#ifndef YWA_UPDATEMANAGER_H
#define YWA_UPDATEMANAGER_H

#include <QObject>
#include <QString>

class QFile;
class QElapsedTimer;
class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

/**
 * @brief 跨平台版本检测与自动更新服务（业务/数据层，不依赖具体界面控件）
 * @details 通过 GitHub Releases API 查询 YwaCode/WA_Plus 最新正式 Release，比较语义化版本号（x.y.z）：
 *          - Windows：下载 Release 中的 Inno Setup 安装包（.exe），以 /SILENT 静默方式启动更新；
 *          - Android：下载 Release 中的签名 APK（.apk），通过 FileProvider 调起系统安装界面；
 *          - UI 层（Ela 设置页 / 安卓 QML）仅连接信号展示弹窗、进度与结果提示。
 */
class Ywa_UpdateManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool checking READ checking NOTIFY checkingChanged)
    Q_PROPERTY(bool downloading READ downloading NOTIFY downloadingChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString releaseNotes READ releaseNotes NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString releaseName READ releaseName NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString assetSizeText READ assetSizeText NOTIFY releaseInfoChanged)
    Q_PROPERTY(QString releasePageUrl READ releasePageUrl NOTIFY releaseInfoChanged)
    Q_PROPERTY(bool canAutoInstall READ canAutoInstall NOTIFY releaseInfoChanged)

public:
    static Ywa_UpdateManager* instance();

    bool checking() const { return _checking; }
    bool downloading() const { return _downloading; }
    int progress() const { return _progress; }
    QString latestVersion() const { return _latestVersion; }
    QString releaseNotes() const { return _releaseNotes; }
    QString releaseName() const { return _releaseName; }
    QString statusText() const { return _statusText; }
    QString assetSizeText() const;
    QString releasePageUrl() const;
    bool canAutoInstall() const { return !_downloadUrl.isEmpty(); }

    QString currentVersion() const;
    static bool isNewerVersion(const QString& candidate, const QString& current);

    // 手动检查（设置页点击「检查更新」）：有更新发 updateAvailable，无更新或失败发 checkFinished
    Q_INVOKABLE void checkNow();
    // 静默自动检查（启动后延迟调用）：仅在发现未忽略的新版本时发 updateAvailable
    Q_INVOKABLE void checkAutomatically();
    // 下载更新包并在下载完成后启动安装流程
    Q_INVOKABLE void downloadAndInstall();
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void ignoreCurrentVersion();

Q_SIGNALS:
    void checkingChanged();
    void downloadingChanged();
    void progressChanged();
    void releaseInfoChanged();
    void statusTextChanged();

    void updateAvailable();
    void checkFinished(bool hasUpdate, const QString& message);
    void downloadFinished(bool success, const QString& message);

private:
    explicit Ywa_UpdateManager(QObject* parent = nullptr);
    ~Ywa_UpdateManager() override;

    void startCheck(bool manual);
    void setChecking(bool checking);
    void setDownloading(bool downloading);
    void setStatusText(const QString& text);
    void setProgress(int value);
    QNetworkRequest buildRequest(const QString& url) const;
    void finishDownloadCleanup();
    void installPackageFile(const QString& filePath);

    QNetworkAccessManager* _network{nullptr};
    QNetworkReply* _checkReply{nullptr};
    QNetworkReply* _downloadReply{nullptr};
    QFile* _downloadFile{nullptr};
    QString _partialFilePath;
    QElapsedTimer* _progressTimer{nullptr};

    bool _checking{false};
    bool _downloading{false};
    bool _manualCheck{false};
    int _progress{0};

    QString _latestVersion;
    QString _releaseNotes;
    QString _releaseName;
    QString _downloadUrl;
    QString _assetName;
    QString _releasePageUrl;
    QString _statusText;
    qint64 _assetSize{0};
    QString _autoPromptedTag;
};

#endif // YWA_UPDATEMANAGER_H
