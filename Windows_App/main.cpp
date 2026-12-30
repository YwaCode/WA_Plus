#include <QApplication>
#include <QIcon>
#include <QScreen>

#include "ElaApplication.h"
#include "ElaLog.h"
#include "Ywa_FileAssociation.h"
#include "mainwindow.h"
#ifdef Q_OS_WIN
#include <Windows.h>
#endif
int main(int argc, char* argv[])
{
    QGuiApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    // Qt WebEngine 要求：创建 QApplication 之前开启 OpenGL 上下文共享
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
#endif
    QApplication a(argc, argv);
#ifdef YWA_APP_VERSION
    a.setApplicationVersion(QStringLiteral(YWA_APP_VERSION));
#endif
    // 全局默认窗口图标：所有未单独设置图标的窗口统一使用 WA.ico
    a.setWindowIcon(QIcon(QStringLiteral(":/logos/WA.ico")));
    // 为软件生成的 .yb / .ywa 文件注册 WA.ico 图标关联（当前用户注册表）
    Ywa_FileAssociation::registerFileIcons();
    eApp->init();
    MainWindow w;
    w.show();
    return a.exec();
}
