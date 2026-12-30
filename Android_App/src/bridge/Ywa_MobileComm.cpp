#include "Ywa_MobileComm.h"

#include <QAbstractSocket>
#include <QCoreApplication>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QPermissions>
#include <QStringDecoder>
#include <QVariantMap>

#include "Ywa_BluetoothManager.h"
#include "Ywa_CameraStreamManager.h"
#include "Ywa_TcpClientManager.h"
#include "Ywa_TcpServerManager.h"
#include "Ywa_UdpManager.h"

Ywa_MobileComm::Ywa_MobileComm(QObject* parent)
    : QObject(parent)
    , _loopTimer(new QTimer(this))
    , _tcpClient(new Ywa_TcpClientManager(this))
    , _tcpServer(new Ywa_TcpServerManager(this))
    , _udp(new Ywa_UdpManager(this))
    , _bluetooth(new Ywa_BluetoothManager(this))
{
    // 默认连接参数：本机当前 IP + 8080 端口（与桌面端习惯一致，UDP 远程 / 本地端口也默认 8080）
    _deviceIp = localIpAddress();
    _endpoints.insert(QStringLiteral("tcpClient"), Endpoint{_deviceIp, 8080, 0});
    _endpoints.insert(QStringLiteral("tcpServer"), Endpoint{QStringLiteral("0.0.0.0"), 8080, 0});
    _endpoints.insert(QStringLiteral("udp"), Endpoint{_deviceIp, 8080, 8080});
    _endpoints.insert(QStringLiteral("bluetooth"), Endpoint{QString(), 0, 0});
    const Endpoint initial = _endpoints.value(_protocol);
    _host = initial.host;
    _port = initial.port;
    _localPort = initial.localPort;

    _loopTimer->setInterval(_loopIntervalMs);
    connect(_loopTimer, &QTimer::timeout, this, [this]() {
        if (!_connected)
        {
            stopLoopSend();
            return;
        }
        sendText(_loopText, _loopAppendNewLine);
    });

    bindManagerSignals();
    bindBluetoothSignals();
}

Ywa_MobileComm::~Ywa_MobileComm()
{
    if (_loopTimer)
    {
        _loopTimer->stop();
    }
    _tcpClient->disconnectFromHost();
    _tcpServer->stopListen();
    _udp->closeSocket();
    _bluetooth->disconnectFromHost();
}

/**
 * @brief 获取本机当前 IPv4 地址：优先已启用的 Wi-Fi / 以太网接口，跳过回环与链路本地地址
 */
QString Ywa_MobileComm::localIpAddress()
{
    QString fallback;
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces)
    {
        const QNetworkInterface::InterfaceFlags flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || (flags & QNetworkInterface::IsLoopBack))
        {
            continue;
        }
        const bool preferred = iface.type() == QNetworkInterface::Wifi
            || iface.type() == QNetworkInterface::Ethernet;
        const QList<QNetworkAddressEntry> entries = iface.addressEntries();
        for (const QNetworkAddressEntry& entry : entries)
        {
            const QHostAddress address = entry.ip();
            if (address.protocol() != QAbstractSocket::IPv4Protocol)
            {
                continue;
            }
            const QString text = address.toString();
            if (text.startsWith(QLatin1String("169.254.")) || text == QLatin1String("127.0.0.1"))
            {
                continue;
            }
            if (preferred)
            {
                return text;
            }
            if (fallback.isEmpty())
            {
                fallback = text;
            }
        }
    }
    return fallback.isEmpty() ? QStringLiteral("127.0.0.1") : fallback;
}

/**
 * @brief 刷新本机 IP：仍使用旧默认 IP 的协议地址同步为新 IP，手动改过的地址保持不变
 */
void Ywa_MobileComm::refreshLocalIp()
{
    const QString newIp = localIpAddress();
    if (newIp == _deviceIp)
    {
        return;
    }
    const QString oldIp = _deviceIp;
    _deviceIp = newIp;
    Q_EMIT deviceIpChanged();

    for (auto it = _endpoints.begin(); it != _endpoints.end(); ++it)
    {
        if (it.value().host == oldIp || it.value().host.isEmpty())
        {
            it.value().host = newIp;
        }
    }
    if (_host == oldIp || _host.isEmpty())
    {
        _host = newIp;
        Q_EMIT hostChanged();
    }
}

/**
 * @brief 绑定三个连接管理器的信号到界面状态（只处理当前协议的管理器）
 */
void Ywa_MobileComm::bindManagerSignals()
{
    // ---------------- TCP 客户端 ----------------
    connect(_tcpClient, &Ywa_TcpClientManager::connected, this, [this]() {
        if (_protocol != QLatin1String("tcpClient"))
        {
            return;
        }
        setConnected(true);
        setStateText(QStringLiteral("已连接 %1:%2").arg(_host).arg(_port));
    });
    connect(_tcpClient, &Ywa_TcpClientManager::disconnected, this, [this]() {
        if (_protocol != QLatin1String("tcpClient"))
        {
            return;
        }
        const bool wasConnected = _connected;
        stopLoopSend();
        setConnected(false);
        if (wasConnected)
        {
            setStateText(QStringLiteral("连接已断开"));
        }
    });
    connect(_tcpClient, &Ywa_TcpClientManager::errorOccurred, this, [this](const QString& message) {
        if (_protocol != QLatin1String("tcpClient"))
        {
            return;
        }
        stopLoopSend();
        setConnected(false);
        setStateText(QStringLiteral("连接失败：%1").arg(message));
    });
    connect(_tcpClient, &Ywa_TcpClientManager::dataReceived, this, [this](const QByteArray& data) {
        if (_protocol != QLatin1String("tcpClient"))
        {
            return;
        }
        appendReceived(data, true);
    });

    // ---------------- TCP 服务端 ----------------
    connect(_tcpServer, &Ywa_TcpServerManager::listening, this, [this]() {
        if (_protocol != QLatin1String("tcpServer"))
        {
            return;
        }
        setConnected(true);
        setStateText(_clientCount > 0 ? QStringLiteral("%1 个客户端已接入").arg(_clientCount)
                                      : QStringLiteral("监听端口 %1 · 等待客户端").arg(_port));
    });
    connect(_tcpServer, &Ywa_TcpServerManager::listenFailed, this, [this](const QString& message) {
        if (_protocol != QLatin1String("tcpServer"))
        {
            return;
        }
        setConnected(false);
        setStateText(QStringLiteral("监听失败：%1").arg(message));
    });
    connect(_tcpServer, &Ywa_TcpServerManager::clientCountChanged, this, [this](int count) {
        if (_protocol != QLatin1String("tcpServer"))
        {
            return;
        }
        if (_clientCount == count)
        {
            return;
        }
        _clientCount = count;
        Q_EMIT clientCountChanged();
        Q_EMIT canSendChanged();
        if (_connected)
        {
            setStateText(count > 0 ? QStringLiteral("%1 个客户端已接入").arg(count)
                                   : QStringLiteral("监听端口 %1 · 等待客户端").arg(_port));
        }
    });
    connect(_tcpServer, &Ywa_TcpServerManager::stopped, this, [this]() {
        if (_protocol != QLatin1String("tcpServer"))
        {
            return;
        }
        stopLoopSend();
        setConnected(false);
        if (_clientCount != 0)
        {
            _clientCount = 0;
            Q_EMIT clientCountChanged();
        }
        setStateText(QStringLiteral("未连接"));
    });
    connect(_tcpServer, &Ywa_TcpServerManager::dataReceived, this, [this](const QByteArray& data) {
        if (_protocol != QLatin1String("tcpServer"))
        {
            return;
        }
        appendReceived(data, true);
    });

    // ---------------- UDP ----------------
    connect(_udp, &Ywa_UdpManager::bound, this, [this]() { onUdpBound(); });
    connect(_udp, &Ywa_UdpManager::bindFailed, this, [this](const QString& message) {
        if (_protocol != QLatin1String("udp"))
        {
            return;
        }
        stopLoopSend();
        setConnected(false);
        setStateText(QStringLiteral("绑定失败：%1").arg(message));
    });
    connect(_udp, &Ywa_UdpManager::closed, this, [this]() {
        if (_protocol != QLatin1String("udp"))
        {
            return;
        }
        stopLoopSend();
        setConnected(false);
        setStateText(QStringLiteral("未连接"));
    });
    connect(_udp, &Ywa_UdpManager::dataReceived, this, [this](const QByteArray& data) {
        if (_protocol != QLatin1String("udp"))
        {
            return;
        }
        appendReceived(data);
    });
    // UDP 视频分片重组后的完整帧包 / 音频包转发给媒体层（不进文本接收与调试解析）
    connect(_udp, &Ywa_UdpManager::videoFrameReceived, this, [this](const QByteArray& packet) {
        if (_protocol != QLatin1String("udp"))
        {
            return;
        }
        Q_EMIT mediaVideoPacket(packet);
    });
    connect(_udp, &Ywa_UdpManager::audioPacketReceived, this, [this](const QByteArray& packet) {
        if (_protocol != QLatin1String("udp"))
        {
            return;
        }
        Q_EMIT mediaAudioPacket(packet);
    });
}

void Ywa_MobileComm::setProtocol(const QString& protocol)
{
    const QString normalized = (protocol == QLatin1String("tcpServer"))
        ? QStringLiteral("tcpServer")
        : (protocol == QLatin1String("udp")
               ? QStringLiteral("udp")
               : (protocol == QLatin1String("bluetooth") ? QStringLiteral("bluetooth") : QStringLiteral("tcpClient")));
    if (normalized == _protocol)
    {
        return;
    }

    // 保存当前协议参数，切换后恢复新协议自己的参数
    _endpoints[_protocol] = Endpoint{_host, _port, _localPort};
    disconnectDevice();

    _protocol = normalized;
    const Endpoint target = _endpoints.value(_protocol);
    _host = target.host;
    _port = target.port;
    _localPort = target.localPort;
    Q_EMIT protocolChanged();
    Q_EMIT canSendChanged();
    Q_EMIT hostChanged();
    Q_EMIT portChanged();
    Q_EMIT localPortChanged();
    setStateText(QStringLiteral("未连接"));
}

void Ywa_MobileComm::setHost(const QString& host)
{
    const QString trimmed = host.trimmed();
    if (_host == trimmed)
    {
        return;
    }
    _host = trimmed;
    _endpoints[_protocol].host = trimmed;
    Q_EMIT hostChanged();
}

void Ywa_MobileComm::setPort(int port)
{
    const int bounded = qBound(0, port, 65535);
    if (_port == bounded)
    {
        return;
    }
    _port = bounded;
    _endpoints[_protocol].port = bounded;
    Q_EMIT portChanged();
}

void Ywa_MobileComm::setLocalPort(int port)
{
    const int bounded = qBound(1, port, 65535);
    if (_localPort == bounded)
    {
        return;
    }
    _localPort = bounded;
    _endpoints[_protocol].localPort = bounded;
    Q_EMIT localPortChanged();
}

void Ywa_MobileComm::setLoopIntervalMs(int ms)
{
    const int bounded = qBound(10, ms, 60000);
    if (_loopIntervalMs == bounded)
    {
        return;
    }
    _loopIntervalMs = bounded;
    if (_loopTimer->isActive())
    {
        _loopTimer->start(_loopIntervalMs);
    }
    Q_EMIT loopIntervalMsChanged();
}

void Ywa_MobileComm::setHexDisplay(bool hex)
{
    if (_hexDisplay == hex)
    {
        return;
    }
    _hexDisplay = hex;
    rebuildReceiveView();
    Q_EMIT hexDisplayChanged();
}

void Ywa_MobileComm::setConnected(bool connected)
{
    if (_connected == connected)
    {
        return;
    }
    _connected = connected;
    Q_EMIT connectedChanged();
    Q_EMIT canSendChanged();
    if (!connected)
    {
        // 连接断开：清空媒体帧过滤状态，并通知媒体层清空未收完的帧缓冲与音频队列
        _mediaRemaining = 0;
        _mediaProbe.clear();
        Q_EMIT mediaReset();
    }
}

void Ywa_MobileComm::setStateText(const QString& text)
{
    if (_stateText == text)
    {
        return;
    }
    _stateText = text;
    Q_EMIT stateTextChanged();
}

/**
 * @brief 按当前协议发起连接：TCP 客户端连接 / TCP 服务端监听 / UDP 绑定本地端口
 */
void Ywa_MobileComm::connectDevice()
{
    stopLoopSend();
    resetReceiveCache();

    if (_protocol == QLatin1String("tcpClient"))
    {
        if (_host.isEmpty() || _port <= 0)
        {
            setStateText(QStringLiteral("请填写有效的服务端地址和端口"));
            return;
        }
        setConnected(false);
        setStateText(QStringLiteral("正在连接 %1:%2 …").arg(_host).arg(_port));
        _tcpClient->connectToHost(_host, static_cast<quint16>(_port));
        return;
    }

    if (_protocol == QLatin1String("tcpServer"))
    {
        if (_port <= 0)
        {
            setStateText(QStringLiteral("请填写有效的监听端口"));
            return;
        }
        const QString address = _host.isEmpty() ? QStringLiteral("0.0.0.0") : _host;
        setConnected(false);
        setStateText(QStringLiteral("正在启动监听 %1:%2 …").arg(address).arg(_port));
        if (!_tcpServer->startListen(address, static_cast<quint16>(_port)) && !_connected)
        {
            // listenFailed 信号里通常已给出具体原因，这里只做兜底
            if (_stateText.startsWith(QStringLiteral("正在启动监听")))
            {
                setStateText(QStringLiteral("启动监听失败"));
            }
        }
        return;
    }

    if (_protocol == QLatin1String("bluetooth"))
    {
        const QString address = _host.trimmed();
        if (address.isEmpty())
        {
            setStateText(QStringLiteral("请先搜索并选择蓝牙设备"));
            return;
        }
        const QString name = _bluetoothDeviceName.isEmpty() ? address : _bluetoothDeviceName;
        runWithBluetoothPermission([this, address, name]() {
            if (_protocol != QLatin1String("bluetooth"))
            {
                return;
            }
            setConnected(false);
            setStateText(QStringLiteral("正在连接蓝牙 %1 …").arg(name));
            _bluetooth->connectToDevice(address, name);
        });
        return;
    }

    // UDP：先绑定本地端口，绑定成功后由 onUdpBound 设置远端地址与状态
    if (_localPort <= 0)
    {
        setStateText(QStringLiteral("请填写有效的本地端口"));
        return;
    }
    if (_udp->isBound())
    {
        _udp->closeSocket();
    }
    if (!_udp->bindLocalPort(static_cast<quint16>(_localPort)))
    {
        setConnected(false);
    }
}

void Ywa_MobileComm::disconnectDevice()
{
    stopLoopSend();
    _tcpClient->disconnectFromHost();
    _tcpServer->stopListen();
    _udp->closeSocket();
    _bluetooth->disconnectFromHost();
    setConnected(false);
    if (_clientCount != 0)
    {
        _clientCount = 0;
        Q_EMIT clientCountChanged();
        Q_EMIT canSendChanged();
    }
    setStateText(QStringLiteral("未连接"));
}

/**
 * @brief UDP 本地端口绑定成功：设置远端地址并进入可收发状态
 */
void Ywa_MobileComm::onUdpBound()
{
    if (_protocol != QLatin1String("udp"))
    {
        return;
    }
    if (_port > 0 && !_host.isEmpty())
    {
        _udp->setRemote(_host, static_cast<quint16>(_port));
    }
    else
    {
        // 未配置远端：发送时回发给最近一次收到的对端
        _udp->setRemote(QString(), 0);
    }
    setConnected(true);
    setStateText(QStringLiteral("UDP 已打开（本地 %1）").arg(_localPort));
}

void Ywa_MobileComm::sendText(const QString& text, bool appendNewLine)
{
    if (!_connected || text.isEmpty())
    {
        return;
    }
    QByteArray data = text.toUtf8();
    if (appendNewLine && !data.endsWith('\n'))
    {
        data.append("\r\n");
    }
    sendBytes(data);
}

void Ywa_MobileComm::sendBytes(const QByteArray& data)
{
    if (!_connected || data.isEmpty())
    {
        return;
    }
    if (_protocol == QLatin1String("tcpClient"))
    {
        _tcpClient->sendData(data);
    }
    else if (_protocol == QLatin1String("tcpServer"))
    {
        _tcpServer->sendData(data);
    }
    else if (_protocol == QLatin1String("udp"))
    {
        _udp->sendData(data);
    }
    else
    {
        _bluetooth->sendData(data);
    }
}

void Ywa_MobileComm::startLoopSend(const QString& text, bool appendNewLine, int intervalMs)
{
    if (text.isEmpty() || !_connected)
    {
        stopLoopSend();
        return;
    }
    _loopText = text;
    _loopAppendNewLine = appendNewLine;
    setLoopIntervalMs(intervalMs);
    if (!_loopSending)
    {
        _loopSending = true;
        Q_EMIT loopSendingChanged();
    }
    // 立即发送一次，之后按间隔重复（与桌面通信面板一致）
    sendText(_loopText, _loopAppendNewLine);
    _loopTimer->start(_loopIntervalMs);
}

void Ywa_MobileComm::stopLoopSend()
{
    if (_loopTimer->isActive())
    {
        _loopTimer->stop();
    }
    if (_loopSending)
    {
        _loopSending = false;
        Q_EMIT loopSendingChanged();
    }
}

void Ywa_MobileComm::clearReceive()
{
    resetReceiveCache();
}

/**
 * @brief 清空接收缓存、显示文本与累计字节数
 */
void Ywa_MobileComm::resetReceiveCache()
{
    _receiveEntries.clear();
    _receiveBufferBytes = 0;
    _hexColumn = 0;
    _receiveText.clear();
    if (_receivedBytes != 0)
    {
        _receivedBytes = 0;
        Q_EMIT receivedBytesChanged();
    }
    Q_EMIT receiveTextChanged();
}

/**
 * @brief 过滤 TCP 流中的实时视频 / 音频帧（长度前缀协议：[4 字节大端长度 + JPEG / YAUD]）
 * @details 用跨分片的帧边界状态机精确吞掉媒体帧全部字节（含帧中间分片），
 *          避免大块二进制进入调试解析引擎 / 文本接收区；返回剩余的普通文本数据。
 *          兼容原始 JPEG / MJPEG 流（按二进制特征兜底丢弃）。
 */
QByteArray Ywa_MobileComm::filterMediaStream(const QByteArray& data)
{
    QByteArray buffer;
    if (!_mediaProbe.isEmpty())
    {
        buffer = _mediaProbe;
        _mediaProbe.clear();
        buffer.append(data);
    }
    else
    {
        buffer = data;
    }

    constexpr quint32 kMaxFrameBytes = 8u * 1024u * 1024u;
    QByteArray textPart;
    qsizetype pos = 0;
    const qsizetype total = buffer.size();
    while (pos < total)
    {
        if (_mediaRemaining > 0)
        {
            const qsizetype take = qMin(_mediaRemaining, total - pos);
            _mediaRemaining -= take;
            pos += take;
            continue;
        }

        const qsizetype avail = total - pos;
        if (avail < 4)
        {
            _mediaProbe = buffer.mid(pos);
            break;
        }

        const auto* bytes = reinterpret_cast<const uchar*>(buffer.constData() + pos);
        const quint32 payloadSize = (static_cast<quint32>(bytes[0]) << 24)
            | (static_cast<quint32>(bytes[1]) << 16)
            | (static_cast<quint32>(bytes[2]) << 8)
            | static_cast<quint32>(bytes[3]);
        if (payloadSize > 0 && payloadSize <= kMaxFrameBytes)
        {
            if (avail < 8 && (bytes[4] == 0xFF || bytes[4] == 'Y'))
            {
                // 头部不足以判断帧签名，暂存等下一批数据
                _mediaProbe = buffer.mid(pos);
                break;
            }
            if (avail >= 6)
            {
                const bool jpegPayload = bytes[4] == 0xFF && bytes[5] == 0xD8;
                const bool audioPayload = avail >= 8 && bytes[4] == 'Y' && bytes[5] == 'A'
                    && bytes[6] == 'U' && bytes[7] == 'D';
                if (jpegPayload || audioPayload)
                {
                    const qsizetype frameTotal = 4 + static_cast<qsizetype>(payloadSize);
                    const qsizetype take = qMin(frameTotal, avail);
                    _mediaRemaining = frameTotal - take;
                    pos += take;
                    continue;
                }
            }
        }

        // 非长度前缀媒体帧：若剩余数据符合原始 JPEG / MJPEG 特征则整块丢弃，否则作为普通文本
        const QByteArray rest = buffer.mid(pos);
        if (YwaMedia::looksLikeVideoData(rest))
        {
            break;
        }
        textPart.append(rest);
        break;
    }
    return textPart;
}

/**
 * @brief 收到数据：通知调试解析引擎，并追加到接收区显示缓存
 * @param data 收到的原始字节
 * @param tcpStream 是否来自 TCP 字节流（按长度前缀帧协议精确过滤媒体帧）
 */
void Ywa_MobileComm::appendReceived(const QByteArray& data, bool tcpStream)
{
    if (data.isEmpty())
    {
        return;
    }

    // 实时视频 / 音频二进制与普通文本共用连接：先交给媒体层解析（未开启接收时其内部直接忽略）
    Q_EMIT mediaStreamData(data);

    // 视频帧 / 音频包是二进制数据：不进入调试解析引擎与文本接收区，避免共享连接时误解析或刷屏卡顿
    const QByteArray textData = tcpStream
        ? filterMediaStream(data)
        : (YwaMedia::looksLikeVideoData(data) ? QByteArray() : data);

    _receivedBytes += static_cast<int>(data.size());
    Q_EMIT receivedBytesChanged();

    if (textData.isEmpty())
    {
        return;
    }

    // 先转给调试桥接的数据解析引擎（不依赖界面）
    Q_EMIT dataReceivedRaw(textData);

    // 缓存条目（限制总量，超出时从头丢弃）
    _receiveEntries.append(textData);
    _receiveBufferBytes += textData.size();
    while (_receiveBufferBytes > kMaxReceiveBufferBytes && _receiveEntries.size() > 1)
    {
        const QByteArray front = _receiveEntries.takeFirst();
        _receiveBufferBytes -= front.size();
    }

    _receiveText += formatReceiveData(textData);
    if (_receiveText.size() > kMaxReceiveTextChars)
    {
        _receiveText = _receiveText.right(kMaxReceiveTextChars / 2);
        // 截断后从整行开始，避免留下半行
        const int newlinePos = _receiveText.indexOf(QLatin1Char('\n'));
        if (newlinePos >= 0 && newlinePos < 4096)
        {
            _receiveText.remove(0, newlinePos + 1);
        }
    }
    Q_EMIT receiveTextChanged();
}

/**
 * @brief 把原始数据格式化成当前显示模式对应的文本（HEX 每行 16 字节 / 字符）
 * @details 与 Windows 端 Ywa_PageCommBase::formatReceiveData 逻辑保持一致
 */
QString Ywa_MobileComm::formatReceiveData(const QByteArray& data)
{
    if (_hexDisplay)
    {
        QString text;
        text.reserve(data.size() * 3);
        for (const char byte : data)
        {
            text += QString::number(static_cast<quint8>(byte), 16).rightJustified(2, QLatin1Char('0')).toUpper();
            text += QLatin1Char(' ');
            if (++_hexColumn >= kHexBytesPerLine)
            {
                text += QLatin1Char('\n');
                _hexColumn = 0;
            }
        }
        return text;
    }

    // 字符显示：先按 UTF-8 解码，失败再回退本地编码
    QStringDecoder utf8Decoder(QStringDecoder::Utf8);
    QString text = utf8Decoder(data);
    if (utf8Decoder.hasError())
    {
        text = QString::fromLocal8Bit(data);
    }

    QString visibleText;
    visibleText.reserve(text.size());
    for (const QChar ch : text)
    {
        const ushort code = ch.unicode();
        if (code == u'\r' || code == u'\n' || code == u'\t' || (code >= 0x20 && code != 0x7F))
        {
            visibleText.append(ch);
            continue;
        }
        visibleText.append(QStringLiteral("\\x")
                           + QString::number(code, 16).rightJustified(2, QLatin1Char('0')).toUpper());
    }
    return visibleText;
}

/**
 * @brief 切换显示模式后按缓存条目重新生成接收文本
 */
void Ywa_MobileComm::rebuildReceiveView()
{
    _receiveText.clear();
    _hexColumn = 0;
    for (const QByteArray& entry : _receiveEntries)
    {
        _receiveText += formatReceiveData(entry);
    }
    Q_EMIT receiveTextChanged();
}

/**
 * @brief 绑定共享蓝牙管理器（Windows_App/Function/Ywa_BluetoothManager）的信号
 */
void Ywa_MobileComm::bindBluetoothSignals()
{
    connect(_bluetooth, &Ywa_BluetoothManager::devicesDiscovered, this,
            [this](const QList<Ywa_BluetoothDeviceInfo>& devices) {
                QVariantList list;
                list.reserve(devices.size());
                for (const Ywa_BluetoothDeviceInfo& device : devices)
                {
                    QVariantMap item;
                    item.insert(QStringLiteral("address"), device.address);
                    item.insert(QStringLiteral("name"), device.name);
                    item.insert(QStringLiteral("paired"), device.paired);
                    item.insert(QStringLiteral("connected"), device.connected);
                    list.append(item);
                }
                _bluetoothDevices = list;
                Q_EMIT bluetoothDevicesChanged();
            });
    connect(_bluetooth, &Ywa_BluetoothManager::scanFinished, this, [this](bool ok, const QString& message) {
        setBluetoothScanning(false);
        if (!ok)
        {
            setStateText(QStringLiteral("蓝牙搜索失败：%1").arg(message));
        }
        else if (!_connected && _protocol == QLatin1String("bluetooth"))
        {
            setStateText(QStringLiteral("搜索完成，点击设备发起连接"));
        }
    });
    connect(_bluetooth, &Ywa_BluetoothManager::connected, this, [this](const QString& name, const QString& address) {
        if (_protocol != QLatin1String("bluetooth"))
        {
            return;
        }
        _bluetoothDeviceName = name;
        setConnected(true);
        setStateText(QStringLiteral("蓝牙已连接：%1 (%2)").arg(name).arg(address));
    });
    connect(_bluetooth, &Ywa_BluetoothManager::disconnected, this, [this]() {
        if (_protocol != QLatin1String("bluetooth"))
        {
            return;
        }
        const bool wasConnected = _connected;
        stopLoopSend();
        setConnected(false);
        if (wasConnected)
        {
            setStateText(QStringLiteral("连接已断开"));
        }
    });
    connect(_bluetooth, &Ywa_BluetoothManager::errorOccurred, this, [this](const QString& message) {
        if (_protocol != QLatin1String("bluetooth"))
        {
            return;
        }
        stopLoopSend();
        setConnected(false);
        setStateText(QStringLiteral("蓝牙连接失败：%1").arg(message));
    });
    connect(_bluetooth, &Ywa_BluetoothManager::dataReceived, this, [this](const QByteArray& data) {
        if (_protocol != QLatin1String("bluetooth"))
        {
            return;
        }
        appendReceived(data);
    });
}

void Ywa_MobileComm::setBluetoothScanning(bool scanning)
{
    if (_bluetoothScanning == scanning)
    {
        return;
    }
    _bluetoothScanning = scanning;
    Q_EMIT bluetoothScanningChanged();
}

/**
 * @brief 请求蓝牙运行时权限（Android 12+ 附近设备 / 旧版位置权限由 QtBluetooth 按平台映射）
 */
void Ywa_MobileComm::runWithBluetoothPermission(const std::function<void()>& action)
{
    QBluetoothPermission permission;
    permission.setCommunicationModes(QBluetoothPermission::Access);
    if (qApp->checkPermission(permission) == Qt::PermissionStatus::Granted)
    {
        action();
        return;
    }
    qApp->requestPermission(permission, this, [this, action](const QPermission& result) {
        if (result.status() == Qt::PermissionStatus::Granted)
        {
            action();
        }
        else
        {
            setStateText(QStringLiteral("未授予蓝牙权限，请在系统设置中允许“附近设备”权限"));
        }
    });
}

/**
 * @brief 搜索附近经典蓝牙设备（SPP / RFCOMM），结果通过 bluetoothDevices 属性刷新
 */
void Ywa_MobileComm::scanBluetoothDevices()
{
    if (_bluetoothScanning)
    {
        return;
    }
    runWithBluetoothPermission([this]() {
        if (_protocol != QLatin1String("bluetooth"))
        {
            setProtocol(QStringLiteral("bluetooth"));
        }
        if (_bluetooth->isScanning())
        {
            return;
        }
        setBluetoothScanning(true);
        setStateText(QStringLiteral("正在搜索蓝牙设备…"));
        if (!_bluetooth->scanDevices(true))
        {
            setBluetoothScanning(false);
        }
    });
}

/**
 * @brief 选择设备并连接：把协议切到蓝牙、记录设备地址与名称后发起连接
 */
void Ywa_MobileComm::connectBluetoothDevice(const QString& address, const QString& name)
{
    if (address.trimmed().isEmpty())
    {
        return;
    }
    if (_protocol != QLatin1String("bluetooth"))
    {
        setProtocol(QStringLiteral("bluetooth"));
    }
    _bluetoothDeviceName = name;
    setHost(address.trimmed());
    connectDevice();
}
