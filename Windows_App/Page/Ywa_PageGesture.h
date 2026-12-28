#ifndef YWA_PAGEGESTURE_H
#define YWA_PAGEGESTURE_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QSet>
#include <QString>
#include <QVector>
#include <QWidget>

#include "Ywa_ExternalVision.h"

class ElaComboBox;
class ElaLineEdit;
class ElaMultiSelectComboBox;
class ElaPushButton;
class ElaSpinBox;
class ElaText;
class ElaToggleButton;
class QEvent;
class QHBoxLayout;
class QShowEvent;
class Ywa_CameraStreamManager;
class Ywa_SerialManager;
class Ywa_TcpClientManager;
class Ywa_TcpServerManager;
class Ywa_UdpManager;
class Ywa_VerticalSplitter;
class Ywa_VideoView;

/**
 * @brief 实时视觉识别页面（导航栏“视觉识别”下的第一界面）
 * @details 上半部分为本地摄像头实时画面（预览与推理解耦：画面立即显示不阻塞，推理在独立线程异步执行）；
 *          下半部分三行控件贴着上半部分（顶部）水平居中排列：
 *          - 通信方式与连接：可选串口 / TCP 客户端 / TCP 服务端 / UDP，参数与配置页 / 调试页共享；
 *          - 摄像头与识别模型：选择本地摄像头、刷新、选择已训练 / 导入的 YOLO 模型、开始 / 停止识别；
 *          - 显示目标 / 目标指令：多选要显示识别框的目标类别；为每个目标类别单独编辑发送指令。
 *          画面上用不同颜色的框标出识别到的目标并显示类别名称与置信度；
 *          目标稳定后按该目标类别对应的指令通过通信方式发送（未单独配置时使用模型默认指令）。
 */
class Ywa_PageGesture : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_PageGesture(QWidget* parent = nullptr);
    ~Ywa_PageGesture() override;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    enum class LinkType
    {
        Serial,
        TcpClient,
        TcpServer,
        Udp
    };

    void initUi();
    void initBackend();
    void applyProtocol(LinkType type);
    void updateConnectButtonText();
    void refreshCameraList();
    void refreshResolutionOptions();
    void refreshSerialPorts();
    void onConnectToggled(bool toggled);
    void disconnectCurrent();
    void updateConnectionState(bool connected);
    void onRecognizeToggled(bool toggled);
    void onLocalFrame(const QImage& frame);
    // 异步推理：提交最新帧到工作线程（不阻塞界面），结果回到界面线程处理
    void submitInference(const QImage& frame);
    void onInferenceResult(const Ywa_ExternalModelRunner::Result& result);
    // 把原始画面 + 最近一次识别结果（按“显示目标”过滤）绘制到视频视图
    void renderPreview(const QImage& frame);
    // 目标显示过滤（多选下拉）与每个目标的发送指令
    QStringList knownClassNames() const;
    void ensureClassKnown(const QString& className);
    void refreshTargetFilterButton();
    void editTargetCommands();
    // 刷新“识别模型”下拉（视觉模型目录中训练 / 导入的 YOLO 模型）并应用当前选择
    void refreshModelList();
    void onModelSelectionChanged(int index);
    // 导入本地模型（.pt）：复制到视觉模型目录、读取类别与尺寸并写入 vision_models.json
    void importLocalModel();
    void sendBytes(const QByteArray& data);
    QWidget* createLabeledGroup(const QString& label, QWidget* control);

    LinkType _linkType{LinkType::Serial};
    bool _connected{false};

    // 界面
    Ywa_VerticalSplitter* _splitter{nullptr};
    Ywa_VideoView* _videoView{nullptr};

    ElaComboBox* _protocolBox{nullptr};
    QWidget* _paramWidget{nullptr};
    QHBoxLayout* _paramLayout{nullptr};
    ElaComboBox* _serialPortBox{nullptr};
    ElaComboBox* _baudBox{nullptr};
    ElaLineEdit* _hostEdit{nullptr};
    ElaSpinBox* _portSpin{nullptr};
    ElaSpinBox* _localPortSpin{nullptr};
    ElaToggleButton* _connectButton{nullptr};
    ElaText* _clientCountText{nullptr};

    ElaComboBox* _cameraBox{nullptr};
    ElaPushButton* _refreshCameraButton{nullptr};
    ElaComboBox* _modelBox{nullptr};
    ElaPushButton* _importModelButton{nullptr};
    ElaToggleButton* _recognizeButton{nullptr};
    // 采集 / 识别参数控件（开始识别时读取生效）
    ElaComboBox* _resolutionBox{nullptr};
    ElaComboBox* _fpsBox{nullptr};
    ElaComboBox* _qualityBox{nullptr};
    ElaComboBox* _inferSizeBox{nullptr};
    ElaSpinBox* _confSpin{nullptr};
    // 多选下拉按键：勾选画面中要显示识别框的目标对象
    ElaMultiSelectComboBox* _targetFilterBox{nullptr};
    ElaPushButton* _targetCommandButton{nullptr};
    // 帧率显示开关
    ElaToggleButton* _fpsToggle{nullptr};
    // 当前多选下拉里已填充的目标类别名称（避免重复重建）
    QStringList _targetFilterNames;

    // 后端
    Ywa_CameraStreamManager* _camera{nullptr};
    Ywa_SerialManager* _serial{nullptr};
    Ywa_TcpClientManager* _client{nullptr};
    Ywa_TcpServerManager* _server{nullptr};
    Ywa_UdpManager* _udp{nullptr};

    // 外部模型库（训练 / 导入的 YOLO 模型）与当前选中的模型
    QVector<Ywa_VisionModelInfo> _externalModels;
    int _activeExternalIndex{-1};
    Ywa_ExternalModelRunner _extRunner;
    int _extLastClass{-1};
    int _extStableFrames{0};
    int _extActiveClass{-1};
    QHash<int, qint64> _extLastTriggerMs;

    // 预览与最近一次推理结果（异步推理，预览每帧立即显示，不等待推理返回）
    QImage _lastPreviewFrame;
    Ywa_ExternalModelRunner::Result _lastResult;
    QSize _lastResultFrameSize;
    // 画面中隐藏识别框的目标类别名称（默认空 = 全部显示）
    QSet<QString> _hiddenClasses;

    // 识别状态
    bool _recognizing{false};
    QElapsedTimer _recognizeClock;
    qint64 _lastRecognizeMs{0};
    int _noHandFrames{0};
    QString _lastSentCommand;
    qint64 _sentCount{0};

    // 实时帧率显示（按预览帧计数，每 500ms 刷新一次）
    bool _showFps{true};
    double _currentFps{0.0};
    int _fpsFrameCount{0};
    QElapsedTimer _fpsClock;
};

#endif // YWA_PAGEGESTURE_H
