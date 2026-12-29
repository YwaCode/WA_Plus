#ifndef YWA_MOBILESETTINGS_H
#define YWA_MOBILESETTINGS_H

#include <QObject>
#include <QString>

/**
 * @brief 安卓端设置桥接类：深浅主题偏好、版本信息与清空本地数据
 * @details 主题偏好保存在 QSettings（应用私有存储）；清空本地数据时发出 clearRequested，
 *          由 main.cpp 统一清理通信接收缓存与调试控件配置。不依赖界面控件。
 */
class Ywa_MobileSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)

public:
    explicit Ywa_MobileSettings(QObject* parent = nullptr);

    bool darkMode() const { return _darkMode; }
    void setDarkMode(bool dark);
    QString appVersion() const;

    // 清空本地数据：主题偏好 + 调试控件配置 + 接收缓存
    Q_INVOKABLE void clearLocalData();

    // 用户使用手册：读取下位机 C 协议代码模板（key 限白名单），并支持一键复制到系统剪贴板
    Q_INVOKABLE QString manualCode(const QString& key) const;
    Q_INVOKABLE bool copyText(const QString& text);

Q_SIGNALS:
    void darkModeChanged();
    void clearRequested();

private:
    bool _darkMode{false};
};

#endif // YWA_MOBILESETTINGS_H
