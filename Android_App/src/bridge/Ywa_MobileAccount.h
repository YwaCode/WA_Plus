#ifndef YWA_MOBILEACCOUNT_H
#define YWA_MOBILEACCOUNT_H

#include <QImage>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

/**
 * @brief 安卓端账号桥接：本地多账号注册 / 登录 / 资料 / 头像（支持从系统相册选择）
 * @details 与 Windows 端 Ywa_UserManager 相同的本地多账号语义（随机盐 + 多次 SHA-256 哈希、
 *          “记住登录状态”、昵称 / 个性签名 / 头像），数据目录适配 Android 应用私有目录
 *          （accounts.json + avatars/），不依赖桌面端 ConfigManager 的安装目录路径。
 */
class Ywa_MobileAccount : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool loggedIn READ loggedIn NOTIFY accountChanged)
    Q_PROPERTY(QString username READ username NOTIFY accountChanged)
    Q_PROPERTY(QString nickname READ nickname NOTIFY accountChanged)
    Q_PROPERTY(QString signature READ signature NOTIFY accountChanged)
    Q_PROPERTY(QString avatarPath READ avatarPath NOTIFY accountChanged)
    Q_PROPERTY(QString rememberedAccount READ rememberedAccount NOTIFY accountChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    explicit Ywa_MobileAccount(QObject* parent = nullptr);

    bool loggedIn() const { return _loggedIn; }
    QString username() const { return _username; }
    QString nickname() const { return _nickname; }
    QString signature() const { return _signature; }
    QString avatarPath() const;
    QString rememberedAccount() const { return _rememberedAccount; }
    QString lastError() const { return _lastError; }

    // 注册新账号：要求用户名 2-20 字符、邮箱格式有效、密码 6-64 字符；成功后自动登录
    Q_INVOKABLE bool registerAccount(const QString& username, const QString& email, const QString& password);
    // 登录：account 可为用户名或邮箱；rememberMe 为真时下次启动自动恢复登录状态
    Q_INVOKABLE bool login(const QString& account, const QString& password, bool rememberMe);
    Q_INVOKABLE void logout();
    // 更新昵称与个性签名（需已登录）
    Q_INVOKABLE bool updateProfile(const QString& nickname, const QString& signature);
    // 从系统相册 / 文件选择返回的 URL（file:// 或 Android content://）读取图片并保存为当前账号头像
    Q_INVOKABLE bool setAvatarFromUrl(const QUrl& url);
    // 清空全部本地账号、会话与头像文件（设置页「清空本地数据」会调用）
    Q_INVOKABLE void clearAllData();

Q_SIGNALS:
    void accountChanged();
    void lastErrorChanged();

private:
    struct UserRecord
    {
        QString username;
        QString email;
        QString passwordSalt;
        QString passwordHash;
        QString createdAt;
        QString nickname;
        QString signature;
        QString avatarFileName;
    };

    void load();
    void save() const;
    const UserRecord* findUser(const QString& key) const;
    void applyCurrentFromRecord(const UserRecord& record);
    void clearCurrent();
    void setLastError(const QString& message);
    static QString storageFilePath();
    static QString avatarDir();
    static QString generateSalt();
    static QString hashPassword(const QString& password, const QString& salt);
    static QImage loadImageFromUrl(const QUrl& url);

    QList<UserRecord> _users;
    bool _loggedIn{false};
    QString _rememberedAccount;
    QString _autoLogin;
    QString _username;
    QString _email;
    QString _nickname;
    QString _signature;
    QString _avatarFileName;
    QString _lastError;
};

#endif // YWA_MOBILEACCOUNT_H
