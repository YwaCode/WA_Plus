#include "Ywa_PageTcpClient.h"

#include <QSignalBlocker>

#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaSpinBox.h"
#include "ElaToggleButton.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_PageInterfaceConfig.h"
#include "Ywa_TcpClientManager.h"

namespace
{
constexpr int kControlHeight = 32;
constexpr int kButtonWidth = 96;
constexpr int kMessageDisplayMsec = 2000;
} // namespace

Ywa_PageTcpClient::Ywa_PageTcpClient(QWidget* parent)
    : Ywa_PageCommBase(QStringLiteral("TCP 接收区"), parent)
    , _client(new Ywa_TcpClientManager(this))
{
    initConfigPage();

    connect(_client, &Ywa_TcpClientManager::connected, this, [this]() {
        setConnectedState(true);
        _hostEdit->setEnabled(false);
        _portSpin->setEnabled(false);

        // 连上后开关保持按下态，文字改为“断开”（通信面板与配置页两个开关同步）
        const QList<ElaToggleButton*> buttons = {_connectButton, _configConnectButton};
        for (ElaToggleButton* button : buttons)
        {
            if (!button)
            {
                continue;
            }
            const QSignalBlocker blocker(button);
            button->setText(QStringLiteral("断开"));
            button->setIsToggled(true);
        }

        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               QStringLiteral("TCP 已连接"),
                               QStringLiteral("已连接 %1:%2").arg(_hostEdit->text()).arg(_portSpin->value()),
                               kMessageDisplayMsec,
                               this);
    });

    connect(_client, &Ywa_TcpClientManager::disconnected, this, [this]() {
        resetConnectButton();
        ElaMessageBar::information(ElaMessageBarType::TopRight,
                                   QStringLiteral("TCP 已断开"),
                                   QStringLiteral("与服务端的连接已断开"),
                                   kMessageDisplayMsec,
                                   this);
    });

    connect(_client, &Ywa_TcpClientManager::dataReceived, this, [this](const QByteArray& data) {
        appendReceiveData(data);
    });

    connect(_client, &Ywa_TcpClientManager::errorOccurred, this, [this](const QString& message) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               QStringLiteral("TCP 连接异常"),
                               message,
                               kMessageDisplayMsec,
                               this);

        // 连接没建立成功时把开关弹回，允许重新连接
        if (!_client->isConnected())
        {
            resetConnectButton();
        }
    });
}

Ywa_PageTcpClient::~Ywa_PageTcpClient() = default;

/**
 * @brief 取 TCP 客户端配置页
 */
QWidget* Ywa_PageTcpClient::configPage() const
{
    return _configPage;
}

/**
 * @brief 构建 TCP 客户端配置页：远程地址 / 远程端口；连接开关放在通信界面
 */
void Ywa_PageTcpClient::initConfigPage()
{
    _configPage = new Ywa_PageInterfaceConfig(QStringLiteral("TCP 客户端配置"),
                                              QStringLiteral("填写远程地址与端口，可在本配置页或通信面板点击“连接”建立全局连接；连接期间参数不可修改"));

    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    _hostEdit = new ElaLineEdit(_configPage);
    _hostEdit->setFixedHeight(kControlHeight);
    _hostEdit->setFixedWidth(200);
    _hostEdit->setText(config->tcpClientHost());
    _hostEdit->setPlaceholderText(QStringLiteral("远程 IP 或域名"));
    _configPage->addRow(QStringLiteral("远程地址"), _hostEdit);

    _portSpin = new ElaSpinBox(_configPage);
    _portSpin->setFixedHeight(kControlHeight);
    _portSpin->setFixedWidth(140);
    _portSpin->setRange(1, 65535);
    _portSpin->setValue(config->tcpClientPort());
    _configPage->addRow(QStringLiteral("远程端口"), _portSpin);

    // 配置页全局连接开关：与通信面板开关同步，调试页 / 实时视频流页共用同一条连接
    _configConnectButton = new ElaToggleButton(QStringLiteral("连接"), _configPage);
    _configConnectButton->setFixedSize(kButtonWidth, kControlHeight);
    _configPage->addRow(QStringLiteral("连接"), _configConnectButton);
    connect(_configConnectButton, &ElaToggleButton::toggled, this, &Ywa_PageTcpClient::onConnectToggled);

    // 连接开关放到通信界面接收区标题行
    _connectButton = new ElaToggleButton(QStringLiteral("连接"), this);
    _connectButton->setFixedSize(kButtonWidth, kControlHeight);
    setConnectButton(_connectButton);

    connect(_connectButton, &ElaToggleButton::toggled, this, &Ywa_PageTcpClient::onConnectToggled);

    // 与视频流页共享远程地址 / 端口：本页修改时写入共享配置，视频流页修改时同步回本页
    connect(_hostEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        Ywa_ConfigManager::instance()->setTcpClientEndpoint(text, _portSpin->value());
    });
    connect(_portSpin, &QSpinBox::valueChanged, this, [this](int value) {
        Ywa_ConfigManager::instance()->setTcpClientEndpoint(_hostEdit->text(), value);
    });
    connect(config, &Ywa_ConfigManager::tcpClientEndpointChanged, this, [this](const QString& host, int port) {
        const QSignalBlocker hostBlocker(_hostEdit);
        const QSignalBlocker portBlocker(_portSpin);
        if (_hostEdit->text() != host)
        {
            _hostEdit->setText(host);
        }
        if (_portSpin->value() != port)
        {
            _portSpin->setValue(port);
        }
    });
}

/**
 * @brief 连接开关切换：按下发起连接，抬起断开连接
 */
void Ywa_PageTcpClient::onConnectToggled(bool isToggled)
{
    // 两个开关保持同一状态（配置页全局按钮 / 通信面板按钮）
    const QList<ElaToggleButton*> buttons = {_connectButton, _configConnectButton};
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
        _client->disconnectFromHost();
        return;
    }

    if (_client->isConnected())
    {
        return;
    }

    const QString host = _hostEdit->text().trimmed();
    if (host.isEmpty())
    {
        resetConnectButton();
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               QStringLiteral("无法连接"),
                               QStringLiteral("请先填写远程地址"),
                               kMessageDisplayMsec,
                               this);
        return;
    }

    // 异步连接：界面立即返回，结果由 connected / errorOccurred 通知
    _client->connectToHost(host, static_cast<quint16>(_portSpin->value()));
}

/**
 * @brief 把连接开关恢复到未连接外观，并允许修改地址与端口
 */
void Ywa_PageTcpClient::resetConnectButton()
{
    setConnectedState(false);
    _hostEdit->setEnabled(true);
    _portSpin->setEnabled(true);
    const QList<ElaToggleButton*> buttons = {_connectButton, _configConnectButton};
    for (ElaToggleButton* button : buttons)
    {
        if (!button)
        {
            continue;
        }
        const QSignalBlocker blocker(button);
        button->setText(QStringLiteral("连接"));
        button->setIsToggled(false);
    }
}

/**
 * @brief 通过 TCP 客户端把字节发出去
 */
void Ywa_PageTcpClient::sendBytes(const QByteArray& data)
{
    _client->sendData(data);
}
