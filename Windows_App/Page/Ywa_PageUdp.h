#ifndef YWA_PAGEUDP_H
#define YWA_PAGEUDP_H

#include "Ywa_PageCommBase.h"

class ElaLineEdit;
class ElaSpinBox;
class ElaToggleButton;
class Ywa_PageInterfaceConfig;
class Ywa_UdpManager;

/**
 * @brief UDP 通信面板
 * @details 远程地址 / 端口与本地端口放在 UDP 配置页，
 *          打开开关位于通信面板接收区标题行，通信面板负责接收显示与发送
 */
class Ywa_PageUdp : public Ywa_PageCommBase
{
    Q_OBJECT

public:
    explicit Ywa_PageUdp(QWidget* parent = nullptr);
    ~Ywa_PageUdp() override;

    // UDP 配置页（远程地址 / 远程端口 / 本地端口）
    QWidget* configPage() const;
    // 对应的 UDP 连接（供调试页共享同一条连接，不转移所有权）
    Ywa_UdpManager* udpManager() const { return _udp; }

protected:
    void sendBytes(const QByteArray& data) override;

private:
    void initConfigPage();
    void onOpenToggled(bool isToggled);
    void resetOpenButton();
    void applyRemote();

    Ywa_UdpManager* _udp{nullptr};
    Ywa_PageInterfaceConfig* _configPage{nullptr};
    ElaLineEdit* _remoteHostEdit{nullptr};
    ElaSpinBox* _remotePortSpin{nullptr};
    ElaSpinBox* _localPortSpin{nullptr};
    ElaToggleButton* _openButton{nullptr};
    // 配置页里的全局打开开关（与通信面板打开开关同步，控制同一个全局 UDP 连接）
    ElaToggleButton* _configOpenButton{nullptr};
};

#endif // YWA_PAGEUDP_H
