#ifndef YWA_DATASETMAKER_H
#define YWA_DATASETMAKER_H

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class ElaComboBox;
class ElaContentDialog;
class ElaLineEdit;
class ElaPushButton;
class ElaSpinBox;
class ElaText;
class ElaTreeView;
class QEvent;
class QModelIndex;
class QProcess;
class QResizeEvent;
class QStandardItem;
class QStandardItemModel;
class QWheelEvent;

/**
 * @brief 图片标注画布：显示当前图片，左键拖动绘制 YOLO 目标框，拖动已有框可移动，拖动 8 个手柄可改变框大小，右键 / Delete 删除
 * @details 所有框使用归一化坐标（x, y, w, h ∈ [0,1]，左上角原点）保存；
 *          鼠标滚轮以光标为中心放大 / 缩小图片（1x~12x），放大后按住鼠标中键或 Alt+左键拖动可平移图片，
 *          左键拖动画框、点击/拖动已有框可选中或移动，选中框的四角与四边中点共 8 个白色手柄可拖动缩放（悬停变色光标提示）；
 *          右键框可改类别 / 删除，右键空白可重置缩放。
 */
class Ywa_AnnotationCanvas : public QWidget
{
    Q_OBJECT

public:
    struct Box
    {
        int classId{0};
        QRectF norm; // x, y, w, h（归一化，左上角原点）
    };

    explicit Ywa_AnnotationCanvas(QWidget* parent = nullptr);

    void setClasses(const QStringList& classNames);
    void setCurrentClassId(int classId);
    void setImage(const QImage& image, const QString& imageName = QString());
    void setAnnotations(const QVector<Box>& boxes);
    QVector<Box> annotations() const { return _boxes; }
    int selectedIndex() const { return _selected; }
    void removeSelected();
    void clearAnnotations();
    bool hasImage() const { return !_image.isNull(); }

Q_SIGNALS:
    // 标注框新增 / 移动 / 删除 / 改类别后发出
    void annotationsChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    enum ResizeHandle
    {
        HandleNone = -1,
        HandleTopLeft = 0,
        HandleTop,
        HandleTopRight,
        HandleRight,
        HandleBottomRight,
        HandleBottom,
        HandleBottomLeft,
        HandleLeft
    };

    QRectF baseImageRect() const;
    QRectF imageRect() const;
    QRectF normToPixel(const QRectF& norm) const;
    QRectF pixelToNorm(const QRectF& pixels) const;
    int boxAt(const QPointF& pos) const;
    QPointF handlePoint(const QRectF& pixelRect, int handle) const;
    int handleAt(int boxIndex, const QPointF& pos) const;
    Qt::CursorShape cursorForHandle(int handle) const;
    void applyResize(const QPointF& pos);
    void updateHoverCursor(const QPointF& pos);
    void clampPan();
    void resetView();

    QImage _image;
    QString _imageName;
    QStringList _classes;
    QVector<Box> _boxes;
    int _selected{-1};
    int _currentClass{-1};
    bool _drawing{false};
    bool _moving{false};
    bool _moveChanged{false};
    // 拖动选中框手柄缩放
    bool _resizing{false};
    int _resizeHandle{HandleNone};
    bool _resizeChanged{false};
    QPointF _resizeStartPos;
    QRectF _resizeStartNorm;
    QPointF _drawStart;
    QRectF _drawCurrent;
    QPointF _moveStartPos;
    QRectF _moveStartNorm;
    // 缩放 / 平移：_zoom 相对适应窗口尺寸的倍数，_pan 为相对居中位置的像素偏移
    double _zoom{1.0};
    QPointF _pan;
    bool _panning{false};
    QPointF _panStartMouse;
    QPointF _panStartOffset;
};

/**
 * @brief 数据集制作页（“yolo模型训练”页的标签页之一）
 * @details 左侧：本地文件夹树（只列出包含图片的目录与图片文件），点击图片在工作区打开；
 *          右侧：类别选择 / 新增类别、删除选中框、标注画布（拖动画框 / 移动 / 右键或 Delete 删除）；
 *          每张图片的标注自动保存为 YOLO 格式 txt；打开文件夹后若检测到视频文件（mp4/avi/mov 等），
 *          顶部工具栏会出现“视频转图片集”按钮，可按自定义张数均匀抽帧到自选文件夹并自动打开该文件夹继续标注；
 *          点击“生成数据集”让用户选择保存位置并导出本软件专属的
 *          .ywa 加密数据集文件（内部为 YOLO 结构：images/train、labels/train、data.yaml），并发出 datasetReady 通知训练页。
 */
class Ywa_DatasetMaker : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_DatasetMaker(QWidget* parent = nullptr);
    ~Ywa_DatasetMaker() override;

Q_SIGNALS:
    // 数据集生成完成：datasetPath 为生成的 .ywa 加密数据集文件路径（也兼容传普通数据集目录）
    void datasetReady(const QString& datasetPath);

protected:
    // 辅助标注进行中拦截进度弹窗的关闭事件（不允许用户中途关掉）
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void initUi();
    void openFolder();
    void setRootFolder(const QString& dir);
    void buildTree();
    void addDirectoryItems(QStandardItem* parent, const QString& dirPath);
    void onTreeClicked(const QModelIndex& index);
    void loadImage(const QString& imagePath);
    void saveCurrentAnnotation();
    void addClass();
    void refreshClassUi();
    void saveClasses();
    void generateDataset();
    // 辅助标注：用当前已标注图片快速训练一个辅助模型，自动标注剩余的未标注图片
    void assistLabel();
    void refreshAssistButton();
    void refreshVideoButton();
    void convertVideoToFrames();
    void startVideoProcess(const QString& videoPath, const QString& outDir, int count);
    QString pythonExecutable() const;
    QString workerScriptPath() const;
    QString labelPathForImage(const QString& imagePath) const;
    void loadAnnotation(const QString& imagePath, QVector<Ywa_AnnotationCanvas::Box>& boxes);
    QString lastRootFile() const;

    ElaPushButton* _openButton{nullptr};
    ElaPushButton* _videoButton{nullptr};
    ElaPushButton* _assistButton{nullptr};
    ElaPushButton* _generateButton{nullptr};
    ElaComboBox* _classBox{nullptr};
    ElaLineEdit* _classEdit{nullptr};
    ElaPushButton* _addClassButton{nullptr};
    ElaPushButton* _deleteBoxButton{nullptr};
    ElaTreeView* _treeView{nullptr};
    QStandardItemModel* _treeModel{nullptr};
    Ywa_AnnotationCanvas* _canvas{nullptr};

    QString _rootDir;
    QStringList _classNames;
    QStringList _imageFiles;
    QStringList _videoFiles;
    QString _currentImagePath;
    QProcess* _videoProcess{nullptr};
    bool _videoConverting{false};
    // 辅助标注后台进程与进度弹窗
    QProcess* _assistProcess{nullptr};
    bool _assistRunning{false};
    QByteArray _assistBuffer;
    QString _assistTempDir;
    ElaContentDialog* _assistDialog{nullptr};
};

#endif // YWA_DATASETMAKER_H
