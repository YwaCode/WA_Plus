#ifndef YWA_CONFIGMANAGER_H
#define YWA_CONFIGMANAGER_H

#include <QImage>
#include <QJsonArray>
#include <QObject>
#include <QSize>
#include <QString>

/**
 * @brief 软件配置与存储路径管理类（业务 / 数据层）
 * @details 统一管理配置文本 ywa_config.json 以及各类数据目录：
 *          - 启动时调用 loadOrCreate()：没有配置文件则按默认值新建，有则读取已有配置并补全缺失项；
 *          - 缓存目录即配置文件所在目录（以 config 结尾），配置文件 ywa_config.json 就放在该目录下；
 *          - 图片目录以 image 结尾、视频目录以 video 结尾、3D 模型目录以 model 结尾、视觉模型目录以 vision 结尾；
 *            默认都位于软件安装目录下：
 *            <安装目录>/config、<安装目录>/image、<安装目录>/video、<安装目录>/model、<安装目录>/vision；
 *            （视觉模型目录保存手势训练模型 / 训练样本 / 用户导入的外部视觉模型库及其配置）；
 *          - 更改目录时，用户选择任意父文件夹，程序自动在其后续接 config / image / video / model / vision 子文件夹，
 *            并把原目录下的全部内容迁移到新路径后删除原目录；
 *          - 缓存目录被改到其它位置后，会在安装目录写入配置文件位置记录（ywa_config_location.txt），
 *            下次启动据此找到移动后的配置文件；
 *          - 提供清空全部本地记录（删除账号、配置、图片、视频等并恢复默认路径）的接口；
 *          - 保存窗口尺寸、主题模式、上次所在导航页等基本配置；提供头像保存到图片目录的接口。
 *          不依赖任何界面控件。
 */
class Ywa_ConfigManager : public QObject
{
    Q_OBJECT

public:
    static Ywa_ConfigManager* instance();

    // 启动自检：读取已有配置或新建默认配置文件，并确保 config / image / video / model 目录存在
    void loadOrCreate();

    QString appDir() const;
    // 配置文件完整路径：<缓存目录>/ywa_config.json
    QString configFilePath() const;
    // 配置文件位置记录文件：<安装目录>/ywa_config_location.txt
    QString locatorFilePath() const;

    // 缓存目录（即配置文件所在目录，以 config 结尾）
    QString cacheDir() const { return _cacheDir; }
    QString imageDir() const { return _imageDir; }
    QString videoDir() const { return _videoDir; }
    // 3D 模型目录（以 model 结尾，调试界面导入的 3D 模型文件统一保存在这里）
    QString modelDir() const { return _modelDir; }
    // 视觉模型目录（以 vision 结尾，保存手势训练模型 / 样本 / 用户导入的外部视觉模型库）
    QString visionDir() const { return _visionDir; }

    // 更改存储目录：selectedDir 为用户选择的父文件夹，
    // 程序自动在其下续接 config / image / video / model 子文件夹作为最终目录；
    // 原目录内容迁移到最终目录并删除原目录，成功后写入配置
    // 失败时返回 false，errorMessage 给出原因（文件名等）
    bool setCacheDir(const QString& selectedDir, QString* errorMessage = nullptr);
    bool setImageDir(const QString& selectedDir, QString* errorMessage = nullptr);
    bool setVideoDir(const QString& selectedDir, QString* errorMessage = nullptr);
    bool setModelDir(const QString& selectedDir, QString* errorMessage = nullptr);
    bool setVisionDir(const QString& selectedDir, QString* errorMessage = nullptr);

    // 把外部导入的 3D 模型文件复制到模型目录，返回保存后的文件名（不含路径，基于 modelDir 解析）。
    // 源文件已在模型目录内时直接返回原文件名；同名文件已存在时自动追加序号避免覆盖；失败返回空字符串。
    QString saveModelFile(const QString& sourcePath);

    // 清空全部本地记录：删除缓存目录（含配置文件）、图片目录、视频目录、3D 模型目录、视觉模型目录及旧版遗留数据文件，
    // 并把路径与界面基本配置恢复为默认值（软件安装目录下的 config / image / video / model / vision）
    bool clearLocalData(QString* errorMessage = nullptr);

    // 一键清空视觉模型数据：删除视觉模型目录下的全部内容（手势训练模型 / 样本 / 外部模型库文件与配置）并重建空目录，
    // 不影响账号、配置与其它目录
    bool clearModelData(QString* errorMessage = nullptr);

    // 把头像图片保存到图片目录，返回保存后的文件名（非完整路径）；失败返回空字符串
    QString saveAvatarImage(const QImage& image, const QString& prefix) const;

    // ---------------- 基本配置 ----------------
    QSize windowSize() const { return QSize(_windowWidth, _windowHeight); }
    void saveWindowSize(const QSize& size);

    int themeMode() const { return _themeMode; }
    void saveThemeMode(int themeMode);

    // ---------------- 主窗口外观设置（设置页可选，重启后恢复） ----------------
    // 主窗口绘制模式：0 Normal / 1 Pixmap / 2 Movie（ElaWindowType::PaintMode，默认 Normal）
    int windowPaintMode() const { return _windowPaintMode; }
    void saveWindowPaintMode(int mode);
    // 窗口效果：0 Normal / 1 ElaMica / 2 Mica / 3 MicaAlt / 4 Acrylic（ElaApplicationType::WindowDisplayMode，默认 Normal）
    int windowDisplayMode() const { return _windowDisplayMode; }
    void saveWindowDisplayMode(int mode);
    // 导航栏模式：0 Auto / 1 Minimal / 2 Compact / 3 Maximal（ElaNavigationType::NavigationDisplayMode，默认 Auto）
    int navigationBarDisplayMode() const { return _navigationBarDisplayMode; }
    void saveNavigationBarDisplayMode(int mode);
    // 堆栈切换模式：0 None / 1 Popup / 2 Scale / 3 Flip / 4 Blur（ElaWindowType::StackSwitchMode，默认 Scale）
    int stackSwitchMode() const { return _stackSwitchMode; }
    void saveStackSwitchMode(int mode);

    QString currentPageKey() const { return _currentPageKey; }
    void saveCurrentPageKey(const QString& pageKey);

    // ---------------- 3D 模型皮肤 ----------------
    // 最近导入 / 选用的 3D 模型文件名（不含路径，位于模型目录 modelDir 内；空表示默认飞机模型）
    // 之后新建 / 拖出 3D 控件时默认加载该皮肤
    QString lastModelSkin() const { return _lastModelSkin; }
    void setLastModelSkin(const QString& fileName);

    // ---------------- 手势识别指令绑定 ----------------
    // 手势识别页面添加的手势绑定列表（QJsonArray：每项 {name, fingerCount, command, enabled}），默认空
    // 由手势识别页在添加 / 编辑 / 删除 / 启用切换时写入并持久化，清空本地记录时一并清空
    QJsonArray gestureBindings() const { return _gestureBindings; }
    void setGestureBindings(const QJsonArray& bindings);

    // ---------------- TCP 端点配置 ----------------
    // TCP 客户端 / 服务端当前使用的地址与端口（配置页与视频流页共享，界面间实时同步，不写入配置文件）
    // 获取本机当前网络 IP（IPv4，优先物理网卡；取不到可用地址时回退 127.0.0.1）
    static QString localIpAddress();

    QString tcpClientHost() const { return _tcpClientHost; }
    int tcpClientPort() const { return _tcpClientPort; }
    void setTcpClientEndpoint(const QString& host, int port);

    QString tcpServerHost() const { return _tcpServerHost; }
    int tcpServerPort() const { return _tcpServerPort; }
    void setTcpServerEndpoint(const QString& host, int port);

    // UDP 远程地址 / 远程端口 / 本地端口（配置页与视频流页共享，界面间实时同步，不写入配置文件）
    QString udpRemoteHost() const { return _udpRemoteHost; }
    int udpRemotePort() const { return _udpRemotePort; }
    int udpLocalPort() const { return _udpLocalPort; }
    void setUdpEndpoint(const QString& host, int remotePort, int localPort);

    // 把当前配置写回配置文件（QSaveFile 原子写入）
    bool save() const;

Q_SIGNALS:
    // 任意存储目录变更 / 清空后发出
    void pathsChanged();
    // TCP 客户端 / 服务端的地址或端口发生变化（配置页与视频流页据此保持同步）
    void tcpClientEndpointChanged(const QString& host, int port);
    void tcpServerEndpointChanged(const QString& host, int port);
    // UDP 远程地址 / 远程端口 / 本地端口发生变化（配置页与视频流页据此保持同步）
    void udpEndpointChanged(const QString& host, int remotePort, int localPort);

private:
    explicit Ywa_ConfigManager(QObject* parent = nullptr);

    bool changeDirectory(QString& member, const QString& targetDir, QString* errorMessage);
    bool writeConfigLocation() const;

    // 缓存目录（配置文件所在目录，以 config 结尾）
    QString _cacheDir;
    // 图片目录（以 image 结尾）/ 视频目录（以 video 结尾）/ 3D 模型目录（以 model 结尾）/ 视觉模型目录（以 vision 结尾）
    QString _imageDir;
    QString _videoDir;
    QString _modelDir;
    QString _visionDir;
    int _windowWidth{1250};
    int _windowHeight{700};
    int _themeMode{0};
    int _windowPaintMode{2};
    int _windowDisplayMode{0};
    int _navigationBarDisplayMode{0};
    int _stackSwitchMode{2};
    QString _currentPageKey;
    QString _lastModelSkin;
    QJsonArray _gestureBindings;
    // TCP 客户端 / 服务端当前地址与端口（默认本机 IP + 8080，仅本次运行内共享，不持久化）
    QString _tcpClientHost;
    int _tcpClientPort{8080};
    QString _tcpServerHost;
    int _tcpServerPort{8080};
    // UDP 远程地址 / 远程端口 / 本地端口（默认本机 IP + 1346 / 1347，仅本次运行内共享，不持久化）
    QString _udpRemoteHost;
    int _udpRemotePort{1346};
    int _udpLocalPort{1347};
};

#endif // YWA_CONFIGMANAGER_H
