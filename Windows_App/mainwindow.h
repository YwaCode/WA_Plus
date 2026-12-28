#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QPixmap>

#include "ElaWindow.h"

class ElaContentDialog;
class QCloseEvent;
class Ywa_LoginDialog;
class Ywa_ProfileDialog;

class MainWindow : public ElaWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void initConfig();
    void initWindow();
    void initContent();
    void initUser();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void onUserInfoCardClicked();
    void refreshUserCard();
    void showLoginDialog();
    void showProfileDialog();
    void confirmChangeAccount();

    ElaContentDialog* _closeDialog{nullptr};
    Ywa_LoginDialog* _loginDialog{nullptr};
    Ywa_ProfileDialog* _profileDialog{nullptr};
    // Ela 默认用户卡片头像（未登录或未设置头像时使用）
    QPixmap _defaultCardPixmap;
};

#endif // MAINWINDOW_H
