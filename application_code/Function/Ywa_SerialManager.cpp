#include "Ywa_SerialManager.h"

#include <QMetaObject>
#include <QSerialPortInfo>
#include <QThread>
#include <QTimer>

#include "Ywa_SerialPortWorker.h"

namespace
{
// 打开串口的最长等待时间：超时直接判定失败，避免界面长时间无响应
constexpr int kOpenTimeoutMsec = 2000;
} // namespace

Ywa_SerialManager::Ywa_SerialManager(QObject* parent)
    : QObject(parent)
    , _thread(new QThread(this))
    , _worker(new Ywa_SerialPortWorker())
    , _openWatchdog(new QTimer(this))
{
    // 工作对象移入独立线程，串口读写全部在该线程内完成
    _worker->moveToThread(_thread);
    connect(_thread, &QThread::finished, _worker, &QObject::deleteLater);

    connect(_worker, &Ywa_SerialPortWorker::dataReceived, this, &Ywa_SerialManager::dataReceived);
    connect(_worker, &Ywa_SerialPortWorker::bytesWritten, this, &Ywa_SerialManager::bytesWritten);
    connect(_worker, &Ywa_SerialPortWorker::errorOccurred, this, &Ywa_SerialManager::errorOccurred);
    connect(_worker, &Ywa_SerialPortWorker::portOpened, this, &Ywa_SerialManager::onWorkerOpened);
    connect(_worker, &Ywa_SerialPortWorker::openFailed, this, &Ywa_SerialManager::onWorkerOpenFailed);
    connect(_worker, &Ywa_SerialPortWorker::portClosed, this, &Ywa_SerialManager::onWorkerClosed);

    _openWatchdog->setSingleShot(true);
    connect(_openWatchdog, &QTimer::timeout, this, &Ywa_SerialManager::onOpenTimeout);

    _thread->start();
}

Ywa_SerialManager::~Ywa_SerialManager()
{
    _openWatchdog->stop();

    if (!_thread->isRunning())
    {
        return;
    }

    // 用异步方式请求关闭，避免工作线程正好阻塞在 open() 时把析构卡死
    QMetaObject::invokeMethod(_worker, "closePort", Qt::QueuedConnection);
    _thread->quit();
    _thread->wait(3000);
}

QList<Ywa_SerialManager::PortInfo> Ywa_SerialManager::availablePorts()
{
    QList<PortInfo> portList;
    const QList<QSerialPortInfo> infos = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo& info : infos)
    {
        PortInfo portInfo;
        portInfo.portName = info.portName();
        portInfo.description = info.description();
        portList.append(portInfo);
    }
    return portList;
}

QList<qint32> Ywa_SerialManager::standardBaudRates()
{
    return {1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600};
}

void Ywa_SerialManager::openPort(const QString& portName, qint32 baudRate,
                                 QSerialPort::DataBits dataBits, QSerialPort::Parity parity,
                                 QSerialPort::StopBits stopBits, QSerialPort::FlowControl flowControl)
{
    if (portName.isEmpty())
    {
        emit errorOccurred(QStringLiteral("请先选择一个串口"));
        return;
    }

    _portName = portName;
    _baudRate = baudRate;
    _openPending = true;

    // 丢给工作线程异步执行，界面线程立即返回
    QMetaObject::invokeMethod(_worker, "openPort", Qt::QueuedConnection,
                              Q_ARG(QString, portName), Q_ARG(qint32, baudRate),
                              Q_ARG(int, static_cast<int>(dataBits)),
                              Q_ARG(int, static_cast<int>(parity)),
                              Q_ARG(int, static_cast<int>(stopBits)),
                              Q_ARG(int, static_cast<int>(flowControl)));
    _openWatchdog->start(kOpenTimeoutMsec);
}

void Ywa_SerialManager::closePort()
{
    _openPending = false;
    _openWatchdog->stop();
    QMetaObject::invokeMethod(_worker, "closePort", Qt::QueuedConnection);
}

void Ywa_SerialManager::sendData(const QByteArray& data)
{
    QMetaObject::invokeMethod(_worker, "sendData", Qt::QueuedConnection,
                              Q_ARG(QByteArray, data));
}

QByteArray Ywa_SerialManager::sendText(const QString& text, bool appendNewLine)
{
    QByteArray data = text.toUtf8();
    if (appendNewLine)
    {
        data.append("\r\n");
    }
    sendData(data);
    // 返回实际发出的字节，供界面做发送回显
    return data;
}

void Ywa_SerialManager::onWorkerOpened(const QString& portName, qint32 baudRate)
{
    if (!_openPending)
    {
        // 已经按超时判定失败，这里把迟到的连接直接关掉
        QMetaObject::invokeMethod(_worker, "closePort", Qt::QueuedConnection);
        return;
    }

    _openPending = false;
    _openWatchdog->stop();
    _isOpen = true;
    _portName = portName;
    _baudRate = baudRate;
    emit portOpened(portName, baudRate);
}

void Ywa_SerialManager::onWorkerOpenFailed(const QString& message)
{
    if (!_openPending)
    {
        return;
    }

    _openPending = false;
    _openWatchdog->stop();
    _isOpen = false;
    emit errorOccurred(message);
}

void Ywa_SerialManager::onWorkerClosed()
{
    const bool wasOpen = _isOpen;
    _isOpen = false;

    // 打开检测阶段被取消时串口本来就没打开，不必提示“已断开”
    if (wasOpen)
    {
        emit portClosed();
    }
}

void Ywa_SerialManager::onOpenTimeout()
{
    if (!_openPending)
    {
        return;
    }

    _openPending = false;
    _isOpen = false;
    emit errorOccurred(QStringLiteral("打开串口超时：%1").arg(_portName));
    QMetaObject::invokeMethod(_worker, "closePort", Qt::QueuedConnection);
}
