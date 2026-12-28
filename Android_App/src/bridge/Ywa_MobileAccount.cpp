#include "Ywa_MobileAccount.h"

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRect>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

namespace
{
constexpr int kHashIterations = 2048;
constexpr int kUsernameMinLength = 2;
constexpr int kUsernameMaxLength = 20;
constexpr int kPasswordMinLength = 6;
constexpr int kPasswordMaxLength = 64;
constexpr int kNicknameMaxLength = 36;
constexpr int kSignatureMaxLength = 80;
constexpr int kAvatarSize = 256;

QString currentTimeText()
{
    return QDateTime::currentDateTime().toString(Qt::ISODate);
}
} // namespace

Ywa_MobileAccount::Ywa_MobileAccount(QObject* parent)
    : QObject(parent)
{
    load();
}

QString Ywa_MobileAccount::avatarPath() const
{
    if (!_loggedIn || _avatarFileName.isEmpty())
    {
        return QString();
    }
    const QString fullPath = QDir(avatarDir()).filePath(_avatarFileName);
    if (!QFileInfo::exists(fullPath))
    {
        return QString();
    }
    return QUrl::fromLocalFile(fullPath).toString();
}

QString Ywa_MobileAccount::storageFilePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("accounts.json"));
}

QString Ywa_MobileAccount::avatarDir()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("avatars"));
}

QString Ywa_MobileAccount::generateSalt()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'));
}

/**
 * @brief 与桌面端一致的加盐哈希：SHA-256 迭代 2048 次后转十六进制
 */
QString Ywa_MobileAccount::hashPassword(const QString& password, const QString& salt)
{
    QByteArray block = (salt + QLatin1Char(':') + password).toUtf8();
    for (int i = 0; i < kHashIterations; ++i)
    {
        block = QCryptographicHash::hash(block, QCryptographicHash::Sha256);
    }
    return QString::fromLatin1(block.toHex());
}

void Ywa_MobileAccount::setLastError(const QString& message)
{
    if (_lastError == message)
    {
        return;
    }
    _lastError = message;
    Q_EMIT lastErrorChanged();
}

const Ywa_MobileAccount::UserRecord* Ywa_MobileAccount::findUser(const QString& key) const
{
    const QString trimmed = key.trimmed();
    if (trimmed.isEmpty())
    {
        return nullptr;
    }
    for (const UserRecord& record : _users)
    {
        if (record.username.compare(trimmed, Qt::CaseInsensitive) == 0
            || record.email.compare(trimmed, Qt::CaseInsensitive) == 0)
        {
            return &record;
        }
    }
    return nullptr;
}

void Ywa_MobileAccount::applyCurrentFromRecord(const UserRecord& record)
{
    _username = record.username;
    _email = record.email;
    _nickname = record.nickname.isEmpty() ? record.username : record.nickname;
    _signature = record.signature;
    _avatarFileName = record.avatarFileName;
}

void Ywa_MobileAccount::clearCurrent()
{
    _username.clear();
    _email.clear();
    _nickname.clear();
    _signature.clear();
    _avatarFileName.clear();
}

/**
 * @brief 读取 accounts.json：账号列表、记住的账号与自动登录会话
 */
void Ywa_MobileAccount::load()
{
    QFile file(storageFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
    {
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isObject())
    {
        return;
    }
    const QJsonObject root = document.object();
    _rememberedAccount = root.value(QStringLiteral("rememberedAccount")).toString();
    _autoLogin = root.value(QStringLiteral("autoLogin")).toString();
    _users.clear();

    const QJsonArray array = root.value(QStringLiteral("users")).toArray();
    for (const QJsonValue& value : array)
    {
        if (!value.isObject())
        {
            continue;
        }
        const QJsonObject object = value.toObject();
        UserRecord record;
        record.username = object.value(QStringLiteral("username")).toString();
        record.email = object.value(QStringLiteral("email")).toString();
        record.passwordSalt = object.value(QStringLiteral("passwordSalt")).toString();
        record.passwordHash = object.value(QStringLiteral("passwordHash")).toString();
        record.createdAt = object.value(QStringLiteral("createdAt")).toString();
        record.nickname = object.value(QStringLiteral("nickname")).toString();
        record.signature = object.value(QStringLiteral("signature")).toString();
        record.avatarFileName = object.value(QStringLiteral("avatarFileName")).toString();
        if (!record.username.isEmpty())
        {
            _users.append(record);
        }
    }

    // 恢复“记住登录状态”的会话
    if (!_autoLogin.isEmpty())
    {
        const UserRecord* record = findUser(_autoLogin);
        if (record && record->username == _autoLogin)
        {
            _loggedIn = true;
            applyCurrentFromRecord(*record);
        }
        else
        {
            _autoLogin.clear();
        }
    }
}

/**
 * @brief 原子写入 accounts.json
 */
void Ywa_MobileAccount::save() const
{
    const QString path = storageFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QJsonArray usersArray;
    for (const UserRecord& record : _users)
    {
        QJsonObject object;
        object.insert(QStringLiteral("username"), record.username);
        object.insert(QStringLiteral("email"), record.email);
        object.insert(QStringLiteral("passwordSalt"), record.passwordSalt);
        object.insert(QStringLiteral("passwordHash"), record.passwordHash);
        object.insert(QStringLiteral("createdAt"), record.createdAt);
        object.insert(QStringLiteral("nickname"), record.nickname);
        object.insert(QStringLiteral("signature"), record.signature);
        object.insert(QStringLiteral("avatarFileName"), record.avatarFileName);
        usersArray.append(object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("rememberedAccount"), _rememberedAccount);
    root.insert(QStringLiteral("autoLogin"), _autoLogin);
    root.insert(QStringLiteral("users"), usersArray);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

/**
 * @brief 注册新账号：校验用户名 / 邮箱 / 密码，成功后自动登录
 */
bool Ywa_MobileAccount::registerAccount(const QString& username, const QString& email, const QString& password)
{
    setLastError(QString());
    const QString name = username.trimmed();
    const QString mail = email.trimmed();

    if (name.isEmpty())
    {
        setLastError(QStringLiteral("请输入用户名"));
        return false;
    }
    if (name.size() < kUsernameMinLength || name.size() > kUsernameMaxLength)
    {
        setLastError(QStringLiteral("用户名长度需为 %1-%2 个字符").arg(kUsernameMinLength).arg(kUsernameMaxLength));
        return false;
    }
    if (mail.isEmpty() || !mail.contains(QLatin1Char('@')) || !mail.contains(QLatin1Char('.')))
    {
        setLastError(QStringLiteral("请输入有效的邮箱地址"));
        return false;
    }
    if (password.size() < kPasswordMinLength || password.size() > kPasswordMaxLength)
    {
        setLastError(QStringLiteral("密码长度需为 %1-%2 个字符").arg(kPasswordMinLength).arg(kPasswordMaxLength));
        return false;
    }
    for (const UserRecord& record : _users)
    {
        if (record.username.compare(name, Qt::CaseInsensitive) == 0)
        {
            setLastError(QStringLiteral("用户名已存在"));
            return false;
        }
        if (record.email.compare(mail, Qt::CaseInsensitive) == 0)
        {
            setLastError(QStringLiteral("该邮箱已被注册"));
            return false;
        }
    }

    UserRecord record;
    record.username = name;
    record.email = mail;
    record.passwordSalt = generateSalt();
    record.passwordHash = hashPassword(password, record.passwordSalt);
    record.createdAt = currentTimeText();
    record.nickname = name;
    _users.append(record);

    _loggedIn = true;
    _autoLogin = name;
    _rememberedAccount = name;
    applyCurrentFromRecord(record);
    save();
    Q_EMIT accountChanged();
    return true;
}

bool Ywa_MobileAccount::login(const QString& account, const QString& password, bool rememberMe)
{
    setLastError(QString());
    if (account.trimmed().isEmpty() || password.isEmpty())
    {
        setLastError(QStringLiteral("请输入账号和密码"));
        return false;
    }
    const UserRecord* record = findUser(account);
    if (!record || record->passwordHash != hashPassword(password, record->passwordSalt))
    {
        setLastError(QStringLiteral("账号或密码错误"));
        return false;
    }

    _loggedIn = true;
    _autoLogin = rememberMe ? record->username : QString();
    _rememberedAccount = rememberMe ? record->username : QString();
    applyCurrentFromRecord(*record);
    save();
    Q_EMIT accountChanged();
    return true;
}

void Ywa_MobileAccount::logout()
{
    _loggedIn = false;
    _autoLogin.clear();
    clearCurrent();
    save();
    Q_EMIT accountChanged();
}

bool Ywa_MobileAccount::updateProfile(const QString& nickname, const QString& signature)
{
    setLastError(QString());
    if (!_loggedIn)
    {
        setLastError(QStringLiteral("请先登录"));
        return false;
    }
    const QString nick = nickname.trimmed();
    const QString sign = signature.trimmed();
    if (nick.size() > kNicknameMaxLength)
    {
        setLastError(QStringLiteral("昵称最多 %1 个字符").arg(kNicknameMaxLength));
        return false;
    }
    if (sign.size() > kSignatureMaxLength)
    {
        setLastError(QStringLiteral("个性签名最多 %1 个字符").arg(kSignatureMaxLength));
        return false;
    }
    for (UserRecord& record : _users)
    {
        if (record.username == _username)
        {
            record.nickname = nick.isEmpty() ? record.username : nick;
            record.signature = sign;
            _nickname = record.nickname;
            _signature = record.signature;
            save();
            Q_EMIT accountChanged();
            return true;
        }
    }
    setLastError(QStringLiteral("当前账号不存在"));
    return false;
}

/**
 * @brief 从本地相册 / 文件读取图片（支持 Android content:// 与本地文件路径），居中裁切为方形并保存头像
 */
bool Ywa_MobileAccount::setAvatarFromUrl(const QUrl& url)
{
    setLastError(QString());
    if (!_loggedIn)
    {
        setLastError(QStringLiteral("请先登录后再设置头像"));
        return false;
    }
    const QImage image = loadImageFromUrl(url);
    if (image.isNull())
    {
        setLastError(QStringLiteral("无法读取所选图片"));
        return false;
    }

    // 居中裁切为正方形再缩放到 256x256，保证头像不变形
    const int side = qMin(image.width(), image.height());
    const QRect cropRect((image.width() - side) / 2, (image.height() - side) / 2, side, side);
    const QImage avatar = image.copy(cropRect).scaled(kAvatarSize, kAvatarSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    QDir().mkpath(avatarDir());
    QString safeName = _username;
    safeName.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")), QStringLiteral("_"));
    const QString newFileName = QStringLiteral("avatar_%1_%2.png")
                                    .arg(safeName)
                                    .arg(QDateTime::currentMSecsSinceEpoch());
    const QString newPath = QDir(avatarDir()).filePath(newFileName);
    if (!avatar.save(newPath, "PNG"))
    {
        setLastError(QStringLiteral("头像保存失败"));
        return false;
    }

    // 删除旧头像文件并更新账号记录
    const QString oldFileName = _avatarFileName;
    for (UserRecord& record : _users)
    {
        if (record.username == _username)
        {
            record.avatarFileName = newFileName;
            if (!oldFileName.isEmpty() && oldFileName != newFileName)
            {
                const QString oldPath = QDir(avatarDir()).filePath(oldFileName);
                if (QFileInfo::exists(oldPath))
                {
                    QFile::remove(oldPath);
                }
            }
            break;
        }
    }
    _avatarFileName = newFileName;
    save();
    Q_EMIT accountChanged();
    return true;
}

void Ywa_MobileAccount::clearAllData()
{
    _users.clear();
    _loggedIn = false;
    _rememberedAccount.clear();
    _autoLogin.clear();
    clearCurrent();
    setLastError(QString());

    const QString storage = storageFilePath();
    if (QFileInfo::exists(storage))
    {
        QFile::remove(storage);
    }
    QDir avatars(avatarDir());
    if (avatars.exists())
    {
        const QStringList files = avatars.entryList(QDir::Files);
        for (const QString& fileName : files)
        {
            avatars.remove(fileName);
        }
    }
    Q_EMIT accountChanged();
}

/**
 * @brief 读取图片：file:// 本地文件直接读取；Android content:// 通过 ContentResolver 读取字节
 */
QImage Ywa_MobileAccount::loadImageFromUrl(const QUrl& url)
{
    if (url.isLocalFile())
    {
        QImage image(url.toLocalFile());
        if (!image.isNull())
        {
            return image;
        }
    }

#ifdef Q_OS_ANDROID
    const QString text = url.toString();
    if (text.startsWith(QLatin1String("content://")))
    {
        QJniObject context = QNativeInterface::QAndroidApplication::context();
        if (context.isValid())
        {
            QJniObject resolver = context.callObjectMethod("getContentResolver", "()Landroid/content/ContentResolver;");
            QJniObject uriString = QJniObject::fromString(text);
            QJniObject uri = QJniObject::callStaticObjectMethod(
                "android.net.Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;", uriString.object());
            QJniObject stream = resolver.callObjectMethod(
                "openInputStream", "(Landroid/net/Uri;)Ljava/io/InputStream;", uri.object());
            if (stream.isValid())
            {
                QJniEnvironment jni;
                JNIEnv* env = jni.jniEnv();
                if (env != nullptr)
                {
                    jclass inputClass = env->FindClass("java/io/InputStream");
                    if (inputClass != nullptr)
                    {
                        jmethodID readMethod = env->GetMethodID(inputClass, "read", "([B)I");
                        jbyteArray buffer = env->NewByteArray(8192);
                        if (readMethod != nullptr && buffer != nullptr)
                        {
                            QByteArray data;
                            while (true)
                            {
                                const jint count = env->CallIntMethod(stream.object(), readMethod, buffer);
                                if (count <= 0)
                                {
                                    break;
                                }
                                jbyte* bytes = env->GetByteArrayElements(buffer, nullptr);
                                if (bytes != nullptr)
                                {
                                    data.append(reinterpret_cast<const char*>(bytes), static_cast<qsizetype>(count));
                                    env->ReleaseByteArrayElements(buffer, bytes, JNI_ABORT);
                                }
                            }
                            if (!data.isEmpty())
                            {
                                QImage image;
                                if (image.loadFromData(data) && !image.isNull())
                                {
                                    env->DeleteLocalRef(buffer);
                                    env->DeleteLocalRef(inputClass);
                                    return image;
                                }
                            }
                        }
                        if (buffer != nullptr)
                        {
                            env->DeleteLocalRef(buffer);
                        }
                        env->DeleteLocalRef(inputClass);
                    }
                }
            }
        }
    }
#endif

    return QImage();
}
