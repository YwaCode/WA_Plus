#include "Ywa_TcpClientManager.h"

#include <QAbstractSocket>
#include <QTcpSocket>

Ywa_TcpClientManager::Ywa_TcpClientManager(QObject* parent)
    : QObject(parent)
    , _socket(new QTcpSocket(this))
{
    connect(_socket, &QTcpSocket::connected, this, &Ywa_TcpClientManager::connected);
    connect(_socket, &QTcpSocket::disconnected, this, &Ywa_TcpClientManager::disconnected);

    // 收到数据立即读出全部缓存，交给界面显示
    connect(_socket, &QTcpSocket::readyRead, this, [this]() {
        const QByteArray data = _socket->readAll();
        if (!data.isEmpty())
        {
            Q_EMIT dataReceived(data);
        }
    });

    // 连接失败、对端重置等异常统一转成文字提示
    connect(_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error) {
        Q_UNUSED(error);
        Q_EMIT errorOccurred(_socket->errorString());
    });
}

Ywa_TcpClientManager::~Ywa_TcpClientManager()
{
    // 析构前主动断开，避免套接字在析构过程中仍收到数据
    if (_socket->state() != QAbstractSocket::UnconnectedState)
    {
        _socket->abort();
    }
}

/**
 * @brief 连接远程主机
 * @details 若已存在连接（或正在连接）先中止，保证每次都以新的参数发起连接
 */
void Ywa_TcpClientManager::connectToHost(const QString& host, quint16 port)
{
    if (host.isEmpty())
    {
        Q_EMIT errorOccurred(QStringLiteral("请先填写远程地址"));
        return;
    }

    if (_socket->state() != QAbstractSocket::UnconnectedState)
    {
        _socket->abort();
    }

    _socket->connectToHost(host, port);
}

/**
 * @brief 主动断开连接
 */
void Ywa_TcpClientManager::disconnectFromHost()
{
    if (_socket->state() == QAbstractSocket::UnconnectedState)
    {
        return;
    }

    // 正在连接途中直接 abort，已连接则走正常的四次挥手
    if (_socket->state() == QAbstractSocket::ConnectedState)
    {
        _socket->disconnectFromHost();
        return;
    }

    _socket->abort();
}

/**
 * @brief 发送数据（未连接时直接忽略）
 */
void Ywa_TcpClientManager::sendData(const QByteArray& data)
{
    if (data.isEmpty() || !isConnected())
    {
        return;
    }

    _socket->write(data);
    _socket->flush();
}

bool Ywa_TcpClientManager::isConnected() const
{
    return _socket->state() == QAbstractSocket::ConnectedState;
}
