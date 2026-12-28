#ifndef YWA_THREEVIEW_H
#define YWA_THREEVIEW_H

#include <QWidget>

class QLabel;
class QTimer;

/**
 * @brief 3D 姿态展示控件（基于 Three.js，通过 Qt WebEngine 加载）
 * @details 编译启用 Qt WebEngine（CMake 定义 YWA_HAS_WEBENGINE=1）且 bin/3d/three.min.js 存在时，
 *          内部用 QWebEngineView 加载内嵌 Three.js 的 HTML 场景，实时把三轴角度（度）传给模型，
 *          支持鼠标拖动旋转视角、滚轮缩放；未启用或缺少 three.min.js 时显示占位提示。
 */
class Ywa_ThreeView : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_ThreeView(QWidget* parent = nullptr);
    ~Ywa_ThreeView() override;

    // 设置绕 X / Y / Z 轴的旋转角度（度）
    void setAngles(double xDeg, double yDeg, double zDeg);
    // 加载外部 3D 模型文件（支持 .obj / .gltf / .glb / .json）；会先把文件复制到模型目录 modelDir 再加载
    void loadModelFile(const QString& filePath);
    // 鼠标滚轮缩放视角（由上层透明鼠标层转发）
    void zoomByWheel(int angleDeltaY);
    // 恢复默认飞机模型
    void resetModel();
    // 当前正在显示的模型文件名（空表示默认飞机模型），用于“皮肤”菜单勾选当前项
    QString currentModelName() const { return _currentModelName; }

Q_SIGNALS:
    // 3D 画面内右键请求（内部拦截 WebEngine 右键后发出，globalPos 为屏幕坐标）
    void contextMenuRequested(const QPoint& globalPos);

private:
    void initWebEngine();
    // 加载内置默认模型（bin/3d/奶蛙.glb）
    void loadBuiltInDefaultModel();
    void applyThemeToPage();
    void applyPlaceholderTheme();
    void flushAngles();
    // 统一发出右键请求（短时间内的重复触发去重，避免同一手势弹出两个菜单）
    void requestContextMenu(const QPoint& globalPos);

    QWidget* _webView{nullptr};
    qint64 _lastContextMenuMs{0};
    QLabel* _placeholder{nullptr};
    QTimer* _flushTimer{nullptr};
    QString _html;
    QString _pendingModelPath;
    QString _currentModelName;
    bool _pageReady{false};
    bool _dirty{false};
    double _xDeg{0.0};
    double _yDeg{0.0};
    double _zDeg{0.0};
};

#endif // YWA_THREEVIEW_H
