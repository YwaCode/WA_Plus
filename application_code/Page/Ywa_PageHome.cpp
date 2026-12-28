#include "Ywa_PageHome.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStringDecoder>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaContentDialog.h"
#include "ElaMessageBar.h"
#include "ElaPlainTextEdit.h"
#include "ElaPushButton.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ElaToggleButton.h"
#include "Ywa_PageInterfaceConfig.h"
#include "Ywa_SerialManager.h"
#include "Ywa_VerticalSplitter.h"

namespace
{
// 工具条控件统一高度，保证横排控件对齐
constexpr int kControlHeight = 32;
// 工具条上的按钮统一宽度，保证视觉对齐
constexpr int kButtonWidth = 96;
// 清空按钮文字较长，单独给一个更宽的尺寸
constexpr int kClearButtonWidth = 126;
constexpr int kMessageDisplayMsec = 2000;
// HEX 显示每行字节数，保证换行后排列整齐
constexpr int kHexBytesPerLine = 16;
// 间隔发送上限：毫秒模式下最长 10 分钟（换成秒模式则上限为 600 秒）
constexpr int kIntervalMaxMsec = 10 * 60 * 1000;
// 间隔发送下限（毫秒），避免间隔过小把界面刷死
constexpr int kIntervalMinMsec = 10;
} // namespace

Ywa_PageHome::Ywa_PageHome(QWidget* parent)
    : QWidget(parent)
    , _serial(new Ywa_SerialManager(this))
{
    initUi();
    initConnections();
    initConfigPage();
}

Ywa_PageHome::~Ywa_PageHome() = default;

/**
 * @brief 取串口配置页
 */
QWidget* Ywa_PageHome::configPage() const
{
    return _configPage;
}

/**
 * @brief 构建通信界面：上部接收区自适应撑满，底部为发送工具条与输入框
 */
void Ywa_PageHome::initUi()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(0);

    // 接收区与底部区域之间的可拖动分隔条
    _splitter = new Ywa_VerticalSplitter(this);

    // ------------------------------------------------------------ 接收区（占满剩余空间）
    auto* receivePanel = new QWidget(_splitter);
    receivePanel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* receiveLayout = new QVBoxLayout(receivePanel);
    receiveLayout->setContentsMargins(0, 0, 0, 0);
    receiveLayout->setSpacing(8);

    _receiveTitle = new ElaText(QStringLiteral("串口接收区"), receivePanel);
    _receiveTitle->setTextPixelSize(15);

    _receiveEdit = new ElaPlainTextEdit(receivePanel);
    _receiveEdit->setReadOnly(true);
    _receiveEdit->setPlaceholderText(QStringLiteral("打开串口后，实时接收到的数据会显示在这里"));
    _receiveEdit->setMaximumBlockCount(10000);
    _receiveEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    // 接收区标题行：标题 + 右侧“打开串口”开关与“清空输出区”按钮
    auto* receiveHeadRow = new QHBoxLayout();
    receiveHeadRow->setSpacing(8);
    receiveHeadRow->setContentsMargins(0, 0, 0, 0);
    receiveHeadRow->addWidget(_receiveTitle);
    receiveHeadRow->addStretch(1);

    // 打开/关闭串口开关放在通信界面，收发时可直接操作
    _connectButton = new ElaToggleButton(QStringLiteral("打开串口"), receivePanel);
    _connectButton->setFixedSize(kButtonWidth, kControlHeight);
    receiveHeadRow->addWidget(_connectButton);

    _clearReceiveButton = new ElaPushButton(QStringLiteral("清空输出区"), receivePanel);
    _clearReceiveButton->setFixedSize(kClearButtonWidth, kControlHeight);
    receiveHeadRow->addWidget(_clearReceiveButton);

    receiveLayout->addLayout(receiveHeadRow);
    receiveLayout->addWidget(_receiveEdit, 1);

    // ------------------------------------------------------------ 工具条（单行，与其他通信面板保持一致）
    auto* toolRow = new QHBoxLayout();
    toolRow->setSpacing(6);
    toolRow->setContentsMargins(0, 0, 0, 0);

    // 接收区显示模式：字符 / HEX（按下变深色表示 HEX）
    _hexButton = new ElaToggleButton(QStringLiteral("字符显示"), this);
    _hexButton->setFixedHeight(kControlHeight);
    _hexButton->setFixedWidth(kButtonWidth);

    _clearButton = new ElaPushButton(QStringLiteral("清空输入区"), this);
    _clearButton->setFixedHeight(kControlHeight);
    _clearButton->setFixedWidth(kClearButtonWidth);

    _sendButton = new ElaPushButton(QStringLiteral("发送"), this);
    _sendButton->setFixedHeight(kControlHeight);
    _sendButton->setFixedWidth(kButtonWidth);
    _sendButton->setEnabled(false);

    // 循环发送开关：按下变深色并开始按间隔自动发送，再按一次停止
    _loopSendButton = new ElaToggleButton(QStringLiteral("循环发送"), this);
    _loopSendButton->setFixedHeight(kControlHeight);
    _loopSendButton->setFixedWidth(kButtonWidth);
    _loopSendButton->setEnabled(false);

    _loopSendTimer = new QTimer(this);
    _loopSendTimer->setTimerType(Qt::PreciseTimer);

    _intervalSpin = new ElaSpinBox(this);
    _intervalSpin->setFixedHeight(kControlHeight);
    // 宽度留足，保证多位数字与上下箭头都能完整显示
    _intervalSpin->setFixedWidth(110);
    // 不再显示“间隔”文字，用提示说明用途
    _intervalSpin->setToolTip(QStringLiteral("循环发送的时间间隔"));
    // 毫秒模式下最小 10ms，避免设置过小把界面刷死
    _intervalSpin->setRange(kIntervalMinMsec, kIntervalMaxMsec);
    _intervalSpin->setValue(1000);

    _intervalUnitBox = new ElaComboBox(this);
    _intervalUnitBox->setFixedHeight(kControlHeight);
    _intervalUnitBox->setFixedWidth(84);
    _intervalUnitBox->addItem(QStringLiteral("ms"), 1);
    _intervalUnitBox->addItem(QStringLiteral("s"), 1000);

    // 勾选后回车直接发送，不勾选则必须点“发送”按钮
    _enterSendCheck = new ElaCheckBox(QStringLiteral("回车发送"), this);
    _enterSendCheck->setFixedHeight(kControlHeight);

    toolRow->addStretch(1);
    toolRow->addWidget(_hexButton);
    toolRow->addStretch(1);
    toolRow->addWidget(_clearButton);
    toolRow->addStretch(1);
    toolRow->addWidget(_sendButton);
    toolRow->addStretch(1);
    toolRow->addWidget(_loopSendButton);
    toolRow->addStretch(1);
    toolRow->addWidget(_intervalSpin);
    toolRow->addStretch(1);
    toolRow->addWidget(_intervalUnitBox);
    toolRow->addStretch(1);
    toolRow->addWidget(_enterSendCheck);
    toolRow->addStretch(1);

    // ------------------------------------------------------------ 发送输入框（独占一行，横向铺满）
    auto* sendRow = new QHBoxLayout();
    sendRow->setSpacing(0);
    sendRow->setContentsMargins(0, 0, 0, 0);

    _sendEdit = new ElaPlainTextEdit(this);
    _sendEdit->setMinimumHeight(60);
    _sendEdit->setPlaceholderText(QStringLiteral("输入要发送的内容，支持多行，发送后不会自动清空"));
    // 按控件宽度自动换行，超出高度用纵向滚动条（支持鼠标滚轮）
    _sendEdit->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    _sendEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    _sendEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // 宽高都随可用空间伸缩：拖动分隔条或缩放窗口时输入框跟着变化
    _sendEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    // 回车发送：勾选后拦截回车键，交给发送逻辑处理
    _sendEdit->installEventFilter(this);

    sendRow->addWidget(_sendEdit, 1);

    // 底部区域：单行工具条 + 发送行
    auto* bottomPanel = new QWidget(_splitter);
    auto* bottomLayout = new QVBoxLayout(bottomPanel);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(8);
    bottomLayout->addLayout(toolRow);
    // 发送行占满底部剩余高度，随分隔条拖动而伸缩
    bottomLayout->addLayout(sendRow, 1);

    // 接收区占满剩余高度，底部区域保持自身高度；可拖动分隔条调整
    _splitter->addWidget(receivePanel);
    _splitter->addWidget(bottomPanel);
    _splitter->setStretchFactor(0, 1);
    _splitter->setStretchFactor(1, 0);
    _splitter->setSizes({1000, 230});
    rootLayout->addWidget(_splitter, 1);
}

/**
 * @brief 构建串口配置页：串口 / 波特率 / 数据位 / 校验位 / 停止位 / 流控；打开串口开关放在通信界面
 * @details 页面不带父对象，由主窗口交给导航栏的堆叠页面接管
 */
void Ywa_PageHome::initConfigPage()
{
    _configPage = new Ywa_PageInterfaceConfig(QStringLiteral("串口配置"),
                                              QStringLiteral("选择串口与通信参数，可在本配置页或通信面板点击“打开串口”建立全局连接；串口打开期间参数不可修改"));

    _portBox = new ElaComboBox(_configPage);
    // 宽度足够显示“COM7（蓝牙链接上的标准串行）”这类较长描述
    _portBox->setFixedWidth(240);
    _portBox->setFixedHeight(kControlHeight);
    // 点开下拉框前自动重新扫描，插拔设备后无需重进页面
    _portBox->installEventFilter(this);
    _configPage->addRow(QStringLiteral("串口"), _portBox);

    _baudBox = new ElaComboBox(_configPage);
    _baudBox->setFixedWidth(120);
    _baudBox->setFixedHeight(kControlHeight);

    // 填充常用波特率，默认 115200
    const QList<qint32> baudRates = Ywa_SerialManager::standardBaudRates();
    for (const qint32 rate : baudRates)
    {
        _baudBox->addItem(QString::number(rate), rate);
    }
    const int defaultBaudIndex = _baudBox->findData(115200);
    if (defaultBaudIndex >= 0)
    {
        _baudBox->setCurrentIndex(defaultBaudIndex);
    }
    _configPage->addRow(QStringLiteral("波特率"), _baudBox);

    // 数据位：5 / 6 / 7 / 8，默认 8
    _dataBitsBox = new ElaComboBox(_configPage);
    _dataBitsBox->setFixedWidth(120);
    _dataBitsBox->setFixedHeight(kControlHeight);
    _dataBitsBox->addItem(QStringLiteral("5"), static_cast<int>(QSerialPort::Data5));
    _dataBitsBox->addItem(QStringLiteral("6"), static_cast<int>(QSerialPort::Data6));
    _dataBitsBox->addItem(QStringLiteral("7"), static_cast<int>(QSerialPort::Data7));
    _dataBitsBox->addItem(QStringLiteral("8"), static_cast<int>(QSerialPort::Data8));
    _dataBitsBox->setCurrentIndex(_dataBitsBox->findData(static_cast<int>(QSerialPort::Data8)));
    _configPage->addRow(QStringLiteral("数据位"), _dataBitsBox);

    // 校验位：无 / 偶 / 奇 / 空格 / 标记，默认无校验
    _parityBox = new ElaComboBox(_configPage);
    _parityBox->setFixedWidth(140);
    _parityBox->setFixedHeight(kControlHeight);
    _parityBox->addItem(QStringLiteral("无校验"), static_cast<int>(QSerialPort::NoParity));
    _parityBox->addItem(QStringLiteral("偶校验"), static_cast<int>(QSerialPort::EvenParity));
    _parityBox->addItem(QStringLiteral("奇校验"), static_cast<int>(QSerialPort::OddParity));
    _parityBox->addItem(QStringLiteral("空格校验"), static_cast<int>(QSerialPort::SpaceParity));
    _parityBox->addItem(QStringLiteral("标记校验"), static_cast<int>(QSerialPort::MarkParity));
    _parityBox->setCurrentIndex(_parityBox->findData(static_cast<int>(QSerialPort::NoParity)));
    _configPage->addRow(QStringLiteral("校验位"), _parityBox);

    // 停止位：1 / 1.5 / 2，默认 1
    _stopBitsBox = new ElaComboBox(_configPage);
    _stopBitsBox->setFixedWidth(120);
    _stopBitsBox->setFixedHeight(kControlHeight);
    _stopBitsBox->addItem(QStringLiteral("1"), static_cast<int>(QSerialPort::OneStop));
    _stopBitsBox->addItem(QStringLiteral("1.5"), static_cast<int>(QSerialPort::OneAndHalfStop));
    _stopBitsBox->addItem(QStringLiteral("2"), static_cast<int>(QSerialPort::TwoStop));
    _stopBitsBox->setCurrentIndex(_stopBitsBox->findData(static_cast<int>(QSerialPort::OneStop)));
    _configPage->addRow(QStringLiteral("停止位"), _stopBitsBox);

    // 流控：无 / 硬件（RTS/CTS）/ 软件（XON/XOFF），默认无流控
    _flowControlBox = new ElaComboBox(_configPage);
    _flowControlBox->setFixedWidth(200);
    _flowControlBox->setFixedHeight(kControlHeight);
    _flowControlBox->addItem(QStringLiteral("无流控"), static_cast<int>(QSerialPort::NoFlowControl));
    _flowControlBox->addItem(QStringLiteral("硬件流控 (RTS/CTS)"), static_cast<int>(QSerialPort::HardwareControl));
    _flowControlBox->addItem(QStringLiteral("软件流控 (XON/XOFF)"), static_cast<int>(QSerialPort::SoftwareControl));
    _flowControlBox->setCurrentIndex(_flowControlBox->findData(static_cast<int>(QSerialPort::NoFlowControl)));
    _configPage->addRow(QStringLiteral("流控"), _flowControlBox);

    // 配置页全局打开串口开关：与通信面板开关同步，调试页共用同一条串口连接
    _configConnectButton = new ElaToggleButton(QStringLiteral("打开串口"), _configPage);
    _configConnectButton->setFixedSize(kButtonWidth, kControlHeight);
    _configPage->addRow(QStringLiteral("连接"), _configConnectButton);
    connect(_configConnectButton, &ElaToggleButton::toggled, this, &Ywa_PageHome::onConnectToggled);

    refreshPortList();
}

/**
 * @brief 连接界面控件与后台串口信号
 */
void Ywa_PageHome::initConnections()
{
    connect(_connectButton, &ElaToggleButton::toggled, this, &Ywa_PageHome::onConnectToggled);
    connect(_sendButton, &ElaPushButton::clicked, this, &Ywa_PageHome::sendCurrentText);

    connect(_hexButton, &ElaToggleButton::toggled, this, &Ywa_PageHome::onHexModeToggled);
    connect(_clearButton, &ElaPushButton::clicked, this, &Ywa_PageHome::clearSendText);
    connect(_clearReceiveButton, &ElaPushButton::clicked, this, &Ywa_PageHome::clearReceiveArea);
    connect(_intervalUnitBox, &ElaComboBox::currentIndexChanged, this,
            &Ywa_PageHome::onIntervalUnitChanged);
    connect(_intervalSpin, &QSpinBox::valueChanged, this, &Ywa_PageHome::updateLoopSendInterval);
    connect(_loopSendButton, &ElaToggleButton::toggled, this, &Ywa_PageHome::onLoopSendToggled);
    connect(_loopSendTimer, &QTimer::timeout, this, &Ywa_PageHome::sendCurrentText);

    connect(_serial, &Ywa_SerialManager::dataReceived, this, [this](const QByteArray& data) {
        appendReceiveData(data);
    });
    connect(_serial, &Ywa_SerialManager::portOpened, this, [this](const QString& name, qint32 baud) {
        updateConnectionState(true);
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               QStringLiteral("串口已连接"),
                               QStringLiteral("%1 打开成功，波特率 %2").arg(name).arg(baud),
                               kMessageDisplayMsec,
                               this);
    });
    connect(_serial, &Ywa_SerialManager::portClosed, this, [this]() {
        updateConnectionState(false);
        ElaMessageBar::information(ElaMessageBarType::TopRight,
                                   QStringLiteral("串口已关闭"),
                                   QStringLiteral("串口连接已断开"),
                                   kMessageDisplayMsec,
                                   this);
    });
    connect(_serial, &Ywa_SerialManager::errorOccurred, this, [this](const QString& message) {
        if (!_serial->isOpen())
        {
            // 打开或后台检测失败：开关弹回未按下，并用 Ela 弹窗提示
            updateConnectionState(false);
            showOpenFailureDialog(message);
            return;
        }

        ElaMessageBar::error(ElaMessageBarType::TopRight,
                             QStringLiteral("串口异常"),
                             message,
                             kMessageDisplayMsec,
                             this);
    });
}

/**
 * @brief 刷新可用串口列表
 */
void Ywa_PageHome::refreshPortList()
{
    if (!_portBox)
    {
        return;
    }

    const bool isOpen = _serial->isOpen();
    const QString currentPort = _portBox->currentData().toString();

    _portBox->clear();
    const QList<Ywa_SerialManager::PortInfo> ports = Ywa_SerialManager::availablePorts();
    for (const Ywa_SerialManager::PortInfo& port : ports)
    {
        const QString text = port.description.isEmpty()
            ? port.portName
            : QStringLiteral("%1 (%2)").arg(port.portName, port.description);
        _portBox->addItem(text, port.portName);
    }

    if (ports.isEmpty())
    {
        _portBox->addItem(QStringLiteral("未检测到串口"));
    }
    else
    {
        // 尽量保持之前选中的串口
        const int lastIndex = _portBox->findData(currentPort);
        if (lastIndex >= 0)
        {
            _portBox->setCurrentIndex(lastIndex);
        }
    }

    // 未连接时允许操作连接开关
    if (!isOpen && _connectButton)
    {
        _connectButton->setEnabled(true);
    }
}

/**
 * @brief 根据连接状态同步控件状态与开关外观
 */
void Ywa_PageHome::updateConnectionState(bool isOpen)
{
    // 串口打开期间所有通信参数都不可修改
    const QList<ElaComboBox*> configBoxes = {_portBox, _baudBox, _dataBitsBox, _parityBox, _stopBitsBox, _flowControlBox};
    for (ElaComboBox* box : configBoxes)
    {
        if (box)
        {
            box->setEnabled(!isOpen);
        }
    }
    _sendButton->setEnabled(isOpen);
    _loopSendButton->setEnabled(isOpen);

    // 串口断开时立即停止循环发送，避免空转
    if (!isOpen && _loopSendButton->getIsToggled())
    {
        _loopSendButton->setIsToggled(false);
    }

    const QList<ElaToggleButton*> connectButtons = {_connectButton, _configConnectButton};
    for (ElaToggleButton* button : connectButtons)
    {
        if (!button)
        {
            continue;
        }
        const QSignalBlocker blocker(button);
        button->setText(isOpen ? QStringLiteral("关闭串口") : QStringLiteral("打开串口"));
        button->setIsToggled(isOpen);
    }
}

/**
 * @brief 弹出 Ela 风格弹窗提示串口打开失败
 * @details 用 show() 非阻塞显示，弹窗期间不影响界面其他操作
 */
void Ywa_PageHome::showOpenFailureDialog(const QString& message)
{
    if (!_openFailureDialog.isNull())
    {
        _openFailureDialog->close();
    }

    auto* dialog = new ElaContentDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QStringLiteral("串口打开失败"));
    // 消息型弹窗只保留一个确认按钮
    dialog->setLeftButtonVisible(false);
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("知道了"));

    auto* content = new QWidget(this);
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(15, 25, 15, 10);
    contentLayout->setSpacing(6);

    auto* title = new ElaText(QStringLiteral("串口打开失败"), content);
    title->setTextStyle(ElaTextType::Title);

    auto* detail = new ElaText(message, content);
    detail->setTextStyle(ElaTextType::Body);
    detail->setWordWrap(true);

    contentLayout->addWidget(title);
    contentLayout->addWidget(detail);
    contentLayout->addStretch();

    dialog->setCentralWidget(content);
    dialog->resize(420, 190);

    _openFailureDialog = dialog;
    dialog->show();
}

/**
 * @brief 追加文本到接收区并自动滚到底部
 */
void Ywa_PageHome::appendReceiveText(const QString& text)
{
    if (text.isEmpty())
    {
        return;
    }

    _receiveEdit->moveCursor(QTextCursor::End);
    _receiveEdit->insertPlainText(text);
    _receiveEdit->moveCursor(QTextCursor::End);

    if (QScrollBar* scrollBar = _receiveEdit->verticalScrollBar())
    {
        scrollBar->setValue(scrollBar->maximum());
    }
}

/**
 * @brief 连接开关切换：按下尝试打开，抬起则关闭
 */
void Ywa_PageHome::onConnectToggled(bool isToggled)
{
    // 配置页与通信面板两个开关保持同一状态
    const QList<ElaToggleButton*> connectButtons = {_connectButton, _configConnectButton};
    for (ElaToggleButton* button : connectButtons)
    {
        if (button && button->getIsToggled() != isToggled)
        {
            const QSignalBlocker blocker(button);
            button->setIsToggled(isToggled);
        }
    }

    if (isToggled)
    {
        const QString portName = _portBox->currentData().toString();
        if (portName.isEmpty())
        {
            // 没有可用串口：不改变开关颜色
            updateConnectionState(false);
            showOpenFailureDialog(QStringLiteral("没有可用的串口，请连接设备后重新选择"));
            return;
        }

        // 异步打开：界面立即返回，实际是否打开成功由后台自检结果通知
        _serial->openPort(portName,
                          _baudBox->currentData().toInt(),
                          static_cast<QSerialPort::DataBits>(_dataBitsBox->currentData().toInt()),
                          static_cast<QSerialPort::Parity>(_parityBox->currentData().toInt()),
                          static_cast<QSerialPort::StopBits>(_stopBitsBox->currentData().toInt()),
                          static_cast<QSerialPort::FlowControl>(_flowControlBox->currentData().toInt()));
        return;
    }

    // 用户再次点击已按下的开关 -> 关闭串口（含正在后台检测中的打开）
    if (_serial->isOpen() || _serial->isOpenPending())
    {
        _serial->closePort();
    }
}

/**
 * @brief 真实接收数据：缓存并显示，同时累计接收字节数
 */
void Ywa_PageHome::appendReceiveData(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }

    _receiveTotalBytes += data.size();
    updateReceiveTitle();

    _receiveEntries.append(data);
    _receiveBufferBytes += data.size();

    // 只保留最近的数据，避免长时间接收导致内存无限增长
    constexpr qsizetype kMaxBufferSize = 512 * 1024;
    while (_receiveBufferBytes > kMaxBufferSize && _receiveEntries.size() > 1)
    {
        _receiveBufferBytes -= _receiveEntries.first().size();
        _receiveEntries.removeFirst();
    }

    appendReceiveText(formatReceiveData(_receiveEntries.last()));
}

/**
 * @brief 刷新接收区标题上的累计接收字节数
 */
void Ywa_PageHome::updateReceiveTitle()
{
    if (_receiveTotalBytes <= 0)
    {
        _receiveTitle->setText(QStringLiteral("串口接收区"));
        return;
    }

    _receiveTitle->setText(QStringLiteral("串口接收区（已接收 %1 字节）").arg(_receiveTotalBytes));
}

/**
 * @brief 把原始数据格式化成当前显示模式对应的文本（HEX 或字符）
 * @details HEX 模式按每行 16 字节对齐换行，跨数据块时通过 _hexColumn 续接同一行
 */
QString Ywa_PageHome::formatReceiveData(const QByteArray& data)
{
    if (_isHexMode)
    {
        // 十六进制显示：每个字节两位，每行 16 字节
        QString text;
        text.reserve(data.size() * 3);
        for (const char byte : data)
        {
            text += QString::number(static_cast<quint8>(byte), 16).rightJustified(2, QLatin1Char('0')).toUpper();
            text += QLatin1Char(' ');
            if (++_hexColumn >= kHexBytesPerLine)
            {
                text += QLatin1Char('\n');
                _hexColumn = 0;
            }
        }
        return text;
    }

    // 字符显示：先按 UTF-8 解码，失败（设备多用 GBK 等本地编码）再回退本地编码
    QStringDecoder utf8Decoder(QStringDecoder::Utf8);
    QString text = utf8Decoder(data);
    if (utf8Decoder.hasError())
    {
        text = QString::fromLocal8Bit(data);
    }

    // 不可见字符（0x00、0x01 等）转成 \xNN，避免收到数据却什么都看不到
    QString visibleText;
    visibleText.reserve(text.size());
    for (const QChar ch : text)
    {
        const ushort code = ch.unicode();
        if (code == u'\r' || code == u'\n' || code == u'\t' || (code >= 0x20 && code != 0x7F))
        {
            visibleText.append(ch);
            continue;
        }
        visibleText.append(QStringLiteral("\\x")
                           + QString::number(code, 16).rightJustified(2, QLatin1Char('0')).toUpper());
    }
    return visibleText;
}

/**
 * @brief 清空接收区并按当前模式重绘全部缓存内容（切换显示模式时调用）
 */
void Ywa_PageHome::refreshReceiveView()
{
    _receiveEdit->clear();
    // 整体重绘时 HEX 行号从头开始
    _hexColumn = 0;
    for (const QByteArray& entry : _receiveEntries)
    {
        appendReceiveText(formatReceiveData(entry));
    }
}

/**
 * @brief 切换接收区显示模式：字符 / HEX
 */
void Ywa_PageHome::onHexModeToggled(bool isToggled)
{
    _isHexMode = isToggled;
    _hexButton->setText(isToggled ? QStringLiteral("HEX显示") : QStringLiteral("字符显示"));
    refreshReceiveView();
}

/**
 * @brief 切换间隔单位时同步数值上限：ms 最长 10 分钟，s 最长 600 秒
 */
void Ywa_PageHome::onIntervalUnitChanged(int index)
{
    Q_UNUSED(index);

    const int factor = _intervalUnitBox->currentData().toInt();
    // 秒模式下最小 1 秒，毫秒模式下最小 10ms
    _intervalSpin->setRange(factor == 1 ? kIntervalMinMsec : 1, kIntervalMaxMsec / factor);
    updateLoopSendInterval();
}

/**
 * @brief 当前设置的间隔时间（毫秒）
 */
int Ywa_PageHome::currentIntervalMsec() const
{
    const int factor = _intervalUnitBox->currentData().toInt();
    return qMax(kIntervalMinMsec, _intervalSpin->value() * factor);
}

/**
 * @brief 循环发送开关：按下开始按间隔自动发送，再按一次停止
 */
void Ywa_PageHome::onLoopSendToggled(bool isToggled)
{
    if (!isToggled)
    {
        _loopSendTimer->stop();
        _loopSendButton->setText(QStringLiteral("循环发送"));
        return;
    }

    if (_sendEdit->toPlainText().isEmpty())
    {
        // 没有可发送的内容：开关弹回未按下
        _loopSendButton->setIsToggled(false);
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               QStringLiteral("无法循环发送"),
                               QStringLiteral("发送内容为空，请先输入要发送的内容"),
                               kMessageDisplayMsec,
                               this);
        return;
    }

    _loopSendTimer->start(currentIntervalMsec());
    _loopSendButton->setText(QStringLiteral("停止发送"));
    // 按下后立即发送一次，之后按间隔重复
    sendCurrentText();
}

/**
 * @brief 循环发送进行中修改间隔值/单位时，按新间隔重新计时
 */
void Ywa_PageHome::updateLoopSendInterval()
{
    if (_loopSendTimer && _loopSendTimer->isActive())
    {
        _loopSendTimer->start(currentIntervalMsec());
    }
}

/**
 * @brief 清空发送输入区
 */
void Ywa_PageHome::clearSendText()
{
    _sendEdit->clear();
}

/**
 * @brief 清空接收区内容、缓存与累计字节数
 */
void Ywa_PageHome::clearReceiveArea()
{
    _receiveEntries.clear();
    _receiveBufferBytes = 0;
    _receiveTotalBytes = 0;
    _hexColumn = 0;
    _receiveEdit->clear();
    updateReceiveTitle();
}

/**
 * @brief 发送输入框中的内容（接收区只显示真正收到的数据，不显示发送内容）
 */
void Ywa_PageHome::sendCurrentText()
{
    const QString text = _sendEdit->toPlainText();
    if (text.isEmpty())
    {
        return;
    }

    // 发送后保留输入内容，由用户自行清空
    _serial->sendText(text);
}

/**
 * @brief 页面显示时自动刷新串口列表（取代原来的“刷新”按钮）
 */
void Ywa_PageHome::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);

    if (!_serial->isOpen())
    {
        refreshPortList();
    }
}

/**
 * @brief 点开串口下拉框前重新扫描可用串口；勾选“回车发送”后拦截输入框回车
 */
bool Ywa_PageHome::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == _portBox && event->type() == QEvent::MouseButtonPress && !_serial->isOpen())
    {
        refreshPortList();
    }
    else if (watched == _sendEdit && event->type() == QEvent::KeyPress && _enterSendCheck->isChecked())
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        const bool isEnter = keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter;
        // Shift+回车保留原有的换行输入
        if (isEnter && !(keyEvent->modifiers() & Qt::ShiftModifier))
        {
            sendCurrentText();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
