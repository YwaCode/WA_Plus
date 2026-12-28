#ifndef YWA_TCPSERVERMANAGER_H
#define YWA_TCPSERVERMANAGER_H

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>

class QTcpServer;
class QTcpSocket;

/**
 * @brief TCP 服务端管理类
 * @details 内部持有 QTcpServer 与已连接的客户端套接字列表，
 *          发送时向所有已连接客户端广播；客户端断开后立即从列表移除并 deleteLater。
 */
class Ywa_TcpServerManager : public QObject
{
    Q_OBJECT

public:
    explicit Ywa_TcpServerManager(QObject* parent = nullptr);
    ~Ywa_TcpServerManager() override;

    // 启动监听：成功发出 listening()，失败发出 listenFailed() 并返回 false
    bool startListen(const QString& address, quint16 port);
    void stopListen();

    // 广播给所有已连接客户端
    void sendData(const QByteArray& data);
    int clientCount() const;

Q_SIGNALS:
    void listening();
    void listenFailed(const QString& message);
    void clientCountChanged(int count);
    // 任意客户端发来的数据
    void dataReceived(const QByteArray& data);
    void stopped();

private:
    void onNewConnection();
    void onClientReadyRead();
    void onClientDisconnected();

    QTcpServer* _server{nullptr};
    QList<QTcpSocket*> _clients;
};

#endif // YWA_TCPSERVERMANAGER_H
