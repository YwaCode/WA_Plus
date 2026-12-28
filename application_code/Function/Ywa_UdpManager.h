#ifndef YWA_UDPMANAGER_H
#define YWA_UDPMANAGER_H

#include <QByteArray>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QString>

class QUdpSocket;

/**
 * @brief UDP 管理类
 * @details 内部持有一个 QUdpSocket：绑定本地端口后即可收发报文；
 *          未显式设置远端时，自动用最近一次收到报文的对端地址作为回复目标。
 */
class Ywa_UdpManager : public QObject
{
    Q_OBJECT

public:
    explicit Ywa_UdpManager(QObject* parent = nullptr);
    ~Ywa_UdpManager() override;

    bool bindLocalPort(quint16 port);
    void closeSocket();

    void setRemote(const QString& host, quint16 port);
    void sendData(const QByteArray& data);
    // 发送一帧已封装的视频包（内部按 UDP 分片发送，需已绑定本地端口）
    void sendVideoFrame(const QByteArray& packet);

    bool isBound() const;

Q_SIGNALS:
    void bound();
    void bindFailed(const QString& message);
    void dataReceived(const QByteArray& data);
    // 收到并重组完成的一帧视频包（格式与 Ywa_CameraStreamManager::encodedFrameReady 一致：[4 字节大端长度 + JPEG]）
    void videoFrameReceived(const QByteArray& packet);
    // 收到的一包音频数据（格式见 YwaMedia::kAudioHeaderSize 注释）
    void audioPacketReceived(const QByteArray& packet);
    void closed();

private:
    void onReadyRead();
    void handleVideoFragment(const QByteArray& datagram);
    void resetVideoReceive();

    QUdpSocket* _socket{nullptr};
    // 界面配置的远端地址（端口为 0 表示没有配置）
    QHostAddress _remoteAddress;
    quint16 _remotePort{0};
    // 最近一次收到报文的对端地址，便于未配置远端时直接回复
    QHostAddress _lastSenderAddress;
    quint16 _lastSenderPort{0};
    // 视频分片发送：帧序号递增
    quint32 _txFrameId{0};
    // 视频分片接收重组状态（一次只重组一帧）
    quint32 _rxFrameId{0};
    quint16 _rxFragmentCount{0};
    quint16 _rxReceivedFragments{0};
    QList<QByteArray> _rxFragments;
};

#endif // YWA_UDPMANAGER_H
