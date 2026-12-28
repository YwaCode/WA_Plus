#ifndef YWA_TCPCLIENTMANAGER_H
#define YWA_TCPCLIENTMANAGER_H

#include <QByteArray>
#include <QObject>
#include <QString>

class QTcpSocket;

/**
 * @brief TCP 客户端管理类
 * @details 内部持有一个 QTcpSocket，全部异步工作在界面线程中完成，
 *          连接 / 断开 / 收发都通过信号回报给界面。
 */
class Ywa_TcpClientManager : public QObject
{
    Q_OBJECT

public:
    explicit Ywa_TcpClientManager(QObject* parent = nullptr);
    ~Ywa_TcpClientManager() override;

    // 异步连接：立即返回，结果通过 connected / errorOccurred 信号通知
    void connectToHost(const QString& host, quint16 port);
    void disconnectFromHost();

    void sendData(const QByteArray& data);
    bool isConnected() const;

Q_SIGNALS:
    void connected();
    void disconnected();
    void dataReceived(const QByteArray& data);
    void errorOccurred(const QString& message);

private:
    QTcpSocket* _socket{nullptr};
};

#endif // YWA_TCPCLIENTMANAGER_H
