#ifndef YWA_SERIALPORTWORKER_H
#define YWA_SERIALPORTWORKER_H

#include <QObject>
#include <QSerialPort>
#include <QString>

class QTimer;

/**
 * @brief 串口 I/O 工作对象
 * @details 运行在独立线程中；QSerialPort 也在这个线程内创建（其内部 I/O 通知对象会绑定
 *          到创建线程），接收采用 readyRead 通知 + 定时轮询双保险，避免通知丢失导致收不到数据
 */
class Ywa_SerialPortWorker : public QObject
{
    Q_OBJECT

public:
    explicit Ywa_SerialPortWorker(QObject* parent = nullptr);
    ~Ywa_SerialPortWorker() override;

public Q_SLOTS:
    // dataBits / parity / stopBits / flowControl 传 QSerialPort 对应枚举的整数值
    void openPort(const QString& portName, qint32 baudRate, int dataBits, int parity, int stopBits, int flowControl);
    void closePort();
    void sendData(const QByteArray& data);
    // 后台自检：确认串口确实可以正常收发后，才向上层上报打开成功
    void verifyOpenState();
    // 读取当前可用数据：readyRead 通知与轮询定时器共用同一入口
    void readAvailableData();

Q_SIGNALS:
    void dataReceived(const QByteArray& data);
    void portOpened(const QString& portName, qint32 baudRate);
    void openFailed(const QString& message);
    void portClosed();
    void errorOccurred(const QString& message);
    void bytesWritten(qint64 bytes);

private Q_SLOTS:
    void onErrorOccurred(QSerialPort::SerialPortError error);

private:
    // 在工作线程内按需创建串口对象与轮询定时器
    void ensurePort();

    QSerialPort* _port{nullptr};
    QTimer* _pollTimer{nullptr};
    // 打开/关闭代次：用于丢弃已经过期的后台自检任务
    quint64 _openGeneration{0};
};

#endif // YWA_SERIALPORTWORKER_H
