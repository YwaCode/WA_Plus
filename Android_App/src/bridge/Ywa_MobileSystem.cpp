#include "Ywa_MobileSystem.h"

#include <QTimer>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>

namespace {

QJniObject androidContext()
{
    return QNativeInterface::QAndroidApplication::context();
}

// 读取屏幕密度（Android dp 缩放系数），用于把系统栏的物理像素换算成 QML 逻辑像素
double androidDensity(const QJniObject& activity)
{
    QJniObject resources = activity.callObjectMethod("getResources", "()Landroid/content/res/Resources;");
    if (!resources.isValid())
    {
        return 1.0;
    }
    QJniObject metrics = resources.callObjectMethod("getDisplayMetrics", "()Landroid/util/DisplayMetrics;");
    if (!metrics.isValid())
    {
        return 1.0;
    }
    const jfloat density = metrics.getField<jfloat>("density");
    return density > 0.01f ? static_cast<double>(density) : 1.0;
}

int androidDimenPx(const QJniObject& activity, const char* name)
{
    QJniObject resources = activity.callObjectMethod("getResources", "()Landroid/content/res/Resources;");
    if (!resources.isValid())
    {
        return 0;
    }
    const jint id = resources.callMethod<jint>(
        "getIdentifier", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I",
        QJniObject::fromString(QString::fromLatin1(name)).object<jstring>(),
        QJniObject::fromString(QStringLiteral("dimen")).object<jstring>(),
        QJniObject::fromString(QStringLiteral("android")).object<jstring>());
    if (id <= 0)
    {
        return 0;
    }
    return resources.callMethod<jint>("getDimensionPixelSize", "(I)I", id);
}

/**
 * @brief 读取系统栏占用高度（物理像素）：优先 WindowInsets.getInsets(systemBars())，
 *        低版本回退旧 API，再兜底 dimen 资源；窗口尚未布局完成时返回 false
 */
bool readSystemBarsPx(const QJniObject& activity, int& topPx, int& bottomPx)
{
    topPx = 0;
    bottomPx = 0;
    QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
    if (window.isValid())
    {
        QJniObject decorView = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
        if (decorView.isValid())
        {
            QJniObject insets = decorView.callObjectMethod("getRootWindowInsets", "()Landroid/view/WindowInsets;");
            if (insets.isValid())
            {
                if (QNativeInterface::QAndroidApplication::sdkVersion() >= 30)
                {
                    const jint systemBars = QJniObject::callStaticMethod<jint>(
                        "android/view/WindowInsets$Type", "systemBars", "()I");
                    QJniObject bars = insets.callObjectMethod(
                        "getInsets", "(I)Landroid/graphics/Insets;", systemBars);
                    if (bars.isValid())
                    {
                        topPx = bars.getField<jint>("top");
                        bottomPx = bars.getField<jint>("bottom");
                        return true;
                    }
                }
                topPx = insets.callMethod<jint>("getSystemWindowInsetTop", "()I");
                bottomPx = insets.callMethod<jint>("getSystemWindowInsetBottom", "()I");
                return true;
            }
        }
    }
    topPx = androidDimenPx(activity, "status_bar_height");
    bottomPx = androidDimenPx(activity, "navigation_bar_height");
    return topPx > 0 || bottomPx > 0;
}

} // namespace
#endif

Ywa_MobileSystem::Ywa_MobileSystem(QObject* parent)
    : QObject(parent)
{
#ifdef Q_OS_ANDROID
    // 窗口还没完成布局前先给一个保守的顶部间距，等 WindowInsets 可用后再刷新为真实值
    _statusBarHeight = 28;
    refresh();
    QTimer::singleShot(250, this, [this]() { refresh(); });
    QTimer::singleShot(800, this, [this]() { refresh(); });
#endif
}

bool Ywa_MobileSystem::isAndroid() const
{
#ifdef Q_OS_ANDROID
    return true;
#else
    return false;
#endif
}

void Ywa_MobileSystem::refresh()
{
#ifdef Q_OS_ANDROID
    const QJniObject activity = androidContext();
    if (!activity.isValid())
    {
        return;
    }
    int topPx = 0;
    int bottomPx = 0;
    if (!readSystemBarsPx(activity, topPx, bottomPx))
    {
        return;
    }
    const double density = androidDensity(activity);
    setInsets(qRound(topPx / density), qRound(bottomPx / density));
#endif
}

void Ywa_MobileSystem::setInsets(int top, int bottom)
{
    top = qMax(0, top);
    bottom = qMax(0, bottom);
    if (top == _statusBarHeight && bottom == _navigationBarHeight)
    {
        return;
    }
    _statusBarHeight = top;
    _navigationBarHeight = bottom;
    Q_EMIT insetsChanged();
}
