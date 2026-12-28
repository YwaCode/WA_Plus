#ifndef YWA_EXTERNALVISION_H
#define YWA_EXTERNALVISION_H

#include <QByteArray>
#include <QImage>
#include <QMap>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

/**
 * @brief 外部视觉模型条目（用户导入的模型库 + 自定义命名 / 识别目标配置）
 * @details 模型文件统一保存在“视觉模型目录”（visionDir，默认 <安装目录>/vision，可在设置页更改路径 / 清空）；
 *          元数据保存在 visionDir/vision_models.json，随目录迁移，清空模型数据时一并删除。
 */
struct Ywa_VisionModelInfo
{
    QString id;                    // 唯一标识
    QString name;                  // 用户命名的识别目标 / 模型名称
    QString fileName;              // 视觉模型目录内的模型文件名（或用户选择的绝对路径）
    int inputWidth{224};           // 模型输入宽度
    int inputHeight{224};          // 模型输入高度
    int thresholdPercent{60};      // 置信度阈值（百分比，0~100）
    QString command;               // 默认发送指令（未单独配置某类别时使用）：% / %1 = 类别编号，%n = 模型名，%c = 置信度%，%% = 百分号
    QStringList classes;           // 模型的目标类别名称列表（来自训练数据集的 names）
    QStringList excludedClasses;   // 用户已删除 / 排除的目标类别（识别到也不再自动补回指令列表）
    QMap<QString, QString> classCommands; // 每个目标类别各自的发送指令（键为类别名称）
};

/**
 * @brief 外部视觉模型库管理（业务 / 数据层）：模型条目的读写、模型文件导入与校验
 * @details 推理部分等待接入 YOLO 模型库；当前仅负责模型文件与配置的本地保存 / 迁移 / 清空。
 */
class Ywa_ExternalVision
{
public:
    // visionDir/vision_models.json
    static QString modelsFilePath();
    static bool loadModels(QVector<Ywa_VisionModelInfo>& models);
    static bool saveModels(const QVector<Ywa_VisionModelInfo>& models);

    // 把外部模型文件复制到视觉模型目录（同名内容不同则自动追加序号），返回保存后的文件名；失败返回空
    static QString saveModelFile(const QString& sourcePath);

    // 生成唯一模型 id
    static QString makeModelId();

    // 校验模型文件（当前仅检查文件存在且非空；YOLO 引擎接入后再做格式校验）
    static bool validateModelFile(const QString& filePath, QString* errorMessage = nullptr);

    // 读取本地模型文件信息（需要 Python 工作进程加载模型）：成功时输出目标类别名称列表与建议推理尺寸 imgsz
    static bool inspectModel(const QString& filePath, QStringList* classes, int* imgsz,
                             QString* errorMessage = nullptr);
};

/**
 * @brief 外部视觉模型推理器（YOLO + OpenCV 工作进程）
 * @details 通过持久 Python 工作进程运行本地 YOLO 模型（.pt）：
 *          进程接收 Qt 发送的 JPEG 画面字节，用 OpenCV(cv2) 解码后交给 ultralytics YOLO 推理，
 *          返回画面中所有置信度达标的目标（类别编号、类别名称、置信度、像素框）；
 *          模型路径可以是视觉模型目录内相对路径或用户选择的绝对路径。
 */
class Ywa_ExternalModelRunner
{
public:
    // 单个识别目标
    struct Detection
    {
        int classIndex{-1};      // 目标类别编号
        QString className;       // 目标类别名称（模型 names 中对应的名称）
        float confidence{0.0f};  // 置信度（0~1）
        QRectF box;              // 原图像素坐标框（left, top, width, height）
    };

    struct Result
    {
        bool valid{false};         // 是否识别到目标（最高置信度达标）
        int classIndex{-1};        // 最高置信度目标的类别编号
        QString className;         // 最高置信度目标的类别名称
        float confidence{0.0f};    // 最高置信度（0~1）
        QRectF box;                // 最高置信度目标的像素框
        QVector<Detection> detections; // 所有置信度达标的目标（按置信度降序）
        QString error;             // 出错信息（未出错为空）
    };

    Ywa_ExternalModelRunner();
    ~Ywa_ExternalModelRunner();
    Ywa_ExternalModelRunner(const Ywa_ExternalModelRunner&) = delete;
    Ywa_ExternalModelRunner& operator=(const Ywa_ExternalModelRunner&) = delete;

    // 按模型条目加载模型（从 visionDir 下读取 fileName）
    bool load(const Ywa_VisionModelInfo& info, QString* errorMessage = nullptr);
    void unload();
    bool isLoaded() const;
    // 是否有异步推理任务正在进行
    bool isBusy() const;

    // 对一帧画面做同步推理（会阻塞调用线程；实时预览请使用 classifyAsync）
    Result classify(const QImage& frame);

    // 异步推理：在独立工作线程执行，不阻塞界面；已有任务进行中时直接丢弃并返回 false（只推理最新帧）；
    // 完成后在调用者所在线程（界面线程）回调结果
    bool classifyAsync(const QImage& frame, std::function<void(const Result&)> callback);

    // 指令展开：\n \r \t 转义 + % / %1（类别编号）、%n（模型名）、%c（置信度百分比）、%%（百分号）占位符
    static QByteArray expandCommand(const QString& format, int classIndex, const QString& modelName, float confidence);

private:
    class Private;
    Private* _d{nullptr};
};

#endif // YWA_EXTERNALVISION_H
