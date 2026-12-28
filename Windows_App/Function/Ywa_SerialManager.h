#ifndef YWA_SERIALMANAGER_H
#define YWA_SERIALMANAGER_H

#include <QList>
#include <QObject>
#include <QSerialPort>
#include <QString>

class QThread;
class QTimer;
class Ywa_SerialPortWorker;

/**
 * @brief 串口后台管理类
 * @details 真正的串口读写放在独立线程（Ywa_SerialPortWorker）里，打开串口这类可能阻塞的操作
 *          不会卡住界面；同时带打开超时保护，超时后立即回报失败。
 */
class Ywa_SerialManager : public QObject
{
    Q_OBJECT

public:
    struct PortInfo
    {
        QString portName;
        QString description;
    };

    explicit Ywa_SerialManager(QObject* parent = nullptr);
    ~Ywa_SerialManager() override;

    static QList<PortInfo> availablePorts();
    static QList<qint32> standardBaudRates();

    // 异步打开：立即返回，结果通过 portOpened / errorOccurred 信号通知
    // 默认参数为 8 位数据位 / 无校验 / 1 位停止位 / 无流控（8-N-1）
    void openPort(const QString& portName, qint32 baudRate,
                  QSerialPort::DataBits dataBits = QSerialPort::Data8,
                  QSerialPort::Parity parity = QSerialPort::NoParity,
                  QSerialPort::StopBits stopBits = QSerialPort::OneStop,
                  QSerialPort::FlowControl flowControl = QSerialPort::NoFlowControl);
    void closePort();

    bool isOpen() const { return _isOpen; }
    // 是否正在后台检测打开结果（检测期间界面仍可正常操作其他功能）
    bool isOpenPending() const { return _openPending; }
    QString portName() const { return _portName; }
    qint32 baudRate() const { return _baudRate; }

    void sendData(const QByteArray& data);
    // 返回实际发送的字节（含自动追加的换行），方便界面做发送回显
    QByteArray sendText(const QString& text, bool appendNewLine = true);

Q_SIGNALS:
    void dataReceived(const QByteArray& data);
    void portOpened(const QString& portName, qint32 baudRate);
    void portClosed();
    void bytesWritten(qint64 bytes);
    void errorOccurred(const QString& message);

private Q_SLOTS:
    void onWorkerOpened(const QString& portName, qint32 baudRate);
    void onWorkerOpenFailed(const QString& message);
    void onWorkerClosed();
    void onOpenTimeout();

private:
    QThread* _thread{nullptr};
    Ywa_SerialPortWorker* _worker{nullptr};
    QTimer* _openWatchdog{nullptr};

    bool _isOpen{false};
    bool _openPending{false};
    QString _portName;
    qint32 _baudRate{0};
};

#endif // YWA_SERIALMANAGER_H
