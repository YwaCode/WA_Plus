#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QPixmap>
#include <QPointer>

#include "ElaWindow.h"

class ElaContentDialog;
class ElaProgressBar;
class ElaText;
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
    void initAutoUpdate();
    void showUpdateDialog();
    void showDownloadProgressDialog();
    void onUpdateDownloadFinished(bool success, const QString& message);

    ElaContentDialog* _closeDialog{nullptr};
    QPointer<ElaContentDialog> _updateDialog;
    QPointer<ElaContentDialog> _downloadDialog;
    ElaProgressBar* _downloadBar{nullptr};
    ElaText* _downloadStatusText{nullptr};
    Ywa_LoginDialog* _loginDialog{nullptr};
    Ywa_ProfileDialog* _profileDialog{nullptr};
    // Ela 默认用户卡片头像（未登录或未设置头像时使用）
    QPixmap _defaultCardPixmap;
};

#endif // MAINWINDOW_H
