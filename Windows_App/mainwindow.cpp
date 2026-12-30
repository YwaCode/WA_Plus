/*
 * mainwindow.cpp
 * 主窗口实现文件
 * 功能：导航栏以 Ela 自带的下拉折叠节点组织
 *       串口助手 → 串口 / TCP / UDP → 各自的通信面板与配置页；
 *       导航栏最底部为设置页；左上角为用户卡片（登录 / 编辑资料入口）
 */

#include "mainwindow.h"

#include <QCloseEvent>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QPlainTextEdit>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include "ElaApplication.h"
#include "ElaContentDialog.h"
#include "ElaMessageBar.h"
#include "ElaProgressBar.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_UpdateManager.h"
#include "Ywa_LoginDialog.h"
#include "Ywa_PageBluetooth.h"
#include "Ywa_PageHome.h"
#include "Ywa_PageDebug.h"
#include "Ywa_PageGesture.h"
#include "Ywa_PageManual.h"
#include "Ywa_PageVisionModels.h"
#include "Ywa_PageSettings.h"
#include "Ywa_PageTcpClient.h"
#include "Ywa_PageTcpServer.h"
#include "Ywa_PageUdp.h"
#include "Ywa_PageVideoStream.h"
#include "Ywa_ProfileDialog.h"
#include "Ywa_UserManager.h"

/**
 * @brief MainWindow构造函数
 * @param parent 父窗口指针
 * @details 启动时读取或新建配置文件恢复基本配置，初始化窗口、导航内容与用户卡片，
 *          并接管关闭按钮事件
 */
MainWindow::MainWindow(QWidget* parent)
    : ElaWindow(parent)
{
    // 读取或新建配置文件，恢复窗口 / 主题等基本配置
    initConfig();

    // 初始化窗口基本设置
    initWindow();

    // 初始化导航内容
    initContent();

    // 初始化用户卡片与登录状态
    initUser();

    // 接管关闭按钮：弹出确认对话框
    _closeDialog = new ElaContentDialog(this);
    connect(_closeDialog, &ElaContentDialog::rightButtonClicked, this, &MainWindow::closeWindow);
    connect(_closeDialog, &ElaContentDialog::middleButtonClicked, this, [=]() {
        _closeDialog->close();
        showMinimized();
    });
    // 禁用默认关闭行为
    setIsDefaultClosed(false);
    connect(this, &MainWindow::closeButtonClicked, this, [=]() {
        _closeDialog->exec();
    });

    // 版本更新检测：启动后延迟静默检查 GitHub Release，有新版本时弹窗询问是否更新
    initAutoUpdate();
}

MainWindow::~MainWindow()
{
}

/**
 * @brief 初始化全局版本更新检测：连接更新弹窗、下载进度与安装启动信号，并安排启动后的自动检查
 */
void MainWindow::initAutoUpdate()
{
    Ywa_UpdateManager* updater = Ywa_UpdateManager::instance();
    connect(updater, &Ywa_UpdateManager::updateAvailable, this, &MainWindow::showUpdateDialog);
    connect(updater, &Ywa_UpdateManager::downloadFinished, this, &MainWindow::onUpdateDownloadFinished);
    connect(updater, &Ywa_UpdateManager::progressChanged, this, [this, updater]() {
        if (_downloadBar)
        {
            _downloadBar->setValue(updater->progress());
        }
    });
    connect(updater, &Ywa_UpdateManager::statusTextChanged, this, [this, updater]() {
        if (_downloadStatusText)
        {
            _downloadStatusText->setText(updater->statusText());
        }
    });
    QTimer::singleShot(3500, updater, &Ywa_UpdateManager::checkAutomatically);
}

/**
 * @brief 弹出「发现新版本」确认框：用户可选择立即更新、稍后提醒或忽略此版本
 */
void MainWindow::showUpdateDialog()
{
    if (_updateDialog)
    {
        _updateDialog->raise();
        _updateDialog->activateWindow();
        return;
    }

    Ywa_UpdateManager* updater = Ywa_UpdateManager::instance();
    auto* dialog = new ElaContentDialog(this);
    _updateDialog = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("忽略此版本"));
    dialog->setMiddleButtonText(QStringLiteral("稍后提醒"));
    dialog->setRightButtonText(updater->canAutoInstall() ? QStringLiteral("立即更新") : QStringLiteral("前往下载页"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 22, 18, 8);
    layout->setSpacing(8);

    auto* title = new ElaText(QStringLiteral("发现新版本 WA+ v%1").arg(updater->latestVersion()), content);
    title->setTextStyle(ElaTextType::Title);
    auto* sub = new ElaText(
        QStringLiteral("当前版本 v%1    ·    安装包大小：%2").arg(updater->currentVersion(), updater->assetSizeText()),
        content);
    sub->setTextStyle(ElaTextType::Body);
    sub->setTextPixelSize(12);

    auto* notes = new QPlainTextEdit(content);
    notes->setReadOnly(true);
    notes->setPlainText(updater->releaseNotes());
    notes->setMinimumHeight(210);
    notes->setStyleSheet(QStringLiteral(
        "QPlainTextEdit { border: 1px solid rgba(128,128,128,70); border-radius: 8px; padding: 8px; background: transparent; }"));

    layout->addWidget(title);
    layout->addWidget(sub);
    layout->addWidget(notes, 1);
    dialog->setCentralWidget(content);
    dialog->resize(560, 470);

    connect(dialog, &ElaContentDialog::leftButtonClicked, updater, &Ywa_UpdateManager::ignoreCurrentVersion);
    connect(dialog, &ElaContentDialog::middleButtonClicked, dialog, &ElaContentDialog::close);
    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, updater]() {
        if (updater->canAutoInstall())
        {
            updater->downloadAndInstall();
            QTimer::singleShot(150, this, &MainWindow::showDownloadProgressDialog);
        }
        else
        {
            QDesktopServices::openUrl(QUrl(updater->releasePageUrl()));
        }
    });
    dialog->show();
}

/**
 * @brief 下载进度弹窗：显示安装包下载百分比与状态，用户可点击「取消下载」中止
 */
void MainWindow::showDownloadProgressDialog()
{
    if (_downloadDialog)
    {
        return;
    }
    Ywa_UpdateManager* updater = Ywa_UpdateManager::instance();
    auto* dialog = new ElaContentDialog(this);
    _downloadDialog = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonVisible(false);
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("取消下载"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 22, 18, 10);
    layout->setSpacing(12);

    auto* title = new ElaText(QStringLiteral("正在下载更新包 v%1").arg(updater->latestVersion()), content);
    title->setTextStyle(ElaTextType::Title);
    _downloadStatusText = new ElaText(updater->statusText(), content);
    _downloadStatusText->setTextPixelSize(13);
    _downloadStatusText->setWordWrap(true);
    _downloadBar = new ElaProgressBar(content);
    _downloadBar->setMinimum(0);
    _downloadBar->setMaximum(100);
    _downloadBar->setValue(updater->progress());
    _downloadBar->setFixedHeight(14);

    layout->addWidget(title);
    layout->addWidget(_downloadStatusText);
    layout->addWidget(_downloadBar);
    dialog->setCentralWidget(content);
    dialog->resize(480, 240);

    connect(dialog, &ElaContentDialog::rightButtonClicked, updater, &Ywa_UpdateManager::cancelDownload);
    dialog->show();
}

/**
 * @brief 下载结束回调：关闭进度框并提示安装已启动或失败原因
 */
void MainWindow::onUpdateDownloadFinished(bool success, const QString& message)
{
    if (_downloadDialog)
    {
        _downloadDialog->close();
    }
    _downloadBar = nullptr;
    _downloadStatusText = nullptr;
    if (success)
    {
        ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("版本更新"), message, 3600, this);
    }
    else
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("版本更新"), message, 3600, this);
    }
}

/**
 * @brief 读取或新建配置文件，恢复软件基本配置
 * @details 默认配置文件为 <软件安装目录>/config/ywa_config.json：
 *          没有就按默认值新建，有则读取并恢复主题模式、窗口尺寸、上次导航页与存储路径；
 *          存储目录（config / image / video）的创建与校验也在其中完成
 */
void MainWindow::initConfig()
{
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    // 启动自检：没有配置文件就新建，有则读取已有配置
    config->loadOrCreate();

    // 恢复主题模式（ElaThemeType::Light = 0 / Dark = 1）
    eTheme->setThemeMode(static_cast<ElaThemeType::ThemeMode>(config->themeMode()));

    // 用户切换主题时自动保存
    connect(eTheme, &ElaTheme::themeModeChanged, this, [](ElaThemeType::ThemeMode themeMode) {
        Ywa_ConfigManager::instance()->saveThemeMode(static_cast<int>(themeMode));
    });

    // 缓存一份 Ela 默认卡片头像，未登录或未设置头像时使用
    _defaultCardPixmap = QPixmap(QStringLiteral(":/logos/WAjpg.jpg"));

    // 主窗口绘制背景资源：静态（Pixmap）白天 Miku.png / 黑夜 WorldTree.jpg；
    // 动态（Movie）白天 Miku.gif / 黑夜 WorldTree.gif
    setWindowPixmap(ElaThemeType::Light, QPixmap(QStringLiteral(":/logos/Miku.png")));
    setWindowPixmap(ElaThemeType::Dark, QPixmap(QStringLiteral(":/logos/WorldTree.jpg")));
    setWindowMoviePath(ElaThemeType::Light, QStringLiteral(":/logos/Miku.gif"));
    setWindowMoviePath(ElaThemeType::Dark, QStringLiteral(":/logos/WorldTree.gif"));

    // 恢复上次选择的外观设置：主窗口绘制 / 窗口效果 / 导航栏模式 / 堆栈切换模式
    setWindowPaintMode(static_cast<ElaWindowType::PaintMode>(qBound(0, config->windowPaintMode(), 2)));
    setNavigationBarDisplayMode(
        static_cast<ElaNavigationType::NavigationDisplayMode>(qBound(0, config->navigationBarDisplayMode(), 3)));
    setStackSwitchMode(static_cast<ElaWindowType::StackSwitchMode>(qBound(0, config->stackSwitchMode(), 4)));
    const int displayMode = qBound(0, config->windowDisplayMode(), 4);
    if (displayMode != ElaApplicationType::Normal)
    {
        // 窗口效果需要原生窗口句柄，等窗口显示后应用
        QTimer::singleShot(1, this, [displayMode]() {
            eApp->setWindowDisplayMode(static_cast<ElaApplicationType::WindowDisplayMode>(displayMode));
        });
    }
}

/**
 * @brief 初始化窗口基本设置
 * @details 窗口图标、标题与尺寸；尺寸优先恢复配置文件中的值
 */
void MainWindow::initWindow()
{
    setFocusPolicy(Qt::StrongFocus);

    // 窗口图标与标题
    setWindowIcon(QIcon(":/logos/WA.ico"));
    setWindowTitle(QStringLiteral("WA+"));

    // 窗口尺寸最小 1250x700，优先恢复上次保存的尺寸
    setMinimumSize(1250, 700);
    const QSize savedSize = Ywa_ConfigManager::instance()->windowSize();
    if (savedSize.width() >= 1250 && savedSize.height() >= 700)
    {
        resize(savedSize);
    }
    else
    {
        resize(1250, 700);
    }
}

/**
 * @brief 初始化导航内容
 * @details 全部使用 Ela 导航栏的折叠（下拉展开）节点组织：
 *          通信助手
 *          ├─ 串口 → 串口通信面板 / 串口配置
 *          ├─ TCP  → TCP 客户端 → 通信面板 / 配置 / 实时视频流
 *          │          TCP 服务端 → 通信面板 / 配置 / 实时视频流
 *          └─ UDP  → UDP 通信面板 / UDP 配置
 *          协议参数的控件都放在配置页，连接开关放在通信面板；
 *          导航栏最底部为设置节点。
 */
void MainWindow::initContent()
{
    // 顶层折叠节点
    QString assistantKey;
    addExpanderNode(QStringLiteral("通信助手"), assistantKey, ElaIconType::Plug);

    // 串口折叠节点
    QString serialKey;
    addExpanderNode(QStringLiteral("串口"), serialKey, assistantKey, ElaIconType::Plug);
    auto* serialPage = new Ywa_PageHome(this);
    addPageNode(QStringLiteral("串口通信面板"), serialPage, serialKey, 0, ElaIconType::House);
    addPageNode(QStringLiteral("串口配置"), serialPage->configPage(), serialKey, 0, ElaIconType::Gear);
    auto* serialDebugPage = new Ywa_PageDebug(Ywa_PageDebug::Protocol::Serial, this);
    serialDebugPage->attachSerialBackend(serialPage->serialManager());
    addPageNode(QStringLiteral("串口调试"), serialDebugPage, serialKey, 0, ElaIconType::ChartLine);

    // TCP 折叠节点
    QString tcpKey;
    addExpanderNode(QStringLiteral("TCP"), tcpKey, assistantKey, ElaIconType::Server);

    // TCP 客户端折叠节点：通信面板 / 配置 / 实时视频流 / 调试
    QString tcpClientKey;
    addExpanderNode(QStringLiteral("TCP 客户端"), tcpClientKey, tcpKey, ElaIconType::Plug);
    auto* tcpClientPage = new Ywa_PageTcpClient(this);
    addPageNode(QStringLiteral("通信面板"), tcpClientPage, tcpClientKey, 0, ElaIconType::House);
    addPageNode(QStringLiteral("配置"), tcpClientPage->configPage(), tcpClientKey, 0, ElaIconType::Gear);
    auto* videoClientPage = new Ywa_PageVideoStream(Ywa_PageVideoStream::Role::Client, this,
                                                    tcpClientPage->clientManager());
    addPageNode(QStringLiteral("实时视频流"), videoClientPage, tcpClientKey, 0, ElaIconType::Video);
    auto* debugClientPage = new Ywa_PageDebug(Ywa_PageDebug::Protocol::TcpClient, this);
    debugClientPage->attachTcpClientBackend(tcpClientPage->clientManager());
    addPageNode(QStringLiteral("调试"), debugClientPage, tcpClientKey, 0, ElaIconType::ChartLine);

    // TCP 服务端折叠节点：通信面板 / 配置 / 实时视频流 / 调试
    QString tcpServerKey;
    addExpanderNode(QStringLiteral("TCP 服务端"), tcpServerKey, tcpKey, ElaIconType::Server);
    auto* tcpServerPage = new Ywa_PageTcpServer(this);
    addPageNode(QStringLiteral("通信面板"), tcpServerPage, tcpServerKey, 0, ElaIconType::House);
    addPageNode(QStringLiteral("配置"), tcpServerPage->configPage(), tcpServerKey, 0, ElaIconType::Gear);
    auto* videoServerPage = new Ywa_PageVideoStream(Ywa_PageVideoStream::Role::Server, this,
                                                    nullptr, tcpServerPage->serverManager());
    addPageNode(QStringLiteral("实时视频流"), videoServerPage, tcpServerKey, 0, ElaIconType::Video);
    auto* debugServerPage = new Ywa_PageDebug(Ywa_PageDebug::Protocol::TcpServer, this);
    debugServerPage->attachTcpServerBackend(tcpServerPage->serverManager());
    addPageNode(QStringLiteral("调试"), debugServerPage, tcpServerKey, 0, ElaIconType::ChartLine);

    // UDP 折叠节点：通信面板 / 配置 / 实时视频流 / 调试
    QString udpKey;
    addExpanderNode(QStringLiteral("UDP"), udpKey, assistantKey, ElaIconType::Globe);
    auto* udpPage = new Ywa_PageUdp(this);
    addPageNode(QStringLiteral("UDP 通信面板"), udpPage, udpKey, 0, ElaIconType::House);
    addPageNode(QStringLiteral("UDP 配置"), udpPage->configPage(), udpKey, 0, ElaIconType::Gear);
    auto* videoUdpPage = new Ywa_PageVideoStream(Ywa_PageVideoStream::Role::Udp, this,
                                                 nullptr, nullptr, udpPage->udpManager());
    addPageNode(QStringLiteral("实时视频流"), videoUdpPage, udpKey, 0, ElaIconType::Video);
    auto* debugUdpPage = new Ywa_PageDebug(Ywa_PageDebug::Protocol::Udp, this);
    debugUdpPage->attachUdpBackend(udpPage->udpManager());
    addPageNode(QStringLiteral("UDP 调试"), debugUdpPage, udpKey, 0, ElaIconType::ChartLine);

    // 蓝牙折叠节点：通信面板 / 配置 / 调试（不提供实时视频流页）
    QString bluetoothKey;
    addExpanderNode(QStringLiteral("蓝牙"), bluetoothKey, assistantKey, ElaIconType::Bluetooth);
    auto* bluetoothPage = new Ywa_PageBluetooth(this);
    addPageNode(QStringLiteral("蓝牙通信面板"), bluetoothPage, bluetoothKey, 0, ElaIconType::House);
    addPageNode(QStringLiteral("蓝牙配置"), bluetoothPage->configPage(), bluetoothKey, 0, ElaIconType::Gear);
    auto* debugBluetoothPage = new Ywa_PageDebug(Ywa_PageDebug::Protocol::Bluetooth, this);
    debugBluetoothPage->attachBluetoothBackend(bluetoothPage->bluetoothManager());
    addPageNode(QStringLiteral("蓝牙调试"), debugBluetoothPage, bluetoothKey, 0, ElaIconType::ChartLine);

    // 视觉识别折叠节点（与“通信助手”同级的独立入口）：实时视觉识别 / yolo模型训练
    QString visionKey;
    addExpanderNode(QStringLiteral("视觉识别"), visionKey, ElaIconType::Camera);
    auto* gesturePage = new Ywa_PageGesture(this);
    addPageNode(QStringLiteral("实时视觉识别"), gesturePage, visionKey, 0, ElaIconType::CameraWeb);
    auto* visionModelsPage = new Ywa_PageVisionModels(this);
    addPageNode(QStringLiteral("yolo模型训练"), visionModelsPage, visionKey, 0, ElaIconType::Brain);

    // 用户使用手册与设置同属导航栏底部节点：紧贴设置上方，不与“视觉识别”直接相邻
    QString manualKey;
    auto* manualPage = new Ywa_PageManual(this);
    addFooterNode(QStringLiteral("用户使用手册"), manualPage, manualKey, 0, ElaIconType::BookOpen);

    // 导航栏最底部的设置入口（Ela 底部节点）
    QString settingsKey;
    auto* settingsPage = new Ywa_PageSettings(this);
    addFooterNode(QStringLiteral("设置"), settingsPage, settingsKey, 0, ElaIconType::GearComplex);

    // 恢复上次停留的导航页（配置为空或节点不存在时保持默认页）
    const QString savedPageKey = Ywa_ConfigManager::instance()->currentPageKey();
    if (!savedPageKey.isEmpty())
    {
        navigation(savedPageKey);
    }

    // 记录导航切换，供下次启动恢复
    connect(this, &ElaWindow::navigationNodeClicked, this,
            [](ElaNavigationType::NavigationNodeType nodeType, QString nodeKey) {
                Q_UNUSED(nodeType);
                Ywa_ConfigManager::instance()->saveCurrentPageKey(nodeKey);
            });
}

/**
 * @brief 初始化用户卡片与登录状态
 * @details 启动时恢复“记住登录状态”的会话；未登录时卡片显示“未登录 / 点击此处登录账号”
 */
void MainWindow::initUser()
{
    Ywa_UserManager* userManager = Ywa_UserManager::instance();
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    userManager->restoreSession();
    refreshUserCard();

    connect(this, &ElaWindow::userInfoCardClicked, this, &MainWindow::onUserInfoCardClicked);
    connect(userManager, &Ywa_UserManager::loginStateChanged, this, &MainWindow::refreshUserCard);
    connect(userManager, &Ywa_UserManager::profileChanged, this, &MainWindow::refreshUserCard);
    // 存储路径迁移后头像文件位置变化：刷新卡片头像，并同步更新配置文本里的头像完整路径
    connect(config, &Ywa_ConfigManager::pathsChanged, this, [this, userManager]() {
        userManager->refreshStoredPaths();
        refreshUserCard();
    });
}

/**
 * @brief 根据当前登录状态刷新左上角用户卡片（头像 / 昵称或账号 / 个性签名）
 */
void MainWindow::refreshUserCard()
{
    Ywa_UserManager* manager = Ywa_UserManager::instance();
    if (!manager->isLoggedIn())
    {
        setUserInfoCardTitle(QStringLiteral("未登录"));
        setUserInfoCardSubTitle(QStringLiteral("点击此处登录账号"));
        setUserInfoCardPixmap(_defaultCardPixmap);
        return;
    }

    const Ywa_UserManager::UserProfile profile = manager->currentProfile();
    // 标题：昵称优先，昵称为空时显示账号；副标题：个性签名（可为空）
    setUserInfoCardTitle(profile.nickname.isEmpty() ? profile.username : profile.nickname);
    setUserInfoCardSubTitle(profile.signature);

    // 头像：加载图片目录下的头像文件，未设置时使用默认头像
    QPixmap avatarPixmap;
    const QString avatarPath = manager->avatarFilePath();
    if (!avatarPath.isEmpty() && QFileInfo::exists(avatarPath))
    {
        const QImage image(avatarPath);
        if (!image.isNull())
        {
            avatarPixmap = QPixmap::fromImage(image.scaled(128, 128, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
        }
    }
    setUserInfoCardPixmap(avatarPixmap.isNull() ? _defaultCardPixmap : avatarPixmap);
}

/**
 * @brief 点击左上角用户卡片：未登录弹出登录/注册小窗，已登录弹出编辑资料小窗
 */
void MainWindow::onUserInfoCardClicked()
{
    if (Ywa_UserManager::instance()->isLoggedIn())
    {
        showProfileDialog();
        return;
    }
    showLoginDialog();
}

/**
 * @brief 弹出用户登录 / 注册小窗
 */
void MainWindow::showLoginDialog()
{
    if (!_loginDialog)
    {
        _loginDialog = new Ywa_LoginDialog(this);
        connect(_loginDialog, &Ywa_LoginDialog::loginSucceeded, this, [this](const QString& username) {
            refreshUserCard();
            ElaMessageBar::success(ElaMessageBarType::TopRight,
                                   QStringLiteral("登录成功"),
                                   QStringLiteral("欢迎，%1").arg(username),
                                   2500,
                                   this);
        });
    }
    _loginDialog->resetToLoginMode();
    _loginDialog->moveToCenter();
    _loginDialog->show();
    _loginDialog->raise();
    _loginDialog->activateWindow();
}

/**
 * @brief 弹出编辑资料小窗（已登录时点击用户卡片）
 */
void MainWindow::showProfileDialog()
{
    if (!_profileDialog)
    {
        _profileDialog = new Ywa_ProfileDialog(this);
        connect(_profileDialog, &Ywa_ProfileDialog::profileSaved, this, [this]() {
            refreshUserCard();
            ElaMessageBar::success(ElaMessageBarType::TopRight,
                                   QStringLiteral("资料已保存"),
                                   QStringLiteral("个人资料已更新"),
                                   2200,
                                   this);
        });
        connect(_profileDialog, &Ywa_ProfileDialog::changeAccountRequested, this, &MainWindow::confirmChangeAccount);
    }
    _profileDialog->loadFromCurrentUser();
    _profileDialog->moveToCenter();
    _profileDialog->show();
    _profileDialog->raise();
    _profileDialog->activateWindow();
}

/**
 * @brief 在编辑资料窗上弹出“是否更换账号？”确认窗
 */
void MainWindow::confirmChangeAccount()
{
    auto* dialog = new ElaContentDialog(_profileDialog);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("更换账号"));

    auto* content = new QWidget(dialog);
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(15, 25, 15, 10);
    contentLayout->setSpacing(6);

    auto* title = new ElaText(QStringLiteral("是否更换账号？"), content);
    title->setTextStyle(ElaTextType::Title);

    auto* detail = new ElaText(QStringLiteral("更换账号将退出当前登录状态并返回登录窗口，当前账号的资料与头像仍保存在本机"), content);
    detail->setTextStyle(ElaTextType::Body);
    detail->setWordWrap(true);

    contentLayout->addWidget(title);
    contentLayout->addWidget(detail);
    contentLayout->addStretch();

    dialog->setCentralWidget(content);
    dialog->resize(420, 210);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this]() {
        // 退出当前账号 → 关闭资料窗 → 打开登录窗
        Ywa_UserManager::instance()->logout();
        if (_profileDialog)
        {
            _profileDialog->reject();
        }
        QTimer::singleShot(0, this, [this]() {
            showLoginDialog();
        });
    });
    dialog->show();
}

/**
 * @brief 关闭窗口前保存窗口尺寸与当前导航页
 */
void MainWindow::closeEvent(QCloseEvent* event)
{
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    config->saveWindowSize(size());
    config->saveCurrentPageKey(getCurrentNavigationPageKey());
    ElaWindow::closeEvent(event);
    // 确保关闭主窗口后程序真正退出：避免 WebEngine 残留导致进程在后台不退
    QTimer::singleShot(0, qApp, []() { QCoreApplication::quit(); });
}
