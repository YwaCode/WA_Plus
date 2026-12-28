#include "Ywa_SerialPortWorker.h"

#include <QTimer>

namespace
{
// 打开成功后稍等片刻再自检，给驱动留出上报错误（被占用/设备被拔出）的机会
constexpr int kVerifyDelayMsec = 120;
// 轮询兜底间隔：万一 readyRead 通知丢失，也能在下个周期把数据读上来
constexpr int kPollIntervalMsec = 30;
} // namespace

Ywa_SerialPortWorker::Ywa_SerialPortWorker(QObject* parent)
    : QObject(parent)
{
}

Ywa_SerialPortWorker::~Ywa_SerialPortWorker()
{
    if (_pollTimer)
    {
        _pollTimer->stop();
    }

    if (_port && _port->isOpen())
    {
        _port->close();
    }
}

/**
 * @brief 在工作线程内创建串口对象与轮询定时器
 * @details QSerialPort 内部的 I/O 通知对象会绑定到创建它的线程，所以不能提前在界面线程创建
 */
void Ywa_SerialPortWorker::ensurePort()
{
    if (!_port)
    {
        _port = new QSerialPort(this);
        connect(_port, &QSerialPort::readyRead, this, &Ywa_SerialPortWorker::readAvailableData);
        connect(_port, &QSerialPort::errorOccurred, this, &Ywa_SerialPortWorker::onErrorOccurred);
        connect(_port, &QSerialPort::bytesWritten, this, &Ywa_SerialPortWorker::bytesWritten);
    }

    if (!_pollTimer)
    {
        _pollTimer = new QTimer(this);
        _pollTimer->setInterval(kPollIntervalMsec);
        connect(_pollTimer, &QTimer::timeout, this, &Ywa_SerialPortWorker::readAvailableData);
    }
}

void Ywa_SerialPortWorker::openPort(const QString& portName, qint32 baudRate, int dataBits, int parity, int stopBits, int flowControl)
{
    ++_openGeneration;
    ensurePort();

    if (portName.isEmpty())
    {
        emit openFailed(QStringLiteral("请先选择一个串口"));
        return;
    }

    if (_port->isOpen())
    {
        _port->close();
    }

    _port->setPortName(portName);
    _port->setBaudRate(baudRate);
    _port->setDataBits(static_cast<QSerialPort::DataBits>(dataBits));
    _port->setParity(static_cast<QSerialPort::Parity>(parity));
    _port->setStopBits(static_cast<QSerialPort::StopBits>(stopBits));
    _port->setFlowControl(static_cast<QSerialPort::FlowControl>(flowControl));

    // 这里可能因为端口被占用而阻塞数秒，所以放在工作线程里执行
    if (!_port->open(QIODevice::ReadWrite))
    {
        emit openFailed(QStringLiteral("打开串口失败：%1").arg(_port->errorString()));
        return;
    }

    // 打开即启动轮询兜底：与 readyRead 一起保证数据能被读上来
    _pollTimer->start();

    // 先不自报成功：交给后台自检确认串口真的可用后再上报，期间界面线程不受影响
    const quint64 generation = _openGeneration;
    QTimer::singleShot(kVerifyDelayMsec, this, [this, generation]() {
        if (generation != _openGeneration)
        {
            // 期间已被关闭或重新打开，丢弃这次过期的自检
            return;
        }
        verifyOpenState();
    });
}

void Ywa_SerialPortWorker::verifyOpenState()
{
    if (!_port)
    {
        emit openFailed(QStringLiteral("串口对象未初始化"));
        return;
    }

    const QString portName = _port->portName();
    const qint32 baudRate = _port->baudRate();

    QString failReason;
    if (!_port->isOpen())
    {
        failReason = QStringLiteral("串口未能正常打开：设备可能已被拔出或被其他程序占用");
    }
    else if (!_port->isReadable() || !_port->isWritable())
    {
        failReason = QStringLiteral("串口打开后无法收发数据：%1").arg(_port->errorString());
    }
    else if (_port->error() != QSerialPort::NoError)
    {
        failReason = QStringLiteral("串口打开后状态异常：%1").arg(_port->errorString());
    }

    if (!failReason.isEmpty())
    {
        if (_pollTimer)
        {
            _pollTimer->stop();
        }
        if (_port->isOpen())
        {
            _port->close();
        }
        emit openFailed(failReason);
        return;
    }

    emit portOpened(portName, baudRate);
}

void Ywa_SerialPortWorker::closePort()
{
    ++_openGeneration;

    if (_pollTimer)
    {
        _pollTimer->stop();
    }

    if (!_port || !_port->isOpen())
    {
        return;
    }
    _port->close();
    emit portClosed();
}

void Ywa_SerialPortWorker::sendData(const QByteArray& data)
{
    if (!_port || !_port->isOpen())
    {
        emit errorOccurred(QStringLiteral("串口未打开，无法发送数据"));
        return;
    }

    if (_port->write(data) < 0)
    {
        emit errorOccurred(QStringLiteral("发送失败：%1").arg(_port->errorString()));
    }
}

/**
 * @brief 读取串口缓冲区里的全部数据
 * @details 由 readyRead 信号与轮询定时器共同调用，两路谁先到谁读，读到空数据就跳过
 */
void Ywa_SerialPortWorker::readAvailableData()
{
    if (!_port || !_port->isOpen())
    {
        return;
    }

    const QByteArray data = _port->readAll();
    if (!data.isEmpty())
    {
        emit dataReceived(data);
    }
}

void Ywa_SerialPortWorker::onErrorOccurred(QSerialPort::SerialPortError error)
{
    if (error == QSerialPort::NoError || !_port)
    {
        return;
    }

    // 打开阶段的错误由 openFailed 统一上报，避免重复提示
    if (!_port->isOpen())
    {
        return;
    }

    if (error == QSerialPort::ResourceError)
    {
        const QString message = _port->errorString();
        closePort();
        emit errorOccurred(QStringLiteral("串口已断开：%1").arg(message));
        return;
    }

    emit errorOccurred(_port->errorString());
}
