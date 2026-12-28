#ifndef YWA_PAGEBLUETOOTH_H
#define YWA_PAGEBLUETOOTH_H

#include "Ywa_BluetoothManager.h"
#include "Ywa_PageCommBase.h"

class ElaComboBox;
class ElaPushButton;
class ElaText;
class ElaToggleButton;

/**
 * @brief 蓝牙通信面板
 * @details 结构与 TCP 客户端 / UDP 页面一致：
 *          - 通信面板继承 Ywa_PageCommBase，负责接收显示与发送；
 *          - 蓝牙设备选择、扫描与连接开关放在蓝牙配置页，配置页整体居中排版；
 *          - 配置页与通信面板接收区标题行各有一个“连接”开关，同步控制同一个蓝牙串口连接，
 *            调试页共用这条连接（发送命令 / 解析波形与 3D 数据）。
 */
class Ywa_PageBluetooth : public Ywa_PageCommBase
{
    Q_OBJECT

public:
    explicit Ywa_PageBluetooth(QWidget* parent = nullptr);
    ~Ywa_PageBluetooth() override;

    // 蓝牙配置页（设备选择 / 扫描 / 状态 / 连接开关）
    QWidget* configPage() const;
    // 对应的蓝牙连接（供调试页共享同一条连接，不转移所有权）
    Ywa_BluetoothManager* bluetoothManager() const { return _bluetooth; }

protected:
    void sendBytes(const QByteArray& data) override;

private:
    void initConfigPage();
    void startScan(bool inquiry);
    void onDevicesDiscovered(const QList<Ywa_BluetoothDeviceInfo>& devices);
    void onScanFinished(bool ok, const QString& message);
    void onConnectToggled(bool isToggled);
    void resetConnectButton();
    void setToggleState(bool toggled, const QString& text);

    Ywa_BluetoothManager* _bluetooth{nullptr};
    QWidget* _configPage{nullptr};

    // 配置页控件
    ElaComboBox* _deviceBox{nullptr};
    ElaPushButton* _scanButton{nullptr};
    ElaText* _statusText{nullptr};
    ElaToggleButton* _configConnectButton{nullptr};
    // 通信面板接收区标题行的连接开关
    ElaToggleButton* _connectButton{nullptr};

    // 用户主动点击“扫描”后的结果提示标记
    bool _userScanRequested{false};
    int _lastDeviceCount{0};
};

#endif // YWA_PAGEBLUETOOTH_H
