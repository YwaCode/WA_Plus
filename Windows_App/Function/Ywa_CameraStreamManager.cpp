#include "Ywa_CameraStreamManager.h"

#include <QAudioDevice>
#include <QAudioSink>
#include <QAudioSource>
#include <QBuffer>
#include <QCamera>
#include <QCameraDevice>
#include <QCameraFormat>
#include <QIODevice>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QTimer>
#include <QVideoFrame>
#include <QVideoSink>

namespace
{
// 单帧 JPEG 的大小上限：避免异常数据把重组缓冲撑爆
constexpr quint32 kMaxFrameBytes = 8 * 1024 * 1024;
// 单个音频包携带的最大 PCM 字节数（10 字节包头 + 1024 字节 PCM < 1200，避免 UDP 超过常见 MTU 产生 IP 分片）
constexpr int kMaxAudioPcmChunk = 1024;

// 采样格式对应的单采样字节数；非法格式返回 0
int sampleFormatBytes(QAudioFormat::SampleFormat format)
{
    switch (format)
    {
    case QAudioFormat::UInt8:
        return 1;
    case QAudioFormat::Int16:
        return 2;
    case QAudioFormat::Int32:
    case QAudioFormat::Float:
        return 4;
    default:
        return 0;
    }
}

// 按音频包格式封装一块 PCM：'Y''A''U''D' + 采样率(4，大端) + 声道数(1) + 采样格式(1) + PCM
QByteArray buildAudioPacket(const QAudioFormat& format, const char* pcm, int size)
{
    QByteArray packet;
    packet.reserve(YwaMedia::kAudioHeaderSize + size);
    packet.append(YwaMedia::kAudioPacketMagic, 4);

    const quint32 sampleRate = static_cast<quint32>(format.sampleRate());
    packet.append(static_cast<char>((sampleRate >> 24) & 0xFF));
    packet.append(static_cast<char>((sampleRate >> 16) & 0xFF));
    packet.append(static_cast<char>((sampleRate >> 8) & 0xFF));
    packet.append(static_cast<char>(sampleRate & 0xFF));
    packet.append(static_cast<char>(format.channelCount() & 0xFF));
    packet.append(static_cast<char>(static_cast<quint8>(format.sampleFormat())));
    packet.append(pcm, size);
    return packet;
}
} // namespace

Ywa_CameraStreamManager::Ywa_CameraStreamManager(QObject* parent)
    : QObject(parent)
{
}

Ywa_CameraStreamManager::~Ywa_CameraStreamManager()
{
    stopCamera();
}

/**
 * @brief 枚举当前可用的本地摄像头
 */
QList<Ywa_CameraStreamManager::CameraInfo> Ywa_CameraStreamManager::availableCameras()
{
    QList<CameraInfo> cameraList;
    const QList<QCameraDevice> devices = QMediaDevices::videoInputs();
    for (const QCameraDevice& device : devices)
    {
        CameraInfo info;
        info.id = QString::fromUtf8(device.id());
        info.description = device.description().isEmpty() ? info.id : device.description();

        // 取该摄像头支持的最大分辨率作为界面分辨率设置的上限
        QSize maxResolution;
        const QList<QCameraFormat> formats = device.videoFormats();
        for (const QCameraFormat& format : formats)
        {
            const QSize resolution = format.resolution();
            if (resolution.width() * resolution.height() > maxResolution.width() * maxResolution.height())
            {
                maxResolution = resolution;
            }
        }
        info.maxResolution = maxResolution;

        cameraList.append(info);
    }
    return cameraList;
}

void Ywa_CameraStreamManager::setStreamOptions(const QSize& resolution, int fps, int jpegQuality)
{
    if (resolution.isValid() && resolution.width() > 0 && resolution.height() > 0)
    {
        _resolution = resolution;
    }
    _fps = qBound(1, fps, 30);
    _jpegQuality = qBound(10, jpegQuality, 100);
}

/**
 * @brief 启动本地摄像头采集
 * @details 每次启动重新创建 QCamera / QMediaCaptureSession / QVideoSink，停止时统一释放
 */
bool Ywa_CameraStreamManager::startCamera(const QString& cameraId)
{
    if (_isCameraRunning)
    {
        return true;
    }

    const QList<QCameraDevice> devices = QMediaDevices::videoInputs();
    if (devices.isEmpty())
    {
        Q_EMIT cameraError(QStringLiteral("未检测到可用的本地摄像头"));
        return false;
    }

    QCameraDevice selectedDevice = devices.first();
    if (!cameraId.isEmpty())
    {
        for (const QCameraDevice& device : devices)
        {
            if (QString::fromUtf8(device.id()) == cameraId)
            {
                selectedDevice = device;
                break;
            }
        }
    }

    _camera = new QCamera(selectedDevice, this);
    // 选择与目标分辨率最接近且帧率足够的摄像头格式，避免默认高分辨率 / 低帧率格式拖慢每帧转换与预览
    {
        QCameraFormat bestFormat;
        int bestScore = 1 << 30;
        const QList<QCameraFormat> formats = selectedDevice.videoFormats();
        for (const QCameraFormat& format : formats)
        {
            const QSize res = format.resolution();
            if (res.width() < _resolution.width() || res.height() < _resolution.height())
            {
                continue;
            }
            if (format.maxFrameRate() < 24.0)
            {
                continue;
            }
            const int score = (res.width() - _resolution.width()) + (res.height() - _resolution.height());
            if (score < bestScore)
            {
                bestScore = score;
                bestFormat = format;
            }
        }
        if (!bestFormat.isNull())
        {
            _camera->setCameraFormat(bestFormat);
        }
    }
    _captureSession = new QMediaCaptureSession(this);
    _videoSink = new QVideoSink(this);
    _captureSession->setCamera(_camera);
    _captureSession->setVideoSink(_videoSink);

    connect(_videoSink, &QVideoSink::videoFrameChanged, this, &Ywa_CameraStreamManager::onVideoFrame);
    connect(_camera, &QCamera::errorOccurred, this, [this](QCamera::Error error, const QString& errorString) {
        if (error == QCamera::NoError)
        {
            return;
        }
        const QString message = errorString.isEmpty() ? QStringLiteral("本地摄像头打开失败") : errorString;
        // 避免在摄像头自身信号回调里直接析构它，延迟到事件循环下一轮再停止并上报
        QTimer::singleShot(0, this, [this, message]() {
            if (!_isCameraRunning)
            {
                return;
            }
            stopCamera();
            Q_EMIT cameraError(message);
        });
    });

    _frameThrottle.invalidate();
    _isCameraRunning = true;
    _camera->start();
    return true;
}

/**
 * @brief 停止本地摄像头采集并释放相关对象
 */
void Ywa_CameraStreamManager::stopCamera()
{
    _isCameraRunning = false;
    _isSending = false;

    if (_videoSink)
    {
        _videoSink->disconnect(this);
    }
    if (_camera)
    {
        _camera->stop();
        _camera->disconnect(this);
    }
    if (_captureSession)
    {
        _captureSession->setCamera(nullptr);
        _captureSession->disconnect(this);
    }

    delete _captureSession;
    _captureSession = nullptr;
    delete _camera;
    _camera = nullptr;
    delete _videoSink;
    _videoSink = nullptr;
}

void Ywa_CameraStreamManager::setSending(bool sending)
{
    _isSending = sending;
}

/**
 * @brief 采集到一帧画面：按设定帧率节流 → 缩放到目标分辨率 → 通知预览并按需编码为 JPEG 帧包
 */
void Ywa_CameraStreamManager::onVideoFrame(const QVideoFrame& frame)
{
    if (!_isCameraRunning || !frame.isValid())
    {
        return;
    }

    // 按设定帧率丢帧，避免满帧处理占用过高
    const int intervalMs = qMax(1, 1000 / qMax(1, _fps));
    if (_frameThrottle.isValid() && _frameThrottle.elapsed() < intervalMs)
    {
        return;
    }
    _frameThrottle.restart();

    QImage image = frame.toImage();
    if (image.isNull())
    {
        return;
    }
    if (image.size() != _resolution)
    {
        // 实时预览优先流畅：使用快速缩放，避免每帧平滑缩放拖低帧率
        image = image.scaled(_resolution, Qt::KeepAspectRatio, Qt::FastTransformation);
    }

    // 本地预览帧
    Q_EMIT localFrameReady(image);

    if (!_isSending)
    {
        return;
    }

    // 编码为 JPEG
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    if (!buffer.open(QIODevice::WriteOnly))
    {
        return;
    }
    if (!image.save(&buffer, "JPEG", _jpegQuality))
    {
        buffer.close();
        return;
    }
    buffer.close();
    if (jpeg.isEmpty() || static_cast<quint32>(jpeg.size()) > kMaxFrameBytes)
    {
        return;
    }

    // 帧包格式：4 字节大端长度 + JPEG 数据
    const quint32 payloadSize = static_cast<quint32>(jpeg.size());
    QByteArray packet;
    packet.reserve(4 + jpeg.size());
    packet.append(static_cast<char>((payloadSize >> 24) & 0xFF));
    packet.append(static_cast<char>((payloadSize >> 16) & 0xFF));
    packet.append(static_cast<char>((payloadSize >> 8) & 0xFF));
    packet.append(static_cast<char>(payloadSize & 0xFF));
    packet.append(jpeg);

    Q_EMIT encodedFrameReady(packet);
}

/**
 * @brief 收到网络字节流：自动兼容多种常见视频格式并解码出画面
 * @details 支持三种格式，无需发送端特殊改造：
 *          1) [4 字节大端长度 + JPEG]（本软件发送格式，可夹杂 'YAUD' 音频包）；
 *          2) 连续原始 JPEG 帧（每帧 FF D8 ... FF D9，直接拼接发送）；
 *          3) HTTP MJPEG 分段流（multipart/x-mixed-replace 或带边界头 / Content-Length 的 MJPEG，
 *             直接按 JPEG 起始 / 结束标记提取画面，自动忽略分段头与 boundary）。
 *          UDP 每包若是一整帧 JPEG 也会直接按 2) 解出。
 */
void Ywa_CameraStreamManager::appendReceivedData(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }
    _receiveBuffer.append(data);

    while (!_receiveBuffer.isEmpty())
    {
        const auto* bytes = reinterpret_cast<const uchar*>(_receiveBuffer.constData());

        // ---------- 格式 1：4 字节大端长度前缀 + JPEG / YAUD ----------
        if (_receiveBuffer.size() >= 4)
        {
            const quint32 payloadSize = (static_cast<quint32>(bytes[0]) << 24)
                | (static_cast<quint32>(bytes[1]) << 16)
                | (static_cast<quint32>(bytes[2]) << 8)
                | static_cast<quint32>(bytes[3]);
            const bool plausibleSize = payloadSize > 0 && payloadSize <= kMaxFrameBytes;
            bool needMoreSignature = false;
            bool lengthPrefixed = false;
            if (plausibleSize)
            {
                if (_receiveBuffer.size() < 6)
                {
                    // 开头 4 字节看起来像合法长度，但还没收到负载签名，等下一批数据再判断
                    needMoreSignature = true;
                }
                else
                {
                    const bool jpegPayload = bytes[4] == 0xFF && bytes[5] == 0xD8;
                    const bool audioPayload = _receiveBuffer.size() >= 8
                        && bytes[4] == 'Y' && bytes[5] == 'A' && bytes[6] == 'U' && bytes[7] == 'D';
                    lengthPrefixed = jpegPayload || audioPayload;
                }
            }
            if (needMoreSignature)
            {
                break;
            }
            if (lengthPrefixed)
            {
                if (_receiveBuffer.size() < 4 + static_cast<int>(payloadSize))
                {
                    break;
                }
                const QByteArray payload = _receiveBuffer.mid(4, static_cast<int>(payloadSize));
                _receiveBuffer.remove(0, 4 + static_cast<int>(payloadSize));
                if (YwaMedia::isAudioPacket(payload))
                {
                    Q_EMIT audioPacketReceived(payload);
                    continue;
                }
                if (!_videoDecodeEnabled)
                {
                    continue;
                }
                QImage frame;
                if (frame.loadFromData(payload, "JPEG") && !frame.isNull())
                {
                    Q_EMIT remoteFrameReady(frame);
                }
                continue;
            }
        }

        // ---------- 格式 2 / 3：原始 JPEG 或 MJPEG 分段流 ----------
        // 不足 4 字节时先保留，等下一批数据（避免把长度前缀的前几个字节误当噪声清掉）
        if (_receiveBuffer.size() < 4)
        {
            break;
        }
        // 找 JPEG 起始标记 FF D8，丢弃其前面的分段头 / boundary / 噪声
        int soi = -1;
        for (int i = 0; i + 1 < _receiveBuffer.size(); ++i)
        {
            const auto* current = reinterpret_cast<const uchar*>(_receiveBuffer.constData());
            if (current[i] == 0xFF && current[i + 1] == 0xD8)
            {
                soi = i;
                break;
            }
        }
        if (soi < 0)
        {
            // 没有起点：只保留末尾可能是半个 FF D8 的 1 个字节，避免段头撑大缓冲
            if (!_receiveBuffer.isEmpty()
                && static_cast<uchar>(_receiveBuffer.at(_receiveBuffer.size() - 1)) == 0xFF)
            {
                _receiveBuffer = _receiveBuffer.right(1);
            }
            else
            {
                _receiveBuffer.clear();
            }
            break;
        }
        if (soi > 0)
        {
            _receiveBuffer.remove(0, soi);
        }

        // 找 JPEG 结束标记 FF D9
        int eoi = -1;
        {
            const auto* current = reinterpret_cast<const uchar*>(_receiveBuffer.constData());
            for (int i = 2; i + 1 < _receiveBuffer.size(); ++i)
            {
                if (current[i] == 0xFF && current[i + 1] == 0xD9)
                {
                    eoi = i + 1;
                    break;
                }
            }
        }
        if (eoi < 0)
        {
            if (_receiveBuffer.size() > static_cast<int>(kMaxFrameBytes))
            {
                _receiveBuffer.clear();
            }
            break;
        }
        const QByteArray jpeg = _receiveBuffer.left(eoi + 1);
        _receiveBuffer.remove(0, eoi + 1);
        if (!_videoDecodeEnabled)
        {
            continue;
        }
        QImage frame;
        if (frame.loadFromData(jpeg, "JPEG") && !frame.isNull())
        {
            Q_EMIT remoteFrameReady(frame);
        }
    }

    // 防御：极端情况下缓冲仍异常增长时丢弃
    if (_receiveBuffer.size() > static_cast<int>(kMaxFrameBytes) + 4)
    {
        _receiveBuffer.clear();
    }
}

void Ywa_CameraStreamManager::resetReceiveBuffer()
{
    _receiveBuffer.clear();
}

// ============================================================================
// Ywa_AudioStreamManager：麦克风采集与扬声器播放
// ============================================================================

Ywa_AudioStreamManager::Ywa_AudioStreamManager(QObject* parent)
    : QObject(parent)
{
}

Ywa_AudioStreamManager::~Ywa_AudioStreamManager()
{
    stopCapture();
    releaseSink();
}

/**
 * @brief 枚举当前可用的麦克风
 */
QList<Ywa_AudioStreamManager::AudioDeviceInfo> Ywa_AudioStreamManager::availableInputs()
{
    QList<AudioDeviceInfo> deviceList;
    const QList<QAudioDevice> devices = QMediaDevices::audioInputs();
    for (const QAudioDevice& device : devices)
    {
        AudioDeviceInfo info;
        info.id = QString::fromUtf8(device.id());
        info.description = device.description().isEmpty() ? info.id : device.description();
        deviceList.append(info);
    }
    return deviceList;
}

/**
 * @brief 枚举当前可用的扬声器
 */
QList<Ywa_AudioStreamManager::AudioDeviceInfo> Ywa_AudioStreamManager::availableOutputs()
{
    QList<AudioDeviceInfo> deviceList;
    const QList<QAudioDevice> devices = QMediaDevices::audioOutputs();
    for (const QAudioDevice& device : devices)
    {
        AudioDeviceInfo info;
        info.id = QString::fromUtf8(device.id());
        info.description = device.description().isEmpty() ? info.id : device.description();
        deviceList.append(info);
    }
    return deviceList;
}

/**
 * @brief 按设备 id 查找麦克风；找不到时退回系统默认麦克风
 */
QAudioDevice Ywa_AudioStreamManager::findInputDevice(const QString& deviceId) const
{
    if (!deviceId.isEmpty())
    {
        const QList<QAudioDevice> devices = QMediaDevices::audioInputs();
        for (const QAudioDevice& device : devices)
        {
            if (QString::fromUtf8(device.id()) == deviceId)
            {
                return device;
            }
        }
    }
    return QMediaDevices::defaultAudioInput();
}

/**
 * @brief 按设备 id 查找扬声器；找不到时退回系统默认扬声器
 */
QAudioDevice Ywa_AudioStreamManager::findOutputDevice(const QString& deviceId) const
{
    if (!deviceId.isEmpty())
    {
        const QList<QAudioDevice> devices = QMediaDevices::audioOutputs();
        for (const QAudioDevice& device : devices)
        {
            if (QString::fromUtf8(device.id()) == deviceId)
            {
                return device;
            }
        }
    }
    return QMediaDevices::defaultAudioOutput();
}

/**
 * @brief 启动麦克风采集
 * @details 使用设备首选格式采集（保证设备支持），读取到的 PCM 按采样帧边界切块后
 *          封装为音频包通过 audioFrameReady 发出；启动失败时发出 audioError
 */
bool Ywa_AudioStreamManager::startCapture(const QString& deviceId)
{
    stopCapture();

    const QAudioDevice device = findInputDevice(deviceId);
    if (device.isNull())
    {
        Q_EMIT audioError(QStringLiteral("未检测到可用的麦克风"));
        return false;
    }

    QAudioFormat format = device.preferredFormat();
    if (!format.isValid() || format.sampleRate() <= 0 || format.channelCount() <= 0
        || sampleFormatBytes(format.sampleFormat()) <= 0)
    {
        // 首选格式异常时退回 16kHz 单声道 16 位 PCM
        format = QAudioFormat();
        format.setSampleRate(16000);
        format.setChannelCount(1);
        format.setSampleFormat(QAudioFormat::Int16);
    }

    _source = new QAudioSource(device, format, this);
    if (_source->isNull())
    {
        releaseSource();
        Q_EMIT audioError(QStringLiteral("麦克风启动失败"));
        return false;
    }

    _captureFormat = format;
    _captureDevice = _source->start();
    if (!_captureDevice)
    {
        releaseSource();
        Q_EMIT audioError(QStringLiteral("麦克风打开失败，请检查设备是否被占用"));
        return false;
    }

    connect(_captureDevice, &QIODevice::readyRead, this, &Ywa_AudioStreamManager::onCaptureReadyRead);
    _isCapturing = true;
    return true;
}

/**
 * @brief 停止麦克风采集并释放相关对象
 */
void Ywa_AudioStreamManager::stopCapture()
{
    releaseSource();
}

void Ywa_AudioStreamManager::releaseSource()
{
    if (_captureDevice)
    {
        _captureDevice->disconnect(this);
        _captureDevice = nullptr;
    }
    if (_source)
    {
        _source->stop();
        _source->disconnect(this);
        delete _source;
        _source = nullptr;
    }
    _isCapturing = false;
}

/**
 * @brief 读取采集到的 PCM，按采样帧边界切块并封装成音频包发出
 */
void Ywa_AudioStreamManager::onCaptureReadyRead()
{
    if (!_captureDevice || !_isCapturing)
    {
        return;
    }
    const QByteArray pcm = _captureDevice->readAll();
    if (pcm.isEmpty())
    {
        return;
    }

    // 切块大小取采样帧字节数的整数倍，避免把一个采样帧拆到两个包里
    const int sampleBytes = sampleFormatBytes(_captureFormat.sampleFormat());
    const int frameBytes = qMax(1, _captureFormat.channelCount() * sampleBytes);
    const int chunkSize = qMax(frameBytes, (kMaxAudioPcmChunk / frameBytes) * frameBytes);

    int offset = 0;
    while (offset < pcm.size())
    {
        const int size = qMin(chunkSize, static_cast<int>(pcm.size()) - offset);
        Q_EMIT audioFrameReady(buildAudioPacket(_captureFormat, pcm.constData() + offset, size));
        offset += size;
    }
}

/**
 * @brief 选择扬声器设备；设备变化后释放当前播放器，下一包音频到来时按新设备重建
 */
void Ywa_AudioStreamManager::setOutputDevice(const QString& deviceId)
{
    if (_outputDeviceId == deviceId)
    {
        return;
    }
    _outputDeviceId = deviceId;
    releaseSink();
}

/**
 * @brief 开启 / 关闭语音播放
 */
void Ywa_AudioStreamManager::setPlaybackEnabled(bool enabled)
{
    if (_isPlaybackEnabled == enabled)
    {
        return;
    }
    _isPlaybackEnabled = enabled;
    if (!enabled)
    {
        releaseSink();
    }
}

/**
 * @brief 播放一包收到的音频数据
 * @details 按包头里的采样率 / 声道 / 采样格式创建 QAudioSink（格式或输出设备变化时重建），
 *          再把 PCM 写入扬声器
 */
void Ywa_AudioStreamManager::playAudioPacket(const QByteArray& packet)
{
    if (!_isPlaybackEnabled || !YwaMedia::isAudioPacket(packet))
    {
        return;
    }

    const auto* bytes = reinterpret_cast<const uchar*>(packet.constData());
    const quint32 sampleRate = (static_cast<quint32>(bytes[4]) << 24)
        | (static_cast<quint32>(bytes[5]) << 16)
        | (static_cast<quint32>(bytes[6]) << 8)
        | static_cast<quint32>(bytes[7]);
    const int channels = static_cast<int>(bytes[8]);
    const auto sampleFormat = static_cast<QAudioFormat::SampleFormat>(bytes[9]);
    if (sampleRate == 0 || channels <= 0 || sampleFormatBytes(sampleFormat) <= 0)
    {
        return;
    }

    QAudioFormat format;
    format.setSampleRate(static_cast<int>(sampleRate));
    format.setChannelCount(channels);
    format.setSampleFormat(sampleFormat);

    if (!_sink || _sinkFormat != format)
    {
        releaseSink();

        const QAudioDevice device = findOutputDevice(_outputDeviceId);
        if (device.isNull())
        {
            Q_EMIT audioError(QStringLiteral("未检测到可用的扬声器"));
            return;
        }

        // 输出设备不支持对端格式时退回设备首选格式，保证能出声
        const QAudioFormat playFormat = device.isFormatSupported(format) ? format : device.preferredFormat();
        _sink = new QAudioSink(device, playFormat, this);
        if (_sink->isNull())
        {
            releaseSink();
            Q_EMIT audioError(QStringLiteral("扬声器启动失败"));
            return;
        }
        _sinkFormat = format;
        // 约 200ms 缓冲，减少网络抖动导致的断音
        _sink->setBufferSize(qMax<qsizetype>(4096, playFormat.bytesForDuration(200000)));
        _sinkDevice = _sink->start();
        if (!_sinkDevice)
        {
            releaseSink();
            Q_EMIT audioError(QStringLiteral("扬声器打开失败"));
            return;
        }
    }

    if (_sinkDevice)
    {
        _sinkDevice->write(packet.constData() + YwaMedia::kAudioHeaderSize,
                           static_cast<qint64>(packet.size() - YwaMedia::kAudioHeaderSize));
    }
}

void Ywa_AudioStreamManager::releaseSink()
{
    _sinkDevice = nullptr;
    if (_sink)
    {
        _sink->stop();
        _sink->disconnect(this);
        delete _sink;
        _sink = nullptr;
    }
    _sinkFormat = QAudioFormat();
}
