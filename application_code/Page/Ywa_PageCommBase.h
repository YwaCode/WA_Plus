#ifndef YWA_PAGECOMMBASE_H
#define YWA_PAGECOMMBASE_H

#include <QByteArray>
#include <QList>
#include <QString>
#include <QWidget>

class ElaCheckBox;
class ElaComboBox;
class ElaPlainTextEdit;
class ElaPushButton;
class ElaSpinBox;
class ElaText;
class ElaToggleButton;
class QEvent;
class QHBoxLayout;
class QTimer;
class Ywa_VerticalSplitter;

/**
 * @brief 通信面板基类
 * @details 只保留通信本身用到的部分：上下分栏、接收区、发送工具条
 *          （回车发送 / 循环发送 / 清空输入区 / 清空输出区）与发送输入框，
 *          并在接收区标题行预留连接开关的位置（由子类通过 setConnectButton 放入）。
 *          协议相关的配置控件全部放在各自的配置页，不在此处理。
 *          具体的数据收发由子类实现 sendBytes()，收到的数据通过 appendReceiveData() 显示。
 */
class Ywa_PageCommBase : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_PageCommBase(const QString& receiveTitle, QWidget* parent = nullptr);
    ~Ywa_PageCommBase() override;

    // 当前是否已连接（可发送）
    bool isConnected() const { return _isConnected; }

protected:
    // 真正把字节发出去，由子类实现（TCP 客户端 / TCP 服务端 / UDP）
    virtual void sendBytes(const QByteArray& data) = 0;

    // 真实接收到的数据追加到接收区，并累计接收字节数
    void appendReceiveData(const QByteArray& data);
    // 同步发送 / 循环发送按钮的可用状态；断开时自动停止循环发送
    void setConnectedState(bool connected);
    // 把页面自己的连接开关放到接收区标题行（清空输出区按钮左侧）
    void setConnectButton(ElaToggleButton* button);

    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void initUi();
    void initConnections();
    void updateReceiveTitle();
    void appendReceiveText(const QString& text);
    QString formatReceiveData(const QByteArray& data);
    void refreshReceiveView();
    void onHexModeToggled(bool isToggled);
    void onIntervalUnitChanged(int index);
    void onLoopSendToggled(bool isToggled);
    void updateLoopSendInterval();
    int currentIntervalMsec() const;
    void sendCurrentText();
    void clearSendText();
    void clearReceiveArea();

    Ywa_VerticalSplitter* _splitter{nullptr};

    // 接收区
    QString _receiveTitleText;
    ElaText* _receiveTitle{nullptr};
    ElaPushButton* _clearReceiveButton{nullptr};
    ElaPlainTextEdit* _receiveEdit{nullptr};
    QHBoxLayout* _receiveHeadRow{nullptr};

    // 显示模式
    ElaToggleButton* _hexButton{nullptr};
    bool _isHexMode{false};

    // 发送工具条
    ElaPushButton* _clearButton{nullptr};
    ElaToggleButton* _loopSendButton{nullptr};
    QTimer* _loopSendTimer{nullptr};
    ElaSpinBox* _intervalSpin{nullptr};
    ElaComboBox* _intervalUnitBox{nullptr};
    ElaCheckBox* _enterSendCheck{nullptr};

    // 发送输入框
    ElaPlainTextEdit* _sendEdit{nullptr};
    ElaPushButton* _sendButton{nullptr};

    // 接收区缓存，切换显示模式时按原顺序重绘
    QList<QByteArray> _receiveEntries;
    // HEX 模式下当前行已显示的字节数，用于每行 16 字节对齐换行
    int _hexColumn{0};
    // 缓存占用的原始字节总数（超过上限时从头丢弃）
    qsizetype _receiveBufferBytes{0};
    // 累计接收字节数
    qint64 _receiveTotalBytes{0};
    bool _isConnected{false};
};

#endif // YWA_PAGECOMMBASE_H
