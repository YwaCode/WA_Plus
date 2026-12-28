#ifndef YWA_PAGEHOME_H
#define YWA_PAGEHOME_H

#include <QByteArray>
#include <QList>
#include <QPointer>
#include <QWidget>

class ElaCheckBox;
class ElaComboBox;
class ElaContentDialog;
class ElaPlainTextEdit;
class ElaPushButton;
class ElaSpinBox;
class ElaText;
class ElaToggleButton;
class Ywa_PageInterfaceConfig;
class Ywa_SerialManager;
class Ywa_VerticalSplitter;
class QTimer;

/**
 * @brief 主页（串口通信界面）
 * @details 上部为可随窗口自适应的接收区，底部为发送工具条与输入框；
 *          串口、波特率、数据位、校验位、停止位、流控在独立的串口配置页，
 *          打开/关闭串口开关位于通信界面接收区标题行。
 */
class Ywa_PageHome : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_PageHome(QWidget* parent = nullptr);
    ~Ywa_PageHome() override;

    // 串口配置页（串口 / 波特率 / 数据位 / 校验位 / 停止位 / 流控），由主窗口挂到导航栏
    QWidget* configPage() const;
    // 对应的串口连接（供调试页共享同一条已打开的连接，不转移所有权）
    Ywa_SerialManager* serialManager() const { return _serial; }

private:
    void initUi();
    void initConnections();
    void initConfigPage();
    void refreshPortList();
    void updateConnectionState(bool isOpen);
    void appendReceiveData(const QByteArray& data);
    void updateReceiveTitle();
    void appendReceiveText(const QString& text);
    QString formatReceiveData(const QByteArray& data);
    void refreshReceiveView();
    void showOpenFailureDialog(const QString& message);
    void onHexModeToggled(bool isToggled);
    void onConnectToggled(bool isToggled);
    void onIntervalUnitChanged(int index);
    void onLoopSendToggled(bool isToggled);
    void updateLoopSendInterval();
    int currentIntervalMsec() const;
    void sendCurrentText();
    void clearSendText();
    void clearReceiveArea();

protected:
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    Ywa_SerialManager* _serial{nullptr};
    Ywa_PageInterfaceConfig* _configPage{nullptr};
    Ywa_VerticalSplitter* _splitter{nullptr};

    // 接收区
    ElaText* _receiveTitle{nullptr};
    ElaPushButton* _clearReceiveButton{nullptr};
    ElaPlainTextEdit* _receiveEdit{nullptr};

    // 串口配置控件（位于配置页）
    ElaComboBox* _portBox{nullptr};
    ElaComboBox* _baudBox{nullptr};
    ElaComboBox* _dataBitsBox{nullptr};
    ElaComboBox* _parityBox{nullptr};
    ElaComboBox* _stopBitsBox{nullptr};
    ElaComboBox* _flowControlBox{nullptr};
    // 串口开关（位于通信界面接收区标题行）
    ElaToggleButton* _connectButton{nullptr};
    // 配置页里的全局打开串口开关（与通信面板开关同步，调试页共用同一条串口连接）
    ElaToggleButton* _configConnectButton{nullptr};

    // 发送工具条
    ElaToggleButton* _hexButton{nullptr};
    ElaPushButton* _clearButton{nullptr};
    ElaCheckBox* _enterSendCheck{nullptr};
    // 间隔发送：数值 + 单位（ms / s）
    ElaSpinBox* _intervalSpin{nullptr};
    ElaComboBox* _intervalUnitBox{nullptr};
    // 循环发送开关与定时器
    ElaToggleButton* _loopSendButton{nullptr};
    QTimer* _loopSendTimer{nullptr};

    // 接收区缓存，切换显示模式时按原顺序重绘
    QList<QByteArray> _receiveEntries;
    // HEX 模式下当前行已显示的字节数，用于每行 16 字节对齐换行
    int _hexColumn{0};
    // 缓存占用的原始字节总数（超过上限时从头丢弃）
    qsizetype _receiveBufferBytes{0};
    // 累计接收字节数
    qint64 _receiveTotalBytes{0};
    bool _isHexMode{false};

    // 发送区
    ElaPlainTextEdit* _sendEdit{nullptr};
    ElaPushButton* _sendButton{nullptr};

    // 串口打开失败提示弹窗（非阻塞显示）
    QPointer<ElaContentDialog> _openFailureDialog;
};

#endif // YWA_PAGEHOME_H
