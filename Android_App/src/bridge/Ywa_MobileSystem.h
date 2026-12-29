#ifndef YWA_MOBILESYSTEM_H
#define YWA_MOBILESYSTEM_H

#include <QObject>

/**
 * @brief 安卓系统窗口安全区（状态栏 / 导航栏高度，单位与 QML 一致的逻辑像素 dp）
 * @details Android 15+ 强制 edge-to-edge，页面内容会绘制到状态栏下方；
 *          通过 WindowInsets 读取系统栏真实高度与挖孔安全区（横屏时左右避让刘海 / 挖孔），
 *          供 QML 给页面加安全间距；手柄全屏横屏界面通过 enter/exitGamepadMode 请求屏幕方向与沉浸式全屏。
 *          非 Android 平台（桌面冒烟测试）恒为 0、方向接口为空实现。
 */
class Ywa_MobileSystem : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int statusBarHeight READ statusBarHeight NOTIFY insetsChanged)
    Q_PROPERTY(int navigationBarHeight READ navigationBarHeight NOTIFY insetsChanged)
    Q_PROPERTY(int cutoutLeft READ cutoutLeft NOTIFY insetsChanged)
    Q_PROPERTY(int cutoutRight READ cutoutRight NOTIFY insetsChanged)
    Q_PROPERTY(bool android READ isAndroid CONSTANT)

public:
    explicit Ywa_MobileSystem(QObject* parent = nullptr);

    int statusBarHeight() const { return _statusBarHeight; }
    int navigationBarHeight() const { return _navigationBarHeight; }
    int cutoutLeft() const { return _cutoutLeft; }
    int cutoutRight() const { return _cutoutRight; }
    bool isAndroid() const;

    // 重新读取系统栏高度与挖孔安全区（窗口完成布局后才拿得到真实 WindowInsets）
    Q_INVOKABLE void refresh();

    // 手柄全屏横屏界面：请求固定横屏显示方向 + 隐藏系统栏（沉浸式），退出时恢复跟随系统方向与系统栏
    Q_INVOKABLE void enterGamepadMode();
    Q_INVOKABLE void exitGamepadMode();

Q_SIGNALS:
    void insetsChanged();

private:
    void setInsets(int top, int bottom, int left, int right);

    int _statusBarHeight{0};
    int _navigationBarHeight{0};
    int _cutoutLeft{0};
    int _cutoutRight{0};
};

#endif // YWA_MOBILESYSTEM_H
