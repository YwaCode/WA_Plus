#include "Ywa_BluetoothManager.h"

#include <QBluetoothAddress>
#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothDeviceInfo>
#include <QBluetoothLocalDevice>
#include <QBluetoothServiceInfo>
#include <QBluetoothSocket>
#include <QBluetoothUuid>
#include <QTimer>
#include <algorithm>

namespace
{
// 连接超时时间（毫秒）
constexpr int kConnectTimeoutMs = 15000;

// 搜索错误转换为中文提示
QString discoveryErrorText(int error, const QString& detail)
{
    switch (static_cast<QBluetoothDeviceDiscoveryAgent::Error>(error))
    {
    case QBluetoothDeviceDiscoveryAgent::NoError:
        return detail;
    case QBluetoothDeviceDiscoveryAgent::PoweredOffError:
        return QStringLiteral("电脑蓝牙未开启：请先在 Windows 设置中打开蓝牙后重试");
    case QBluetoothDeviceDiscoveryAgent::InvalidBluetoothAdapterError:
        return QStringLiteral("未检测到可用的蓝牙适配器，请确认电脑支持蓝牙并已开启");
    case QBluetoothDeviceDiscoveryAgent::LocationServiceTurnedOffError:
        return QStringLiteral("系统定位服务未开启：请在 Windows 设置中开启定位后重试");
    case QBluetoothDeviceDiscoveryAgent::MissingPermissionsError:
        return QStringLiteral("缺少蓝牙权限：请允许应用使用蓝牙后重试");
    case QBluetoothDeviceDiscoveryAgent::UnsupportedPlatformError:
        return QStringLiteral("当前系统不支持蓝牙搜索");
    case QBluetoothDeviceDiscoveryAgent::UnsupportedDiscoveryMethod:
        return QStringLiteral("当前系统不支持经典蓝牙设备搜索");
    case QBluetoothDeviceDiscoveryAgent::InputOutputError:
        return QStringLiteral("蓝牙搜索失败：系统蓝牙通信异常，请重试");
    case QBluetoothDeviceDiscoveryAgent::UnknownError:
    default:
        return detail.isEmpty() ? QStringLiteral("蓝牙设备搜索失败") : QStringLiteral("蓝牙设备搜索失败：%1").arg(detail);
    }
}

// 连接错误转换为中文提示
QString socketErrorText(QBluetoothSocket::SocketError error, const QString& detail)
{
    switch (error)
    {
    case QBluetoothSocket::SocketError::NoSocketError:
        return detail.isEmpty() ? QStringLiteral("蓝牙连接失败") : detail;
    case QBluetoothSocket::SocketError::RemoteHostClosedError:
        return QStringLiteral("蓝牙设备已断开连接");
    case QBluetoothSocket::SocketError::HostNotFoundError:
        return QStringLiteral("未找到该蓝牙设备：请确认设备已开机、在附近并已在 Windows 中配对");
    case QBluetoothSocket::SocketError::ServiceNotFoundError:
        return QStringLiteral("设备未提供蓝牙串口（SPP）服务，或尚未完成配对");
    case QBluetoothSocket::SocketError::NetworkError:
        return QStringLiteral("蓝牙连接异常：请确认电脑与设备蓝牙均已开启且距离足够近");
    case QBluetoothSocket::SocketError::UnsupportedProtocolError:
        return QStringLiteral("当前系统不支持蓝牙串口（RFCOMM）连接");
    case QBluetoothSocket::SocketError::OperationError:
        return QStringLiteral("蓝牙连接操作失败，请重新选择设备后重试");
    case QBluetoothSocket::SocketError::MissingPermissionsError:
        return QStringLiteral("缺少蓝牙权限：请允许应用使用蓝牙后重试");
    case QBluetoothSocket::SocketError::UnknownSocketError:
    default:
        return detail.isEmpty() ? QStringLiteral("蓝牙连接失败") : QStringLiteral("蓝牙连接失败：%1").arg(detail);
    }
}
} // namespace

Ywa_BluetoothManager::Ywa_BluetoothManager(QObject* parent)
    : QObject(parent)
{
    // 经典蓝牙设备搜索（Windows 会同时列出现有已配对设备与附近可发现设备）
    _discoveryAgent = new QBluetoothDeviceDiscoveryAgent(this);
    _discoveryAgent->setLowEnergyDiscoveryTimeout(0);
    const auto recordDevice = [this](const QBluetoothDeviceInfo& info) {
        if (!_scanning || info.address().isNull())
        {
            return;
        }
        // 仅保留经典蓝牙设备（蓝牙串口 SPP 属于经典蓝牙），过滤纯低功耗 BLE 设备
        if (info.coreConfigurations() == QBluetoothDeviceInfo::LowEnergyCoreConfiguration)
        {
            return;
        }
        const QString address = info.address().toString().toUpper();
        if (address.isEmpty())
        {
            return;
        }
        const QString name = info.name().trimmed();
        auto it = _discovered.find(address);
        if (it == _discovered.end())
        {
            Ywa_BluetoothDeviceInfo device;
            device.address = address;
            device.name = name.isEmpty() ? address : name;
            _discovered.insert(address, device);
        }
        else if (!name.isEmpty())
        {
            it->name = name;
        }
    };
    connect(_discoveryAgent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, recordDevice);
    connect(_discoveryAgent, &QBluetoothDeviceDiscoveryAgent::deviceUpdated, this,
            [recordDevice](const QBluetoothDeviceInfo& info, QBluetoothDeviceInfo::Fields) { recordDevice(info); });
    connect(_discoveryAgent, &QBluetoothDeviceDiscoveryAgent::finished, this, [this]() {
        if (!_scanning)
        {
            return;
        }
        finishScan(true, QString());
    });
    connect(_discoveryAgent, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this,
            [this](QBluetoothDeviceDiscoveryAgent::Error error) {
                if (!_scanning)
                {
                    return;
                }
                finishScan(false, discoveryErrorText(static_cast<int>(error), _discoveryAgent->errorString()));
            });

    // 连接超时保护：避免目标设备无响应时界面一直停留在“连接中…”
    _connectTimer = new QTimer(this);
    _connectTimer->setSingleShot(true);
    connect(_connectTimer, &QTimer::timeout, this, [this]() {
        if (!_connecting)
        {
            return;
        }
        _connecting = false;
        _connected = false;
        cleanupSocket();
        Q_EMIT errorOccurred(QStringLiteral("连接超时：请确认设备已开机、处于可连接状态且在电脑附近，并已在 Windows 中完成配对"));
    });
}

Ywa_BluetoothManager::~Ywa_BluetoothManager()
{
    _scanning = false;
    _connecting = false;
    _connected = false;
    if (_connectTimer)
    {
        _connectTimer->stop();
    }
    if (_discoveryAgent && _discoveryAgent->isActive())
    {
        _discoveryAgent->stop();
    }
    cleanupSocket();
}

/**
 * @brief 搜索经典蓝牙设备（后台由 Qt 异步执行，不阻塞界面）
 * @details inquiry 参数用于兼容界面接口：Windows 下经典蓝牙搜索会同时返回已配对设备与附近可发现设备
 */
bool Ywa_BluetoothManager::scanDevices(bool inquiry)
{
    Q_UNUSED(inquiry);
    if (_scanning)
    {
        return false;
    }
    _scanning = true;
    _discovered.clear();
    _discoveryAgent->start(QBluetoothDeviceDiscoveryAgent::ClassicMethod);
    return true;
}

/**
 * @brief 搜索结束：补全配对 / 连接状态，按已连接、已配对、名称排序后发出结果
 */
void Ywa_BluetoothManager::finishScan(bool ok, const QString& message)
{
    _scanning = false;

    QList<Ywa_BluetoothDeviceInfo> devices;
    QBluetoothLocalDevice localDevice;
    const bool localValid = localDevice.isValid();
    QList<QBluetoothAddress> connectedAddresses;
    if (localValid)
    {
        connectedAddresses = localDevice.connectedDevices();
    }
    devices.reserve(_discovered.size());
    for (auto it = _discovered.cbegin(); it != _discovered.cend(); ++it)
    {
        Ywa_BluetoothDeviceInfo device = it.value();
        if (localValid)
        {
            const QBluetoothAddress address(device.address);
            device.paired = localDevice.pairingStatus(address) != QBluetoothLocalDevice::Unpaired;
            device.connected = connectedAddresses.contains(address);
        }
        devices.append(device);
    }
    std::sort(devices.begin(), devices.end(),
              [](const Ywa_BluetoothDeviceInfo& left, const Ywa_BluetoothDeviceInfo& right) {
                  if (left.connected != right.connected)
                  {
                      return left.connected;
                  }
                  if (left.paired != right.paired)
                  {
                      return left.paired;
                  }
                  return QString::compare(left.name, right.name, Qt::CaseInsensitive) < 0;
              });

    Q_EMIT devicesDiscovered(devices);
    Q_EMIT scanFinished(ok, message);
}

/**
 * @brief 异步连接指定蓝牙串口设备（RFCOMM / SPP）
 */
bool Ywa_BluetoothManager::connectToDevice(const QString& address, const QString& name)
{
    if (_connecting || _connected)
    {
        return false;
    }
    const QBluetoothAddress btAddress(address.trimmed());
    if (btAddress.isNull())
    {
        Q_EMIT errorOccurred(QStringLiteral("蓝牙设备地址无效，请重新选择设备"));
        return false;
    }

    _deviceAddress = address.trimmed().toUpper();
    _deviceName = name.trimmed().isEmpty() ? _deviceAddress : name.trimmed();
    cleanupSocket();

    _socket = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, this);
    QBluetoothSocket* sock = _socket;

    connect(sock, &QBluetoothSocket::connected, this, [this, sock]() {
        if (sock != _socket)
        {
            return;
        }
        _connectTimer->stop();
        _connecting = false;
        _connected = true;
        Q_EMIT connected(_deviceName, _deviceAddress);
    });
    connect(sock, &QBluetoothSocket::disconnected, this, [this, sock]() {
        if (sock != _socket)
        {
            return;
        }
        _connectTimer->stop();
        _connecting = false;
        _connected = false;
        cleanupSocket();
        Q_EMIT disconnected();
    });
    connect(sock, &QBluetoothSocket::readyRead, this, [this, sock]() {
        if (sock != _socket)
        {
            return;
        }
        const QByteArray data = sock->readAll();
        if (!data.isEmpty())
        {
            Q_EMIT dataReceived(data);
        }
    });
    connect(sock, &QBluetoothSocket::errorOccurred, this, [this, sock](QBluetoothSocket::SocketError error) {
        if (sock != _socket)
        {
            return;
        }
        const QString detail = sock->errorString();
        _connectTimer->stop();
        _connecting = false;
        _connected = false;
        cleanupSocket();
        Q_EMIT errorOccurred(socketErrorText(error, detail));
    });

    _connecting = true;
    _connectTimer->start(kConnectTimeoutMs);
    // 蓝牙串口服务（SPP）UUID：00001101-0000-1000-8000-00805F9B34FB，由 Qt / 系统自动 SDP 查询通道
    _socket->connectToService(btAddress, QBluetoothUuid(QBluetoothUuid::ServiceClassUuid::SerialPort));
    return true;
}

/**
 * @brief 主动断开当前连接（或取消正在进行的连接）
 */
void Ywa_BluetoothManager::disconnectFromHost()
{
    const bool wasConnected = _connected;
    _connecting = false;
    _connected = false;
    if (_connectTimer)
    {
        _connectTimer->stop();
    }
    cleanupSocket();
    if (wasConnected)
    {
        Q_EMIT disconnected();
    }
}

/**
 * @brief 通过已建立的蓝牙串口发送数据
 */
void Ywa_BluetoothManager::sendData(const QByteArray& data)
{
    if (data.isEmpty() || !_connected || !_socket)
    {
        return;
    }
    if (_socket->state() != QBluetoothSocket::SocketState::ConnectedState)
    {
        return;
    }
    _socket->write(data);
}

/**
 * @brief 断开套接字信号并释放当前套接字
 */
void Ywa_BluetoothManager::cleanupSocket()
{
    if (!_socket)
    {
        return;
    }
    QBluetoothSocket* sock = _socket;
    _socket = nullptr;
    QObject::disconnect(sock, nullptr, this, nullptr);
    if (sock->state() != QBluetoothSocket::SocketState::UnconnectedState)
    {
        sock->abort();
    }
    sock->deleteLater();
}
