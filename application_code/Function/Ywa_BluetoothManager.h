#ifndef YWA_BLUETOOTHMANAGER_H
#define YWA_BLUETOOTHMANAGER_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

class QBluetoothDeviceDiscoveryAgent;
class QBluetoothSocket;
class QTimer;

/**
 * @brief 搜索到 / 选择的一个蓝牙设备信息
 */
struct Ywa_BluetoothDeviceInfo
{
    // 设备地址，格式为 "AA:BB:CC:DD:EE:FF"
    QString address;
    // 设备名称（为空时使用地址代替）
    QString name;
    // 是否已配对 / 已被系统记住
    bool paired{false};
    // 当前是否处于已连接状态
    bool connected{false};
};

/**
 * @brief 蓝牙串口（SPP / RFCOMM）管理类（业务 / 数据层）
 * @details 基于 Qt Bluetooth 模块实现，全部操作异步、不阻塞界面线程：
 *          - scanDevices()：使用 QBluetoothDeviceDiscoveryAgent 的经典蓝牙方式搜索，
 *            Windows 会同时列出现有已配对设备与附近可发现设备；结果通过 devicesDiscovered / scanFinished 返回；
 *          - connectToDevice(address, name)：使用 QBluetoothSocket 以 RFCOMM 连接设备的蓝牙串口服务
 *            （SPP UUID 00001101-0000-1000-8000-00805F9B34FB，由 Qt 自动完成 SDP 查询），
 *            连接成功发出 connected，之后收到数据发出 dataReceived，断开发出 disconnected；
 *          - sendData(data)：通过已建立的蓝牙串口发送字节；
 *          - 15 秒连接超时保护，失败时给出中文原因。
 *          不依赖任何界面控件。
 */
class Ywa_BluetoothManager : public QObject
{
    Q_OBJECT

public:
    using DeviceInfo = Ywa_BluetoothDeviceInfo;

    explicit Ywa_BluetoothManager(QObject* parent = nullptr);
    ~Ywa_BluetoothManager() override;

    // 搜索设备（经典蓝牙，包含已配对与附近可发现设备）；已有搜索进行中时返回 false
    bool scanDevices(bool inquiry);
    bool isScanning() const { return _scanning; }

    // 异步连接蓝牙串口设备（address 为 "AA:BB:CC:DD:EE:FF"）；结果通过 connected / errorOccurred 通知
    bool connectToDevice(const QString& address, const QString& name);
    void disconnectFromHost();
    bool isConnecting() const { return _connecting; }
    bool isConnected() const { return _connected; }

    void sendData(const QByteArray& data);
    QString deviceName() const { return _deviceName; }
    QString deviceAddress() const { return _deviceAddress; }

Q_SIGNALS:
    // 一次搜索结束后的设备列表（按已连接 / 已配对 / 名称排序）
    void devicesDiscovered(const QList<Ywa_BluetoothDeviceInfo>& devices);
    // 搜索结束：ok 为 false 时 message 说明失败原因（如系统蓝牙未开启）
    void scanFinished(bool ok, const QString& message);
    void connected(const QString& name, const QString& address);
    void disconnected();
    void dataReceived(const QByteArray& data);
    void errorOccurred(const QString& message);

private:
    // 结束当前搜索：标记配对 / 连接状态并发出设备列表与搜索完成信号
    void finishScan(bool ok, const QString& message);
    // 断开信号并释放当前蓝牙套接字
    void cleanupSocket();

    QBluetoothDeviceDiscoveryAgent* _discoveryAgent{nullptr};
    QBluetoothSocket* _socket{nullptr};
    QTimer* _connectTimer{nullptr};

    bool _scanning{false};
    bool _connecting{false};
    bool _connected{false};
    QString _deviceName;
    QString _deviceAddress;
    // 本次搜索收集到的设备（按地址去重）
    QHash<QString, Ywa_BluetoothDeviceInfo> _discovered;
};

#endif // YWA_BLUETOOTHMANAGER_H
