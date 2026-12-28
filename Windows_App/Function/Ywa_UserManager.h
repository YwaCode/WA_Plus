#ifndef YWA_USERMANAGER_H
#define YWA_USERMANAGER_H

#include <QList>
#include <QObject>
#include <QString>

/**
 * @brief 用户账号管理类（业务 / 数据层）
 * @details 负责账号注册、登录校验、退出登录、个人资料（昵称 / 个签 / 性别 / 生日 /
 *          国家 / 省份 / 地区 / 头像文件名）、“保持登录状态”与本地持久化；
 *          不依赖任何界面控件，只通过 loginStateChanged / profileChanged 信号通知变化。
 *          账号数据写入程序所在目录的 ywa_config.json（与界面配置共用同一份配置文本，
 *          包含账号、加盐密码哈希、资料、头像文件名与头像完整路径、登录会话）；
 *          密码不保存明文，只保存随机盐 + 多次 SHA-256 哈希。
 */
class Ywa_UserManager : public QObject
{
    Q_OBJECT

public:
    // 用户公开资料（不含密码信息）；username / email 由账号本身决定，不随资料编辑改变
    struct UserProfile
    {
        QString username;
        QString email;
        QString nickname;       // 昵称
        QString signature;      // 个性签名（可为空）
        QString gender;         // 性别：保密 / 男 / 女
        QString birthday;       // 生日：yyyy-MM-dd，可为空
        QString country;        // 国家
        QString province;       // 省份
        QString region;         // 地区（城市）
        QString avatarFileName; // 头像图片文件名（保存在配置管理器的图片目录下）
    };

    static Ywa_UserManager* instance();

    // 注册新账号：成功返回 true 并自动登录；失败原因可通过 lastError() 获取
    bool registerUser(const QString& username, const QString& email, const QString& password);
    // 登录：account 可以是用户名或邮箱；rememberMe 为 true 时下次启动自动恢复登录状态
    bool login(const QString& account, const QString& password, bool rememberMe);
    // 退出登录：清除当前登录用户与自动登录状态
    void logout();
    // 清空全部本地记录：删除所有账号、资料与登录状态（供设置页“清空本地记录”调用）
    void clearAllData();

    bool isLoggedIn() const { return _isLoggedIn; }
    QString currentUsername() const { return _currentProfile.username; }
    QString currentEmail() const { return _currentProfile.email; }
    QString lastError() const { return _lastError; }

    // 当前登录用户的资料
    UserProfile currentProfile() const { return _currentProfile; }
    // 更新当前登录用户的资料并持久化；成功返回 true，失败原因见 lastError()
    bool updateProfile(const UserProfile& profile);
    // 当前头像图片的完整路径；未设置头像时返回空字符串
    QString avatarFilePath() const;

    // 恢复“记住登录状态”的会话（程序启动时调用）
    bool restoreSession();
    // 上次勾选“记住登录状态”的账号（用户名），用于登录框回填
    QString rememberedAccount() const { return _rememberedAccount; }
    // 重新写回配置文本（例如图片目录变更后同步更新账号的头像完整路径）
    bool refreshStoredPaths();

Q_SIGNALS:
    void loginStateChanged();
    void profileChanged();

private:
    struct UserRecord
    {
        QString username;
        QString email;
        QString passwordSalt;
        QString passwordHash;
        QString createdAt;
        // 个人资料
        QString nickname;
        QString signature;
        QString gender;
        QString birthday;
        QString country;
        QString province;
        QString region;
        QString avatarFileName;
    };

    explicit Ywa_UserManager(QObject* parent = nullptr);

    void load();
    bool save() const;
    const UserRecord* findUser(const QString& account) const;
    UserProfile profileFromRecord(const UserRecord& record) const;
    static QString hashPassword(const QString& password, const QString& salt);
    static QString generateSalt();
    // 配置文本路径（程序目录 ywa_config.json，与界面配置共用同一份配置文本）
    static QString storageFilePath();
    // 旧版本使用的独立账号文件（程序目录 ywa_users.json），仅用于升级时导入一次
    static QString legacyStorageFilePath();

    QList<UserRecord> _users;
    bool _autoLogin{false};
    QString _rememberedAccount;
    bool _isLoggedIn{false};
    UserProfile _currentProfile;
    QString _lastError;
};

#endif // YWA_USERMANAGER_H
