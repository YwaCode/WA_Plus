#ifndef YWA_MOBILESETTINGS_H
#define YWA_MOBILESETTINGS_H

#include <QObject>
#include <QString>

/**
 * @brief 安卓端设置桥接类：深浅主题偏好、隐私政策同意状态、版本信息与清空本地数据
 * @details 主题偏好与隐私政策同意版本保存在 QSettings（应用私有存储）；清空本地数据时发出 clearRequested，
 *          由 main.cpp 统一清理通信接收缓存与调试控件配置。不依赖界面控件。
 *          剪贴板仅提供「写入」能力（Android 走 JNI 直接 setPrimaryClip），不调用任何读取剪贴板接口。
 */
class Ywa_MobileSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)
    Q_PROPERTY(bool privacyAccepted READ privacyAccepted NOTIFY privacyAcceptedChanged)
    // 当前登录状态（由 main.cpp 与 Ywa_MobileAccount 同步）：一键复制需先登录
    Q_PROPERTY(bool loggedIn READ loggedIn WRITE setLoggedIn NOTIFY loggedInChanged)
    Q_PROPERTY(QString privacyPolicyUrl READ privacyPolicyUrl CONSTANT)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)

public:
    explicit Ywa_MobileSettings(QObject* parent = nullptr);

    bool darkMode() const { return _darkMode; }
    void setDarkMode(bool dark);
    bool privacyAccepted() const;
    bool loggedIn() const { return _loggedIn; }
    void setLoggedIn(bool loggedIn);
    QString privacyPolicyUrl() const;
    QString appVersion() const;

    // 用户点击隐私政策弹窗「同意并继续」后记录同意状态（按政策版本）
    Q_INVOKABLE void acceptPrivacy();

    // 清空本地数据：主题偏好 + 调试控件配置 + 接收缓存 + 隐私政策同意状态
    Q_INVOKABLE void clearLocalData();

    // 用户使用手册：读取下位机 C 协议代码模板（key 限白名单），并支持一键复制到系统剪贴板（仅写入）
    Q_INVOKABLE QString manualCode(const QString& key) const;
    // 一键复制：需同时满足「已同意隐私政策」且「已登录」，只写不读
    Q_INVOKABLE bool copyText(const QString& text);

Q_SIGNALS:
    void darkModeChanged();
    void privacyAcceptedChanged();
    void loggedInChanged();
    void clearRequested();

private:
    bool _darkMode{false};
    bool _privacyAccepted{false};
    bool _loggedIn{false};
};

#endif // YWA_MOBILESETTINGS_H
