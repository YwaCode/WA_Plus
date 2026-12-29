#include "Ywa_ConfigManager.h"

#include <QAbstractSocket>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QSaveFile>
#include <QStringList>

namespace
{
// 配置文件名与“配置文件位置记录”文件名（记录文件位于软件安装目录）
constexpr const char* kConfigFileName = "ywa_config.json";
constexpr const char* kConfigLocationFileName = "ywa_config_location.txt";
// 各类目录最后一级固定的子文件夹名
constexpr const char* kConfigLeaf = "config";
constexpr const char* kImageLeaf = "image";
constexpr const char* kVideoLeaf = "video";
constexpr const char* kModelLeaf = "model";
// 视觉模型目录：保存手势训练模型 / 样本与用户导入的外部视觉模型库
constexpr const char* kVisionLeaf = "vision";
// 旧版本直接放在安装目录的遗留文件名（清空本地记录时一并删除）
constexpr const char* kLegacyConfigFile = "ywa_config.json";
constexpr const char* kLegacyUsersFile = "ywa_users.json";

// 把路径规范化为绝对路径（相对路径按程序目录解析；为空时用 fallback）
QString normalizeDirPath(const QString& path, const QString& appDir, const QString& fallback)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty())
    {
        return QDir::cleanPath(fallback);
    }
    if (QDir::isRelativePath(trimmed))
    {
        return QDir::cleanPath(QDir(appDir).filePath(trimmed));
    }
    return QDir::cleanPath(trimmed);
}

/**
 * @brief 规范化目录路径，并保证最后一级是指定子文件夹名（config / image / video）
 * @details 例如选择 D:/Data 作为图片位置 → D:/Data/image；
 *          若选择的路径本身已以 image 结尾则不再重复追加
 */
QString ensureLeafDirectory(const QString& path, const QString& leaf, const QString& appDir, const QString& fallback)
{
    const QString base = normalizeDirPath(path, appDir, fallback);
    if (base.isEmpty())
    {
        return QDir::cleanPath(fallback);
    }
    if (QString::compare(QFileInfo(base).fileName(), leaf, Qt::CaseInsensitive) == 0)
    {
        return QDir::cleanPath(base);
    }
    return QDir::cleanPath(QDir(base).filePath(leaf));
}

/**
 * @brief 递归迁移目录内容：把 from 下的全部文件/子目录移动到 to（覆盖同名文件）
 * @details 跨盘导致 QFile::rename 失败时退化为复制后删除；失败时 errorMessage 给出原因
 */
bool moveDirectoryContents(const QString& from, const QString& to, QString* errorMessage)
{
    QDir fromDir(from);
    if (!fromDir.exists())
    {
        return true;
    }
    if (!QDir().mkpath(to))
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("无法创建目标目录：%1").arg(to);
        }
        return false;
    }

    const QFileInfoList entries = fromDir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QFileInfo& info : entries)
    {
        const QString srcPath = info.absoluteFilePath();
        const QString dstPath = QDir(to).filePath(info.fileName());

        if (info.isDir() && !info.isSymLink())
        {
            if (!moveDirectoryContents(srcPath, dstPath, errorMessage))
            {
                return false;
            }
            continue;
        }

        // 目标位置已有同名项时先删除，避免迁移失败
        const QFileInfo dstInfo(dstPath);
        if (dstInfo.exists())
        {
            if (dstInfo.isDir())
            {
                if (!QDir(dstPath).removeRecursively())
                {
                    if (errorMessage)
                    {
                        *errorMessage = QStringLiteral("无法覆盖目标目录：%1").arg(dstPath);
                    }
                    return false;
                }
            }
            else if (!QFile::remove(dstPath))
            {
                if (errorMessage)
                {
                    *errorMessage = QStringLiteral("无法覆盖目标文件：%1").arg(dstPath);
                }
                return false;
            }
        }

        if (!QFile::rename(srcPath, dstPath))
        {
            // 跨盘或其他原因无法重命名时，退化为复制后删除源文件
            if (!QFile::copy(srcPath, dstPath))
            {
                if (errorMessage)
                {
                    *errorMessage = QStringLiteral("迁移文件失败：%1").arg(info.fileName());
                }
                return false;
            }
            if (!QFile::remove(srcPath))
            {
                if (errorMessage)
                {
                    *errorMessage = QStringLiteral("清理原文件失败：%1").arg(info.fileName());
                }
                return false;
            }
        }
    }
    return true;
}
} // namespace

Ywa_ConfigManager::Ywa_ConfigManager(QObject* parent)
    : QObject(parent)
{
    // 构造时先给出默认目录，保证实例在 loadOrCreate() 之前被访问时也有合理路径
    const QString baseDir = QDir::cleanPath(QCoreApplication::applicationDirPath());
    _cacheDir = QDir(baseDir).filePath(QString::fromLatin1(kConfigLeaf));
    _imageDir = QDir(baseDir).filePath(QString::fromLatin1(kImageLeaf));
    _videoDir = QDir(baseDir).filePath(QString::fromLatin1(kVideoLeaf));
    _modelDir = QDir(baseDir).filePath(QString::fromLatin1(kModelLeaf));
    _visionDir = QDir(baseDir).filePath(QString::fromLatin1(kVisionLeaf));

    // TCP 客户端 / 服务端地址与 UDP 远程地址默认取本机当前网络 IP，端口沿用各自默认值
    _tcpClientHost = localIpAddress();
    _tcpServerHost = _tcpClientHost;
    _udpRemoteHost = _tcpClientHost;
}

/**
 * @brief 取全局唯一实例
 */
Ywa_ConfigManager* Ywa_ConfigManager::instance()
{
    static Ywa_ConfigManager manager;
    return &manager;
}

QString Ywa_ConfigManager::appDir() const
{
    return QDir::cleanPath(QCoreApplication::applicationDirPath());
}

/**
 * @brief 配置文件完整路径：<缓存目录>/ywa_config.json
 */
QString Ywa_ConfigManager::configFilePath() const
{
    const QString configDir = _cacheDir.isEmpty() ? QDir(appDir()).filePath(QString::fromLatin1(kConfigLeaf)) : _cacheDir;
    return QDir(configDir).filePath(QString::fromLatin1(kConfigFileName));
}

/**
 * @brief 配置文件位置记录：<安装目录>/ywa_config_location.txt
 * @details 当用户把缓存目录（配置文件所在目录）改到其它位置时，下次启动靠这份记录找到配置文件
 */
QString Ywa_ConfigManager::locatorFilePath() const
{
    return QDir(appDir()).filePath(QString::fromLatin1(kConfigLocationFileName));
}

/**
 * @brief 启动自检：定位/迁移配置文件 → 读取已有配置（没有则用默认值）→ 确保目录存在 → 保存
 */
void Ywa_ConfigManager::loadOrCreate()
{
    const QString baseDir = appDir();
    const QString defaultConfigDir = QDir(baseDir).filePath(QString::fromLatin1(kConfigLeaf));
    const QString defaultImage = QDir(baseDir).filePath(QString::fromLatin1(kImageLeaf));
    const QString defaultVideo = QDir(baseDir).filePath(QString::fromLatin1(kVideoLeaf));
    const QString defaultModel = QDir(baseDir).filePath(QString::fromLatin1(kModelLeaf));
    const QString defaultVision = QDir(baseDir).filePath(QString::fromLatin1(kVisionLeaf));

    // 先回到默认值，文件里缺失的字段按默认值处理
    _cacheDir = defaultConfigDir;
    _imageDir = defaultImage;
    _videoDir = defaultVideo;
    _modelDir = defaultModel;
    _visionDir = defaultVision;
    _windowWidth = 1250;
    _windowHeight = 700;
    _themeMode = 0;
    _windowPaintMode = 0;
    _windowDisplayMode = 0;
    _navigationBarDisplayMode = 0;
    _stackSwitchMode = 2;
    _currentPageKey.clear();
    _lastModelSkin.clear();
    _gestureBindings = QJsonArray();

    // 1. 读取配置文件位置记录：缓存目录被改到其它位置时，配置文件也随之移动
    QFile locatorFile(locatorFilePath());
    if (locatorFile.open(QIODevice::ReadOnly))
    {
        const QString locatedFile = QString::fromUtf8(locatorFile.readAll()).trimmed();
        locatorFile.close();
        if (!locatedFile.isEmpty() && QFileInfo::exists(locatedFile))
        {
            const QString locatedDir = QDir::cleanPath(QFileInfo(locatedFile).absolutePath());
            // 仅接受以 config 结尾的目录，保证“缓存目录就是 config 文件夹”的约定
            if (QString::compare(QFileInfo(locatedDir).fileName(), QString::fromLatin1(kConfigLeaf), Qt::CaseInsensitive) == 0)
            {
                _cacheDir = locatedDir;
            }
        }
    }

    // 2. 旧版本配置文件直接位于软件安装目录：自动迁移到 <安装目录>/config 下
    const QString legacyConfigFile = QDir(baseDir).filePath(QString::fromLatin1(kLegacyConfigFile));
    if (QFileInfo::exists(legacyConfigFile) && !QFileInfo::exists(configFilePath()))
    {
        QDir().mkpath(_cacheDir);
        QFile::rename(legacyConfigFile, configFilePath());
    }

    // 3. 读取配置文件（缓存目录以配置文件实际所在位置为准，不再使用旧字段 cacheDir）
    QFile file(configFilePath());
    if (file.exists() && file.open(QIODevice::ReadOnly))
    {
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        file.close();
        if (document.isObject())
        {
            const QJsonObject root = document.object();
            _imageDir = ensureLeafDirectory(root.value(QStringLiteral("imageDir")).toString(),
                                            QString::fromLatin1(kImageLeaf), baseDir, defaultImage);
            _videoDir = ensureLeafDirectory(root.value(QStringLiteral("videoDir")).toString(),
                                            QString::fromLatin1(kVideoLeaf), baseDir, defaultVideo);
            _modelDir = ensureLeafDirectory(root.value(QStringLiteral("modelDir")).toString(),
                                            QString::fromLatin1(kModelLeaf), baseDir, defaultModel);
            _visionDir = ensureLeafDirectory(root.value(QStringLiteral("visionDir")).toString(),
                                             QString::fromLatin1(kVisionLeaf), baseDir, defaultVision);

            const int width = root.value(QStringLiteral("windowWidth")).toInt(1250);
            const int height = root.value(QStringLiteral("windowHeight")).toInt(700);
            if (width > 0 && height > 0)
            {
                _windowWidth = width;
                _windowHeight = height;
            }
            _themeMode = root.value(QStringLiteral("themeMode")).toInt(0);
            _windowPaintMode = qBound(0, root.value(QStringLiteral("windowPaintMode")).toInt(0), 2);
            _windowDisplayMode = qBound(0, root.value(QStringLiteral("windowDisplayMode")).toInt(0), 4);
            _navigationBarDisplayMode = qBound(0, root.value(QStringLiteral("navigationBarDisplayMode")).toInt(0), 3);
            _stackSwitchMode = qBound(0, root.value(QStringLiteral("stackSwitchMode")).toInt(2), 4);
            _currentPageKey = root.value(QStringLiteral("currentPageKey")).toString();
            _lastModelSkin = root.value(QStringLiteral("lastModelSkin")).toString();
            _gestureBindings = root.value(QStringLiteral("gestureBindings")).toArray();
        }
    }

    // 4. 确保各目录存在（首次运行会自动创建 <安装目录>/config、image、video）
    QDir().mkpath(_cacheDir);
    QDir().mkpath(_imageDir);
    QDir().mkpath(_videoDir);
    QDir().mkpath(_modelDir);
    QDir().mkpath(_visionDir);

    // 配置文件不存在时这里会新建；存在但缺少字段时顺带补全写回
    save();
}

/**
 * @brief 保存配置到 <缓存目录>/ywa_config.json，并更新配置文件位置记录
 * @details 采用“读取 - 修改 - 写回”方式，保留配置文件中其它模块写入的字段
 *          （如 Ywa_UserManager 写入的 users / session 账号资料与会话信息）
 */
bool Ywa_ConfigManager::save() const
{
    const QString configPath = configFilePath();

    QJsonObject root;
    // 先读出已有内容，避免覆盖账号资料、登录会话等字段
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

    root.insert(QStringLiteral("windowWidth"), _windowWidth);
    root.insert(QStringLiteral("windowHeight"), _windowHeight);
    root.insert(QStringLiteral("themeMode"), _themeMode);
    root.insert(QStringLiteral("windowPaintMode"), _windowPaintMode);
    root.insert(QStringLiteral("windowDisplayMode"), _windowDisplayMode);
    root.insert(QStringLiteral("navigationBarDisplayMode"), _navigationBarDisplayMode);
    root.insert(QStringLiteral("stackSwitchMode"), _stackSwitchMode);
    root.insert(QStringLiteral("currentPageKey"), _currentPageKey);
    root.insert(QStringLiteral("cacheDir"), _cacheDir);
    root.insert(QStringLiteral("configFile"), configPath);
    root.insert(QStringLiteral("imageDir"), _imageDir);
    root.insert(QStringLiteral("videoDir"), _videoDir);
    root.insert(QStringLiteral("modelDir"), _modelDir);
    root.insert(QStringLiteral("visionDir"), _visionDir);
    root.insert(QStringLiteral("lastModelSkin"), _lastModelSkin);
    root.insert(QStringLiteral("gestureBindings"), _gestureBindings);

    QSaveFile file(configPath);
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    const bool succeeded = file.commit();
    if (succeeded)
    {
        writeConfigLocation();
    }
    return succeeded;
}

/**
 * @brief 把当前配置文件完整路径写入安装目录的位置记录文件，供下次启动查找
 */
bool Ywa_ConfigManager::writeConfigLocation() const
{
    QSaveFile locator(locatorFilePath());
    if (!locator.open(QIODevice::WriteOnly))
    {
        return false;
    }
    locator.write(configFilePath().toUtf8());
    return locator.commit();
}

/**
 * @brief 更改某一存储目录：迁移旧目录内容到目标目录 → 删除原目录 → 更新配置
 * @details targetDir 为已包含最后一级子文件夹的最终目录（由 setXxxDir 自动续接）
 */
bool Ywa_ConfigManager::changeDirectory(QString& member, const QString& targetDir, QString* errorMessage)
{
    const QString target = QDir::cleanPath(targetDir);
    const QString current = QDir::cleanPath(member);

    if (target.isEmpty())
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("新路径不能为空");
        }
        return false;
    }

    if (QString::compare(target, current, Qt::CaseInsensitive) == 0)
    {
        // 路径没有变化
        return true;
    }

    // 防止把旧目录搬进旧目录自身内部（会导致无限递归）
    if (target.startsWith(current + QLatin1Char('/'), Qt::CaseInsensitive))
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("新路径不能位于当前目录内部");
        }
        return false;
    }

    if (!QDir().mkpath(target))
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("无法创建新目录：%1").arg(target);
        }
        return false;
    }

    // 迁移原目录下的全部内容到目标目录
    QString moveError;
    if (!moveDirectoryContents(current, target, &moveError))
    {
        if (errorMessage)
        {
            *errorMessage = moveError;
        }
        return false;
    }

    // 迁移成功后删除原目录（含空子目录）
    const bool oldDirExists = QDir(current).exists();
    const bool oldDirRemoved = !oldDirExists || QDir(current).removeRecursively();

    // 新路径生效并写回配置（缓存目录变更时配置文件会随目录迁移后写在新位置，位置记录同步更新）
    member = target;
    save();
    Q_EMIT pathsChanged();

    if (!oldDirRemoved)
    {
        // 内容已经搬到新路径，只是原目录没删干净：告知调用方但仍以新路径为准
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("文件已迁移到新路径，但原目录未能完全删除：%1").arg(current);
        }
        return false;
    }
    return true;
}

/**
 * @brief 更改缓存目录（配置文件所在目录）：在所选目录下自动续接 config 子文件夹
 */
bool Ywa_ConfigManager::setCacheDir(const QString& selectedDir, QString* errorMessage)
{
    const QString target = ensureLeafDirectory(selectedDir,
                                               QString::fromLatin1(kConfigLeaf),
                                               appDir(),
                                               QDir(appDir()).filePath(QString::fromLatin1(kConfigLeaf)));
    return changeDirectory(_cacheDir, target, errorMessage);
}

/**
 * @brief 更改图片目录：在所选目录下自动续接 image 子文件夹
 */
bool Ywa_ConfigManager::setImageDir(const QString& selectedDir, QString* errorMessage)
{
    const QString target = ensureLeafDirectory(selectedDir,
                                               QString::fromLatin1(kImageLeaf),
                                               appDir(),
                                               QDir(appDir()).filePath(QString::fromLatin1(kImageLeaf)));
    return changeDirectory(_imageDir, target, errorMessage);
}

/**
 * @brief 更改视频目录：在所选目录下自动续接 video 子文件夹
 */
bool Ywa_ConfigManager::setVideoDir(const QString& selectedDir, QString* errorMessage)
{
    const QString target = ensureLeafDirectory(selectedDir,
                                               QString::fromLatin1(kVideoLeaf),
                                               appDir(),
                                               QDir(appDir()).filePath(QString::fromLatin1(kVideoLeaf)));
    return changeDirectory(_videoDir, target, errorMessage);
}

/**
 * @brief 更改 3D 模型目录：在所选目录下自动续接 model 子文件夹，迁移全部模型后删除原目录
 */
bool Ywa_ConfigManager::setModelDir(const QString& selectedDir, QString* errorMessage)
{
    const QString target = ensureLeafDirectory(selectedDir,
                                               QString::fromLatin1(kModelLeaf),
                                               appDir(),
                                               QDir(appDir()).filePath(QString::fromLatin1(kModelLeaf)));
    return changeDirectory(_modelDir, target, errorMessage);
}

/**
 * @brief 更改视觉模型目录：在所选目录下自动续接 vision 子文件夹，迁移全部模型文件后删除原目录
 */
bool Ywa_ConfigManager::setVisionDir(const QString& selectedDir, QString* errorMessage)
{
    const QString target = ensureLeafDirectory(selectedDir,
                                               QString::fromLatin1(kVisionLeaf),
                                               appDir(),
                                               QDir(appDir()).filePath(QString::fromLatin1(kVisionLeaf)));
    return changeDirectory(_visionDir, target, errorMessage);
}

/**
 * @brief 把外部导入的 3D 模型文件复制到模型目录
 * @details 源文件已位于模型目录内时不重复复制；同名文件已存在且内容不同则自动追加序号（name_1.ext）避免覆盖。
 *          返回保存后的文件名（不含路径，配合 modelDir() 解析），失败返回空字符串。
 */
QString Ywa_ConfigManager::saveModelFile(const QString& sourcePath)
{
    const QFileInfo sourceInfo(sourcePath);
    if (!sourceInfo.exists() || !sourceInfo.isFile())
    {
        return {};
    }

    const QString dir = _modelDir.isEmpty()
        ? QDir(appDir()).filePath(QString::fromLatin1(kModelLeaf))
        : _modelDir;
    if (!QDir().mkpath(dir))
    {
        return {};
    }

    const QString cleanSource = QDir::cleanPath(sourceInfo.absoluteFilePath());
    const QString cleanTargetDir = QDir::cleanPath(QDir(dir).absolutePath());

    // 源文件已经在模型目录里：直接复用，不重复复制
    if (QDir(sourceInfo.absolutePath()).absolutePath().compare(cleanTargetDir, Qt::CaseInsensitive) == 0)
    {
        return sourceInfo.fileName();
    }

    const QString suffix = sourceInfo.suffix();
    const QString baseName = sourceInfo.completeBaseName().isEmpty() ? sourceInfo.fileName() : sourceInfo.completeBaseName();
    QString candidate = sourceInfo.fileName();
    int index = 1;
    while (QFileInfo::exists(QDir(cleanTargetDir).filePath(candidate)))
    {
        const QString existingPath = QDir(cleanTargetDir).filePath(candidate);
        // 同名同大小且内容一致时直接复用已有副本，避免反复导入产生大量重复文件
        QFile existingFile(existingPath);
        QFile sourceFile(cleanSource);
        bool sameContent = existingFile.size() == sourceInfo.size()
            && existingFile.open(QIODevice::ReadOnly) && sourceFile.open(QIODevice::ReadOnly);
        if (sameContent)
        {
            sameContent = (existingFile.readAll() == sourceFile.readAll());
        }
        if (sameContent)
        {
            return candidate;
        }

        candidate = suffix.isEmpty() ? QStringLiteral("%1_%2").arg(baseName).arg(index)
                                     : QStringLiteral("%1_%2.%3").arg(baseName).arg(index).arg(suffix);
        ++index;
    }

    const QString targetPath = QDir(cleanTargetDir).filePath(candidate);
    if (!QFile::copy(cleanSource, targetPath))
    {
        return {};
    }
    return candidate;
}

/**
 * @brief 清空全部本地记录
 * @details 删除缓存目录（含配置文件）、图片目录、视频目录、旧版遗留数据文件与位置记录，
 *          随后把路径与基本配置恢复为默认值，并在软件安装目录下重新建立默认的
 *          config / image / video 目录与全新的空配置文本
 */
bool Ywa_ConfigManager::clearLocalData(QString* errorMessage)
{
    const QString installDir = appDir();
    const QString defaultConfigDir = QDir(installDir).filePath(QString::fromLatin1(kConfigLeaf));
    const QString defaultImage = QDir(installDir).filePath(QString::fromLatin1(kImageLeaf));
    const QString defaultVideo = QDir(installDir).filePath(QString::fromLatin1(kVideoLeaf));
    const QString defaultModel = QDir(installDir).filePath(QString::fromLatin1(kModelLeaf));
    const QString defaultVision = QDir(installDir).filePath(QString::fromLatin1(kVisionLeaf));

    QStringList failedDirs;

    auto removeDirectorySafely = [&](const QString& dirPath) {
        const QString clean = QDir::cleanPath(dirPath);
        if (clean.isEmpty())
        {
            return;
        }
        // 安全保护：绝不删除软件安装目录本身与磁盘根目录
        if (QString::compare(clean, installDir, Qt::CaseInsensitive) == 0 || QFileInfo(clean).isRoot())
        {
            return;
        }
        if (QDir(clean).exists() && !QDir(clean).removeRecursively())
        {
            failedDirs.append(clean);
        }
    };

    // 1. 删除当前配置的所有存储目录（config / image / video 及其中的全部文件与子文件夹）
    QStringList directories;
    directories << _cacheDir << _imageDir << _videoDir << _modelDir << _visionDir;
    for (const QString& dir : directories)
    {
        removeDirectorySafely(dir);
    }

    // 2. 删除安装目录下可能遗留的旧版数据文件与位置记录
    QFile::remove(QDir(installDir).filePath(QString::fromLatin1(kLegacyConfigFile)));
    QFile::remove(QDir(installDir).filePath(QString::fromLatin1(kLegacyUsersFile)));
    QFile::remove(locatorFilePath());

    // 3. 恢复默认配置：路径回到软件安装目录下的 config / image / video，界面配置回到初始值
    _cacheDir = defaultConfigDir;
    _imageDir = defaultImage;
    _videoDir = defaultVideo;
    _modelDir = defaultModel;
    _visionDir = defaultVision;
    _lastModelSkin.clear();
    _gestureBindings = QJsonArray();
    _windowWidth = 1250;
    _windowHeight = 700;
    _themeMode = 0;
    _windowPaintMode = 0;
    _windowDisplayMode = 0;
    _navigationBarDisplayMode = 0;
    _stackSwitchMode = 2;
    _currentPageKey.clear();

    QDir().mkpath(_cacheDir);
    QDir().mkpath(_imageDir);
    QDir().mkpath(_videoDir);
    QDir().mkpath(_modelDir);
    QDir().mkpath(_visionDir);
    // 写回全新的默认配置文本（不含账号资料，账号由 Ywa_UserManager::clearAllData 清空后重写）
    save();
    Q_EMIT pathsChanged();

    if (!failedDirs.isEmpty())
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("部分目录未能完全删除：%1").arg(failedDirs.join(QStringLiteral("；")));
        }
        return false;
    }
    return true;
}

/**
 * @brief 一键清空视觉模型数据：只清空视觉模型目录（手势训练模型 / 样本 / 外部模型库文件与配置），不影响其它数据
 */
bool Ywa_ConfigManager::clearModelData(QString* errorMessage)
{
    const QString target = _visionDir.isEmpty()
        ? QDir(appDir()).filePath(QString::fromLatin1(kVisionLeaf))
        : _visionDir;
    const QString clean = QDir::cleanPath(target);
    QStringList failed;

    // 安全保护：绝不删除软件安装目录本身与磁盘根目录，并且只允许清理以 vision 结尾的目录
    const bool safeDir = !clean.isEmpty()
        && QString::compare(clean, appDir(), Qt::CaseInsensitive) != 0
        && !QFileInfo(clean).isRoot()
        && QString::compare(QFileInfo(clean).fileName(), QString::fromLatin1(kVisionLeaf), Qt::CaseInsensitive) == 0;
    if (!safeDir)
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("视觉模型目录无效，无法清空");
        }
        return false;
    }

    if (QDir(clean).exists() && !QDir(clean).removeRecursively())
    {
        failed.append(clean);
    }
    QDir().mkpath(clean);

    if (!failed.isEmpty())
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("部分文件未能删除（可能被占用）：%1").arg(failed.join(QStringLiteral("；")));
        }
        return false;
    }
    Q_EMIT pathsChanged();
    return true;
}

/**
 * @brief 把头像图片保存到图片目录，返回文件名（相对 imageDir，便于目录搬迁后继续使用）
 */
QString Ywa_ConfigManager::saveAvatarImage(const QImage& image, const QString& prefix) const
{
    if (image.isNull())
    {
        return {};
    }

    const QString dir = _imageDir.isEmpty() ? QDir(appDir()).filePath(QString::fromLatin1(kImageLeaf)) : _imageDir;
    if (!QDir().mkpath(dir))
    {
        return {};
    }

    // 前缀只保留字母数字，避免非法文件名字符
    QString safePrefix;
    for (const QChar ch : prefix)
    {
        if (ch.isLetterOrNumber())
        {
            safePrefix.append(ch);
        }
    }
    if (safePrefix.isEmpty())
    {
        safePrefix = QStringLiteral("user");
    }

    const QString fileName = QStringLiteral("avatar_%1_%2.png")
                                 .arg(safePrefix, QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmsszzz")));
    const QString filePath = QDir(dir).filePath(fileName);
    if (!image.save(filePath, "PNG"))
    {
        return {};
    }
    return fileName;
}

void Ywa_ConfigManager::saveWindowSize(const QSize& size)
{
    if (!size.isValid() || size.width() <= 0 || size.height() <= 0)
    {
        return;
    }
    _windowWidth = size.width();
    _windowHeight = size.height();
    save();
}

void Ywa_ConfigManager::saveThemeMode(int themeMode)
{
    if (_themeMode == themeMode)
    {
        return;
    }
    _themeMode = themeMode;
    save();
}

void Ywa_ConfigManager::saveWindowPaintMode(int mode)
{
    mode = qBound(0, mode, 2);
    if (_windowPaintMode == mode)
    {
        return;
    }
    _windowPaintMode = mode;
    save();
}

void Ywa_ConfigManager::saveWindowDisplayMode(int mode)
{
    mode = qBound(0, mode, 4);
    if (_windowDisplayMode == mode)
    {
        return;
    }
    _windowDisplayMode = mode;
    save();
}

void Ywa_ConfigManager::saveNavigationBarDisplayMode(int mode)
{
    mode = qBound(0, mode, 3);
    if (_navigationBarDisplayMode == mode)
    {
        return;
    }
    _navigationBarDisplayMode = mode;
    save();
}

void Ywa_ConfigManager::saveStackSwitchMode(int mode)
{
    mode = qBound(0, mode, 4);
    if (_stackSwitchMode == mode)
    {
        return;
    }
    _stackSwitchMode = mode;
    save();
}

void Ywa_ConfigManager::saveCurrentPageKey(const QString& pageKey)
{
    if (_currentPageKey == pageKey)
    {
        return;
    }
    _currentPageKey = pageKey;
    save();
}

/**
 * @brief 记录最近导入 / 选用的 3D 模型皮肤文件名，下次拖出 3D 控件时默认加载该皮肤
 */
void Ywa_ConfigManager::setLastModelSkin(const QString& fileName)
{
    if (_lastModelSkin == fileName)
    {
        return;
    }
    _lastModelSkin = fileName;
    save();
}

/**
 * @brief 保存手势识别页面的手势绑定列表（写入配置文件 gestureBindings 字段）
 */
void Ywa_ConfigManager::setGestureBindings(const QJsonArray& bindings)
{
    if (_gestureBindings == bindings)
    {
        return;
    }
    _gestureBindings = bindings;
    save();
}

/**
 * @brief 获取本机当前网络 IP（IPv4）
 * @details 遍历已启用且非回环的网卡，跳过链路本地地址（169.254.x.x）；
 *          优先返回以太网 / Wi-Fi 等物理网卡的地址，虚拟网卡（VMware / Hyper-V / WSL / Docker 等）
 *          仅作为备选；取不到任何可用地址时回退到 127.0.0.1
 */
QString Ywa_ConfigManager::localIpAddress()
{
    QString virtualFallback;
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces)
    {
        const QNetworkInterface::InterfaceFlags flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || (flags & QNetworkInterface::IsLoopBack))
        {
            continue;
        }

        // 网卡类型或名称看起来像虚拟网卡时排到后面，优先物理网卡地址
        const QString ifaceName = iface.humanReadableName().toLower();
        const bool looksVirtual = iface.type() == QNetworkInterface::Virtual
            || iface.type() == QNetworkInterface::Loopback
            || iface.type() == QNetworkInterface::Unknown
            || ifaceName.contains(QStringLiteral("virtual"))
            || ifaceName.contains(QStringLiteral("vmware"))
            || ifaceName.contains(QStringLiteral("vethernet"))
            || ifaceName.contains(QStringLiteral("hyper-v"))
            || ifaceName.contains(QStringLiteral("virtualbox"))
            || ifaceName.contains(QStringLiteral("wsl"))
            || ifaceName.contains(QStringLiteral("docker"))
            || ifaceName.contains(QStringLiteral("tap"))
            || ifaceName.contains(QStringLiteral("tun"));

        const QList<QNetworkAddressEntry> entries = iface.addressEntries();
        for (const QNetworkAddressEntry& entry : entries)
        {
            const QHostAddress address = entry.ip();
            if (address.protocol() != QAbstractSocket::IPv4Protocol)
            {
                continue;
            }
            if (address.isLoopback() || address.isLinkLocal())
            {
                continue;
            }
            if (!looksVirtual)
            {
                return address.toString();
            }
            if (virtualFallback.isEmpty())
            {
                virtualFallback = address.toString();
            }
        }
    }
    return virtualFallback.isEmpty() ? QStringLiteral("127.0.0.1") : virtualFallback;
}

/**
 * @brief 更新 TCP 客户端地址与端口并通知所有绑定页面（值未变化时不重复通知）
 */
void Ywa_ConfigManager::setTcpClientEndpoint(const QString& host, int port)
{
    if (_tcpClientHost == host && _tcpClientPort == port)
    {
        return;
    }
    _tcpClientHost = host;
    _tcpClientPort = port;
    Q_EMIT tcpClientEndpointChanged(_tcpClientHost, _tcpClientPort);
}

/**
 * @brief 更新 TCP 服务端地址与端口并通知所有绑定页面（值未变化时不重复通知）
 */
void Ywa_ConfigManager::setTcpServerEndpoint(const QString& host, int port)
{
    if (_tcpServerHost == host && _tcpServerPort == port)
    {
        return;
    }
    _tcpServerHost = host;
    _tcpServerPort = port;
    Q_EMIT tcpServerEndpointChanged(_tcpServerHost, _tcpServerPort);
}

/**
 * @brief 更新 UDP 远程地址 / 远程端口 / 本地端口并通知所有绑定页面（值未变化时不重复通知）
 */
void Ywa_ConfigManager::setUdpEndpoint(const QString& host, int remotePort, int localPort)
{
    if (_udpRemoteHost == host && _udpRemotePort == remotePort && _udpLocalPort == localPort)
    {
        return;
    }
    _udpRemoteHost = host;
    _udpRemotePort = remotePort;
    _udpLocalPort = localPort;
    Q_EMIT udpEndpointChanged(_udpRemoteHost, _udpRemotePort, _udpLocalPort);
}
