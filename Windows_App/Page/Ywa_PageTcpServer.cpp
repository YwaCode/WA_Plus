#include "Ywa_PageTcpServer.h"

#include <QSignalBlocker>

#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ElaToggleButton.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_PageInterfaceConfig.h"
#include "Ywa_TcpServerManager.h"

namespace
{
constexpr int kControlHeight = 32;
constexpr int kButtonWidth = 96;
constexpr int kLabelPixelSize = 14;
constexpr int kMessageDisplayMsec = 2000;
} // namespace

Ywa_PageTcpServer::Ywa_PageTcpServer(QWidget* parent)
    : Ywa_PageCommBase(QStringLiteral("TCP 接收区"), parent)
    , _server(new Ywa_TcpServerManager(this))
{
    initConfigPage();

    connect(_server, &Ywa_TcpServerManager::listening, this, [this]() {
        setConnectedState(true);
        _addressEdit->setEnabled(false);
        _portSpin->setEnabled(false);

        // 监听中开关保持按下态，文字改为“停止监听”（通信面板与配置页两个开关同步）
        const QList<ElaToggleButton*> buttons = {_listenButton, _configListenButton};
        for (ElaToggleButton* button : buttons)
        {
            if (!button)
            {
                continue;
            }
            const QSignalBlocker blocker(button);
            button->setText(QStringLiteral("停止监听"));
            button->setIsToggled(true);
        }

        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               QStringLiteral("已开始监听"),
                               QStringLiteral("监听地址 %1:%2").arg(_addressEdit->text()).arg(_portSpin->value()),
                               kMessageDisplayMsec,
                               this);
    });

    connect(_server, &Ywa_TcpServerManager::listenFailed, this, [this](const QString& message) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               QStringLiteral("监听失败"),
                               message,
                               kMessageDisplayMsec,
                               this);
        resetListenButton();
    });

    connect(_server, &Ywa_TcpServerManager::stopped, this, [this]() {
        resetListenButton();
        ElaMessageBar::information(ElaMessageBarType::TopRight,
                                   QStringLiteral("已停止监听"),
                                   QStringLiteral("本地端口已释放"),
                                   kMessageDisplayMsec,
                                   this);
    });

    connect(_server, &Ywa_TcpServerManager::clientCountChanged, this,
            &Ywa_PageTcpServer::updateClientCount);

    connect(_server, &Ywa_TcpServerManager::dataReceived, this, [this](const QByteArray& data) {
        appendReceiveData(data);
    });
}

Ywa_PageTcpServer::~Ywa_PageTcpServer() = default;

/**
 * @brief 取 TCP 服务端配置页
 */
QWidget* Ywa_PageTcpServer::configPage() const
{
    return _configPage;
}

/**
 * @brief 构建 TCP 服务端配置页：监听地址 / 端口 / 客户端数量；监听开关放在通信界面
 */
void Ywa_PageTcpServer::initConfigPage()
{
    _configPage = new Ywa_PageInterfaceConfig(QStringLiteral("TCP 服务端配置"),
                                              QStringLiteral("填写监听地址与端口，可在本配置页或通信面板点击“启动监听”开始全局监听；监听期间参数不可修改"));

    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    _addressEdit = new ElaLineEdit(_configPage);
    _addressEdit->setFixedHeight(kControlHeight);
    _addressEdit->setFixedWidth(200);
    _addressEdit->setText(config->tcpServerHost());
    _addressEdit->setPlaceholderText(QStringLiteral("本机监听 IP"));
    _configPage->addRow(QStringLiteral("监听地址"), _addressEdit);

    _portSpin = new ElaSpinBox(_configPage);
    _portSpin->setFixedHeight(kControlHeight);
    _portSpin->setFixedWidth(140);
    _portSpin->setRange(1, 65535);
    _portSpin->setValue(config->tcpServerPort());
    _configPage->addRow(QStringLiteral("监听端口"), _portSpin);

    // 配置页全局监听开关：与通信面板开关同步，调试页 / 实时视频流页共用同一个监听连接
    _configListenButton = new ElaToggleButton(QStringLiteral("启动监听"), _configPage);
    _configListenButton->setFixedSize(kButtonWidth, kControlHeight);
    _configPage->addRow(QStringLiteral("监听"), _configListenButton);
    connect(_configListenButton, &ElaToggleButton::toggled, this, &Ywa_PageTcpServer::onListenToggled);

    // 监听开关放到通信界面接收区标题行
    _listenButton = new ElaToggleButton(QStringLiteral("启动监听"), this);
    _listenButton->setFixedSize(kButtonWidth, kControlHeight);
    setConnectButton(_listenButton);

    _clientCountText = new ElaText(QStringLiteral("客户端：0"), _configPage);
    _clientCountText->setTextPixelSize(kLabelPixelSize);
    _configPage->addWidgetRow(_clientCountText);

    connect(_listenButton, &ElaToggleButton::toggled, this, &Ywa_PageTcpServer::onListenToggled);

    // 与视频流页共享监听地址 / 端口：本页修改时写入共享配置，视频流页修改时同步回本页
    connect(_addressEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        Ywa_ConfigManager::instance()->setTcpServerEndpoint(text, _portSpin->value());
    });
    connect(_portSpin, &QSpinBox::valueChanged, this, [this](int value) {
        Ywa_ConfigManager::instance()->setTcpServerEndpoint(_addressEdit->text(), value);
    });
    connect(config, &Ywa_ConfigManager::tcpServerEndpointChanged, this, [this](const QString& host, int port) {
        const QSignalBlocker addressBlocker(_addressEdit);
        const QSignalBlocker portBlocker(_portSpin);
        if (_addressEdit->text() != host)
        {
            _addressEdit->setText(host);
        }
        if (_portSpin->value() != port)
        {
            _portSpin->setValue(port);
        }
    });
}

/**
 * @brief 监听开关切换：按下启动监听，抬起停止监听
 */
void Ywa_PageTcpServer::onListenToggled(bool isToggled)
{
    const QList<ElaToggleButton*> buttons = {_listenButton, _configListenButton};
    for (ElaToggleButton* button : buttons)
    {
        if (button && button->getIsToggled() != isToggled)
        {
            const QSignalBlocker blocker(button);
            button->setIsToggled(isToggled);
        }
    }

    if (!isToggled)
    {
        _server->stopListen();
        return;
    }

    const QString address = _addressEdit->text().trimmed();
    // 启动失败时由 listenFailed 信号统一提示并复位开关
    _server->startListen(address, static_cast<quint16>(_portSpin->value()));
}

/**
 * @brief 把监听开关恢复到未监听外观，并允许修改地址与端口
 */
void Ywa_PageTcpServer::resetListenButton()
{
    setConnectedState(false);
    _addressEdit->setEnabled(true);
    _portSpin->setEnabled(true);
    const QList<ElaToggleButton*> buttons = {_listenButton, _configListenButton};
    for (ElaToggleButton* button : buttons)
    {
        if (!button)
        {
            continue;
        }
        const QSignalBlocker blocker(button);
        button->setText(QStringLiteral("启动监听"));
        button->setIsToggled(false);
    }
}

/**
 * @brief 刷新客户端数量显示
 */
void Ywa_PageTcpServer::updateClientCount(int count)
{
    _clientCountText->setText(QStringLiteral("客户端：%1").arg(count));
}

/**
 * @brief 广播字节给所有已连接客户端
 */
void Ywa_PageTcpServer::sendBytes(const QByteArray& data)
{
    _server->sendData(data);
}
