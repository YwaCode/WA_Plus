#ifndef YWA_DEBUGCANVAS_H
#define YWA_DEBUGCANVAS_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QPoint>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QWidget>

class ElaPushButton;
class ElaSlider;
class ElaText;
class QContextMenuEvent;
class QEvent;
class QLabel;
class QResizeEvent;
class QTimer;
class Ywa_CameraStreamManager;
class Ywa_DebugCanvas;
class Ywa_DebugDataEngine;
class Ywa_ThreeView;
class Ywa_VideoView;
class Ywa_WaveformWidget;

/**
 * @brief 可拖动 / 缩放的调试控件容器（波形图 / 按键 / 滑动条 / 3D 视图）
 * @details 不绘制卡片底色、边框与标题栏，只直接展示控件本身，并区分“查看 / 操作”与“移动 / 缩放”：
 *          - 左键默认用于查看 / 操作控件内容：3D 画面拖动旋转视角 + 滚轮缩放、波形图拖动平移 + 滚轮缩放、
 *            按键点击 / 按住发送、滑动条拖动滑杆调值；
 *          - 移动控件：按住 Alt + 左键拖动，或按住鼠标中键拖动（任意内容位置均可）；
 *            拖动过程中可跨区域：拖到中间标签页画布 / 底部控件区 / 右侧控件区的任意一个画布上都会自动迁移过去；
 *          - 缩放控件：鼠标移到控件四边 / 四角（8px 感应带）拖动；
 *          - 右键：任意位置（含 3D 画面内部）弹出统一属性菜单（填充上半 / 下半部分、填充颜色、
 *            数据绑定通道、数据类型、发送命令、导入 3D 模型、删除等）；
 *          - 鼠标悬停显示系统提示（tooltip）说明当前控件的操作方式。
 */
class Ywa_DebugWidget : public QWidget
{
    Q_OBJECT

public:
    enum class Type
    {
        Waveform,
        Button,
        Slider,
        ThreeView,
        Stream
    };

    explicit Ywa_DebugWidget(Type type, QWidget* parent = nullptr);
    ~Ywa_DebugWidget() override;

    Type widgetType() const { return _type; }
    void setDataEngine(Ywa_DebugDataEngine* engine);

    // 当前激活（最后点击 / 右键）的调试控件，供 Delete 键快捷删除使用
    static Ywa_DebugWidget* activeWidget();

    // 按键类型：绑定的键盘按键（Qt::Key），0 表示未绑定
    int boundKey() const { return _boundKey; }
    // 按键类型：外部键盘按下 / 松开触发持续发送
    void triggerBoundKey(bool pressed);
    // 停止持续发送（断开连接时调用）
    void stopContinuousSend();

    // 调试配置序列化：控件类型、名称、命令格式、绑定、回显、数据类型 / 范围 / 步长、通道绑定、皮肤、波形填充色等
    QJsonObject saveConfig() const;
    void loadConfig(const QJsonObject& config);

    // 流媒体控件（TCP 客户端 / 服务端 / UDP 调试页）：接收连接数据并解码显示画面，默认不发送不接收
    bool isStreamWidget() const { return _type == Type::Stream; }
    void appendStreamData(const QByteArray& data);

Q_SIGNALS:
    void sendRequested(const QByteArray& data);
    // 请求填充区域：region 0 = 中间（标签页区域），1 = 下边（底部控件区），2 = 右边（右侧控件区）
    void fillRequested(Ywa_DebugWidget* widget, int region);
    // 控件属性或位置 / 尺寸发生变化（用于调试配置自动保存）
    void configChanged();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void buildContent();
    void updateContentGeometry();
    void openConfigDialog();
    void showContextMenu(const QPoint& globalPos);
    // 右键请求入口：250ms 去重并延迟到下一轮事件循环再弹出菜单（避免在 WebEngine 回调栈内重入）
    void requestContextMenu(const QPoint& globalPos);
    void editCommand();
    // 按键 / 滑动条：开关本地回显、命名自己的回显通道
    void setEchoEnabled(bool enabled);
    void editEchoChannelName();
    // 按键 / 滑动条：自定义控件显示名称（滑动条名称显示在滑动条正上方）
    void editDisplayName();
    void editRange();
    void editStep();
    void pickWaveformFillColor();
    void import3DModel();
    void setSliderValueType(int valueType);
    void setSliderStep(double step);
    double quantizedSliderValue() const;
    // 流媒体控件：摄像头预览 / 发送画面 / 接收画面与参数设置
    void applyStreamOptions();
    void updateStreamState();
    void setStreamPreview(bool enabled);
    void setStreamSending(bool enabled);
    void setStreamReceiveEnabled(bool enabled);
    void setStreamShowFps(bool enabled);
    void updateStreamPlaceholder();
    void onStreamLocalFrame(const QImage& frame);
    void onStreamRemoteFrame(const QImage& frame);
    void onStreamEncodedFrame(const QByteArray& packet);
    void onStreamError(const QString& message);
    int edgeHitTest(const QPoint& pos) const;
    void updateResizeCursor(int directions);
    void startContinuousSend();
    void sendCurrentText();
    void sendSliderValue();
    void updateSliderValueText();
    QByteArray encodeFormatText(const QString& text) const;

    // 滑动条数值角标（悬停 / 拖动时显示）
    void showValueBubble();
    void hideValueBubble();
    void updateValueBubbleGeometry();

    // 拖动 / 缩放 3D 控件时用占位块替代 WebEngine 画面，移动结束后再恢复显示，避免 WebEngine 画面被频繁移动导致闪退
    void beginHeavyDrag();
    void endHeavyDrag();
    // 延迟到下一轮事件循环再按鼠标全局坐标移动控件（可跨画布迁移），避免在 WebEngine 子控件事件处理栈内直接 move 引发重入
    void scheduleDragMove(const QPoint& globalPos);
    // 跨画布拖动：找到鼠标所在的可见调试画布（中间标签页 / 底部控件区 / 右侧控件区），
    // 鼠标进入另一个画布时把控件迁移过去并保持抓取偏移不变
    Ywa_DebugCanvas* canvasAtGlobal(const QPoint& globalPos) const;
    QPoint clampInParent(const QWidget* parent, const QPoint& pos) const;
    bool relocateToCanvasAt(const QPoint& globalPos, const QPoint& grabOffset);

    Type _type;
    Ywa_DebugDataEngine* _engine{nullptr};
    Ywa_WaveformWidget* _waveform{nullptr};
    Ywa_ThreeView* _threeView{nullptr};
    // 流媒体控件：视频显示与摄像头采集编解码
    Ywa_VideoView* _videoView{nullptr};
    Ywa_CameraStreamManager* _stream{nullptr};
    ElaPushButton* _button{nullptr};
    ElaSlider* _slider{nullptr};
    // 滑动条上方显示的控件名称
    ElaText* _nameLabel{nullptr};
    // 滑动条当前值角标（悬停 / 拖动时显示）
    QLabel* _valueBubble{nullptr};
    QTimer* _bubbleHideTimer{nullptr};
    bool _sliderHovered{false};
    bool _sliderDragging{false};
    // 3D 控件拖动 / 缩放期间的占位块
    QLabel* _dragGhost{nullptr};
    bool _moveScheduled{false};

    // 按键 / 滑动条配置
    QString _title;
    QString _formatText;
    bool _appendNewLine{true};
    int _sendIntervalMs{100};
    int _boundKey{0};
    int _valueType{0}; // 0 整型 / 1 浮点
    double _minValue{0.0};
    double _maxValue{100.0};
    double _step{1.0}; // 滑动条精度步长（整型默认 1，浮点默认 0.1）

    // 3D 视图数据绑定：X / Y / Z 轴分别取第几个数据通道（默认 0 / 1 / 2）
    int _threeChannelX{0};
    int _threeChannelY{1};
    int _threeChannelZ{2};

    // 按键 / 滑动条本地回显：每个控件是一个独立通道，默认关闭、默认无通道名
    bool _echoEnabled{false};
    QString _echoChannelName;

    // 流媒体控件配置（摄像头 / 分辨率 / 帧率 / 画质）与运行状态
    QString _streamCameraId;
    QSize _streamResolution{640, 480};
    int _streamFps{15};
    int _streamQuality{70};
    bool _streamPreviewOn{false};
    bool _streamSendOn{false};
    bool _streamReceiveOn{false};
    bool _streamShowFps{true};
    int _streamReceivedFrames{0};
    int _streamFpsCounter{0};
    int _streamDisplayedFps{0};
    QElapsedTimer _streamFpsClock;
    QElapsedTimer _lastStreamRemoteClock;

    QTimer* _sendTimer{nullptr};
    QTimer* _sliderSendTimer{nullptr};

    bool _dragging{false};
    bool _resizing{false};
    int _resizeDirections{0};
    QPoint _dragOffset;
    QPoint _resizeStartGlobal;
    QRect _resizeStartGeometry;

    // 按住 Alt + 左键 / 鼠标中键拖动移动控件
    bool _freeDragging{false};
    QPoint _freeDragStartGlobal;
    QPoint _freeDragStartPos;
    // 拖动时鼠标在控件内的抓取偏移（跨画布迁移后保持控件跟随鼠标的位置不跳）
    QPoint _dragGrabOffset;
    // 延迟移动时最新鼠标全局坐标
    QPoint _pendingDragGlobal;

    // 右键在子控件上按下时已直接弹出菜单，忽略随后系统生成的上下文菜单事件，避免弹两次
    bool _contextMenuConsumeNext{false};
    qint64 _lastContextMenuRequestMs{0};

    // 最近一次被点击 / 右键激活的控件（Delete 键删除目标）
    static QPointer<Ywa_DebugWidget> s_activeWidget;
};

/**
 * @brief 调试标签页画布：接受从工具箱拖入的控件，支持移动 / 缩放 / 删除
 */
class Ywa_DebugCanvas : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_DebugCanvas(QWidget* parent = nullptr);

    void setDataEngine(Ywa_DebugDataEngine* engine);
    // 在指定位置创建控件（type："waveform" / "button" / "slider" / "three"）
    Ywa_DebugWidget* addWidgetByType(const QString& type, const QPoint& pos);
    // 纳入一个从其它画布迁移过来的已有控件（用于“填充上半 / 下半部分”跨区域移动）
    void adoptWidget(Ywa_DebugWidget* widget);
    // 立即销毁本画布内全部控件（含注销回显通道），用于清空 / 导入配置
    void clearWidgets();
    // 当前画布内的控件列表
    QList<Ywa_DebugWidget*> widgets() const;
    // 停止所有控件的持续发送
    void stopAllContinuousSend();

Q_SIGNALS:
    void sendRequested(const QByteArray& data);
    // 转发控件请求填充 中间（0）/ 下边（1）/ 右边（2）
    void fillRequested(Ywa_DebugWidget* widget, int region);
    // 画布内控件新增 / 删除 / 属性 / 位置尺寸变化
    void configChanged();
    // 新建控件（供调试页给流媒体控件接上连接数据）
    void widgetAdded(Ywa_DebugWidget* widget);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    // 画布尺寸变化时，之前“填充”铺满本区域的控件继续跟随铺满（流媒体画面等随区域自适应）
    void resizeEvent(QResizeEvent* event) override;

private:
    Ywa_DebugDataEngine* _engine{nullptr};
    QList<QPointer<Ywa_DebugWidget>> _widgets;
};

#endif // YWA_DEBUGCANVAS_H
