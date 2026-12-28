#include "Ywa_MobileComm.h"

#include <QAbstractSocket>
#include <QHostAddress>
#include <QNetworkInterface>
#include <QStringDecoder>

#include "Ywa_TcpClientManager.h"
#include "Ywa_TcpServerManager.h"
#include "Ywa_UdpManager.h"

Ywa_MobileComm::Ywa_MobileComm(QObject* parent)
    : QObject(parent)
    , _loopTimer(new QTimer(this))
    , _tcpClient(new Ywa_TcpClientManager(this))
    , _tcpServer(new Ywa_TcpServerManager(this))
    , _udp(new Ywa_UdpManager(this))
{
    // 默认连接参数：本机当前 IP + 8080 端口（与桌面端习惯一致，UDP 远程 / 本地端口也默认 8080）
    _deviceIp = localIpAddress();
    _endpoints.insert(QStringLiteral("tcpClient"), Endpoint{_deviceIp, 8080, 0});
    _endpoints.insert(QStringLiteral("tcpServer"), Endpoint{_deviceIp, 8080, 0});
    _endpoints.insert(QStringLiteral("udp"), Endpoint{_deviceIp, 8080, 8080});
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
        appendReceived(data);
    });

    // ---------------- TCP 服务端 ----------------
    connect(_tcpServer, &Ywa_TcpServerManager::listening, this, [this]() {
        if (_protocol != QLatin1String("tcpServer"))
        {
            return;
        }
        const QString address = _host.isEmpty() ? QStringLiteral("0.0.0.0") : _host;
        setConnected(true);
        setStateText(QStringLiteral("监听中 %1:%2").arg(address).arg(_port));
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
        appendReceived(data);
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
}

void Ywa_MobileComm::setProtocol(const QString& protocol)
{
    const QString normalized = (protocol == QLatin1String("tcpServer"))
        ? QStringLiteral("tcpServer")
        : (protocol == QLatin1String("udp") ? QStringLiteral("udp") : QStringLiteral("tcpClient"));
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
    setConnected(false);
    if (_clientCount != 0)
    {
        _clientCount = 0;
        Q_EMIT clientCountChanged();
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
    else
    {
        _udp->sendData(data);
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
 * @brief 收到数据：通知调试解析引擎，并追加到接收区显示缓存
 */
void Ywa_MobileComm::appendReceived(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }

    // 先转给调试桥接的数据解析引擎（不依赖界面）
    Q_EMIT dataReceivedRaw(data);

    _receivedBytes += static_cast<int>(data.size());
    Q_EMIT receivedBytesChanged();

    // 缓存条目（限制总量，超出时从头丢弃）
    _receiveEntries.append(data);
    _receiveBufferBytes += data.size();
    while (_receiveBufferBytes > kMaxReceiveBufferBytes && _receiveEntries.size() > 1)
    {
        const QByteArray front = _receiveEntries.takeFirst();
        _receiveBufferBytes -= front.size();
    }

    _receiveText += formatReceiveData(data);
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
