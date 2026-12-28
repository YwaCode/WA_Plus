#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>
#include <qqml.h>

#include "Ywa_MobileComm.h"
#include "Ywa_MobileDebug.h"
#include "Ywa_MobileSettings.h"
#include "Ywa_MobileWaveformItem.h"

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

    // 通信接收数据 -> 调试解析引擎；调试控件命令 -> 通信连接发送
    QObject::connect(&comm, &Ywa_MobileComm::dataReceivedRaw, &debug, &Ywa_MobileDebug::feedData);
    QObject::connect(&debug, &Ywa_MobileDebug::sendRequested, &comm, &Ywa_MobileComm::sendBytes);

    // 设置页「清空本地数据」：清理接收缓存与调试控件配置
    QObject::connect(&settings, &Ywa_MobileSettings::clearRequested, &comm, [&comm]() {
        comm.stopLoopSend();
        comm.clearReceive();
    });
    QObject::connect(&settings, &Ywa_MobileSettings::clearRequested, &debug, &Ywa_MobileDebug::clearControls);

    // 波形绘制控件注册到 QML（Qt Quick 页面内通过 import WaMobile.Items 使用）
    qmlRegisterType<Ywa_MobileWaveformItem>("WaMobile.Items", 1, 0, "WaveformItem");

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("commBridge"), &comm);
    engine.rootContext()->setContextProperty(QStringLiteral("debugBridge"), &debug);
    engine.rootContext()->setContextProperty(QStringLiteral("settingsBridge"), &settings);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
    {
        return -1;
    }
    return app.exec();
}
