#include "Ywa_PageUdp.h"

#include <QSignalBlocker>

#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaSpinBox.h"
#include "ElaToggleButton.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_PageInterfaceConfig.h"
#include "Ywa_UdpManager.h"

namespace
{
constexpr int kControlHeight = 32;
constexpr int kButtonWidth = 96;
constexpr int kMessageDisplayMsec = 2000;
} // namespace

Ywa_PageUdp::Ywa_PageUdp(QWidget* parent)
    : Ywa_PageCommBase(QStringLiteral("UDP 接收区"), parent)
    , _udp(new Ywa_UdpManager(this))
{
    initConfigPage();

    connect(_udp, &Ywa_UdpManager::bound, this, [this]() {
        setConnectedState(true);
        // 绑定期间不允许改本地端口，避免与已绑定端口不一致
        _localPortSpin->setEnabled(false);
        applyRemote();

        const QList<ElaToggleButton*> buttons = {_openButton, _configOpenButton};
        for (ElaToggleButton* button : buttons)
        {
            if (!button)
            {
                continue;
            }
            const QSignalBlocker blocker(button);
            button->setText(QStringLiteral("关闭"));
            button->setIsToggled(true);
        }

        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               QStringLiteral("UDP 已打开"),
                               QStringLiteral("本地端口 %1 绑定成功").arg(_localPortSpin->value()),
                               kMessageDisplayMsec,
                               this);
    });

    connect(_udp, &Ywa_UdpManager::bindFailed, this, [this](const QString& message) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               QStringLiteral("UDP 打开失败"),
                               message,
                               kMessageDisplayMsec,
                               this);
        resetOpenButton();
    });

    connect(_udp, &Ywa_UdpManager::closed, this, [this]() {
        resetOpenButton();
        ElaMessageBar::information(ElaMessageBarType::TopRight,
                                   QStringLiteral("UDP 已关闭"),
                                   QStringLiteral("本地端口已释放"),
                                   kMessageDisplayMsec,
                                   this);
    });

    connect(_udp, &Ywa_UdpManager::dataReceived, this, [this](const QByteArray& data) {
        appendReceiveData(data);
    });
}

Ywa_PageUdp::~Ywa_PageUdp() = default;

/**
 * @brief 取 UDP 配置页
 */
QWidget* Ywa_PageUdp::configPage() const
{
    return _configPage;
}

/**
 * @brief 构建 UDP 配置页：远程地址 / 远程端口 / 本地端口；打开开关放在通信界面
 */
void Ywa_PageUdp::initConfigPage()
{
    _configPage = new Ywa_PageInterfaceConfig(QStringLiteral("UDP 配置"),
                                              QStringLiteral("填写本地端口，可在本配置页或通信面板点击“打开”绑定全局端口；打开期间修改远程地址/端口立即生效"));

    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    _remoteHostEdit = new ElaLineEdit(_configPage);
    _remoteHostEdit->setFixedHeight(kControlHeight);
    _remoteHostEdit->setFixedWidth(200);
    _remoteHostEdit->setText(config->udpRemoteHost());
    _remoteHostEdit->setPlaceholderText(QStringLiteral("对端 IP 或域名"));
    _configPage->addRow(QStringLiteral("远程地址"), _remoteHostEdit);

    _remotePortSpin = new ElaSpinBox(_configPage);
    _remotePortSpin->setFixedHeight(kControlHeight);
    _remotePortSpin->setFixedWidth(140);
    _remotePortSpin->setRange(1, 65535);
    _remotePortSpin->setValue(config->udpRemotePort());
    _configPage->addRow(QStringLiteral("远程端口"), _remotePortSpin);

    _localPortSpin = new ElaSpinBox(_configPage);
    _localPortSpin->setFixedHeight(kControlHeight);
    _localPortSpin->setFixedWidth(140);
    _localPortSpin->setRange(1, 65535);
    _localPortSpin->setValue(config->udpLocalPort());
    _configPage->addRow(QStringLiteral("本地端口"), _localPortSpin);

    // 配置页全局打开开关：与通信面板开关同步，调试页 / 实时视频流页共用同一个 UDP 连接
    _configOpenButton = new ElaToggleButton(QStringLiteral("打开"), _configPage);
    _configOpenButton->setFixedSize(kButtonWidth, kControlHeight);
    _configPage->addRow(QStringLiteral("连接"), _configOpenButton);
    connect(_configOpenButton, &ElaToggleButton::toggled, this, &Ywa_PageUdp::onOpenToggled);

    // 打开开关放到通信界面接收区标题行
    _openButton = new ElaToggleButton(QStringLiteral("打开"), this);
    _openButton->setFixedSize(kButtonWidth, kControlHeight);
    setConnectButton(_openButton);

    connect(_openButton, &ElaToggleButton::toggled, this, &Ywa_PageUdp::onOpenToggled);

    // 与视频流页共享远程地址 / 远程端口 / 本地端口：本页修改时写入共享配置
    connect(_remoteHostEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        Ywa_ConfigManager::instance()->setUdpEndpoint(text, _remotePortSpin->value(), _localPortSpin->value());
        // 打开状态下修改远端地址 / 端口立即生效
        if (isConnected())
        {
            applyRemote();
        }
    });
    connect(_remotePortSpin, &QSpinBox::valueChanged, this, [this](int value) {
        Ywa_ConfigManager::instance()->setUdpEndpoint(_remoteHostEdit->text(), value, _localPortSpin->value());
        if (isConnected())
        {
            applyRemote();
        }
    });
    connect(_localPortSpin, &QSpinBox::valueChanged, this, [this](int value) {
        Ywa_ConfigManager::instance()->setUdpEndpoint(_remoteHostEdit->text(), _remotePortSpin->value(), value);
    });

    // 视频流页修改共享配置时同步回本页；打开状态下同步后远端立即生效
    connect(config, &Ywa_ConfigManager::udpEndpointChanged, this, [this](const QString& host, int remotePort, int localPort) {
        const QSignalBlocker hostBlocker(_remoteHostEdit);
        const QSignalBlocker remotePortBlocker(_remotePortSpin);
        const QSignalBlocker localPortBlocker(_localPortSpin);
        if (_remoteHostEdit->text() != host)
        {
            _remoteHostEdit->setText(host);
        }
        if (_remotePortSpin->value() != remotePort)
        {
            _remotePortSpin->setValue(remotePort);
        }
        if (_localPortSpin->value() != localPort)
        {
            _localPortSpin->setValue(localPort);
        }
        if (isConnected())
        {
            applyRemote();
        }
    });
}

/**
 * @brief 打开开关切换：按下绑定本地端口，抬起关闭套接字
 */
void Ywa_PageUdp::onOpenToggled(bool isToggled)
{
    const QList<ElaToggleButton*> buttons = {_openButton, _configOpenButton};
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
        _udp->closeSocket();
        return;
    }

    // 绑定失败由 bindFailed 信号统一提示并复位开关
    _udp->bindLocalPort(static_cast<quint16>(_localPortSpin->value()));
}

/**
 * @brief 把打开开关恢复到未打开外观，并允许修改本地端口
 */
void Ywa_PageUdp::resetOpenButton()
{
    setConnectedState(false);
    _localPortSpin->setEnabled(true);
    const QList<ElaToggleButton*> buttons = {_openButton, _configOpenButton};
    for (ElaToggleButton* button : buttons)
    {
        if (!button)
        {
            continue;
        }
        const QSignalBlocker blocker(button);
        button->setText(QStringLiteral("打开"));
        button->setIsToggled(false);
    }
}

/**
 * @brief 把界面上的远端地址与端口同步到 UDP 管理类
 */
void Ywa_PageUdp::applyRemote()
{
    _udp->setRemote(_remoteHostEdit->text().trimmed(),
                    static_cast<quint16>(_remotePortSpin->value()));
}

/**
 * @brief 通过 UDP 把报文发出去
 */
void Ywa_PageUdp::sendBytes(const QByteArray& data)
{
    _udp->sendData(data);
}
