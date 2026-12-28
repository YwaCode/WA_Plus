#include "Ywa_PageCommBase.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QScrollBar>
#include <QStringDecoder>
#include <QTextCursor>
#include <QTimer>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaMessageBar.h"
#include "ElaPlainTextEdit.h"
#include "ElaPushButton.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ElaToggleButton.h"
#include "Ywa_CameraStreamManager.h"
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

Ywa_PageCommBase::Ywa_PageCommBase(const QString& receiveTitle, QWidget* parent)
    : QWidget(parent)
    , _receiveTitleText(receiveTitle)
{
    initUi();
    initConnections();
}

Ywa_PageCommBase::~Ywa_PageCommBase() = default;

/**
 * @brief 构建界面：上部接收区自适应撑满，底部为发送工具条与输入框
 */
void Ywa_PageCommBase::initUi()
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

    _receiveTitle = new ElaText(_receiveTitleText, receivePanel);
    _receiveTitle->setTextPixelSize(15);

    _receiveEdit = new ElaPlainTextEdit(receivePanel);
    _receiveEdit->setReadOnly(true);
    _receiveEdit->setPlaceholderText(QStringLiteral("连接成功后，实时接收到的数据会显示在这里"));
    _receiveEdit->setMaximumBlockCount(10000);
    _receiveEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    // 接收区标题行：标题 + 右侧连接开关（子类放入）+ “清空输出区”按钮
    _receiveHeadRow = new QHBoxLayout();
    _receiveHeadRow->setSpacing(8);
    _receiveHeadRow->setContentsMargins(0, 0, 0, 0);
    _receiveHeadRow->addWidget(_receiveTitle);
    _receiveHeadRow->addStretch(1);

    _clearReceiveButton = new ElaPushButton(QStringLiteral("清空输出区"), receivePanel);
    _clearReceiveButton->setFixedSize(kClearButtonWidth, kControlHeight);
    _receiveHeadRow->addWidget(_clearReceiveButton);

    receiveLayout->addLayout(_receiveHeadRow);
    receiveLayout->addWidget(_receiveEdit, 1);

    // ------------------------------------------------------------ 第一行：显示模式 / 发送 / 回车发送
    auto* toolRow = new QHBoxLayout();
    toolRow->setSpacing(6);
    toolRow->setContentsMargins(0, 0, 0, 0);

    // 接收区显示模式：字符 / HEX（按下变深色表示 HEX）
    _hexButton = new ElaToggleButton(QStringLiteral("字符显示"), this);
    _hexButton->setFixedHeight(kControlHeight);
    _hexButton->setFixedWidth(kButtonWidth);

    _sendButton = new ElaPushButton(QStringLiteral("发送"), this);
    _sendButton->setFixedHeight(kControlHeight);
    _sendButton->setFixedWidth(kButtonWidth);
    // 未连接时不允许发送
    _sendButton->setEnabled(false);

    // 勾选后回车直接发送，不勾选则必须点“发送”按钮
    _enterSendCheck = new ElaCheckBox(QStringLiteral("回车发送"), this);
    _enterSendCheck->setFixedHeight(kControlHeight);

    toolRow->addStretch(1);
    toolRow->addWidget(_hexButton);
    toolRow->addStretch(1);

    // 清空输入区 / 循环发送 / 间隔与前面的控件放在同一行
    _clearButton = new ElaPushButton(QStringLiteral("清空输入区"), this);
    _clearButton->setFixedHeight(kControlHeight);
    _clearButton->setFixedWidth(kClearButtonWidth);
    toolRow->addWidget(_clearButton);
    toolRow->addStretch(1);

    toolRow->addWidget(_sendButton);
    toolRow->addStretch(1);

    // 循环发送开关：按下变深色并开始按间隔自动发送，再按一次停止
    _loopSendButton = new ElaToggleButton(QStringLiteral("循环发送"), this);
    _loopSendButton->setFixedHeight(kControlHeight);
    _loopSendButton->setFixedWidth(kButtonWidth);
    _loopSendButton->setEnabled(false);
    toolRow->addWidget(_loopSendButton);
    toolRow->addStretch(1);

    _loopSendTimer = new QTimer(this);
    _loopSendTimer->setTimerType(Qt::PreciseTimer);

    _intervalSpin = new ElaSpinBox(this);
    _intervalSpin->setFixedHeight(kControlHeight);
    _intervalSpin->setFixedWidth(110);
    _intervalSpin->setToolTip(QStringLiteral("循环发送的时间间隔"));
    _intervalSpin->setRange(kIntervalMinMsec, kIntervalMaxMsec);
    _intervalSpin->setValue(1000);
    toolRow->addWidget(_intervalSpin);
    toolRow->addStretch(1);

    _intervalUnitBox = new ElaComboBox(this);
    _intervalUnitBox->setFixedHeight(kControlHeight);
    _intervalUnitBox->setFixedWidth(84);
    _intervalUnitBox->addItem(QStringLiteral("ms"), 1);
    _intervalUnitBox->addItem(QStringLiteral("s"), 1000);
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
    _sendEdit->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    _sendEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    _sendEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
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
 * @brief 连接界面控件信号
 */
void Ywa_PageCommBase::initConnections()
{
    connect(_sendButton, &ElaPushButton::clicked, this, &Ywa_PageCommBase::sendCurrentText);
    connect(_hexButton, &ElaToggleButton::toggled, this, &Ywa_PageCommBase::onHexModeToggled);
    connect(_clearButton, &ElaPushButton::clicked, this, &Ywa_PageCommBase::clearSendText);
    connect(_clearReceiveButton, &ElaPushButton::clicked, this, &Ywa_PageCommBase::clearReceiveArea);
    connect(_intervalUnitBox, &ElaComboBox::currentIndexChanged, this,
            &Ywa_PageCommBase::onIntervalUnitChanged);
    connect(_intervalSpin, &QSpinBox::valueChanged, this, &Ywa_PageCommBase::updateLoopSendInterval);
    connect(_loopSendButton, &ElaToggleButton::toggled, this, &Ywa_PageCommBase::onLoopSendToggled);
    connect(_loopSendTimer, &QTimer::timeout, this, &Ywa_PageCommBase::sendCurrentText);
}

/**
 * @brief 同步连接状态：打开后启用发送 / 循环发送，断开时停止循环发送
 */
void Ywa_PageCommBase::setConnectedState(bool connected)
{
    _isConnected = connected;
    _sendButton->setEnabled(connected);
    _loopSendButton->setEnabled(connected);

    // 断开时立即停止循环发送，避免空转
    if (!connected && _loopSendButton->getIsToggled())
    {
        _loopSendButton->setIsToggled(false);
    }
}

/**
 * @brief 把连接开关放入接收区标题行（位于“清空输出区”按钮左侧）
 * @details 开关本身由各通信页面创建并维护，这里只负责摆放
 */
void Ywa_PageCommBase::setConnectButton(ElaToggleButton* button)
{
    if (!button || !_receiveHeadRow)
    {
        return;
    }

    if (_clearReceiveButton)
    {
        const int clearIndex = _receiveHeadRow->indexOf(_clearReceiveButton);
        if (clearIndex >= 0)
        {
            _receiveHeadRow->insertWidget(clearIndex, button);
            return;
        }
    }
    _receiveHeadRow->addWidget(button);
}

/**
 * @brief 追加文本到接收区并自动滚到底部
 */
void Ywa_PageCommBase::appendReceiveText(const QString& text)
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
 * @brief 真实接收数据：缓存并显示，同时累计接收字节数
 */
void Ywa_PageCommBase::appendReceiveData(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }

    _receiveTotalBytes += data.size();
    updateReceiveTitle();

    // 与实时视频流页 / 调试页流媒体控件共用连接时，视频帧字节不进入文本显示：
    // 大块 JPEG 二进制逐字节转义并插入文本框会严重拖慢界面线程
    if (YwaMedia::looksLikeVideoData(data))
    {
        return;
    }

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
void Ywa_PageCommBase::updateReceiveTitle()
{
    if (_receiveTotalBytes <= 0)
    {
        _receiveTitle->setText(_receiveTitleText);
        return;
    }

    _receiveTitle->setText(QStringLiteral("%1（已接收 %2 字节）").arg(_receiveTitleText).arg(_receiveTotalBytes));
}

/**
 * @brief 把原始数据格式化成当前显示模式对应的文本（HEX 或字符）
 * @details HEX 模式按每行 16 字节对齐换行，跨数据块时通过 _hexColumn 续接同一行
 */
QString Ywa_PageCommBase::formatReceiveData(const QByteArray& data)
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

    // 字符显示：先按 UTF-8 解码，失败再回退本地编码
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
void Ywa_PageCommBase::refreshReceiveView()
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
void Ywa_PageCommBase::onHexModeToggled(bool isToggled)
{
    _isHexMode = isToggled;
    _hexButton->setText(isToggled ? QStringLiteral("HEX显示") : QStringLiteral("字符显示"));
    refreshReceiveView();
}

/**
 * @brief 切换间隔单位时同步数值上限：ms 最长 10 分钟，s 最长 600 秒
 */
void Ywa_PageCommBase::onIntervalUnitChanged(int index)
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
int Ywa_PageCommBase::currentIntervalMsec() const
{
    const int factor = _intervalUnitBox->currentData().toInt();
    return qMax(kIntervalMinMsec, _intervalSpin->value() * factor);
}

/**
 * @brief 循环发送开关：按下开始按间隔自动发送，再按一次停止
 */
void Ywa_PageCommBase::onLoopSendToggled(bool isToggled)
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
void Ywa_PageCommBase::updateLoopSendInterval()
{
    if (_loopSendTimer && _loopSendTimer->isActive())
    {
        _loopSendTimer->start(currentIntervalMsec());
    }
}

/**
 * @brief 清空发送输入区
 */
void Ywa_PageCommBase::clearSendText()
{
    _sendEdit->clear();
}

/**
 * @brief 清空接收区内容、缓存与累计字节数
 */
void Ywa_PageCommBase::clearReceiveArea()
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
void Ywa_PageCommBase::sendCurrentText()
{
    if (!_isConnected)
    {
        return;
    }

    const QString text = _sendEdit->toPlainText();
    if (text.isEmpty())
    {
        return;
    }

    // 发送后保留输入内容，由用户自行清空；文本按 UTF-8 编码并追加换行
    QByteArray sentData = text.toUtf8();
    sentData.append("\r\n");
    sendBytes(sentData);
}

/**
 * @brief 勾选“回车发送”后拦截输入框回车（Shift+回车保留换行）
 */
bool Ywa_PageCommBase::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == _sendEdit && event->type() == QEvent::KeyPress && _enterSendCheck->isChecked())
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        const bool isEnter = keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter;
        if (isEnter && !(keyEvent->modifiers() & Qt::ShiftModifier))
        {
            sendCurrentText();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
