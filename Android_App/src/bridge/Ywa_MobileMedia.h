#ifndef YWA_MOBILEMEDIA_H
#define YWA_MOBILEMEDIA_H

#include <QAtomicInt>
#include <QByteArray>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQueue>
#include <QString>
#include <QThread>
#include <QWaitCondition>

/**
 * @brief 安卓端实时视频解码线程（独立于界面线程与通信线程）
 * @details 只保留最新一帧待解码 JPEG（解码跟不上时自动丢弃旧帧，不积压），
 *          在线程内用 QImage 解码（QtGui 内置 JPEG 插件，不依赖 Qt Multimedia），
 *          按画质档位缩放后通过 frameDecoded 信号交回主线程显示。
 */
class Ywa_MobileVideoThread : public QThread
{
    Q_OBJECT

public:
    explicit Ywa_MobileVideoThread(QObject* parent = nullptr);
    ~Ywa_MobileVideoThread() override;

    // 画质档位：0 原画（不缩放）/ 1 高清（长边≤1280）/ 2 标清（长边≤854）/ 3 流畅（长边≤640）
    void setQuality(int quality);
    // 投递一帧 JPEG 数据：覆盖尚未解码的旧帧
    void submitFrame(const QByteArray& jpeg);
    void clearPending();
    void stop();

Q_SIGNALS:
    void frameDecoded(const QImage& image);

protected:
    void run() override;

private:
    QMutex _mutex;
    QWaitCondition _condition;
    QByteArray _pending;
    bool _hasPending{false};
    bool _abort{false};
    QAtomicInt _quality{1};
};

/**
 * @brief 安卓端实时音频播放线程（独立线程 + Android AudioTrack）
 * @details 接收 'YAUD' 音频包（采样率 / 声道 / 采样格式 + PCM），
 *          通过 JNI 直接调用 android.media.AudioTrack 播放，不使用 Qt Multimedia，
 *          不申请录音权限、不采集任何音频输入，仅播放对端推送的声音。
 */
class Ywa_MobileAudioThread : public QThread
{
    Q_OBJECT

public:
    explicit Ywa_MobileAudioThread(QObject* parent = nullptr);
    ~Ywa_MobileAudioThread() override;

    void setEnabled(bool enabled);
    void enqueuePacket(const QByteArray& packet);
    void clearQueue();
    void stop();

protected:
    void run() override;

private:
    QMutex _mutex;
    QWaitCondition _condition;
    QQueue<QByteArray> _queue;
    QAtomicInt _enabled{0};
    bool _abort{false};
};

/**
 * @brief 安卓端实时视频 / 音频接收桥接类（业务层，不依赖界面控件）
 * @details 数据来源（main.cpp 中连接）：
 *          - 通信桥的原始数据流（TCP 客户端 / TCP 服务端 / UDP 普通数据）：按本软件帧协议
 *            [4 字节大端长度 + JPEG / YAUD] 与原始 JPEG / MJPEG 流重组解析；
 *          - UDP 视频分片重组后的完整帧包、UDP 音频包。
 *          视频解码在独立线程执行，音频播放经独立线程 + AudioTrack，均不阻塞界面与手柄发送；
 *          视频 / 音频默认关闭，仅在用户主动开启且连接成功后接收处理。
 */
class Ywa_MobileMedia : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool videoEnabled READ videoEnabled WRITE setVideoEnabled NOTIFY videoEnabledChanged)
    Q_PROPERTY(bool audioEnabled READ audioEnabled WRITE setAudioEnabled NOTIFY audioEnabledChanged)
    Q_PROPERTY(int quality READ quality WRITE setQuality NOTIFY qualityChanged)
    Q_PROPERTY(QString qualityText READ qualityText NOTIFY qualityChanged)
    Q_PROPERTY(QImage frame READ frame NOTIFY frameChanged)
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY hasVideoChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)

public:
    explicit Ywa_MobileMedia(QObject* parent = nullptr);
    ~Ywa_MobileMedia() override;

    bool videoEnabled() const { return _videoEnabled; }
    void setVideoEnabled(bool enabled);
    bool audioEnabled() const { return _audioEnabled; }
    void setAudioEnabled(bool enabled);
    int quality() const { return _quality; }
    void setQuality(int quality);
    QString qualityText() const;
    QImage frame() const { return _frame; }
    bool hasVideo() const { return _hasVideo; }
    QString statusText() const { return _statusText; }

    // 通信层数据入口（主线程调用）
    void feedStreamData(const QByteArray& data);
    void feedUdpVideoPacket(const QByteArray& packet);
    void feedAudioPacket(const QByteArray& packet);

    // 断开连接 / 清空缓存（保持开关状态，重连后继续接收）
    Q_INVOKABLE void reset();
    // 退出手柄控制台：关闭视频与音频接收并清空画面
    Q_INVOKABLE void stopAll();
    // 顶栏画质按钮：原画 → 高清 → 标清 → 流畅 循环切换
    Q_INVOKABLE void cycleQuality();

Q_SIGNALS:
    void videoEnabledChanged();
    void audioEnabledChanged();
    void qualityChanged();
    void frameChanged();
    void hasVideoChanged();
    void statusTextChanged();

private:
    void processReceiveBuffer();
    void handleVideoPayload(const QByteArray& jpeg);
    void handleAudioPacket(const QByteArray& packet);
    void setStatusText(const QString& text);
    void onFrameDecoded(const QImage& image);
    void clearVideoState();

    bool _videoEnabled{false};
    bool _audioEnabled{false};
    int _quality{1};
    QImage _frame;
    bool _hasVideo{false};
    QString _statusText;
    QByteArray _receiveBuffer;
    int _fpsCounter{0};
    qint64 _fpsWindowStartMs{0};

    Ywa_MobileVideoThread* _videoThread{nullptr};
    Ywa_MobileAudioThread* _audioThread{nullptr};
};

#endif // YWA_MOBILEMEDIA_H
