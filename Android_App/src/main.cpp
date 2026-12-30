#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

#include "Ywa_MobileAccount.h"
#include "Ywa_MobileComm.h"
#include "Ywa_MobileDebug.h"
#include "Ywa_MobileMedia.h"
#include "Ywa_MobileSettings.h"
#include "Ywa_MobileSystem.h"
#include "Ywa_MobileWaveformItem.h"
#include "Ywa_UpdateManager.h"

/**
 * @brief 安卓端入口：创建三个桥接对象并注入 QML 上下文
 * @details 数据流：通信桥接收到字节 -> 调试桥接解析引擎 -> 帧信号驱动波形；
 *          调试控件的发送请求 -> 通信桥按当前协议发出。UI 层全部在 QML（resources.qrc 内）。
 */
int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("YwaCode"));
    QCoreApplication::setApplicationName(QStringLiteral("WA+"));

    // 使用 Basic 风格作为底层，界面按 Ela 配色与圆角统一自绘
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    Ywa_MobileComm comm;
    Ywa_MobileDebug debug;
    Ywa_MobileSettings settings;
    Ywa_MobileAccount account;
    Ywa_MobileSystem system;
    Ywa_MobileMedia media;

    // 一键复制与登录状态绑定：账号登录 / 退出时同步给设置桥
    settings.setLoggedIn(account.loggedIn());
    QObject::connect(&account, &Ywa_MobileAccount::accountChanged, &settings, [&account, &settings]() {
        settings.setLoggedIn(account.loggedIn());
    });

    // 实时视频 / 音频接收：通信层原始字节流与 UDP 视频帧包 / 音频包转发给媒体桥（独立线程解码播放）
    QObject::connect(&comm, &Ywa_MobileComm::mediaStreamData, &media, &Ywa_MobileMedia::feedStreamData);
    QObject::connect(&comm, &Ywa_MobileComm::mediaVideoPacket, &media, &Ywa_MobileMedia::feedUdpVideoPacket);
    QObject::connect(&comm, &Ywa_MobileComm::mediaAudioPacket, &media, &Ywa_MobileMedia::feedAudioPacket);
    QObject::connect(&comm, &Ywa_MobileComm::mediaReset, &media, &Ywa_MobileMedia::reset);

    // 通信接收数据 -> 调试解析引擎；调试控件命令 -> 通信连接发送
    QObject::connect(&comm, &Ywa_MobileComm::dataReceivedRaw, &debug, &Ywa_MobileDebug::feedData);
    QObject::connect(&debug, &Ywa_MobileDebug::sendRequested, &comm, &Ywa_MobileComm::sendBytes);
    // 连接断开 / 切换协议时立即释放所有按住的调试控件，防止重发定时器残留到下一次连接
    QObject::connect(&comm, &Ywa_MobileComm::connectedChanged, &debug, [&comm, &debug]() {
        if (!comm.connected())
        {
            debug.releaseAllInputs();
        }
    });

    // 设置页「清空本地数据」：清理接收缓存、调试控件与波形绑定、本地账号与头像
    QObject::connect(&settings, &Ywa_MobileSettings::clearRequested, &comm, [&comm]() {
        comm.stopLoopSend();
        comm.clearReceive();
    });
    QObject::connect(&settings, &Ywa_MobileSettings::clearRequested, &debug, &Ywa_MobileDebug::clearControls);
    QObject::connect(&settings, &Ywa_MobileSettings::clearRequested, &debug, &Ywa_MobileDebug::clearBoundChannels);
    QObject::connect(&settings, &Ywa_MobileSettings::clearRequested, &debug, &Ywa_MobileDebug::resetGamepad);
    QObject::connect(&settings, &Ywa_MobileSettings::clearRequested, &account, &Ywa_MobileAccount::clearAllData);

    // 波形绘制控件通过 QML 模块 WaMobile（QML_NAMED_ELEMENT(WaveformItem)）注册，这里不再手动 qmlRegisterType

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("commBridge"), &comm);
    engine.rootContext()->setContextProperty(QStringLiteral("debugBridge"), &debug);
    engine.rootContext()->setContextProperty(QStringLiteral("settingsBridge"), &settings);
    engine.rootContext()->setContextProperty(QStringLiteral("accountBridge"), &account);
    engine.rootContext()->setContextProperty(QStringLiteral("systemBridge"), &system);
    engine.rootContext()->setContextProperty(QStringLiteral("mediaBridge"), &media);
    // 版本更新桥（GitHub Release 检测 / APK 下载安装），自动检查由 Main.qml 在用户同意隐私政策后触发
    engine.rootContext()->setContextProperty(QStringLiteral("updateBridge"), Ywa_UpdateManager::instance());

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

    // 页面在 CMake 的 qt_add_qml_module 中注册为 WaMobile 模块，从模块加载 Main.qml
    engine.loadFromModule(QStringLiteral("WaMobile"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty())
    {
        return -1;
    }
    return app.exec();
}
