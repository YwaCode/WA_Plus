#ifndef YWA_CAMERASTREAMMANAGER_H
#define YWA_CAMERASTREAMMANAGER_H

#include <QAudioFormat>
#include <QByteArray>
#include <QElapsedTimer>
#include <QImage>
#include <QList>
#include <QObject>
#include <QSize>
#include <QString>

class QAudioDevice;
class QAudioSink;
class QAudioSource;
class QCamera;
class QIODevice;
class QMediaCaptureSession;
class QVideoSink;
class QVideoFrame;

namespace YwaMedia
{
// 音频包魔数与固定头长度：'Y''A''U''D'(4) + 采样率(4，大端) + 声道数(1) + 采样格式(1，QAudioFormat::SampleFormat) + PCM 数据
inline constexpr char kAudioPacketMagic[4] = {'Y', 'A', 'U', 'D'};
inline constexpr int kAudioHeaderSize = 10;

inline bool isAudioPacket(const QByteArray& data)
{
    return data.size() > kAudioHeaderSize
        && data.at(0) == kAudioPacketMagic[0]
        && data.at(1) == kAudioPacketMagic[1]
        && data.at(2) == kAudioPacketMagic[2]
        && data.at(3) == kAudioPacketMagic[3];
}

/**
 * @brief 粗判一段收到的字节是不是视频帧（JPEG / 长度前缀帧包 / 帧中间分片）
 * @details 供通信页文本显示、调试页数据解析等非视频消费者过滤视频字节，
 *          避免共享连接时把大块 JPEG 二进制当文本格式化 / 逐行解析造成界面卡顿。
 *          文本命令（含中文 UTF-8）不会包含控制字符，因此不会被误判。
 */
inline bool looksLikeVideoData(const QByteArray& data)
{
    const int size = static_cast<int>(data.size());
    if (size <= 0)
    {
        return false;
    }
    const auto* bytes = reinterpret_cast<const unsigned char*>(data.constData());

    // 1) [4 字节大端长度 + JPEG / YAUD] 帧包（本软件 TCP 视频 / 音频帧格式）
    if (size >= 5)
    {
        const quint32 payloadSize = (static_cast<quint32>(bytes[0]) << 24)
            | (static_cast<quint32>(bytes[1]) << 16)
            | (static_cast<quint32>(bytes[2]) << 8)
            | static_cast<quint32>(bytes[3]);
        if (payloadSize > 0 && payloadSize <= 8 * 1024 * 1024)
        {
            if (bytes[4] == 0xFF && (size == 5 || bytes[5] == 0xD8))
            {
                return true;
            }
            if (size >= 8 && bytes[4] == 'Y' && bytes[5] == 'A' && bytes[6] == 'U' && bytes[7] == 'D')
            {
                return true;
            }
        }
    }

    // 2) 直接以 JPEG 起始标记 FF D8 开头（原始 JPEG / MJPEG 分段流）
    if (size >= 2 && bytes[0] == 0xFF && bytes[1] == 0xD8)
    {
        return true;
    }

    // 3) 帧中间分片：包含 JPEG 起始 / 结束标记，或控制字符占比明显高于文本
    if (size >= 32)
    {
        int controlBytes = 0;
        int jpegMarkers = 0;
        for (int i = 0; i < size; ++i)
        {
            const unsigned char b = bytes[i];
            if (b == 0xFF && i + 1 < size && (bytes[i + 1] == 0xD8 || bytes[i + 1] == 0xD9))
            {
                ++jpegMarkers;
            }
            else if ((b < 0x20 && b != '\r' && b != '\n' && b != '\t') || b == 0x7F)
            {
                ++controlBytes;
            }
        }
        if (jpegMarkers > 0)
        {
            return true;
        }
        if (size >= 64 && controlBytes * 100 >= size * 3)
        {
            return true;
        }
    }
    return false;
}
} // namespace YwaMedia

/**
 * @brief 本地摄像头采集与视频流编解码管理类（业务 / 数据层）
 * @details 负责：
 *          - 枚举 / 选择本地摄像头；
 *          - 通过 QCamera + QMediaCaptureSession + QVideoSink 采集画面并限制帧率；
 *          - 按设定分辨率 / 画质把帧编码为 JPEG，封装成 [4 字节大端长度 + JPEG 数据] 的帧包，
 *            通过 encodedFrameReady 交给网络层（TCP）发送；
 *          - 对网络层收到的字节流按同一帧协议重组、解码，通过 remoteFrameReady 通知界面显示；
 *          不依赖任何界面控件。
 */
class Ywa_CameraStreamManager : public QObject
{
    Q_OBJECT

public:
    struct CameraInfo
    {
        QString id;
        QString description;
        // 该摄像头支持的最大分辨率（无法获取时无效），作为界面分辨率设置的上限
        QSize maxResolution;
    };

    explicit Ywa_CameraStreamManager(QObject* parent = nullptr);
    ~Ywa_CameraStreamManager() override;

    // 当前可用摄像头列表（按系统枚举顺序）
    static QList<CameraInfo> availableCameras();

    // 发送参数：输出分辨率 / 帧率（1~30）/ JPEG 画质（10~100）
    void setStreamOptions(const QSize& resolution, int fps, int jpegQuality);

    // 启动 / 停止本地摄像头采集；启动失败返回 false 或通过 cameraError 通知
    bool startCamera(const QString& cameraId);
    void stopCamera();
    bool isCameraRunning() const { return _isCameraRunning; }

    // 是否把采集到的画面编码后通过 encodedFrameReady 发出（需摄像头已启动）
    void setSending(bool sending);
    bool isSending() const { return _isSending; }

    // 喂入 TCP 收到的字节流：按帧协议重组并解码为 QImage
    void appendReceivedData(const QByteArray& data);
    // 是否解码视频帧为画面（页面/控件隐藏时关闭可避免后台无谓解码；音频包仍正常解析）
    void setVideoDecodeEnabled(bool enabled) { _videoDecodeEnabled = enabled; }
    // 切换连接前清空接收重组缓冲，避免残留半包影响新连接
    void resetReceiveBuffer();

Q_SIGNALS:
    void localFrameReady(const QImage& frame);
    void remoteFrameReady(const QImage& frame);
    void encodedFrameReady(const QByteArray& packet);
    void cameraError(const QString& message);
    // 从 TCP 流中解析出的一包音频数据（格式见 YwaMedia::kAudioHeaderSize 注释）
    void audioPacketReceived(const QByteArray& packet);

private:
    void onVideoFrame(const QVideoFrame& frame);

    QCamera* _camera{nullptr};
    QMediaCaptureSession* _captureSession{nullptr};
    QVideoSink* _videoSink{nullptr};
    bool _isCameraRunning{false};
    bool _isSending{false};

    QSize _resolution{640, 480};
    int _fps{15};
    int _jpegQuality{70};

    QElapsedTimer _frameThrottle;
    QByteArray _receiveBuffer;
    bool _videoDecodeEnabled{true};
};

/**
 * @brief 本地麦克风采集与扬声器播放管理类（业务 / 数据层）
 * @details 负责：
 *          - 枚举 / 选择本地麦克风与扬声器；
 *          - 通过 QAudioSource 采集麦克风 PCM，按音频包格式（YwaMedia::kAudioHeaderSize 头部 + PCM）
 *            切块后通过 audioFrameReady 交给网络层（TCP / UDP）发送；
 *          - 收到对端音频包后按包头格式通过 QAudioSink 写入扬声器播放；
 *          不依赖任何界面控件。
 */
class Ywa_AudioStreamManager : public QObject
{
    Q_OBJECT

public:
    struct AudioDeviceInfo
    {
        QString id;
        QString description;
    };

    explicit Ywa_AudioStreamManager(QObject* parent = nullptr);
    ~Ywa_AudioStreamManager() override;

    // 当前可用的麦克风 / 扬声器列表
    static QList<AudioDeviceInfo> availableInputs();
    static QList<AudioDeviceInfo> availableOutputs();

    // 麦克风采集：启动 / 停止；启动失败返回 false 并发出 audioError
    bool startCapture(const QString& deviceId);
    void stopCapture();
    bool isCapturing() const { return _isCapturing; }

    // 扬声器播放：选择输出设备 / 开启关闭播放；收到的音频包通过 playAudioPacket 播放
    void setOutputDevice(const QString& deviceId);
    void setPlaybackEnabled(bool enabled);
    bool isPlaybackEnabled() const { return _isPlaybackEnabled; }
    void playAudioPacket(const QByteArray& packet);

Q_SIGNALS:
    // 采集到一块已封装的音频包（格式见 YwaMedia::kAudioHeaderSize 注释）
    void audioFrameReady(const QByteArray& audioPacket);
    void audioError(const QString& message);

private:
    void onCaptureReadyRead();
    void releaseSource();
    void releaseSink();
    QAudioDevice findInputDevice(const QString& deviceId) const;
    QAudioDevice findOutputDevice(const QString& deviceId) const;

    // 麦克风采集
    QAudioSource* _source{nullptr};
    QIODevice* _captureDevice{nullptr};
    QAudioFormat _captureFormat;
    bool _isCapturing{false};

    // 扬声器播放
    QAudioSink* _sink{nullptr};
    QIODevice* _sinkDevice{nullptr};
    QAudioFormat _sinkFormat;
    QString _outputDeviceId;
    bool _isPlaybackEnabled{false};
};

#endif // YWA_CAMERASTREAMMANAGER_H
