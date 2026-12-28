#ifndef YWA_PAGETCPSERVER_H
#define YWA_PAGETCPSERVER_H

#include "Ywa_PageCommBase.h"

class ElaLineEdit;
class ElaSpinBox;
class ElaText;
class ElaToggleButton;
class Ywa_PageInterfaceConfig;
class Ywa_TcpServerManager;

/**
 * @brief TCP 服务端通信面板
 * @details 监听地址与端口放在 TCP 服务端配置页，
 *          监听开关位于通信面板接收区标题行，通信面板负责接收显示与发送
 */
class Ywa_PageTcpServer : public Ywa_PageCommBase
{
    Q_OBJECT

public:
    explicit Ywa_PageTcpServer(QWidget* parent = nullptr);
    ~Ywa_PageTcpServer() override;

    // TCP 服务端配置页（监听地址 / 端口 / 客户端数量）
    QWidget* configPage() const;
    // 对应的 TCP 服务端监听（供调试页共享同一条连接，不转移所有权）
    Ywa_TcpServerManager* serverManager() const { return _server; }

protected:
    void sendBytes(const QByteArray& data) override;

private:
    void initConfigPage();
    void onListenToggled(bool isToggled);
    void resetListenButton();
    void updateClientCount(int count);

    Ywa_TcpServerManager* _server{nullptr};
    Ywa_PageInterfaceConfig* _configPage{nullptr};
    ElaLineEdit* _addressEdit{nullptr};
    ElaSpinBox* _portSpin{nullptr};
    ElaToggleButton* _listenButton{nullptr};
    // 配置页里的全局监听开关（与通信面板监听开关同步，控制同一个全局 TCP 服务端监听）
    ElaToggleButton* _configListenButton{nullptr};
    ElaText* _clientCountText{nullptr};
};

#endif // YWA_PAGETCPSERVER_H
