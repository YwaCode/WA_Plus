#include "Ywa_MobileSystem.h"

#include <QTimer>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>

namespace {

// android.content.pm.ActivityInfo 屏幕方向常量
constexpr jint SCREEN_ORIENTATION_UNSPECIFIED = -1;
// 仅设置 Activity 窗口方向，不读取任何传感器或传感器列表
constexpr jint SCREEN_ORIENTATION_LANDSCAPE = 0;
constexpr jint SCREEN_ORIENTATION_PORTRAIT = 1;

QJniObject androidContext()
{
    return QNativeInterface::QAndroidApplication::context();
}

/**
 * @brief 请求 Activity 屏幕方向；AndroidManifest 已声明 orientation|screenSize 等 configChanges，
 *        旋转时只触发 Qt 窗口 resize，不会重建 Activity。
 *        View / Activity 的方向与系统栏操作必须在 Android UI 线程执行（Qt 主循环是 qtMainLoopThread），
 *        否则会抛 CalledFromWrongThreadException，故统一经 runOnAndroidMainThread 调度。
 */
void setRequestedOrientation(jint orientation)
{
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([orientation]() {
        const QJniObject activity = androidContext();
        if (activity.isValid())
        {
            activity.callMethod<void>("setRequestedOrientation", "(I)V", orientation);
        }
    });
}

/**
 * @brief 沉浸式全屏：API 30+ 用 WindowInsetsController 隐藏 / 显示系统栏，
 *        低版本回退 decorView.setSystemUiVisibility（IMMERSIVE_STICKY）。
 */
void setImmersive(bool immersive)
{
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([immersive]() {
        const QJniObject activity = androidContext();
        if (!activity.isValid())
        {
            return;
        }
        const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (!window.isValid())
        {
            return;
        }
        if (QNativeInterface::QAndroidApplication::sdkVersion() >= 30)
        {
            const QJniObject controller =
                window.callObjectMethod("getInsetsController", "()Landroid/view/WindowInsetsController;");
            if (controller.isValid())
            {
                const jint systemBars = QJniObject::callStaticMethod<jint>(
                    "android/view/WindowInsets$Type", "systemBars", "()I");
                if (immersive)
                {
                    // WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE = 1
                    controller.callMethod<void>("setSystemBarsBehavior", "(I)V", 1);
                    controller.callMethod<void>("hide", "(I)V", systemBars);
                }
                else
                {
                    controller.callMethod<void>("show", "(I)V", systemBars);
                }
                return;
            }
        }
        const QJniObject decorView = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
        if (decorView.isValid())
        {
            // View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | HIDE_NAVIGATION | FULLSCREEN
            // | LAYOUT_STABLE | LAYOUT_HIDE_NAVIGATION | LAYOUT_FULLSCREEN
            const jint flags = immersive ? 0x00001706 : 0;
            decorView.callMethod<void>("setSystemUiVisibility", "(I)V", flags);
        }
    });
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

/**
 * @brief 读取挖孔屏（刘海 / 打孔）安全区左右物理像素（API 28+ DisplayCutout）。
 *        横屏时挖孔位于屏幕左侧或右侧，全屏手柄 HUD 需要按此避让交互控件。
 */
bool readCutoutPx(const QJniObject& activity, int& leftPx, int& rightPx)
{
    leftPx = 0;
    rightPx = 0;
    if (QNativeInterface::QAndroidApplication::sdkVersion() < 28)
    {
        return false;
    }
    const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
    if (!window.isValid())
    {
        return false;
    }
    const QJniObject decorView = window.callObjectMethod("getDecorView", "()Landroid/view/View;");
    if (!decorView.isValid())
    {
        return false;
    }
    const QJniObject insets = decorView.callObjectMethod("getRootWindowInsets", "()Landroid/view/WindowInsets;");
    if (!insets.isValid())
    {
        return false;
    }
    const QJniObject cutout = insets.callObjectMethod("getDisplayCutout", "()Landroid/view/DisplayCutout;");
    if (!cutout.isValid())
    {
        return true; // 无挖孔：安全区为 0
    }
    leftPx = cutout.callMethod<jint>("getSafeInsetLeft", "()I");
    rightPx = cutout.callMethod<jint>("getSafeInsetRight", "()I");
    return true;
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
    const bool barsOk = readSystemBarsPx(activity, topPx, bottomPx);
    int leftPx = 0;
    int rightPx = 0;
    const bool cutoutOk = readCutoutPx(activity, leftPx, rightPx);
    if (!barsOk && !cutoutOk)
    {
        return;
    }
    const double density = androidDensity(activity);
    setInsets(qRound(topPx / density), qRound(bottomPx / density),
              qRound(leftPx / density), qRound(rightPx / density));
#endif
}

void Ywa_MobileSystem::enterGamepadMode()
{
#ifdef Q_OS_ANDROID
    setImmersive(true);
    setRequestedOrientation(SCREEN_ORIENTATION_LANDSCAPE);
    // 旋转与系统栏隐藏是异步生效的，稍后重新读取安全区
    QTimer::singleShot(300, this, [this]() { refresh(); });
    QTimer::singleShot(900, this, [this]() { refresh(); });
#endif
}

void Ywa_MobileSystem::exitGamepadMode()
{
#ifdef Q_OS_ANDROID
    // 主界面为竖屏布局：显式锁定回竖屏，避免手机平放时 UNSPECIFIED 仍停留在横屏导致布局被压扁
    setRequestedOrientation(SCREEN_ORIENTATION_PORTRAIT);
    setImmersive(false);
    QTimer::singleShot(300, this, [this]() { refresh(); });
    QTimer::singleShot(900, this, [this]() { refresh(); });
#endif
}

void Ywa_MobileSystem::setInsets(int top, int bottom, int left, int right)
{
    top = qMax(0, top);
    bottom = qMax(0, bottom);
    left = qMax(0, left);
    right = qMax(0, right);
    if (top == _statusBarHeight && bottom == _navigationBarHeight
        && left == _cutoutLeft && right == _cutoutRight)
    {
        return;
    }
    _statusBarHeight = top;
    _navigationBarHeight = bottom;
    _cutoutLeft = left;
    _cutoutRight = right;
    Q_EMIT insetsChanged();
}
