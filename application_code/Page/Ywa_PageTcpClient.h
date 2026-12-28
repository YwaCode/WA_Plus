#ifndef YWA_PAGETCPCLIENT_H
#define YWA_PAGETCPCLIENT_H

#include "Ywa_PageCommBase.h"

class ElaLineEdit;
class ElaSpinBox;
class ElaToggleButton;
class Ywa_PageInterfaceConfig;
class Ywa_TcpClientManager;

/**
 * @brief TCP 客户端通信面板
 * @details 远程地址与端口放在 TCP 客户端配置页，
 *          连接开关位于通信面板接收区标题行，通信面板负责接收显示与发送
 */
class Ywa_PageTcpClient : public Ywa_PageCommBase
{
    Q_OBJECT

public:
    explicit Ywa_PageTcpClient(QWidget* parent = nullptr);
    ~Ywa_PageTcpClient() override;

    // TCP 客户端配置页（远程地址 / 端口）
    QWidget* configPage() const;
    // 对应的 TCP 客户端连接（供调试页共享同一条连接，不转移所有权）
    Ywa_TcpClientManager* clientManager() const { return _client; }

protected:
    void sendBytes(const QByteArray& data) override;

private:
    void initConfigPage();
    void onConnectToggled(bool isToggled);
    void resetConnectButton();

    Ywa_TcpClientManager* _client{nullptr};
    Ywa_PageInterfaceConfig* _configPage{nullptr};
    ElaLineEdit* _hostEdit{nullptr};
    ElaSpinBox* _portSpin{nullptr};
    ElaToggleButton* _connectButton{nullptr};
    // 配置页里的全局连接开关（与通信面板连接开关同步，控制同一条全局 TCP 客户端连接）
    ElaToggleButton* _configConnectButton{nullptr};
};

#endif // YWA_PAGETCPCLIENT_H
