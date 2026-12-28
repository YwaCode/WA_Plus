#ifndef YWA_LOGINDIALOG_H
#define YWA_LOGINDIALOG_H

#include "ElaDialog.h"

class ElaCheckBox;
class ElaLineEdit;
class ElaPushButton;
class ElaText;
class QWidget;

/**
 * @brief 用户登录 / 注册小窗口
 * @details 点击导航栏左上角用户卡片弹出；支持登录与注册两种模式切换。
 *          账号校验与持久化全部交给 Ywa_UserManager，本类只负责界面交互与错误提示。
 */
class Ywa_LoginDialog : public ElaDialog
{
    Q_OBJECT

public:
    explicit Ywa_LoginDialog(QWidget* parent = nullptr);
    ~Ywa_LoginDialog() override;

    // 每次打开前复位到登录模式，并回填上次“记住登录状态”的账号
    void resetToLoginMode();

Q_SIGNALS:
    void loginSucceeded(const QString& username);

private:
    void initUi();
    void setRegisterMode(bool isRegister);
    void onSubmit();
    void showError(const QString& message);

    // 表单字段容器（登录模式只显示账号+密码，注册模式显示用户名/邮箱/密码/确认密码）
    QWidget* _accountField{nullptr};
    QWidget* _usernameField{nullptr};
    QWidget* _emailField{nullptr};
    QWidget* _passwordField{nullptr};
    QWidget* _confirmField{nullptr};

    ElaLineEdit* _accountEdit{nullptr};
    ElaLineEdit* _usernameEdit{nullptr};
    ElaLineEdit* _emailEdit{nullptr};
    ElaLineEdit* _passwordEdit{nullptr};
    ElaLineEdit* _confirmEdit{nullptr};

    ElaCheckBox* _rememberCheck{nullptr};
    ElaPushButton* _switchButton{nullptr};
    ElaPushButton* _submitButton{nullptr};

    bool _isRegisterMode{false};
};

#endif // YWA_LOGINDIALOG_H
