#ifndef YWA_PAGEVISIONMODELS_H
#define YWA_PAGEVISIONMODELS_H

#include <QByteArray>
#include <QProcess>
#include <QWidget>

class ElaComboBox;
class ElaLineEdit;
class ElaPlainTextEdit;
class ElaProgressBar;
class ElaPushButton;
class ElaSpinBox;
class ElaTabWidget;
class ElaText;
class QTimer;
class Ywa_DatasetMaker;

/**
 * @brief YOLO 模型训练页面（导航栏“视觉识别”下的“yolo模型训练”）
 * @details 页面用 ElaTabWidget 分成两个标签页：
 *          - “模型训练”：全流程按钮化：选择数据集 / 基础模型 / 保存目录 → 开始训练 → 导出模型；
 *            顶部右侧“制作数据集”按钮可切到“数据集制作”标签页；
 *          - “数据集制作”（Ywa_DatasetMaker）：左侧树状图浏览本地图片，右侧画框标注并自动保存 YOLO 标注，
 *            “生成数据集”导出 dataset 文件夹 + data.yaml 并自动填入训练页的数据集路径。
 *          - 选择数据集文件夹（含 data.yaml 的 YOLO 数据集）；
 *          - 选择基础模型（默认已下载的 yolo26n.pt，可换其它 .pt / .yaml）；
 *          - 选择保存目录（训练输出全部写在该目录，不占用其它位置）；
 *          - 设置训练轮数 / 图像尺寸 / 批次，点击“开始训练”；
 *          - 训练完成后点击“导出模型…”把 best.pt 导出为 .onnx 或 .pt 到用户自选路径。
 *          训练由本地 Python + ultralytics 在独立进程执行，日志 / 进度实时显示；
 *          训练完成的权重自动登记到视觉模型列表，可在“实时视觉识别”页选择并用于手势 / 目标识别。
 *          说明文字全部放在控件悬停提示（tooltip）中，界面只保留功能控件并居中排布。
 */
class Ywa_PageVisionModels : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_PageVisionModels(QWidget* parent = nullptr);
    ~Ywa_PageVisionModels() override;

private:
    void initUi();
    void browseDataset();
    void browseBaseModel();
    void browseSaveDir();
    void startTraining();
    void stopTraining();
    void exportModel();
    void onReadyRead();
    void onFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void onErrorOccurred(QProcess::ProcessError error);
    void startProcess(const QStringList& args, const QString& workDir, const QString& configDir);
    QString datasetYamlFromDir(const QString& dir) const;
    QString pythonExecutable() const;
    QString ultralyticsRepo() const;
    void appendLog(const QString& text);
    void setBusy(bool busy);
    void pollTrainingProgress();
    void registerTrainedModel(const QString& bestPath);
    void showMessage(bool success, const QString& title, const QString& text);
    // 检测当前电脑是否有可用的 CUDA 显卡（异步）：有显卡才显示“训练设备”下拉，无显卡时隐藏并自动用 CPU
    void detectComputeDevice();

    // 界面
    // 标签页：0 = 模型训练（原训练界面），1 = 数据集制作（Ywa_DatasetMaker）
    ElaTabWidget* _tabWidget{nullptr};
    Ywa_DatasetMaker* _datasetMaker{nullptr};
    ElaLineEdit* _datasetEdit{nullptr};
    ElaLineEdit* _modelEdit{nullptr};
    ElaLineEdit* _saveDirEdit{nullptr};
    ElaLineEdit* _nameEdit{nullptr};
    ElaSpinBox* _epochsSpin{nullptr};
    ElaSpinBox* _batchSpin{nullptr};
    ElaComboBox* _imgszBox{nullptr};
    // 训练设备（CPU / GPU）：仅检测到可用 CUDA 显卡时显示
    ElaComboBox* _deviceBox{nullptr};
    QWidget* _deviceGroup{nullptr};
    ElaPushButton* _datasetButton{nullptr};
    ElaPushButton* _modelButton{nullptr};
    ElaPushButton* _saveDirButton{nullptr};
    ElaPushButton* _startButton{nullptr};
    ElaPushButton* _stopButton{nullptr};
    ElaPushButton* _exportButton{nullptr};
    // 进度行容器（进度条 + 状态文字）：默认隐藏，训练 / 导出进行中才显示
    QWidget* _progressPanel{nullptr};
    ElaProgressBar* _progressBar{nullptr};
    ElaPlainTextEdit* _logEdit{nullptr};
    ElaText* _statusText{nullptr};

    // 训练 / 导出进程
    QProcess* _process{nullptr};
    QTimer* _progressTimer{nullptr};
    QByteArray _outputBuffer;
    QString _bestModelPath;
    QString _runDir;
    // 本次训练使用的 data.yaml（训练完成后从中解析目标类别名称，登记到模型条目）
    QString _activeYaml;
    int _totalEpochs{0};
    bool _busy{false};
    bool _exporting{false};
    bool _stopRequested{false};
};

#endif // YWA_PAGEVISIONMODELS_H
