#include "Ywa_PageBluetooth.h"

#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include "ElaComboBox.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaText.h"
#include "ElaToggleButton.h"

namespace
{
constexpr int kControlHeight = 32;
constexpr int kButtonWidth = 96;
constexpr int kLabelWidth = 88;
constexpr int kLabelPixelSize = 14;
constexpr int kMessageDisplayMsec = 2200;
// 设备名在组合框条目中的存储角色（地址存在默认的 Qt::UserRole）
constexpr int kDeviceNameRole = Qt::UserRole + 1;
} // namespace

Ywa_PageBluetooth::Ywa_PageBluetooth(QWidget* parent)
    : Ywa_PageCommBase(QStringLiteral("蓝牙接收区"), parent)
    , _bluetooth(new Ywa_BluetoothManager(this))
{
    initConfigPage();

    connect(_bluetooth, &Ywa_BluetoothManager::devicesDiscovered, this, &Ywa_PageBluetooth::onDevicesDiscovered);
    connect(_bluetooth, &Ywa_BluetoothManager::scanFinished, this, &Ywa_PageBluetooth::onScanFinished);
    connect(_bluetooth, &Ywa_BluetoothManager::dataReceived, this, [this](const QByteArray& data) {
        appendReceiveData(data);
    });

    connect(_bluetooth, &Ywa_BluetoothManager::connected, this, [this](const QString& name, const QString& address) {
        setConnectedState(true);
        setToggleState(true, QStringLiteral("断开"));
        _deviceBox->setEnabled(false);
        _scanButton->setEnabled(false);
        _statusText->setText(QStringLiteral("已连接：%1").arg(name));
        _statusText->setToolTip(QStringLiteral("%1（%2）").arg(name, address));
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               QStringLiteral("蓝牙已连接"),
                               QStringLiteral("已连接 %1（%2）").arg(name, address),
                               kMessageDisplayMsec,
                               this);
    });

    connect(_bluetooth, &Ywa_BluetoothManager::disconnected, this, [this]() {
        resetConnectButton();
        ElaMessageBar::information(ElaMessageBarType::TopRight,
                                   QStringLiteral("蓝牙已断开"),
                                   QStringLiteral("与蓝牙设备的连接已断开"),
                                   kMessageDisplayMsec,
                                   this);
    });

    connect(_bluetooth, &Ywa_BluetoothManager::errorOccurred, this, [this](const QString& message) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               QStringLiteral("蓝牙连接异常"),
                               message,
                               kMessageDisplayMsec,
                               this);
        if (!_bluetooth->isConnected())
        {
            resetConnectButton();
        }
    });

    // 启动后先快速读取已配对 / 已记住的蓝牙设备（不发起耗时搜索，不打扰用户）
    QTimer::singleShot(0, this, [this]() { startScan(false); });
}

Ywa_PageBluetooth::~Ywa_PageBluetooth() = default;

/**
 * @brief 取蓝牙配置页
 */
QWidget* Ywa_PageBluetooth::configPage() const
{
    return _configPage;
}

/**
 * @brief 构建蓝牙配置页：整体居中排版（标题 / 说明 / 表单 / 连接开关），使用 Ela 组件
 */
void Ywa_PageBluetooth::initConfigPage()
{
    auto* page = new QWidget();
    _configPage = page;

    auto* rootLayout = new QVBoxLayout(page);
    rootLayout->setContentsMargins(24, 20, 24, 20);
    rootLayout->setSpacing(8);

    // 标题
    auto* title = new ElaText(QStringLiteral("蓝牙配置"), page);
    title->setTextStyle(ElaTextType::Subtitle);
    title->setAlignment(Qt::AlignCenter);
    rootLayout->addWidget(title);

    // 说明（居中、限制宽度，保持简洁大气）
    auto* description = new ElaText(
        QStringLiteral("选择蓝牙串口（SPP）设备并连接；首次使用请先在 Windows 蓝牙设置中完成配对。"
                       "连接后可在通信面板收发数据，并在调试页使用波形图 / 按键 / 滑动条 / 3D 视图等调试控件。"),
        page);
    description->setTextStyle(ElaTextType::Caption);
    description->setWordWrap(true);
    description->setAlignment(Qt::AlignCenter);
    description->setMaximumWidth(560);
    auto* descriptionRow = new QHBoxLayout();
    descriptionRow->setContentsMargins(0, 0, 0, 0);
    descriptionRow->addStretch(1);
    descriptionRow->addWidget(description);
    descriptionRow->addStretch(1);
    rootLayout->addLayout(descriptionRow);
    rootLayout->addSpacing(10);

    // 居中表单容器：标签右对齐 + 控件左对齐，列宽统一
    auto* formContainer = new QWidget(page);
    formContainer->setFixedWidth(520);
    auto* formLayout = new QVBoxLayout(formContainer);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(12);

    auto addFormRow = [formContainer, formLayout](const QString& labelText, QWidget* control) {
        auto* row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(12);
        auto* label = new ElaText(labelText, formContainer);
        label->setTextPixelSize(kLabelPixelSize);
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        label->setFixedWidth(kLabelWidth);
        row->addWidget(label);
        row->addWidget(control);
        row->addStretch(1);
        formLayout->addLayout(row);
    };

    // 设备选择行：设备下拉框 + 扫描按钮
    auto* deviceRowWidget = new QWidget(formContainer);
    deviceRowWidget->setFixedHeight(kControlHeight);
    auto* deviceRowLayout = new QHBoxLayout(deviceRowWidget);
    deviceRowLayout->setContentsMargins(0, 0, 0, 0);
    deviceRowLayout->setSpacing(8);

    _deviceBox = new ElaComboBox(deviceRowWidget);
    _deviceBox->setFixedHeight(kControlHeight);
    _deviceBox->setFixedWidth(300);
    _deviceBox->setToolTip(QStringLiteral("选择要连接的蓝牙设备（默认使用蓝牙串口 SPP 服务）"));
    _deviceBox->addItem(QStringLiteral("正在读取蓝牙设备…"), QString());
    deviceRowLayout->addWidget(_deviceBox);

    _scanButton = new ElaPushButton(QStringLiteral("扫描"), deviceRowWidget);
    _scanButton->setFixedSize(88, kControlHeight);
    _scanButton->setToolTip(QStringLiteral("搜索附近的蓝牙设备；已配对设备会保留在列表中"));
    connect(_scanButton, &ElaPushButton::clicked, this, [this]() { startScan(true); });
    deviceRowLayout->addWidget(_scanButton);
    addFormRow(QStringLiteral("设备"), deviceRowWidget);

    // 连接状态行
    _statusText = new ElaText(QStringLiteral("未连接"), formContainer);
    _statusText->setTextPixelSize(kLabelPixelSize);
    addFormRow(QStringLiteral("状态"), _statusText);

    // 配置页连接开关：与通信面板开关同步，控制同一个全局蓝牙连接
    _configConnectButton = new ElaToggleButton(QStringLiteral("连接"), formContainer);
    _configConnectButton->setFixedSize(kButtonWidth, kControlHeight);
    connect(_configConnectButton, &ElaToggleButton::toggled, this, &Ywa_PageBluetooth::onConnectToggled);
    addFormRow(QStringLiteral("连接"), _configConnectButton);

    // 表单整体水平居中，靠上排列，底部留空
    auto* formRow = new QHBoxLayout();
    formRow->setContentsMargins(0, 0, 0, 0);
    formRow->addStretch(1);
    formRow->addWidget(formContainer);
    formRow->addStretch(1);
    rootLayout->addLayout(formRow);
    rootLayout->addStretch(1);

    // 通信面板接收区标题行的连接开关（位于“清空输出区”左侧）
    _connectButton = new ElaToggleButton(QStringLiteral("连接"), this);
    _connectButton->setFixedSize(kButtonWidth, kControlHeight);
    setConnectButton(_connectButton);
    connect(_connectButton, &ElaToggleButton::toggled, this, &Ywa_PageBluetooth::onConnectToggled);
}

/**
 * @brief 开始搜索设备：inquiry=true 搜索附近可发现设备，false 只读取已配对 / 已记住设备
 */
void Ywa_PageBluetooth::startScan(bool inquiry)
{
    if (_bluetooth->isConnected() || _bluetooth->isScanning())
    {
        return;
    }
    _scanButton->setEnabled(false);
    _scanButton->setText(QStringLiteral("扫描中…"));
    if (inquiry)
    {
        _userScanRequested = true;
        if (_statusText && !_bluetooth->isConnected())
        {
            _statusText->setText(QStringLiteral("正在搜索附近设备…"));
        }
    }
    if (!_bluetooth->scanDevices(inquiry))
    {
        _scanButton->setEnabled(true);
        _scanButton->setText(QStringLiteral("扫描"));
        if (!_bluetooth->isConnected() && _statusText)
        {
            _statusText->setText(QStringLiteral("未连接"));
        }
    }
}

/**
 * @brief 用搜索到的设备填充下拉框，并尽量保持原来的选中项
 */
void Ywa_PageBluetooth::onDevicesDiscovered(const QList<Ywa_BluetoothDeviceInfo>& devices)
{
    _lastDeviceCount = static_cast<int>(devices.size());
    const QString previousAddress = _deviceBox->currentData().toString();

    const QSignalBlocker blocker(_deviceBox);
    _deviceBox->clear();
    if (devices.isEmpty())
    {
        _deviceBox->addItem(QStringLiteral("未找到蓝牙设备，请点击“扫描”"), QString());
        return;
    }

    int selectedIndex = 0;
    for (int i = 0; i < devices.size(); ++i)
    {
        const Ywa_BluetoothDeviceInfo& device = devices.at(i);
        QString label = device.name;
        if (device.paired)
        {
            label += QStringLiteral("  · 已配对");
        }
        if (device.connected)
        {
            label += QStringLiteral("  · 已连接");
        }
        _deviceBox->addItem(label, device.address);
        _deviceBox->setItemData(i, device.name, kDeviceNameRole);
        _deviceBox->setItemData(i, QStringLiteral("%1（%2）").arg(device.name, device.address), Qt::ToolTipRole);
        if (!previousAddress.isEmpty() && device.address == previousAddress)
        {
            selectedIndex = i;
        }
    }
    _deviceBox->setCurrentIndex(selectedIndex);
}

/**
 * @brief 搜索结束：恢复扫描按钮状态，用户主动扫描时给出结果提示
 */
void Ywa_PageBluetooth::onScanFinished(bool ok, const QString& message)
{
    const bool userScan = _userScanRequested;
    _userScanRequested = false;

    _scanButton->setText(QStringLiteral("扫描"));
    _scanButton->setEnabled(!_bluetooth->isConnected());
    if (!_bluetooth->isConnected() && _statusText)
    {
        _statusText->setText(QStringLiteral("未连接"));
    }

    if (userScan)
    {
        if (!ok && !message.isEmpty())
        {
            ElaMessageBar::warning(ElaMessageBarType::TopRight,
                                   QStringLiteral("蓝牙扫描失败"),
                                   message,
                                   kMessageDisplayMsec + 600,
                                   this);
        }
        else if (_lastDeviceCount == 0)
        {
            ElaMessageBar::information(ElaMessageBarType::TopRight,
                                       QStringLiteral("未发现蓝牙设备"),
                                       QStringLiteral("请确认电脑蓝牙已开启，设备已开机并处于可发现状态"),
                                       kMessageDisplayMsec + 600,
                                       this);
        }
    }
}

/**
 * @brief 连接开关切换：按下连接选中的蓝牙串口设备，抬起断开（配置页与通信面板两个开关保持同步）
 */
void Ywa_PageBluetooth::onConnectToggled(bool isToggled)
{
    if (!isToggled)
    {
        setToggleState(false, QStringLiteral("连接"));
        _bluetooth->disconnectFromHost();
        _deviceBox->setEnabled(true);
        _scanButton->setEnabled(true);
        if (_statusText && !_bluetooth->isConnected())
        {
            _statusText->setText(QStringLiteral("未连接"));
        }
        return;
    }

    // 两个开关先保持一致
    setToggleState(true, QStringLiteral("连接"));
    if (_bluetooth->isConnected() || _bluetooth->isConnecting())
    {
        return;
    }

    const QString address = _deviceBox->currentData().toString().trimmed();
    if (address.isEmpty())
    {
        resetConnectButton();
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               QStringLiteral("无法连接"),
                               QStringLiteral("请先选择蓝牙设备；若列表为空，请点击“扫描”搜索附近设备"),
                               kMessageDisplayMsec,
                               this);
        return;
    }
    const QString name = _deviceBox->currentData(kDeviceNameRole).toString();

    setToggleState(true, QStringLiteral("连接中…"));
    _deviceBox->setEnabled(false);
    _scanButton->setEnabled(false);
    _statusText->setText(QStringLiteral("正在连接…"));
    if (!_bluetooth->connectToDevice(address, name))
    {
        resetConnectButton();
    }
}

/**
 * @brief 把两个连接开关恢复为未连接外观，并允许重新选择 / 扫描设备
 */
void Ywa_PageBluetooth::resetConnectButton()
{
    setConnectedState(false);
    setToggleState(false, QStringLiteral("连接"));
    if (_deviceBox)
    {
        _deviceBox->setEnabled(true);
    }
    if (_scanButton)
    {
        _scanButton->setEnabled(true);
        if (!_bluetooth->isScanning())
        {
            _scanButton->setText(QStringLiteral("扫描"));
        }
    }
    if (_statusText)
    {
        _statusText->setText(QStringLiteral("未连接"));
        _statusText->setToolTip(QString());
    }
}

/**
 * @brief 同步配置页与通信面板两个连接开关的状态与文字（不触发 toggled 信号）
 */
void Ywa_PageBluetooth::setToggleState(bool toggled, const QString& text)
{
    const QList<ElaToggleButton*> buttons = {_connectButton, _configConnectButton};
    for (ElaToggleButton* button : buttons)
    {
        if (!button)
        {
            continue;
        }
        const QSignalBlocker blocker(button);
        button->setText(text);
        button->setIsToggled(toggled);
    }
}

/**
 * @brief 通过蓝牙串口把字节发出去
 */
void Ywa_PageBluetooth::sendBytes(const QByteArray& data)
{
    if (_bluetooth)
    {
        _bluetooth->sendData(data);
    }
}
