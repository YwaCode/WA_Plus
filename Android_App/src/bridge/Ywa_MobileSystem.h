#ifndef YWA_MOBILESYSTEM_H
#define YWA_MOBILESYSTEM_H

#include <QObject>

/**
 * @brief 安卓系统窗口安全区（状态栏 / 导航栏高度，单位与 QML 一致的逻辑像素 dp）
 * @details Android 15+ 强制 edge-to-edge，页面内容会绘制到状态栏下方；
 *          通过 WindowInsets 读取系统栏真实高度，供 QML 给页面加顶部 / 底部安全间距。
 *          非 Android 平台（桌面冒烟测试）恒为 0。
 */
class Ywa_MobileSystem : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int statusBarHeight READ statusBarHeight NOTIFY insetsChanged)
    Q_PROPERTY(int navigationBarHeight READ navigationBarHeight NOTIFY insetsChanged)
    Q_PROPERTY(bool android READ isAndroid CONSTANT)

public:
    explicit Ywa_MobileSystem(QObject* parent = nullptr);

    int statusBarHeight() const { return _statusBarHeight; }
    int navigationBarHeight() const { return _navigationBarHeight; }
    bool isAndroid() const;

    // 重新读取系统栏高度（窗口完成布局后才拿得到真实 WindowInsets）
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void insetsChanged();

private:
    void setInsets(int top, int bottom);

    int _statusBarHeight{0};
    int _navigationBarHeight{0};
};

#endif // YWA_MOBILESYSTEM_H
