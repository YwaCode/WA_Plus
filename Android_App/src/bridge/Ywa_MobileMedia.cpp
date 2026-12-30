#include "Ywa_MobileMedia.h"

#include <QDateTime>

#include "Ywa_CameraStreamManager.h"

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace
{
// 单帧 JPEG 上限（与桌面端 / UDP 视频分片协议一致）
constexpr int kMaxFrameBytes = 8 * 1024 * 1024;

// 画质档位对应的解码输出长边上限；0 表示原画不缩放
int qualityLimit(int quality)
{
    switch (quality)
    {
    case 0: return 0;      // 原画
    case 1: return 1280;   // 高清
    case 2: return 854;    // 标清
    case 3: return 640;    // 流畅
    default: return 1280;
    }
}
} // namespace

// ============================================================ 视频解码线程
Ywa_MobileVideoThread::Ywa_MobileVideoThread(QObject* parent)
    : QThread(parent)
{
}

Ywa_MobileVideoThread::~Ywa_MobileVideoThread()
{
    stop();
}

void Ywa_MobileVideoThread::setQuality(int quality)
{
    _quality.storeRelease(quality);
}

void Ywa_MobileVideoThread::submitFrame(const QByteArray& jpeg)
{
    if (jpeg.isEmpty())
    {
        return;
    }
    QMutexLocker locker(&_mutex);
    // 覆盖式只保留最新一帧：解码跟不上时自动丢旧帧，不积压内存
    _pending = jpeg;
    _hasPending = true;
    _condition.wakeOne();
}

void Ywa_MobileVideoThread::clearPending()
{
    QMutexLocker locker(&_mutex);
    _pending.clear();
    _hasPending = false;
}

void Ywa_MobileVideoThread::stop()
{
    {
        QMutexLocker locker(&_mutex);
        _abort = true;
        _condition.wakeAll();
    }
    wait();
}

void Ywa_MobileVideoThread::run()
{
    for (;;)
    {
        QByteArray jpeg;
        {
            QMutexLocker locker(&_mutex);
            while (!_hasPending && !_abort)
            {
                _condition.wait(&_mutex);
            }
            if (_abort)
            {
                break;
            }
            jpeg = _pending;
            _pending.clear();
            _hasPending = false;
        }
        if (jpeg.isEmpty())
        {
            continue;
        }

        // 独立线程内解码 JPEG：不阻塞界面绘制与手柄指令发送
        QImage image;
        if (!image.loadFromData(jpeg, "JPEG") || image.isNull())
        {
            continue;
        }
        const int limit = qualityLimit(_quality.loadAcquire());
        if (limit > 0 && qMax(image.width(), image.height()) > limit)
        {
            image = image.scaled(limit, limit, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        Q_EMIT frameDecoded(image);
    }
}

// ============================================================ 音频播放线程
Ywa_MobileAudioThread::Ywa_MobileAudioThread(QObject* parent)
    : QThread(parent)
{
}

Ywa_MobileAudioThread::~Ywa_MobileAudioThread()
{
    stop();
}

void Ywa_MobileAudioThread::setEnabled(bool enabled)
{
    _enabled.storeRelease(enabled ? 1 : 0);
    QMutexLocker locker(&_mutex);
    _condition.wakeAll();
}

void Ywa_MobileAudioThread::enqueuePacket(const QByteArray& packet)
{
    if (packet.isEmpty())
    {
        return;
    }
    QMutexLocker locker(&_mutex);
    // 队列上限：极端情况下网络音频包堆积时丢弃旧包，保持实时
    if (_queue.size() > 64)
    {
        _queue.dequeue();
    }
    _queue.enqueue(packet);
    _condition.wakeOne();
}

void Ywa_MobileAudioThread::clearQueue()
{
    QMutexLocker locker(&_mutex);
    _queue.clear();
}

void Ywa_MobileAudioThread::stop()
{
    {
        QMutexLocker locker(&_mutex);
        _abort = true;
        _condition.wakeAll();
    }
    wait();
}

void Ywa_MobileAudioThread::run()
{
#ifdef Q_OS_ANDROID
    QJniEnvironment env;
    QJniObject track;
    jmethodID writeMethod = nullptr;
    int currentRate = 0;
    int currentChannels = 0;
    int currentEncoding = 0;

    auto releaseTrack = [&]() {
        if (track.isValid())
        {
            track.callMethod<void>("stop", "()V");
            track.callMethod<void>("release", "()V");
            if (env->ExceptionCheck())
            {
                env->ExceptionClear();
            }
            track = QJniObject();
        }
        writeMethod = nullptr;
        currentRate = 0;
        currentChannels = 0;
        currentEncoding = 0;
    };

    auto playPacket = [&](const QByteArray& packet) {
        if (packet.size() <= YwaMedia::kAudioHeaderSize)
        {
            return;
        }
        const auto* bytes = reinterpret_cast<const uchar*>(packet.constData());
        const quint32 sampleRate = (static_cast<quint32>(bytes[4]) << 24)
            | (static_cast<quint32>(bytes[5]) << 16)
            | (static_cast<quint32>(bytes[6]) << 8)
            | static_cast<quint32>(bytes[7]);
        const int channels = static_cast<int>(bytes[8]);
        const int sampleFormat = static_cast<int>(bytes[9]);
        // Qt6 QAudioFormat::SampleFormat：1=UInt8 / 2=Int16 / 3=Int32 / 4=Float（0=Unknown）
        // 与下位机手册 Ywa_ProtocolTxAudio.c 一致；Android AudioFormat：
        // ENCODING_PCM_8BIT=3 / ENCODING_PCM_16BIT=2 / ENCODING_PCM_FLOAT=4
        int encoding = 0;
        int bytesPerSample = 0;
        switch (sampleFormat)
        {
        case 1: encoding = 3; bytesPerSample = 1; break;
        case 2: encoding = 2; bytesPerSample = 2; break;
        case 4: encoding = 4; bytesPerSample = 4; break;
        default: return; // Int32 等采样格式 Android AudioTrack 不支持，丢弃该包
        }
        if (sampleRate == 0 || channels <= 0 || channels > 2)
        {
            return;
        }
        const int channelMask = channels == 1 ? 4 : 12; // CHANNEL_OUT_MONO / CHANNEL_OUT_STEREO

        if (!track.isValid() || sampleRate != static_cast<quint32>(currentRate)
            || channels != currentChannels || encoding != currentEncoding)
        {
            releaseTrack();
            const int bufferSize = qMax(4096, static_cast<int>(sampleRate) * channels * bytesPerSample / 5);
            track = QJniObject("android/media/AudioTrack", "(IIIIII)V",
                               3 /* STREAM_MUSIC */, static_cast<jint>(sampleRate), channelMask,
                               encoding, bufferSize, 1 /* MODE_STREAM */);
            if (!track.isValid())
            {
                return;
            }
            // 注意：QJniEnvironment::findClass 返回的是 Qt 缓存的全局引用，不能 DeleteLocalRef（否则 ART abort）
            jclass cls = env.findClass("android/media/AudioTrack");
            if (cls)
            {
                writeMethod = env->GetMethodID(cls, "write", "([BII)I");
                if (env->ExceptionCheck())
                {
                    env->ExceptionClear();
                    writeMethod = nullptr;
                }
            }
            if (!writeMethod)
            {
                releaseTrack();
                return;
            }
            track.callMethod<void>("play", "()V");
            if (env->ExceptionCheck())
            {
                env->ExceptionClear();
                releaseTrack();
                return;
            }
            currentRate = static_cast<int>(sampleRate);
            currentChannels = channels;
            currentEncoding = encoding;
        }

        const int pcmSize = packet.size() - YwaMedia::kAudioHeaderSize;
        jbyteArray array = env->NewByteArray(pcmSize);
        if (!array)
        {
            if (env->ExceptionCheck())
            {
                env->ExceptionClear();
            }
            return;
        }
        env->SetByteArrayRegion(array, 0, pcmSize,
                                reinterpret_cast<const jbyte*>(packet.constData() + YwaMedia::kAudioHeaderSize));
        env->CallIntMethod(track.object<jobject>(), writeMethod, array, 0, pcmSize);
        env->DeleteLocalRef(array);
        if (env->ExceptionCheck())
        {
            env->ExceptionClear();
        }
    };

    for (;;)
    {
        QByteArray packet;
        bool releaseNeeded = false;
        {
            QMutexLocker locker(&_mutex);
            while (!_abort)
            {
                if (!_enabled.loadAcquire())
                {
                    _queue.clear();
                    releaseNeeded = true;
                    break;
                }
                if (!_queue.isEmpty())
                {
                    packet = _queue.dequeue();
                    break;
                }
                _condition.wait(&_mutex);
            }
            if (_abort)
            {
                break;
            }
        }
        if (releaseNeeded)
        {
            releaseTrack();
            QMutexLocker locker(&_mutex);
            while (!_abort && !_enabled.loadAcquire())
            {
                _condition.wait(&_mutex);
            }
            if (_abort)
            {
                break;
            }
            continue;
        }
        if (!packet.isEmpty())
        {
            playPacket(packet);
        }
    }
    releaseTrack();
#else
    // 非 Android 平台仅消费队列，保持接口一致
    for (;;)
    {
        QByteArray packet;
        {
            QMutexLocker locker(&_mutex);
            while (!_abort && (!_enabled.loadAcquire() || _queue.isEmpty()))
            {
                _condition.wait(&_mutex);
            }
            if (_abort)
            {
                break;
            }
            packet = _queue.dequeue();
        }
        Q_UNUSED(packet);
    }
#endif
}

// ============================================================ 媒体桥接类
Ywa_MobileMedia::Ywa_MobileMedia(QObject* parent)
    : QObject(parent)
{
    _videoThread = new Ywa_MobileVideoThread(this);
    connect(_videoThread, &Ywa_MobileVideoThread::frameDecoded, this, &Ywa_MobileMedia::onFrameDecoded,
            Qt::QueuedConnection);
    _videoThread->setQuality(_quality);
    _videoThread->start();

    _audioThread = new Ywa_MobileAudioThread(this);
    _audioThread->start();
}

Ywa_MobileMedia::~Ywa_MobileMedia()
{
    if (_videoThread)
    {
        _videoThread->stop();
    }
    if (_audioThread)
    {
        _audioThread->stop();
    }
}

void Ywa_MobileMedia::setVideoEnabled(bool enabled)
{
    if (_videoEnabled == enabled)
    {
        return;
    }
    _videoEnabled = enabled;
    _receiveBuffer.clear();
    if (_videoThread)
    {
        _videoThread->clearPending();
    }
    if (!enabled)
    {
        clearVideoState();
        setStatusText(QString());
    }
    else
    {
        setStatusText(QStringLiteral("等待视频画面…"));
    }
    Q_EMIT videoEnabledChanged();
}

void Ywa_MobileMedia::setAudioEnabled(bool enabled)
{
    if (_audioEnabled == enabled)
    {
        return;
    }
    _audioEnabled = enabled;
    if (_audioThread)
    {
        _audioThread->setEnabled(enabled);
        if (!enabled)
        {
            _audioThread->clearQueue();
        }
    }
    Q_EMIT audioEnabledChanged();
}

void Ywa_MobileMedia::setQuality(int quality)
{
    const int clamped = qBound(0, quality, 3);
    if (_quality == clamped)
    {
        return;
    }
    _quality = clamped;
    if (_videoThread)
    {
        _videoThread->setQuality(_quality);
    }
    Q_EMIT qualityChanged();
}

QString Ywa_MobileMedia::qualityText() const
{
    switch (_quality)
    {
    case 0: return QStringLiteral("原画");
    case 1: return QStringLiteral("高清");
    case 2: return QStringLiteral("标清");
    case 3: return QStringLiteral("流畅");
    default: return QStringLiteral("高清");
    }
}

void Ywa_MobileMedia::cycleQuality()
{
    setQuality((_quality + 1) % 4);
}

void Ywa_MobileMedia::reset()
{
    _receiveBuffer.clear();
    if (_videoThread)
    {
        _videoThread->clearPending();
    }
    if (_audioThread)
    {
        _audioThread->clearQueue();
    }
    clearVideoState();
    setStatusText(_videoEnabled ? QStringLiteral("等待视频画面…") : QString());
}

void Ywa_MobileMedia::stopAll()
{
    setVideoEnabled(false);
    setAudioEnabled(false);
    reset();
}

void Ywa_MobileMedia::clearVideoState()
{
    const bool hadFrame = !_frame.isNull();
    const bool wasHasVideo = _hasVideo;
    _frame = QImage();
    _hasVideo = false;
    _fpsCounter = 0;
    _fpsWindowStartMs = 0;
    if (hadFrame)
    {
        Q_EMIT frameChanged();
    }
    if (wasHasVideo)
    {
        Q_EMIT hasVideoChanged();
    }
}

void Ywa_MobileMedia::setStatusText(const QString& text)
{
    if (_statusText == text)
    {
        return;
    }
    _statusText = text;
    Q_EMIT statusTextChanged();
}

void Ywa_MobileMedia::onFrameDecoded(const QImage& image)
{
    if (image.isNull())
    {
        return;
    }
    _frame = image;
    const bool first = !_hasVideo;
    _hasVideo = true;
    Q_EMIT frameChanged();
    if (first)
    {
        Q_EMIT hasVideoChanged();
    }

    // 每秒统计一次接收帧率，更新状态文字
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (_fpsWindowStartMs == 0)
    {
        _fpsWindowStartMs = now;
        _fpsCounter = 0;
    }
    ++_fpsCounter;
    const qint64 elapsed = now - _fpsWindowStartMs;
    if (elapsed >= 1000)
    {
        const int fps = static_cast<int>(_fpsCounter * 1000 / elapsed);
        setStatusText(QStringLiteral("%1×%2 · %3 fps").arg(image.width()).arg(image.height()).arg(fps));
        _fpsWindowStartMs = now;
        _fpsCounter = 0;
    }
}

/**
 * @brief 投递一帧 JPEG 数据给解码线程（仅在视频接收开启时）
 */
void Ywa_MobileMedia::handleVideoPayload(const QByteArray& jpeg)
{
    if (!_videoEnabled || !_videoThread || jpeg.isEmpty())
    {
        return;
    }
    _videoThread->submitFrame(jpeg);
}

void Ywa_MobileMedia::handleAudioPacket(const QByteArray& packet)
{
    if (!_audioEnabled || !_audioThread || !YwaMedia::isAudioPacket(packet))
    {
        return;
    }
    _audioThread->enqueuePacket(packet);
}

/**
 * @brief 通信层原始字节流入口（TCP 客户端 / TCP 服务端 / UDP 普通数据）
 * @details 未开启视频与音频接收时直接丢弃，不保留任何缓冲；
 *          开启后按桌面端相同的帧协议重组：1) [4 字节大端长度 + JPEG / YAUD]；
 *          2) 连续原始 JPEG 帧；3) HTTP MJPEG 分段流。
 */
void Ywa_MobileMedia::feedStreamData(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }
    if (!_videoEnabled && !_audioEnabled)
    {
        _receiveBuffer.clear();
        return;
    }
    _receiveBuffer.append(data);
    processReceiveBuffer();
}

/**
 * @brief UDP 视频分片重组后的完整帧包入口
 * @details 本软件发送格式为 [4 字节长度 + JPEG]，也兼容直接 JPEG 帧
 */
void Ywa_MobileMedia::feedUdpVideoPacket(const QByteArray& packet)
{
    if (packet.isEmpty() || !_videoEnabled)
    {
        return;
    }
    const auto* bytes = reinterpret_cast<const uchar*>(packet.constData());
    if (packet.size() > 5)
    {
        const quint32 payloadSize = (static_cast<quint32>(bytes[0]) << 24)
            | (static_cast<quint32>(bytes[1]) << 16)
            | (static_cast<quint32>(bytes[2]) << 8)
            | static_cast<quint32>(bytes[3]);
        if (payloadSize == static_cast<quint32>(packet.size() - 4)
            && bytes[4] == 0xFF && bytes[5] == 0xD8)
        {
            handleVideoPayload(packet.mid(4));
            return;
        }
    }
    if (packet.size() >= 2 && bytes[0] == 0xFF && bytes[1] == 0xD8)
    {
        handleVideoPayload(packet);
        return;
    }
    feedStreamData(packet);
}

/**
 * @brief UDP 音频包入口（UdpManager 已按 'YAUD' 魔数分流）
 */
void Ywa_MobileMedia::feedAudioPacket(const QByteArray& packet)
{
    if (packet.isEmpty())
    {
        return;
    }
    handleAudioPacket(packet);
}

/**
 * @brief 流式重组解析：从 TCP 字节流中切出完整 JPEG 帧与 YAUD 音频包
 */
void Ywa_MobileMedia::processReceiveBuffer()
{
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
            const bool plausibleSize = payloadSize > 0 && payloadSize <= static_cast<quint32>(kMaxFrameBytes);
            bool needMoreSignature = false;
            bool lengthPrefixed = false;
            if (plausibleSize)
            {
                if (_receiveBuffer.size() < 6)
                {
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
                const qsizetype totalSize = 4 + static_cast<qsizetype>(payloadSize);
                if (_receiveBuffer.size() < totalSize)
                {
                    break;
                }
                const QByteArray payload = _receiveBuffer.mid(4, static_cast<qsizetype>(payloadSize));
                _receiveBuffer.remove(0, totalSize);
                if (YwaMedia::isAudioPacket(payload))
                {
                    handleAudioPacket(payload);
                    continue;
                }
                if (_videoEnabled)
                {
                    handleVideoPayload(payload);
                }
                continue;
            }
        }

        // ---------- 格式 2 / 3：原始 JPEG 或 MJPEG 分段流 ----------
        if (_receiveBuffer.size() < 4)
        {
            break;
        }
        int soi = -1;
        for (int i = 0; i + 1 < _receiveBuffer.size(); ++i)
        {
            if (bytes[i] == 0xFF && bytes[i + 1] == 0xD8)
            {
                soi = i;
                break;
            }
        }
        if (soi < 0)
        {
            // 没有帧起始：只保留末尾可能是半个 FF D8 的 1 个字节
            if (static_cast<uchar>(_receiveBuffer.at(_receiveBuffer.size() - 1)) == 0xFF)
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
            if (_receiveBuffer.size() > kMaxFrameBytes)
            {
                _receiveBuffer.clear();
            }
            break;
        }
        const QByteArray jpeg = _receiveBuffer.left(eoi + 1);
        _receiveBuffer.remove(0, eoi + 1);
        if (_videoEnabled)
        {
            handleVideoPayload(jpeg);
        }
    }

    // 防御：缓冲异常增长时丢弃
    if (_receiveBuffer.size() > kMaxFrameBytes + 4)
    {
        _receiveBuffer.clear();
    }
}
