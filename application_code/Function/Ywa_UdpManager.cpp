#include "Ywa_UdpManager.h"

#include <QAbstractSocket>
#include <QUdpSocket>
#include <cstring>

#include "Ywa_CameraStreamManager.h"

namespace
{
// 视频分片协议：每个 UDP 报文 = 10 字节头 + 分片载荷
// 头格式：'Y''V'(2) + 帧序号(4，大端) + 分片序号(2，大端) + 分片总数(2，大端)
constexpr char kVideoMagic0 = 'Y';
constexpr char kVideoMagic1 = 'V';
constexpr int kVideoHeaderSize = 10;
// 单片最大载荷，避免超过常见 MTU（1500）导致 IP 分片
constexpr int kVideoFragmentPayload = 1200;
// 单帧最多分片数（对应 8MB 帧包上限）
constexpr quint16 kMaxVideoFragments = 8192;

bool isVideoFragment(const QByteArray& datagram)
{
    return datagram.size() > kVideoHeaderSize && datagram.at(0) == kVideoMagic0 && datagram.at(1) == kVideoMagic1;
}
} // namespace

Ywa_UdpManager::Ywa_UdpManager(QObject* parent)
    : QObject(parent)
    , _socket(new QUdpSocket(this))
{
    connect(_socket, &QUdpSocket::readyRead, this, &Ywa_UdpManager::onReadyRead);
}

Ywa_UdpManager::~Ywa_UdpManager()
{
    if (_socket->state() != QAbstractSocket::UnconnectedState)
    {
        _socket->close();
    }
}

/**
 * @brief 绑定本地端口
 * @details 已绑定过时先关闭旧套接字，保证换端口后可以重新绑定
 */
bool Ywa_UdpManager::bindLocalPort(quint16 port)
{
    // 已经绑定在同一端口上时直接返回，避免重复绑定
    if (isBound() && _socket->localPort() == port)
    {
        return true;
    }

    if (_socket->state() == QAbstractSocket::BoundState)
    {
        _socket->close();
    }
    resetVideoReceive();

    if (!_socket->bind(QHostAddress::Any, port))
    {
        Q_EMIT bindFailed(QStringLiteral("绑定本地端口 %1 失败：%2").arg(port).arg(_socket->errorString()));
        return false;
    }

    Q_EMIT bound();
    return true;
}

/**
 * @brief 关闭套接字
 */
void Ywa_UdpManager::closeSocket()
{
    if (_socket->state() != QAbstractSocket::BoundState)
    {
        return;
    }

    _socket->close();
    resetVideoReceive();
    Q_EMIT closed();
}

/**
 * @brief 设置远端地址与端口
 */
void Ywa_UdpManager::setRemote(const QString& host, quint16 port)
{
    const QHostAddress address(host);
    if (address.isNull())
    {
        // 地址非法时清空远端，发送将被忽略
        _remoteAddress.clear();
        _remotePort = 0;
        return;
    }

    _remoteAddress = address;
    _remotePort = port;
}

/**
 * @brief 发送报文
 * @details 优先发往界面配置的远端；没有配置时回发给最近一次收到报文的对端
 */
void Ywa_UdpManager::sendData(const QByteArray& data)
{
    if (data.isEmpty() || !isBound())
    {
        return;
    }

    QHostAddress targetAddress = _remoteAddress;
    quint16 targetPort = _remotePort;
    if (targetPort == 0 || targetAddress.isNull())
    {
        if (_lastSenderPort == 0 || _lastSenderAddress.isNull())
        {
            return;
        }
        targetAddress = _lastSenderAddress;
        targetPort = _lastSenderPort;
    }

    _socket->writeDatagram(data, targetAddress, targetPort);
}

/**
 * @brief 发送一帧视频包
 * @details 把 [4 字节长度 + JPEG] 帧包按 1200 字节切片，每片加帧序号 / 分片序号头部后发出；
 *          目标地址与端口规则与 sendData 一致（优先配置的远端，否则回发最近对端）
 */
void Ywa_UdpManager::sendVideoFrame(const QByteArray& packet)
{
    if (packet.isEmpty() || !isBound())
    {
        return;
    }

    QHostAddress targetAddress = _remoteAddress;
    quint16 targetPort = _remotePort;
    if (targetPort == 0 || targetAddress.isNull())
    {
        if (_lastSenderPort == 0 || _lastSenderAddress.isNull())
        {
            return;
        }
        targetAddress = _lastSenderAddress;
        targetPort = _lastSenderPort;
    }

    const int totalSize = packet.size();
    const int fragmentCount = (totalSize + kVideoFragmentPayload - 1) / kVideoFragmentPayload;
    if (fragmentCount <= 0 || fragmentCount > kMaxVideoFragments)
    {
        return;
    }

    ++_txFrameId;
    if (_txFrameId == 0)
    {
        // 0 保留给“未初始化”，回绕时跳过
        _txFrameId = 1;
    }

    // 预分配一次报文缓冲逐片复用，避免每片都重新分配与逐字节 append
    QByteArray datagram;
    datagram.resize(kVideoHeaderSize + kVideoFragmentPayload);
    char* out = datagram.data();
    out[0] = kVideoMagic0;
    out[1] = kVideoMagic1;
    out[2] = static_cast<char>((_txFrameId >> 24) & 0xFF);
    out[3] = static_cast<char>((_txFrameId >> 16) & 0xFF);
    out[4] = static_cast<char>((_txFrameId >> 8) & 0xFF);
    out[5] = static_cast<char>(_txFrameId & 0xFF);

    for (int index = 0; index < fragmentCount; ++index)
    {
        const int offset = index * kVideoFragmentPayload;
        const int payloadSize = qMin(kVideoFragmentPayload, totalSize - offset);

        out[6] = static_cast<char>((index >> 8) & 0xFF);
        out[7] = static_cast<char>(index & 0xFF);
        out[8] = static_cast<char>((fragmentCount >> 8) & 0xFF);
        out[9] = static_cast<char>(fragmentCount & 0xFF);
        std::memcpy(out + kVideoHeaderSize, packet.constData() + offset, static_cast<size_t>(payloadSize));

        if (payloadSize == kVideoFragmentPayload)
        {
            _socket->writeDatagram(datagram, targetAddress, targetPort);
        }
        else
        {
            _socket->writeDatagram(datagram.constData(), payloadSize + kVideoHeaderSize, targetAddress, targetPort);
        }
    }
}

bool Ywa_UdpManager::isBound() const
{
    return _socket->state() == QAbstractSocket::BoundState;
}

/**
 * @brief 读取所有待处理报文并记录对端地址
 * @details 识别为视频分片的报文交给重组逻辑，不进入普通数据通道
 */
void Ywa_UdpManager::onReadyRead()
{
    while (_socket->hasPendingDatagrams())
    {
        const qint64 pendingSize = _socket->pendingDatagramSize();
        if (pendingSize <= 0)
        {
            // 空报文无法携带有效内容，直接结束本轮读取
            break;
        }

        QByteArray data;
        data.resize(static_cast<int>(pendingSize));

        QHostAddress senderAddress;
        quint16 senderPort = 0;
        const qint64 readSize = _socket->readDatagram(data.data(), data.size(), &senderAddress, &senderPort);
        if (readSize <= 0)
        {
            continue;
        }
        data.resize(static_cast<int>(readSize));

        // 记录对端地址，未配置远端时可以直接回复
        _lastSenderAddress = senderAddress;
        _lastSenderPort = senderPort;

        if (isVideoFragment(data))
        {
            handleVideoFragment(data);
            continue;
        }

        // 音频包（'YAUD' 魔数开头）交给音频层播放，不进入普通数据通道
        if (YwaMedia::isAudioPacket(data))
        {
            Q_EMIT audioPacketReceived(data);
            continue;
        }

        Q_EMIT dataReceived(data);
    }
}

/**
 * @brief 处理一个视频分片：按帧序号重组，收齐后发出完整帧包
 */
void Ywa_UdpManager::handleVideoFragment(const QByteArray& datagram)
{
    if (datagram.size() <= kVideoHeaderSize)
    {
        return;
    }

    const auto* bytes = reinterpret_cast<const uchar*>(datagram.constData());
    const quint32 frameId = (static_cast<quint32>(bytes[2]) << 24)
        | (static_cast<quint32>(bytes[3]) << 16)
        | (static_cast<quint32>(bytes[4]) << 8)
        | static_cast<quint32>(bytes[5]);
    const quint16 index = static_cast<quint16>((static_cast<quint16>(bytes[6]) << 8) | bytes[7]);
    const quint16 count = static_cast<quint16>((static_cast<quint16>(bytes[8]) << 8) | bytes[9]);
    if (count == 0 || count > kMaxVideoFragments || index >= count)
    {
        return;
    }

    // 新的一帧（帧号或分片总数变化）到来：丢弃上一帧未收齐的残留数据
    if (_rxFragmentCount == 0 || frameId != _rxFrameId || count != _rxFragmentCount)
    {
        _rxFrameId = frameId;
        _rxFragmentCount = count;
        _rxFragments.clear();
        _rxFragments.resize(count);
        _rxReceivedFragments = 0;
    }

    // 重复分片直接忽略
    if (!_rxFragments.at(index).isEmpty())
    {
        return;
    }
    _rxFragments[index] = datagram.mid(kVideoHeaderSize);
    ++_rxReceivedFragments;
    if (_rxReceivedFragments < _rxFragmentCount)
    {
        return;
    }

    // 收齐：按分片顺序拼接成完整帧包
    QByteArray packet;
    for (const QByteArray& fragment : _rxFragments)
    {
        packet.append(fragment);
    }
    resetVideoReceive();
    Q_EMIT videoFrameReceived(packet);
}

/**
 * @brief 清空视频分片接收重组状态
 */
void Ywa_UdpManager::resetVideoReceive()
{
    _rxFrameId = 0;
    _rxFragmentCount = 0;
    _rxReceivedFragments = 0;
    _rxFragments.clear();
}
