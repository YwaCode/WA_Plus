#include "Ywa_TcpServerManager.h"

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

Ywa_TcpServerManager::Ywa_TcpServerManager(QObject* parent)
    : QObject(parent)
    , _server(new QTcpServer(this))
{
    connect(_server, &QTcpServer::newConnection, this, &Ywa_TcpServerManager::onNewConnection);
}

Ywa_TcpServerManager::~Ywa_TcpServerManager()
{
    // 析构前先停止监听并断开所有客户端，避免残留连接
    stopListen();
}

/**
 * @brief 启动监听
 * @details 地址为空或非法时退回监听全部网卡（0.0.0.0）
 */
bool Ywa_TcpServerManager::startListen(const QString& address, quint16 port)
{
    if (_server->isListening())
    {
        return true;
    }

    QHostAddress listenAddress = QHostAddress::Any;
    if (!address.isEmpty())
    {
        const QHostAddress parsedAddress(address);
        if (!parsedAddress.isNull())
        {
            listenAddress = parsedAddress;
        }
    }

    if (!_server->listen(listenAddress, port))
    {
        Q_EMIT listenFailed(QStringLiteral("监听 %1:%2 失败：%3")
                                .arg(address.isEmpty() ? QStringLiteral("0.0.0.0") : address)
                                .arg(port)
                                .arg(_server->errorString()));
        return false;
    }

    Q_EMIT listening();
    return true;
}

/**
 * @brief 停止监听并断开全部客户端
 */
void Ywa_TcpServerManager::stopListen()
{
    if (!_server->isListening() && _clients.isEmpty())
    {
        return;
    }

    _server->close();

    // 逐个断开并延迟删除，保证信号处理完毕后再销毁对象
    const QList<QTcpSocket*> clients = _clients;
    _clients.clear();
    for (QTcpSocket* client : clients)
    {
        if (!client)
        {
            continue;
        }
        client->disconnect(this);
        client->abort();
        client->deleteLater();
    }

    Q_EMIT clientCountChanged(0);
    Q_EMIT stopped();
}

/**
 * @brief 向所有已连接客户端广播数据
 */
void Ywa_TcpServerManager::sendData(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }

    for (QTcpSocket* client : _clients)
    {
        if (!client || client->state() != QAbstractSocket::ConnectedState)
        {
            continue;
        }
        client->write(data);
        client->flush();
    }
}

int Ywa_TcpServerManager::clientCount() const
{
    return static_cast<int>(_clients.size());
}

/**
 * @brief 有新客户端接入：加入列表并接管其数据信号
 */
void Ywa_TcpServerManager::onNewConnection()
{
    while (_server->hasPendingConnections())
    {
        QTcpSocket* client = _server->nextPendingConnection();
        if (!client)
        {
            continue;
        }

        _clients.append(client);
        connect(client, &QTcpSocket::readyRead, this, &Ywa_TcpServerManager::onClientReadyRead);
        connect(client, &QTcpSocket::disconnected, this, &Ywa_TcpServerManager::onClientDisconnected);

        Q_EMIT clientCountChanged(static_cast<int>(_clients.size()));
    }
}

/**
 * @brief 接收任意客户端发来的数据
 */
void Ywa_TcpServerManager::onClientReadyRead()
{
    auto* client = qobject_cast<QTcpSocket*>(sender());
    if (!client)
    {
        return;
    }

    const QByteArray data = client->readAll();
    if (!data.isEmpty())
    {
        Q_EMIT dataReceived(data);
    }
}

/**
 * @brief 客户端断开：从列表移除并延迟删除，避免野指针
 */
void Ywa_TcpServerManager::onClientDisconnected()
{
    auto* client = qobject_cast<QTcpSocket*>(sender());
    if (!client)
    {
        return;
    }

    _clients.removeOne(client);
    client->disconnect(this);
    client->deleteLater();

    Q_EMIT clientCountChanged(static_cast<int>(_clients.size()));
}
