#ifndef YWA_PAGESETTINGS_H
#define YWA_PAGESETTINGS_H

#include <QWidget>

class ElaLineEdit;
class ElaPushButton;
class ElaText;
class ElaWindow;
class QButtonGroup;

/**
 * @brief 设置页（导航栏最底部入口）
 * @details 自上而下分为三块居中排版的卡片区域：
 *          1) 外观与交互：调用 Ela 组件（ElaScrollPageArea + ElaRadioButton）提供
 *             主窗口绘制设置（Normal / Pixmap / Movie）、窗口效果（Normal / ElaMica / Mica / Mica-Alt / Acrylic）、
 *             导航栏模式（Minimum / Compact / Maximum / Auto）、堆栈切换模式（None / Popup / Scale / Flip / Blur），
 *             选择后立即生效并写入配置文件，下次启动自动恢复；
 *          2) 存储路径：展示并允许更改“缓存目录 / 图片目录 / 视频目录 / 模型目录 / 视觉模型目录”：
 *             - 缓存目录即配置文件 ywa_config.json 所在目录，以 config 结尾；
 *             - 图片目录以 image 结尾、视频目录以 video 结尾、模型目录以 model 结尾（保存调试界面导入的 3D 模型）；
 *             - 视觉模型目录以 vision 结尾（保存视觉训练模型 / 样本与用户导入的外部视觉模型库）；
 *             - 选择任意文件夹后程序自动在其下续接对应子文件夹，
 *               并调用 Ywa_ConfigManager 把原目录内容迁移到新路径后删除原目录；
 *          3) 数据清理（放在最下方）：
 *             - “清空模型数据”只清空视觉模型目录并重建空目录；
 *             - “清空本地记录”删除全部账号、配置、头像、视频与模型等本地数据并恢复默认路径。
 */
class Ywa_PageSettings : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_PageSettings(QWidget* parent = nullptr);

private:
    enum class DirKind
    {
        Cache,
        Image,
        Video,
        Model,
        Vision
    };

    void initUi();
    void initAppearanceSection(QWidget* column);
    void initStorageSection(QWidget* column);
    void initUpdateSection(QWidget* column);
    void initCleanSection(QWidget* column);
    void syncAppearanceFromConfig();
    void refreshPaths();
    void chooseDirectory(DirKind kind, const QString& title);
    void applyChange(DirKind kind, const QString& newDir);
    void confirmClearLocalData();
    void clearLocalData();
    void confirmClearModelData();
    void clearModelData();

    ElaWindow* _elaWindow{nullptr};
    QButtonGroup* _paintGroup{nullptr};
    QButtonGroup* _displayGroup{nullptr};
    QButtonGroup* _navigationGroup{nullptr};
    QButtonGroup* _stackGroup{nullptr};

    ElaLineEdit* _cacheEdit{nullptr};
    ElaLineEdit* _imageEdit{nullptr};
    ElaLineEdit* _videoEdit{nullptr};
    ElaLineEdit* _modelEdit{nullptr};
    ElaLineEdit* _visionEdit{nullptr};
    ElaText* _updateStatusText{nullptr};
    ElaPushButton* _checkUpdateButton{nullptr};
};

#endif // YWA_PAGESETTINGS_H
