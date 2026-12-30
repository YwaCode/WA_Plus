#include "Ywa_UpdateManager.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVector>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

namespace
{
const QString kLatestApiUrl = QStringLiteral("https://api.github.com/repos/YwaCode/WA_Plus/releases/latest");
const QString kDefaultReleasePage = QStringLiteral("https://github.com/YwaCode/WA_Plus/releases/latest");

QVector<int> parseVersionParts(const QString& version)
{
    QString clean = version.trimmed();
    if (clean.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
    {
        clean = clean.mid(1);
    }
    QVector<int> parts;
    const QStringList segments = clean.split(QLatin1Char('.'));
    for (const QString& seg : segments)
    {
        const QString digits = seg.split(QRegularExpression(QStringLiteral("[^0-9]"))).value(0);
        parts.append(digits.isEmpty() ? 0 : digits.toInt());
    }
    return parts;
}
} // namespace

Ywa_UpdateManager* Ywa_UpdateManager::instance()
{
    static Ywa_UpdateManager* s_instance = new Ywa_UpdateManager();
    return s_instance;
}

Ywa_UpdateManager::Ywa_UpdateManager(QObject* parent)
    : QObject(parent)
    , _network(new QNetworkAccessManager(this))
    , _progressTimer(new QElapsedTimer())
{
    _progressTimer->start();
    // 桌面端遵循系统代理设置，避免部分网络环境下直连 GitHub 失败
    QNetworkProxyFactory::setUseSystemConfiguration(true);
}

Ywa_UpdateManager::~Ywa_UpdateManager()
{
    cancelDownload();
}

QString Ywa_UpdateManager::currentVersion() const
{
#ifdef YWA_APP_VERSION
    return QStringLiteral(YWA_APP_VERSION);
#else
    return QStringLiteral("1.0.0");
#endif
}

bool Ywa_UpdateManager::isNewerVersion(const QString& candidate, const QString& current)
{
    const QVector<int> remote = parseVersionParts(candidate);
    const QVector<int> local = parseVersionParts(current);
    const int count = qMax(remote.size(), local.size());
    for (int i = 0; i < count; ++i)
    {
        const int r = i < remote.size() ? remote.at(i) : 0;
        const int l = i < local.size() ? local.at(i) : 0;
        if (r != l)
        {
            return r > l;
        }
    }
    return false;
}

QString Ywa_UpdateManager::assetSizeText() const
{
    if (_assetSize <= 0)
    {
        return QStringLiteral("未知");
    }
    return QStringLiteral("%1 MB").arg(QString::number(_assetSize / 1024.0 / 1024.0, 'f', 1));
}

QString Ywa_UpdateManager::releasePageUrl() const
{
    return _releasePageUrl.isEmpty() ? kDefaultReleasePage : _releasePageUrl;
}

void Ywa_UpdateManager::setChecking(bool checking)
{
    if (_checking != checking)
    {
        _checking = checking;
        emit checkingChanged();
    }
}

void Ywa_UpdateManager::setDownloading(bool downloading)
{
    if (_downloading != downloading)
    {
        _downloading = downloading;
        emit downloadingChanged();
    }
}

void Ywa_UpdateManager::setStatusText(const QString& text)
{
    if (_statusText != text)
    {
        _statusText = text;
        emit statusTextChanged();
    }
}

void Ywa_UpdateManager::setProgress(int value)
{
    value = qBound(0, value, 100);
    if (_progress != value)
    {
        _progress = value;
        emit progressChanged();
    }
}

QNetworkRequest Ywa_UpdateManager::buildRequest(const QString& url) const
{
    QNetworkRequest request{QUrl(url)};
    request.setRawHeader("User-Agent", "WAPlus-Updater");
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(30000);
    return request;
}

void Ywa_UpdateManager::checkNow()
{
    startCheck(true);
}

void Ywa_UpdateManager::checkAutomatically()
{
    startCheck(false);
}

void Ywa_UpdateManager::startCheck(bool manual)
{
    if (_checking || _downloading)
    {
        return;
    }
    _manualCheck = manual;
    setChecking(true);
    if (manual)
    {
        setStatusText(QStringLiteral("正在检查更新…"));
    }

    _checkReply = _network->get(buildRequest(kLatestApiUrl));
    connect(_checkReply, &QNetworkReply::finished, this, [this]() {
        QNetworkReply* reply = _checkReply;
        _checkReply = nullptr;
        setChecking(false);
        if (!reply)
        {
            return;
        }
        reply->deleteLater();

        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError)
        {
            const QString errMsg = statusCode == 404
                ? QStringLiteral("GitHub 上暂未找到已发布的 Release 版本")
                : QStringLiteral("检查更新失败：无法连接 GitHub（%1）").arg(reply->errorString());
            setStatusText(errMsg);
            if (_manualCheck)
            {
                emit checkFinished(false, errMsg);
            }
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(body);
        if (!doc.isObject())
        {
            const QString errMsg = QStringLiteral("检查更新失败：服务器返回数据无法解析");
            setStatusText(errMsg);
            if (_manualCheck)
            {
                emit checkFinished(false, errMsg);
            }
            return;
        }

        const QJsonObject obj = doc.object();
        QString tag = obj.value(QStringLiteral("tag_name")).toString().trimmed();
        QString ver = tag;
        if (ver.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        {
            ver = ver.mid(1);
        }

        QString pickedUrl;
        QString pickedName;
        qint64 pickedSize = 0;
        const QJsonArray assets = obj.value(QStringLiteral("assets")).toArray();
        for (const QJsonValue& v : assets)
        {
            const QJsonObject asset = v.toObject();
            const QString name = asset.value(QStringLiteral("name")).toString();
#ifdef Q_OS_ANDROID
            const bool matched = name.endsWith(QStringLiteral(".apk"), Qt::CaseInsensitive);
#else
            const bool matched = name.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive);
#endif
            if (!matched)
            {
                continue;
            }
            // 优先选择包含架构 / Setup 标识的主安装包，否则取第一个匹配资产
            if (pickedName.isEmpty()
#ifdef Q_OS_ANDROID
                || name.contains(QStringLiteral("arm64"), Qt::CaseInsensitive)
#else
                || name.contains(QStringLiteral("Setup"), Qt::CaseInsensitive)
#endif
                )
            {
                pickedUrl = asset.value(QStringLiteral("browser_download_url")).toString();
                pickedName = name;
                pickedSize = static_cast<qint64>(asset.value(QStringLiteral("size")).toDouble());
            }
        }

        _releasePageUrl = obj.value(QStringLiteral("html_url")).toString();
        _releaseName = obj.value(QStringLiteral("name")).toString();
        _releaseNotes = obj.value(QStringLiteral("body")).toString().trimmed();
        if (_releaseNotes.isEmpty())
        {
            _releaseNotes = QStringLiteral("本版本为常规迭代更新，建议升级到最新版本以获得最佳体验。");
        }
        _downloadUrl = pickedUrl;
        _assetName = pickedName;
        _assetSize = pickedSize;
        emit releaseInfoChanged();

        if (isNewerVersion(ver, currentVersion()))
        {
            _latestVersion = ver;
            emit releaseInfoChanged();
            setStatusText(QStringLiteral("发现新版本 v%1").arg(ver));

            const QSettings settings(QStringLiteral("YwaCode"), QStringLiteral("WAPlus"));
            const QString ignoredVersion = settings.value(QStringLiteral("update/ignoredVersion")).toString();
            if (_manualCheck)
            {
                emit updateAvailable();
            }
            else if (ignoredVersion != ver && _autoPromptedTag != tag)
            {
                _autoPromptedTag = tag;
                emit updateAvailable();
            }
        }
        else
        {
            _latestVersion = ver;
            emit releaseInfoChanged();
            const QString okMsg = QStringLiteral("当前已是最新版本（v%1）").arg(currentVersion());
            setStatusText(okMsg);
            if (_manualCheck)
            {
                emit checkFinished(true, okMsg);
            }
        }
    });
}

void Ywa_UpdateManager::downloadAndInstall()
{
    if (_downloading)
    {
        return;
    }
    if (_downloadUrl.isEmpty())
    {
        QDesktopServices::openUrl(QUrl(releasePageUrl()));
        return;
    }

    QString dirPath;
#ifdef Q_OS_ANDROID
    // 下载到应用私有 files 目录下 updates/，与 qtprovider_paths.xml 的 files-path 对应
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject filesDirObj = context.callObjectMethod("getFilesDir", "()Ljava/io/File;");
    const QString filesDir = filesDirObj.callObjectMethod("getAbsolutePath", "()Ljava/lang/String;").toString();
    dirPath = QDir(filesDir).filePath(QStringLiteral("updates"));
    // 清理非当前目标的历史更新包，保留当前版本缓存以便权限开启后直接复用
    const QDir updateDir(dirPath);
    const QString targetApkName = QFileInfo(_assetName).fileName();
    for (const QFileInfo& old : updateDir.entryInfoList(QStringList() << QStringLiteral("*.apk"), QDir::Files))
    {
        if (old.fileName() != targetApkName)
        {
            QFile::remove(old.absoluteFilePath());
        }
    }
#else
    dirPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                  .filePath(QStringLiteral("WAPlusUpdate"));
#endif
    QDir dir;
    if (!dir.mkpath(dirPath))
    {
        emit downloadFinished(false, QStringLiteral("无法创建更新包临时目录，请前往下载页手动下载"));
        return;
    }

    // 仅保留纯文件名，防止路径拼接风险
    const QString safeName = QFileInfo(_assetName).fileName();
    const QString filePath = QDir(dirPath).filePath(safeName);

    // 若本地已有大小与 Release 完全一致的安装包（例如开启安装权限后返回重试），直接安装无需重复下载
    if (_assetSize > 0 && QFileInfo(filePath).size() == _assetSize)
    {
        qInfo().noquote() << QStringLiteral("[YwaUpdate] Reuse cached package: %1").arg(filePath);
        installPackageFile(filePath);
        return;
    }

    QFile::remove(filePath);

    auto* file = new QFile(filePath, this);
    if (!file->open(QIODevice::WriteOnly))
    {
        file->deleteLater();
        emit downloadFinished(false, QStringLiteral("没有写入安装包的权限，请前往下载页手动下载"));
        return;
    }

    _downloadFile = file;
    _partialFilePath = filePath;
    setProgress(0);
    setDownloading(true);
    setStatusText(QStringLiteral("正在下载更新包…"));

    _downloadReply = _network->get(buildRequest(_downloadUrl));

    connect(_downloadReply, &QNetworkReply::readyRead, this, [this]() {
        if (!_downloadReply || !_downloadFile)
        {
            return;
        }
        const QByteArray data = _downloadReply->readAll();
        if (!data.isEmpty() && _downloadFile->write(data) != data.size())
        {
            cancelDownload();
            emit downloadFinished(false, QStringLiteral("磁盘空间不足或写入失败，下载已中止"));
        }
    });

    connect(_downloadReply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (total > 0)
        {
            setProgress(static_cast<int>(received * 100 / total));
            // 进度文本每 200ms 刷新一次，避免界面高频重绘
            if (_progressTimer->elapsed() >= 200)
            {
                _progressTimer->restart();
                setStatusText(QStringLiteral("正在下载更新包：%1%（%2 / %3 MB）")
                                  .arg(_progress)
                                  .arg(QString::number(received / 1024.0 / 1024.0, 'f', 1))
                                  .arg(QString::number(total / 1024.0 / 1024.0, 'f', 1)));
            }
        }
        else
        {
            setStatusText(QStringLiteral("正在下载更新包：已下载 %1 MB")
                              .arg(QString::number(received / 1024.0 / 1024.0, 'f', 1)));
        }
    });

    connect(_downloadReply, &QNetworkReply::finished, this, [this]() {
        QNetworkReply* reply = _downloadReply;
        const QString savedPath = _partialFilePath;
        const bool writeOk = _downloadFile ? (_downloadFile->error() == QFileDevice::NoError) : false;
        const QNetworkReply::NetworkError netErr = reply ? reply->error() : QNetworkReply::UnknownNetworkError;
        const QString netErrStr = reply ? reply->errorString() : QString();
        const int httpCode = reply ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
        finishDownloadCleanup();
        _partialFilePath.clear();

        if (netErr != QNetworkReply::NoError || httpCode >= 400 || !writeOk)
        {
            QFile::remove(savedPath);
            const QString errMsg = QStringLiteral("更新包下载失败：网络中断或服务器异常，可稍后重试或前往下载页");
            setStatusText(QStringLiteral("更新包下载失败（%1）").arg(netErr != QNetworkReply::NoError ? netErrStr : QString::number(httpCode)));
            emit downloadFinished(false, errMsg);
            return;
        }

        const qint64 fileSize = QFileInfo(savedPath).size();
        if (!QFileInfo::exists(savedPath) || fileSize <= 0)
        {
            QFile::remove(savedPath);
            emit downloadFinished(false, QStringLiteral("下载的安装包无效，请前往下载页重试"));
            return;
        }

        setProgress(100);

#ifdef Q_OS_ANDROID
        setStatusText(QStringLiteral("安装包已下载，正在准备安装…"));
        qInfo().noquote() << QStringLiteral("[YwaUpdate] APK downloaded: %1 (%2 bytes), launching installer on next loop")
                                 .arg(savedPath).arg(fileSize);
        // 放到下一轮事件循环执行：让界面先完成 100% 进度刷新，避免阻塞在 finished 回调中
        QTimer::singleShot(0, this, [this, savedPath]() {
            installPackageFile(savedPath);
        });
#else
        installPackageFile(savedPath);
#endif
    });
}

void Ywa_UpdateManager::installPackageFile(const QString& filePath)
{
#ifdef Q_OS_ANDROID
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    const QJniObject pathJni = QJniObject::fromString(filePath);
    const jint installResult = QJniObject::callStaticMethod<jint>(
        "org/qtproject/qt/android/YwaPackageInstaller",
        "installApk",
        "(Landroid/content/Context;Ljava/lang/String;)I",
        context.object<jobject>(),
        pathJni.object<jstring>());
    qInfo().noquote() << QStringLiteral("[YwaUpdate] installApk returned %1").arg(installResult);
    if (installResult == 1)
    {
        setStatusText(QStringLiteral("安装包已下载，等待系统安装确认"));
        emit downloadFinished(true, QStringLiteral("已调起系统安装界面，请点击「安装」完成覆盖更新"));
    }
    else if (installResult == 2)
    {
        setStatusText(QStringLiteral("请开启「允许安装未知来源应用」权限"));
        emit downloadFinished(true, QStringLiteral("已打开系统权限设置页，请允许安装未知来源应用后，再点击「立即更新」"));
    }
    else
    {
        setStatusText(QStringLiteral("无法调起系统安装器"));
        emit downloadFinished(false, QStringLiteral("无法启动系统安装器，请点击「前往下载页」使用浏览器下载安装"));
    }
#else
    // Inno Setup 支持 /SILENT 静默安装（显示安装进度条）与 /CLOSEAPPLICATIONS 自动关闭占用程序
    const bool started = QProcess::startDetached(
        filePath, QStringList() << QStringLiteral("/SILENT") << QStringLiteral("/NORESTART")
                                << QStringLiteral("/CLOSEAPPLICATIONS"));
    if (started)
    {
        setStatusText(QStringLiteral("已启动安装程序，软件即将退出以完成更新"));
        emit downloadFinished(true, QStringLiteral("安装程序已启动，软件将自动退出并完成升级"));
        QTimer::singleShot(1200, qApp, &QCoreApplication::quit);
    }
    else
    {
        QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
        setStatusText(QStringLiteral("已下载完成，请手动运行安装包"));
        emit downloadFinished(true, QStringLiteral("安装包已下载到临时目录，请手动运行完成安装"));
    }
#endif
}

void Ywa_UpdateManager::finishDownloadCleanup()
{
    QNetworkReply* reply = _downloadReply;
    _downloadReply = nullptr;
    if (reply)
    {
        reply->disconnect(this);
        reply->deleteLater();
    }

    if (_downloadFile)
    {
        if (_downloadFile->isOpen())
        {
            _downloadFile->close();
        }
        QFile* file = _downloadFile;
        _downloadFile = nullptr;
        file->deleteLater();
    }

    setDownloading(false);
}

void Ywa_UpdateManager::cancelDownload()
{
    if (!_downloadReply && !_downloading)
    {
        return;
    }
    const QString partial = _partialFilePath;
    QNetworkReply* reply = _downloadReply;
    _downloadReply = nullptr;
    if (reply)
    {
        reply->abort();
        reply->disconnect(this);
        reply->deleteLater();
    }
    finishDownloadCleanup();
    _partialFilePath.clear();
    if (!partial.isEmpty())
    {
        QFile::remove(partial);
    }
    setProgress(0);
    setStatusText(QStringLiteral("已取消下载"));
    emit downloadFinished(false, QStringLiteral("已取消本次更新下载"));
}

void Ywa_UpdateManager::ignoreCurrentVersion()
{
    if (_latestVersion.isEmpty())
    {
        return;
    }
    QSettings settings(QStringLiteral("YwaCode"), QStringLiteral("WAPlus"));
    settings.setValue(QStringLiteral("update/ignoredVersion"), _latestVersion);
    setStatusText(QStringLiteral("已忽略 v%1，可在设置中手动检查更新").arg(_latestVersion));
}
