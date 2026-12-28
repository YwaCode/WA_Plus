#include "Ywa_UserManager.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

#include "Ywa_ConfigManager.h"

namespace
{
// 旧版本独立账号文件名（仅升级时导入一次）
constexpr const char* kLegacyStorageFileName = "ywa_users.json";
// 密码哈希迭代次数，抬高本地暴力破解成本
constexpr int kHashIterations = 2048;
// 用户名与密码长度限制
constexpr int kUsernameMinLength = 2;
constexpr int kUsernameMaxLength = 20;
constexpr int kPasswordMinLength = 6;
constexpr int kPasswordMaxLength = 64;
// 资料长度限制
constexpr int kNicknameMaxLength = 36;
constexpr int kSignatureMaxLength = 80;

// 生成时间字符串（ISO 8601）
QString currentTimeText()
{
    return QDateTime::currentDateTime().toString(Qt::ISODate);
}
} // namespace

Ywa_UserManager::Ywa_UserManager(QObject* parent)
    : QObject(parent)
{
    load();
}

/**
 * @brief 取全局唯一实例（程序运行期间共享登录状态）
 */
Ywa_UserManager* Ywa_UserManager::instance()
{
    static Ywa_UserManager manager;
    return &manager;
}

/**
 * @brief 配置文本路径：程序所在目录的 ywa_config.json（与界面配置共用）
 */
QString Ywa_UserManager::storageFilePath()
{
    return Ywa_ConfigManager::instance()->configFilePath();
}

/**
 * @brief 旧版本独立账号文件路径：程序所在目录的 ywa_users.json（仅升级时导入）
 */
QString Ywa_UserManager::legacyStorageFilePath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QString::fromLatin1(kLegacyStorageFileName));
}

/**
 * @brief 从配置文本加载账号数据与会话状态
 * @details 账号资料、头像文件名、头像路径与登录会话（session）统一保存在 ywa_config.json；
 *          若配置文本里还没有 users 字段，则尝试从旧版 ywa_users.json 导入一次并写入配置文本
 */
void Ywa_UserManager::load()
{
    _users.clear();
    _autoLogin = false;
    _rememberedAccount.clear();

    auto parseUsers = [this](const QJsonObject& root) {
        const QJsonArray userArray = root.value(QStringLiteral("users")).toArray();
        for (const QJsonValue& value : userArray)
        {
            const QJsonObject object = value.toObject();
            UserRecord record;
            record.username = object.value(QStringLiteral("username")).toString();
            record.email = object.value(QStringLiteral("email")).toString();
            record.passwordSalt = object.value(QStringLiteral("salt")).toString();
            record.passwordHash = object.value(QStringLiteral("hash")).toString();
            record.createdAt = object.value(QStringLiteral("createdAt")).toString();
            // 个人资料（旧数据没有这些字段时按默认值补齐）
            record.nickname = object.value(QStringLiteral("nickname")).toString();
            record.signature = object.value(QStringLiteral("signature")).toString();
            record.gender = object.value(QStringLiteral("gender")).toString();
            record.birthday = object.value(QStringLiteral("birthday")).toString();
            record.country = object.value(QStringLiteral("country")).toString();
            record.province = object.value(QStringLiteral("province")).toString();
            record.region = object.value(QStringLiteral("region")).toString();
            record.avatarFileName = object.value(QStringLiteral("avatarFileName")).toString();

            if (record.nickname.isEmpty())
            {
                record.nickname = record.username;
            }
            if (record.gender.isEmpty())
            {
                record.gender = QStringLiteral("保密");
            }
            if (record.country.isEmpty())
            {
                record.country = QStringLiteral("中国");
            }

            if (!record.username.isEmpty() && !record.passwordHash.isEmpty())
            {
                _users.append(record);
            }
        }
    };

    // 1. 优先从统一配置文本 ywa_config.json 读取
    QFile configFile(storageFilePath());
    if (configFile.open(QIODevice::ReadOnly))
    {
        const QJsonDocument document = QJsonDocument::fromJson(configFile.readAll());
        configFile.close();
        if (document.isObject())
        {
            const QJsonObject root = document.object();
            if (root.contains(QStringLiteral("users")))
            {
                parseUsers(root);
                const QJsonObject session = root.value(QStringLiteral("session")).toObject();
                _autoLogin = session.value(QStringLiteral("autoLogin")).toBool(false);
                _rememberedAccount = session.value(QStringLiteral("rememberedAccount")).toString();
                if (_rememberedAccount.isEmpty() && _autoLogin)
                {
                    // 兼容旧写法：顶层 rememberedAccount
                    _rememberedAccount = root.value(QStringLiteral("rememberedAccount")).toString();
                }
                return;
            }
        }
    }

    // 2. 升级兼容：从旧版 ywa_users.json 导入并写入配置文本
    QFile legacyFile(legacyStorageFilePath());
    if (!legacyFile.open(QIODevice::ReadOnly))
    {
        return;
    }
    const QJsonDocument legacyDocument = QJsonDocument::fromJson(legacyFile.readAll());
    legacyFile.close();
    if (!legacyDocument.isObject())
    {
        return;
    }
    const QJsonObject legacyRoot = legacyDocument.object();
    parseUsers(legacyRoot);
    _autoLogin = legacyRoot.value(QStringLiteral("autoLogin")).toBool(false);
    _rememberedAccount = legacyRoot.value(QStringLiteral("rememberedAccount")).toString();
    if (!_users.isEmpty() || _autoLogin || !_rememberedAccount.isEmpty())
    {
        // 导入成功后立即写入统一配置文本（读取-修改-写回，不覆盖界面配置字段）
        save();
    }
}

/**
 * @brief 把账号数据、头像路径与登录会话写回配置文本（QSaveFile 保证原子写入）
 * @details 配置文本中同时包含界面配置字段，这里先读出已有内容再修改 users / session 字段
 */
bool Ywa_UserManager::save() const
{
    const QString configPath = storageFilePath();

    QJsonObject root;
    QFile existingFile(configPath);
    if (existingFile.exists() && existingFile.open(QIODevice::ReadOnly))
    {
        const QJsonDocument existingDocument = QJsonDocument::fromJson(existingFile.readAll());
        existingFile.close();
        if (existingDocument.isObject())
        {
            root = existingDocument.object();
        }
    }

    const QString imageDir = Ywa_ConfigManager::instance()->imageDir();
    QJsonArray userArray;
    for (const UserRecord& record : _users)
    {
        QJsonObject object;
        object.insert(QStringLiteral("username"), record.username);
        object.insert(QStringLiteral("email"), record.email);
        object.insert(QStringLiteral("salt"), record.passwordSalt);
        object.insert(QStringLiteral("hash"), record.passwordHash);
        object.insert(QStringLiteral("createdAt"), record.createdAt);
        object.insert(QStringLiteral("nickname"), record.nickname);
        object.insert(QStringLiteral("signature"), record.signature);
        object.insert(QStringLiteral("gender"), record.gender);
        object.insert(QStringLiteral("birthday"), record.birthday);
        object.insert(QStringLiteral("country"), record.country);
        object.insert(QStringLiteral("province"), record.province);
        object.insert(QStringLiteral("region"), record.region);
        object.insert(QStringLiteral("avatarFileName"), record.avatarFileName);
        // 头像在 image 目录下的完整路径（仅便于查看；实际读取以 avatarFileName + 当前图片目录为准）
        if (!record.avatarFileName.isEmpty())
        {
            object.insert(QStringLiteral("avatarPath"), QDir(imageDir).filePath(record.avatarFileName));
        }
        userArray.append(object);
    }
    root.insert(QStringLiteral("users"), userArray);

    QJsonObject session;
    session.insert(QStringLiteral("autoLogin"), _autoLogin);
    session.insert(QStringLiteral("rememberedAccount"), _rememberedAccount);
    session.insert(QStringLiteral("loggedIn"), _isLoggedIn);
    session.insert(QStringLiteral("currentUser"), _isLoggedIn ? _currentProfile.username : QString());
    root.insert(QStringLiteral("session"), session);

    QSaveFile file(configPath);
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

/**
 * @brief 重新写回配置文本（如图片目录迁移后同步更新账号里的头像完整路径）
 */
bool Ywa_UserManager::refreshStoredPaths()
{
    return save();
}

/**
 * @brief 按用户名或邮箱查找账号（不区分大小写）
 */
const Ywa_UserManager::UserRecord* Ywa_UserManager::findUser(const QString& account) const
{
    const QString key = account.trimmed();
    if (key.isEmpty())
    {
        return nullptr;
    }

    for (const UserRecord& record : _users)
    {
        if (record.username.compare(key, Qt::CaseInsensitive) == 0
            || record.email.compare(key, Qt::CaseInsensitive) == 0)
        {
            return &record;
        }
    }
    return nullptr;
}

/**
 * @brief 把账号记录转换为公开资料结构
 */
Ywa_UserManager::UserProfile Ywa_UserManager::profileFromRecord(const UserRecord& record) const
{
    UserProfile profile;
    profile.username = record.username;
    profile.email = record.email;
    profile.nickname = record.nickname.isEmpty() ? record.username : record.nickname;
    profile.signature = record.signature;
    profile.gender = record.gender.isEmpty() ? QStringLiteral("保密") : record.gender;
    profile.birthday = record.birthday;
    profile.country = record.country.isEmpty() ? QStringLiteral("中国") : record.country;
    profile.province = record.province;
    profile.region = record.region;
    profile.avatarFileName = record.avatarFileName;
    return profile;
}

/**
 * @brief 随机盐：UUID 去掉分隔符
 */
QString Ywa_UserManager::generateSalt()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'));
}

/**
 * @brief 密码加盐哈希：SHA-256 迭代多次后转十六进制文本
 */
QString Ywa_UserManager::hashPassword(const QString& password, const QString& salt)
{
    QByteArray block = (salt + QLatin1Char(':') + password).toUtf8();
    for (int i = 0; i < kHashIterations; ++i)
    {
        block = QCryptographicHash::hash(block, QCryptographicHash::Sha256);
    }
    return QString::fromLatin1(block.toHex());
}

/**
 * @brief 注册新账号：校验用户名 / 邮箱 / 密码，成功后自动登录
 */
bool Ywa_UserManager::registerUser(const QString& username, const QString& email, const QString& password)
{
    _lastError.clear();

    const QString name = username.trimmed();
    const QString mail = email.trimmed();

    if (name.isEmpty())
    {
        _lastError = QStringLiteral("请输入用户名");
        return false;
    }
    if (name.size() < kUsernameMinLength || name.size() > kUsernameMaxLength)
    {
        _lastError = QStringLiteral("用户名长度需为 %1-%2 个字符").arg(kUsernameMinLength).arg(kUsernameMaxLength);
        return false;
    }
    for (const QChar ch : name)
    {
        if (ch.isSpace())
        {
            _lastError = QStringLiteral("用户名不能包含空格");
            return false;
        }
    }

    static const QRegularExpression emailPattern(QStringLiteral(R"(^[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}$)"));
    if (mail.isEmpty())
    {
        _lastError = QStringLiteral("请输入邮箱");
        return false;
    }
    if (!emailPattern.match(mail).hasMatch())
    {
        _lastError = QStringLiteral("邮箱格式不正确");
        return false;
    }

    if (password.size() < kPasswordMinLength)
    {
        _lastError = QStringLiteral("密码长度至少 %1 位").arg(kPasswordMinLength);
        return false;
    }
    if (password.size() > kPasswordMaxLength)
    {
        _lastError = QStringLiteral("密码长度不能超过 %1 位").arg(kPasswordMaxLength);
        return false;
    }

    for (const UserRecord& record : _users)
    {
        if (record.username.compare(name, Qt::CaseInsensitive) == 0)
        {
            _lastError = QStringLiteral("用户名已被注册，请更换一个");
            return false;
        }
        if (record.email.compare(mail, Qt::CaseInsensitive) == 0)
        {
            _lastError = QStringLiteral("该邮箱已被注册，请直接登录或更换邮箱");
            return false;
        }
    }

    UserRecord record;
    record.username = name;
    record.email = mail;
    record.passwordSalt = generateSalt();
    record.passwordHash = hashPassword(password, record.passwordSalt);
    record.createdAt = currentTimeText();
    // 新账号的默认资料
    record.nickname = name;
    record.gender = QStringLiteral("保密");
    record.country = QStringLiteral("中国");
    _users.append(record);

    // 注册成功后直接登录，并保持登录状态：账号信息、资料与头像路径会立即写入配置文本
    _isLoggedIn = true;
    _currentProfile = profileFromRecord(record);
    _autoLogin = true;
    _rememberedAccount = record.username;
    if (!save())
    {
        _lastError = QStringLiteral("账号数据保存失败，请检查程序目录写入权限");
        // 回滚内存中的注册结果，避免界面显示已注册但文件里没有
        _users.removeLast();
        _isLoggedIn = false;
        _currentProfile = UserProfile();
        _autoLogin = false;
        _rememberedAccount.clear();
        return false;
    }

    Q_EMIT loginStateChanged();
    return true;
}

/**
 * @brief 登录：校验账号（用户名或邮箱）与密码
 */
bool Ywa_UserManager::login(const QString& account, const QString& password, bool rememberMe)
{
    _lastError.clear();

    const QString key = account.trimmed();
    if (key.isEmpty())
    {
        _lastError = QStringLiteral("请输入账号");
        return false;
    }
    if (password.isEmpty())
    {
        _lastError = QStringLiteral("请输入密码");
        return false;
    }

    const UserRecord* record = findUser(key);
    if (!record || record->passwordHash != hashPassword(password, record->passwordSalt))
    {
        // 不区分“账号不存在”和“密码错误”，避免泄露账号信息
        _lastError = QStringLiteral("账号或密码错误，请重新输入");
        return false;
    }

    _isLoggedIn = true;
    _currentProfile = profileFromRecord(*record);
    _autoLogin = rememberMe;
    if (rememberMe)
    {
        _rememberedAccount = record->username;
    }
    else
    {
        _rememberedAccount.clear();
    }
    save();

    Q_EMIT loginStateChanged();
    return true;
}

/**
 * @brief 退出登录：清除当前用户与自动登录状态
 */
void Ywa_UserManager::logout()
{
    if (!_isLoggedIn && !_autoLogin && _rememberedAccount.isEmpty())
    {
        return;
    }

    _isLoggedIn = false;
    _currentProfile = UserProfile();
    _autoLogin = false;
    _rememberedAccount.clear();
    save();

    Q_EMIT loginStateChanged();
}

/**
 * @brief 清空全部本地记录：删除所有账号、资料与登录状态，并写回空配置
 */
void Ywa_UserManager::clearAllData()
{
    _users.clear();
    _autoLogin = false;
    _rememberedAccount.clear();
    _isLoggedIn = false;
    _currentProfile = UserProfile();
    _lastError.clear();
    // 账号清空后同步写回配置文本（若配置文本已被删除则按当前配置路径重新写入）
    save();

    Q_EMIT loginStateChanged();
    Q_EMIT profileChanged();
}

/**
 * @brief 更新当前登录用户的资料：校验长度后写入对应账号记录并持久化
 */
bool Ywa_UserManager::updateProfile(const UserProfile& profile)
{
    _lastError.clear();

    if (!_isLoggedIn)
    {
        _lastError = QStringLiteral("当前未登录，无法保存资料");
        return false;
    }

    if (profile.nickname.size() > kNicknameMaxLength)
    {
        _lastError = QStringLiteral("昵称不能超过 %1 个字符").arg(kNicknameMaxLength);
        return false;
    }
    if (profile.signature.size() > kSignatureMaxLength)
    {
        _lastError = QStringLiteral("个性签名不能超过 %1 个字符").arg(kSignatureMaxLength);
        return false;
    }

    // 在账号列表里找到当前登录用户对应的记录
    UserRecord* target = nullptr;
    for (UserRecord& record : _users)
    {
        if (record.username.compare(_currentProfile.username, Qt::CaseInsensitive) == 0)
        {
            target = &record;
            break;
        }
    }
    if (!target)
    {
        _lastError = QStringLiteral("当前账号数据不存在，请重新登录");
        return false;
    }

    const UserRecord backup = *target;
    target->nickname = profile.nickname.trimmed();
    target->signature = profile.signature.trimmed();
    target->gender = profile.gender.trimmed();
    target->birthday = profile.birthday.trimmed();
    target->country = profile.country.trimmed();
    target->province = profile.province.trimmed();
    target->region = profile.region.trimmed();
    target->avatarFileName = profile.avatarFileName.trimmed();

    // 昵称留空时仍回退显示用户名，但记录允许为空
    _currentProfile = profileFromRecord(*target);
    // 记录里的 nickname 可能是空，但 profileFromRecord 会回退成用户名；这里以用户实际输入为准保留空值展示逻辑
    _currentProfile.nickname = target->nickname;

    if (!save())
    {
        *target = backup;
        _currentProfile = profileFromRecord(backup);
        _lastError = QStringLiteral("资料保存失败，请检查程序目录写入权限");
        return false;
    }

    Q_EMIT profileChanged();
    return true;
}

/**
 * @brief 当前头像图片的完整路径（图片目录 + 头像文件名）；未设置头像返回空
 */
QString Ywa_UserManager::avatarFilePath() const
{
    if (_currentProfile.avatarFileName.isEmpty())
    {
        return {};
    }
    const QString dir = Ywa_ConfigManager::instance()->imageDir();
    if (dir.isEmpty())
    {
        return {};
    }
    return QDir(dir).filePath(_currentProfile.avatarFileName);
}

/**
 * @brief 恢复上次“记住登录状态”的账号（启动时调用）
 */
bool Ywa_UserManager::restoreSession()
{
    if (!_autoLogin || _rememberedAccount.isEmpty())
    {
        return false;
    }

    const UserRecord* record = findUser(_rememberedAccount);
    if (!record)
    {
        _autoLogin = false;
        _rememberedAccount.clear();
        return false;
    }

    _isLoggedIn = true;
    _currentProfile = profileFromRecord(*record);
    return true;
}
