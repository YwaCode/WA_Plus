#include "Ywa_ExternalVision.h"

#include <QAtomicInt>
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>
#include <QUuid>

#include "Ywa_ConfigManager.h"

namespace
{
constexpr const char* kModelsFileName = "vision_models.json";
constexpr const char* kDefaultCommand = "CLASS: %\\n";
constexpr const char* kWorkerScriptRelPath = "yolo/ywa_yolo.py";
constexpr const char* kDefaultYoloRepo = "D:/FuckingApp/yolo26/ultralytics-main";

QString visionDirPath()
{
    return Ywa_ConfigManager::instance()->visionDir();
}

// Python 解释器：优先使用用户环境（已安装 ultralytics / torch / opencv），否则回退 PATH 中的 python
QString resolvePythonExecutable()
{
    const QStringList candidates = {
        QStringLiteral("D:/FuckingApp/Python_exe_v3.13/python.exe"),
        QStringLiteral("D:/FuckingApp/Python_exe_v3.13/python"),
    };
    for (const QString& candidate : candidates)
    {
        if (QFileInfo::exists(candidate))
        {
            return candidate;
        }
    }
    return QStringLiteral("python");
}

// ultralytics 源码目录（YOLO26 版本）；不存在时使用 Python 环境中已安装的 ultralytics
QString resolveYoloRepo()
{
    const QString repo = QString::fromLatin1(kDefaultYoloRepo);
    if (QFileInfo::exists(repo + QStringLiteral("/ultralytics/__init__.py")))
    {
        return repo;
    }
    return QString();
}

QString resolveWorkerScript()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QString::fromLatin1(kWorkerScriptRelPath));
}
} // namespace

QString Ywa_ExternalVision::modelsFilePath()
{
    return QDir(visionDirPath()).filePath(QString::fromLatin1(kModelsFileName));
}

QString Ywa_ExternalVision::makeModelId()
{
    return QStringLiteral("vm_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
}

/**
 * @brief 读取外部模型列表（vision_models.json）
 */
bool Ywa_ExternalVision::loadModels(QVector<Ywa_VisionModelInfo>& models)
{
    models.clear();
    QFile file(modelsFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
    {
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isArray())
    {
        return false;
    }
    const QJsonArray array = document.array();
    for (const QJsonValue& value : array)
    {
        if (!value.isObject())
        {
            continue;
        }
        const QJsonObject object = value.toObject();
        Ywa_VisionModelInfo info;
        info.id = object.value(QStringLiteral("id")).toString();
        info.name = object.value(QStringLiteral("name")).toString().trimmed();
        info.fileName = object.value(QStringLiteral("fileName")).toString();
        info.inputWidth = qBound(16, object.value(QStringLiteral("inputWidth")).toInt(224), 2048);
        info.inputHeight = qBound(16, object.value(QStringLiteral("inputHeight")).toInt(224), 2048);
        info.thresholdPercent = qBound(1, object.value(QStringLiteral("thresholdPercent")).toInt(60), 100);
        info.command = object.value(QStringLiteral("command")).toString();
        // 目标类别列表 + 每个类别各自的发送指令
        const QJsonArray classesArray = object.value(QStringLiteral("classes")).toArray();
        for (const QJsonValue& classValue : classesArray)
        {
            const QString className = classValue.toString().trimmed();
            if (!className.isEmpty() && !info.classes.contains(className))
            {
                info.classes.append(className);
            }
        }
        const QJsonArray excludedArray = object.value(QStringLiteral("excludedClasses")).toArray();
        for (const QJsonValue& classValue : excludedArray)
        {
            const QString className = classValue.toString().trimmed();
            if (!className.isEmpty() && !info.excludedClasses.contains(className))
            {
                info.excludedClasses.append(className);
            }
        }
        const QJsonObject commandsObject = object.value(QStringLiteral("classCommands")).toObject();
        for (auto it = commandsObject.constBegin(); it != commandsObject.constEnd(); ++it)
        {
            const QString className = it.key().trimmed();
            if (className.isEmpty())
            {
                continue;
            }
            info.classCommands.insert(className, it.value().toString());
            if (!info.classes.contains(className))
            {
                info.classes.append(className);
            }
        }
        if (info.id.isEmpty())
        {
            info.id = makeModelId();
        }
        if (info.name.isEmpty())
        {
            info.name = QFileInfo(info.fileName).completeBaseName();
        }
        if (info.fileName.isEmpty())
        {
            continue;
        }
        if (info.command.isEmpty())
        {
            info.command = QString::fromLatin1(kDefaultCommand);
        }
        models.append(info);
    }
    return true;
}

/**
 * @brief 保存外部模型列表
 */
bool Ywa_ExternalVision::saveModels(const QVector<Ywa_VisionModelInfo>& models)
{
    QJsonArray array;
    for (const Ywa_VisionModelInfo& info : models)
    {
        QJsonObject object;
        object.insert(QStringLiteral("id"), info.id);
        object.insert(QStringLiteral("name"), info.name);
        object.insert(QStringLiteral("fileName"), info.fileName);
        object.insert(QStringLiteral("inputWidth"), info.inputWidth);
        object.insert(QStringLiteral("inputHeight"), info.inputHeight);
        object.insert(QStringLiteral("thresholdPercent"), info.thresholdPercent);
        object.insert(QStringLiteral("command"), info.command);
        QJsonArray classesArray;
        for (const QString& className : info.classes)
        {
            classesArray.append(className);
        }
        object.insert(QStringLiteral("classes"), classesArray);
        QJsonArray excludedArray;
        for (const QString& className : info.excludedClasses)
        {
            excludedArray.append(className);
        }
        object.insert(QStringLiteral("excludedClasses"), excludedArray);
        QJsonObject commandsObject;
        for (auto it = info.classCommands.constBegin(); it != info.classCommands.constEnd(); ++it)
        {
            commandsObject.insert(it.key(), it.value());
        }
        object.insert(QStringLiteral("classCommands"), commandsObject);
        array.append(object);
    }
    const QString path = modelsFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    return file.commit();
}

/**
 * @brief 把外部模型文件复制到视觉模型目录，返回保存后的文件名（同名内容不同自动加序号）
 */
QString Ywa_ExternalVision::saveModelFile(const QString& sourcePath)
{
    const QFileInfo sourceInfo(sourcePath);
    if (!sourceInfo.exists() || !sourceInfo.isFile())
    {
        return {};
    }
    const QString targetDir = QDir::cleanPath(QDir(visionDirPath()).absolutePath());
    if (!QDir().mkpath(targetDir))
    {
        return {};
    }
    const QString cleanSource = QDir::cleanPath(sourceInfo.absoluteFilePath());

    // 源文件已经在视觉模型目录内：直接复用
    if (QDir(sourceInfo.absolutePath()).absolutePath().compare(targetDir, Qt::CaseInsensitive) == 0)
    {
        return sourceInfo.fileName();
    }

    const QString suffix = sourceInfo.suffix();
    const QString baseName = sourceInfo.completeBaseName().isEmpty() ? sourceInfo.fileName()
                                                                     : sourceInfo.completeBaseName();
    QString candidate = sourceInfo.fileName();
    int index = 1;
    while (QFileInfo::exists(QDir(targetDir).filePath(candidate)))
    {
        const QString existingPath = QDir(targetDir).filePath(candidate);
        QFile existingFile(existingPath);
        QFile sourceFile(cleanSource);
        bool sameContent = existingFile.size() == sourceInfo.size()
            && existingFile.open(QIODevice::ReadOnly) && sourceFile.open(QIODevice::ReadOnly);
        if (sameContent)
        {
            sameContent = (existingFile.readAll() == sourceFile.readAll());
        }
        if (sameContent)
        {
            return candidate;
        }
        candidate = suffix.isEmpty() ? QStringLiteral("%1_%2").arg(baseName).arg(index)
                                     : QStringLiteral("%1_%2.%3").arg(baseName).arg(index).arg(suffix);
        ++index;
    }

    const QString targetPath = QDir(targetDir).filePath(candidate);
    if (!QFile::copy(cleanSource, targetPath))
    {
        return {};
    }
    return candidate;
}

/**
 * @brief 校验模型文件（当前仅检查存在且非空；后续接入 YOLO 后再校验模型格式）
 */
bool Ywa_ExternalVision::validateModelFile(const QString& filePath, QString* errorMessage)
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile())
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("模型文件不存在");
        }
        return false;
    }
    if (info.size() <= 0)
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("模型文件为空");
        }
        return false;
    }
    return true;
}

/**
 * @brief 读取本地模型信息（通过 Python 工作进程加载一次模型，读取目标类别名称与建议推理尺寸）
 * @details 用于“导入本地模型”时校验模型文件并回填配置（classes / inputWidth / inputHeight / 默认指令）
 */
bool Ywa_ExternalVision::inspectModel(const QString& filePath, QStringList* classes, int* imgsz,
                                      QString* errorMessage)
{
    auto fail = [errorMessage](const QString& message) {
        if (errorMessage)
        {
            *errorMessage = message;
        }
        return false;
    };
    if (!validateModelFile(filePath, errorMessage))
    {
        return false;
    }
    const QString scriptPath = resolveWorkerScript();
    if (!QFileInfo::exists(scriptPath))
    {
        return fail(QStringLiteral("缺少 YOLO 驱动脚本：%1（请重新 CMake 配置后编译）").arg(scriptPath));
    }
    const QString workDir = visionDirPath();
    QDir().mkpath(workDir);
    const QString configDir = QDir(workDir).filePath(QStringLiteral(".ultralytics"));

    QStringList args;
    args << scriptPath
         << QStringLiteral("--mode") << QStringLiteral("inspect")
         << QStringLiteral("--model") << QDir::cleanPath(QFileInfo(filePath).absoluteFilePath())
         << QStringLiteral("--device") << QStringLiteral("auto")
         << QStringLiteral("--config-dir") << configDir;
    const QString repo = resolveYoloRepo();
    if (!repo.isEmpty())
    {
        args << QStringLiteral("--repo") << repo;
    }
    const QString python = resolvePythonExecutable();

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    env.insert(QStringLiteral("YOLO_VERBOSE"), QStringLiteral("False"));
    env.insert(QStringLiteral("YOLO_CONFIG_DIR"), configDir);
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.setWorkingDirectory(workDir);
    proc.start(python, args);
    if (!proc.waitForStarted(8000))
    {
        return fail(QStringLiteral("无法启动 Python 进程：%1").arg(python));
    }

    QByteArray output;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 90000)
    {
        if (proc.waitForReadyRead(200))
        {
            output.append(proc.readAllStandardOutput());
        }
        if (proc.state() == QProcess::NotRunning)
        {
            output.append(proc.readAllStandardOutput());
            break;
        }
    }
    if (proc.state() != QProcess::NotRunning)
    {
        proc.kill();
        proc.waitForFinished(500);
        return fail(QStringLiteral("读取模型信息超时（模型加载时间过长）"));
    }

    QString parseError = QStringLiteral("无法读取模型信息");
    bool parsed = false;
    const QString outputText = QString::fromUtf8(output);
    const QStringList lines = outputText.split(QRegularExpression(QStringLiteral("[\\r\\n]+")));
    for (const QString& rawLine : lines)
    {
        const QString line = rawLine.trimmed();
        if (line.startsWith(QStringLiteral("YWA_ERROR")))
        {
            parseError = line.mid(9).trimmed();
        }
        else if (line.startsWith(QStringLiteral("YWA_RESULT")))
        {
            const QJsonDocument document = QJsonDocument::fromJson(line.mid(10).trimmed().toUtf8());
            if (!document.isObject())
            {
                continue;
            }
            const QJsonObject object = document.object();
            QStringList parsedClasses;
            const QJsonArray classArray = object.value(QStringLiteral("classes")).toArray();
            for (const QJsonValue& value : classArray)
            {
                const QString name = value.toString().trimmed();
                if (!name.isEmpty() && !parsedClasses.contains(name))
                {
                    parsedClasses.append(name);
                }
            }
            if (classes)
            {
                *classes = parsedClasses;
            }
            if (imgsz)
            {
                *imgsz = qBound(0, object.value(QStringLiteral("imgsz")).toInt(0), 4096);
            }
            parsed = true;
            break;
        }
    }
    if (!parsed)
    {
        return fail(parseError);
    }
    if (errorMessage)
    {
        errorMessage->clear();
    }
    return true;
}
// ============================================================================
// Ywa_ExternalModelRunner（Python + ultralytics + OpenCV(cv2) 推理工作进程）
// ============================================================================

namespace
{
// 实时识别推理上限：模型推理尺寸上限（用户可在界面的“推理尺寸”中在 320~640 之间调节）
constexpr int kMaxInferImgsz = 640;
// 发送给 Python 的 JPEG 帧最大边（缩小后编码 / 传输 / 解码更快）
constexpr int kMaxSendSide = 480;
constexpr int kSendJpegQuality = 75;
} // namespace

class Ywa_ExternalModelRunner::Private
{
public:
    // 工作对象：所有 QProcess 操作都在专用线程中执行，避免阻塞界面线程
    class Worker : public QObject
    {
    public:
        ~Worker() override { cleanupProcess(); }

        QProcess* process{nullptr};
        QByteArray readBuffer;
        bool loaded{false};
        int thresholdPercent{60};
        QString lastError;

        void cleanupProcess()
        {
            if (process)
            {
                process->closeWriteChannel();
                if (process->state() != QProcess::NotRunning)
                {
                    process->terminate();
                    if (!process->waitForFinished(400))
                    {
                        process->kill();
                        process->waitForFinished(400);
                    }
                }
                delete process;
                process = nullptr;
            }
            readBuffer.clear();
            loaded = false;
        }

        // 等待工作进程输出指定前缀的协议行（其余无关日志行自动跳过）；遇到 YWA_ERROR 或被终止返回 false
        bool waitForProtocolLine(const QString& prefix, QString& outPayload, int timeoutMs)
        {
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < timeoutMs)
            {
                int newlineIndex = -1;
                while ((newlineIndex = readBuffer.indexOf('\n')) >= 0)
                {
                    const QByteArray lineBytes = readBuffer.left(newlineIndex);
                    readBuffer.remove(0, newlineIndex + 1);
                    const QString line = QString::fromUtf8(lineBytes).trimmed();
                    if (line.startsWith(prefix))
                    {
                        outPayload = line.mid(prefix.size()).trimmed();
                        return true;
                    }
                    if (line.startsWith(QStringLiteral("YWA_ERROR")))
                    {
                        lastError = line.mid(9).trimmed();
                        outPayload.clear();
                        return false;
                    }
                }
                if (!process)
                {
                    lastError = QStringLiteral("YOLO 推理进程不存在");
                    return false;
                }
                if (process->state() == QProcess::NotRunning)
                {
                    readBuffer.append(process->readAllStandardOutput());
                    if (readBuffer.indexOf('\n') < 0)
                    {
                        const QString rest = QString::fromUtf8(readBuffer).trimmed();
                        if (rest.isEmpty() && lastError.isEmpty())
                        {
                            lastError = QStringLiteral("YOLO 推理进程已退出");
                        }
                        else if (lastError.isEmpty())
                        {
                            lastError = rest;
                        }
                        return false;
                    }
                    continue;
                }
                if (!process->waitForReadyRead(qMin(120, qMax(1, static_cast<int>(timeoutMs - timer.elapsed())))))
                {
                    continue;
                }
                readBuffer.append(process->readAllStandardOutput());
            }
            if (lastError.isEmpty())
            {
                lastError = QStringLiteral("等待 YOLO 推理进程响应超时");
            }
            return false;
        }

        // 启动 Python 推理进程并等待模型加载完成（YWA_READY）
        bool loadSync(const QString& python, const QStringList& args, const QString& workDir,
                      const QString& configDir, int threshold)
        {
            cleanupProcess();
            lastError.clear();
            thresholdPercent = qBound(1, threshold, 100);
            auto* proc = new QProcess();
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
            env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
            env.insert(QStringLiteral("YOLO_VERBOSE"), QStringLiteral("False"));
            env.insert(QStringLiteral("YOLO_CONFIG_DIR"), configDir);
            proc->setProcessEnvironment(env);
            proc->setProcessChannelMode(QProcess::MergedChannels);
            proc->setWorkingDirectory(workDir);
            process = proc;
            proc->start(python, args);
            if (!proc->waitForStarted(8000))
            {
                lastError = QStringLiteral("无法启动 Python 进程：%1").arg(python);
                cleanupProcess();
                return false;
            }
            QString payload;
            if (!waitForProtocolLine(QStringLiteral("YWA_READY"), payload, 60000))
            {
                if (lastError.isEmpty())
                {
                    lastError = QStringLiteral("YOLO 推理进程启动失败");
                }
                cleanupProcess();
                return false;
            }
            loaded = true;
            return true;
        }

        // 推理一帧：缩小画面 → JPEG 编码 → 发给 Python（OpenCV 解码 + YOLO 推理）→ 解析结果并把框映射回原帧坐标
        Result classifySync(const QImage& frame)
        {
            Result result;
            if (!loaded || !process || process->state() != QProcess::Running)
            {
                result.error = QStringLiteral("YOLO 推理进程未运行");
                return result;
            }
            if (frame.isNull())
            {
                result.error = QStringLiteral("画面为空");
                return result;
            }

            QImage sendImage = frame;
            const int maxSide = qMax(sendImage.width(), sendImage.height());
            if (maxSide > kMaxSendSide)
            {
                sendImage = sendImage.scaled(kMaxSendSide, kMaxSendSide, Qt::KeepAspectRatio, Qt::FastTransformation);
            }
            QByteArray jpeg;
            {
                QBuffer buffer(&jpeg);
                buffer.open(QIODevice::WriteOnly);
                sendImage.convertToFormat(QImage::Format_RGB888).save(&buffer, "JPEG", kSendJpegQuality);
            }
            if (jpeg.isEmpty())
            {
                result.error = QStringLiteral("画面编码失败");
                return result;
            }

            // 协议：4 字节大端长度 + JPEG 字节
            QByteArray packet;
            packet.reserve(jpeg.size() + 4);
            const quint32 length = static_cast<quint32>(jpeg.size());
            packet.append(static_cast<char>((length >> 24) & 0xFF));
            packet.append(static_cast<char>((length >> 16) & 0xFF));
            packet.append(static_cast<char>((length >> 8) & 0xFF));
            packet.append(static_cast<char>(length & 0xFF));
            packet.append(jpeg);
            process->write(packet);
            process->waitForBytesWritten(300);

            lastError.clear();
            QString payload;
            if (!waitForProtocolLine(QStringLiteral("YWA_DET"), payload, 3000))
            {
                result.error = lastError.isEmpty() ? QStringLiteral("YOLO 推理超时") : lastError;
                return result;
            }

            const QJsonDocument document = QJsonDocument::fromJson(payload.toUtf8());
            if (!document.isObject())
            {
                result.error = QStringLiteral("推理结果解析失败");
                return result;
            }
            const QJsonObject object = document.object();
            const QString error = object.value(QStringLiteral("error")).toString();
            if (!error.isEmpty())
            {
                result.error = error;
                return result;
            }
            // 推理框坐标在发送帧上，按比例映射回原帧像素坐标
            const double scaleX = static_cast<double>(frame.width()) / qMax(1, sendImage.width());
            const double scaleY = static_cast<double>(frame.height()) / qMax(1, sendImage.height());
            auto parseBox = [scaleX, scaleY](const QJsonValue& value) -> QRectF {
                const QJsonArray arr = value.toArray();
                if (arr.size() < 4)
                {
                    return QRectF();
                }
                const double x1 = arr.at(0).toDouble() * scaleX;
                const double y1 = arr.at(1).toDouble() * scaleY;
                const double x2 = arr.at(2).toDouble() * scaleX;
                const double y2 = arr.at(3).toDouble() * scaleY;
                return QRectF(qMin(x1, x2), qMin(y1, y2), qAbs(x2 - x1), qAbs(y2 - y1));
            };
            const float threshold = static_cast<float>(thresholdPercent) / 100.0f;
            result.classIndex = object.value(QStringLiteral("class")).toInt(-1);
            result.className = object.value(QStringLiteral("name")).toString();
            result.confidence = static_cast<float>(object.value(QStringLiteral("conf")).toDouble(0.0));
            result.box = parseBox(object.value(QStringLiteral("box")));

            const QJsonArray detArray = object.value(QStringLiteral("detections")).toArray();
            for (const QJsonValue& value : detArray)
            {
                const QJsonObject detObject = value.toObject();
                Detection det;
                det.classIndex = detObject.value(QStringLiteral("class")).toInt(-1);
                det.className = detObject.value(QStringLiteral("name")).toString();
                det.confidence = static_cast<float>(detObject.value(QStringLiteral("conf")).toDouble(0.0));
                det.box = parseBox(detObject.value(QStringLiteral("box")));
                if (det.classIndex >= 0 && det.confidence >= threshold)
                {
                    result.detections.append(det);
                }
            }
            result.valid = object.value(QStringLiteral("found")).toBool(false)
                && result.classIndex >= 0
                && (result.confidence >= threshold);
            if (result.valid && result.detections.isEmpty())
            {
                Detection fallback;
                fallback.classIndex = result.classIndex;
                fallback.className = result.className;
                fallback.confidence = result.confidence;
                fallback.box = result.box;
                result.detections.append(fallback);
            }
            return result;
        }
    };

    QThread* thread{nullptr};
    Worker* worker{nullptr};
    QAtomicInt busy{0};
    QAtomicInt loadedFlag{0};

    Private()
    {
        thread = new QThread();
        worker = new Worker();
        worker->moveToThread(thread);
        thread->start();
    }

    ~Private()
    {
        if (thread && thread->isRunning())
        {
            if (worker)
            {
                QMetaObject::invokeMethod(worker, [this]() {
                    if (worker)
                    {
                        worker->cleanupProcess();
                    }
                }, Qt::BlockingQueuedConnection);
            }
            thread->quit();
            thread->wait();
        }
        delete worker;
        worker = nullptr;
        delete thread;
        thread = nullptr;
    }
};

Ywa_ExternalModelRunner::Ywa_ExternalModelRunner()
    : _d(new Private())
{
}

Ywa_ExternalModelRunner::~Ywa_ExternalModelRunner()
{
    if (_d)
    {
        delete _d;
        _d = nullptr;
    }
}

bool Ywa_ExternalModelRunner::isLoaded() const
{
    return _d && _d->loadedFlag.loadAcquire() != 0;
}

bool Ywa_ExternalModelRunner::isBusy() const
{
    return _d && _d->busy.loadAcquire() != 0;
}

void Ywa_ExternalModelRunner::unload()
{
    if (!_d)
    {
        return;
    }
    _d->loadedFlag.storeRelease(0);
    if (_d->thread && _d->thread->isRunning() && _d->worker)
    {
        QMetaObject::invokeMethod(_d->worker, [d = _d]() {
            if (d->worker)
            {
                d->worker->cleanupProcess();
            }
        }, Qt::BlockingQueuedConnection);
    }
    _d->busy.storeRelease(0);
}

/**
 * @brief 启动 YOLO 推理工作进程并加载模型（模型路径可为绝对路径或视觉模型目录内相对路径）
 * @details 实际进程启动在专用工作线程执行；等待模型加载完成期间阻塞调用线程（只在开始识别时调用一次）
 */
bool Ywa_ExternalModelRunner::load(const Ywa_VisionModelInfo& info, QString* errorMessage)
{
    if (!_d || !_d->worker)
    {
        return false;
    }
    unload();
    _d->loadedFlag.storeRelease(0);

    QString modelPath = info.fileName;
    if (!modelPath.isEmpty() && !QFileInfo(modelPath).isAbsolute())
    {
        modelPath = QDir(visionDirPath()).filePath(info.fileName);
    }
    if (modelPath.isEmpty() || !QFileInfo::exists(modelPath))
    {
        const QString message = QStringLiteral("模型文件不存在：%1").arg(modelPath);
        if (errorMessage)
        {
            *errorMessage = message;
        }
        return false;
    }

    const QString scriptPath = resolveWorkerScript();
    if (!QFileInfo::exists(scriptPath))
    {
        const QString message = QStringLiteral("缺少 YOLO 驱动脚本：%1（请重新 CMake 配置后编译）").arg(scriptPath);
        if (errorMessage)
        {
            *errorMessage = message;
        }
        return false;
    }

    const QString workDir = visionDirPath();
    const QString configDir = QDir(workDir).filePath(QStringLiteral(".ultralytics"));
    // 实时识别优先流畅：推理尺寸取模型输入尺寸与上限的较小值
    const int imgsz = qBound(160, qMin(qMax(info.inputWidth, info.inputHeight), kMaxInferImgsz), 640);
    const int threshold = qBound(1, info.thresholdPercent, 100);
    QStringList args;
    args << scriptPath
         << QStringLiteral("--mode") << QStringLiteral("serve")
         << QStringLiteral("--model") << modelPath
         << QStringLiteral("--imgsz") << QString::number(imgsz)
         << QStringLiteral("--conf") << QString::number(static_cast<double>(threshold) / 100.0, 'f', 2)
         << QStringLiteral("--device") << QStringLiteral("auto")
         << QStringLiteral("--config-dir") << configDir;
    const QString repo = resolveYoloRepo();
    if (!repo.isEmpty())
    {
        args << QStringLiteral("--repo") << repo;
    }
    const QString python = resolvePythonExecutable();

    bool ok = false;
    QString error;
    QMetaObject::invokeMethod(_d->worker, [this, &python, &args, &workDir, &configDir, threshold, &ok, &error]() {
        if (_d && _d->worker)
        {
            ok = _d->worker->loadSync(python, args, workDir, configDir, threshold);
            error = _d->worker->lastError;
        }
    }, Qt::BlockingQueuedConnection);
    _d->loadedFlag.storeRelease(ok ? 1 : 0);
    _d->busy.storeRelease(0);
    if (!ok)
    {
        if (errorMessage)
        {
            *errorMessage = error.isEmpty() ? QStringLiteral("YOLO 推理进程启动失败") : error;
        }
        return false;
    }
    return true;
}

/**
 * @brief 同步推理一帧（阻塞调用线程；实时预览请使用 classifyAsync）
 */
Ywa_ExternalModelRunner::Result Ywa_ExternalModelRunner::classify(const QImage& frame)
{
    Result result;
    if (!_d || !_d->worker || !isLoaded())
    {
        result.error = QStringLiteral("YOLO 推理进程未运行");
        return result;
    }
    QMetaObject::invokeMethod(_d->worker, [this, &frame, &result]() {
        if (_d && _d->worker)
        {
            result = _d->worker->classifySync(frame);
        }
    }, Qt::BlockingQueuedConnection);
    return result;
}

/**
 * @brief 异步推理一帧：已有任务进行中时直接丢弃返回 false（只推理最新画面），完成后在界面线程回调
 */
bool Ywa_ExternalModelRunner::classifyAsync(const QImage& frame, std::function<void(const Result&)> callback)
{
    if (!_d || !_d->worker || !isLoaded() || frame.isNull())
    {
        return false;
    }
    if (_d->busy.fetchAndStoreOrdered(1) != 0)
    {
        return false;
    }
    Private* d = _d;
    QMetaObject::invokeMethod(d->worker, [d, frame, callback]() {
        if (!d->worker)
        {
            d->busy.storeRelease(0);
            return;
        }
        Result result = d->worker->classifySync(frame);
        d->busy.storeRelease(0);
        if (callback && QCoreApplication::instance())
        {
            QMetaObject::invokeMethod(QCoreApplication::instance(), [callback, result]() {
                callback(result);
            }, Qt::QueuedConnection);
        }
    }, Qt::QueuedConnection);
    return true;
}

/**
 * @brief 展开外部模型指令：\n \r \t 转义，% / %1 = 类别编号，%n = 模型名，%c = 置信度百分比，%% = 百分号
 */
QByteArray Ywa_ExternalModelRunner::expandCommand(const QString& format, int classIndex, const QString& modelName,
                                                  float confidence)
{
    QString text = format;
    text.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
    text.replace(QStringLiteral("\\r"), QStringLiteral("\r"));
    text.replace(QStringLiteral("\\t"), QStringLiteral("\t"));

    const QString number = QString::number(classIndex);
    const QString confidenceText = QString::number(qRound(confidence * 100.0f));
    QString expanded;
    expanded.reserve(text.size() + 16);
    for (int i = 0; i < text.size(); ++i)
    {
        const QChar ch = text.at(i);
        if (ch != QLatin1Char('%'))
        {
            expanded.append(ch);
            continue;
        }
        if (i + 1 < text.size())
        {
            const QChar next = text.at(i + 1);
            if (next == QLatin1Char('%'))
            {
                expanded.append(QLatin1Char('%'));
                ++i;
                continue;
            }
            if (next == QLatin1Char('n') || next == QLatin1Char('N'))
            {
                expanded.append(modelName);
                ++i;
                continue;
            }
            if (next == QLatin1Char('c') || next == QLatin1Char('C'))
            {
                expanded.append(confidenceText);
                ++i;
                continue;
            }
            if (next == QLatin1Char('1'))
            {
                expanded.append(number);
                ++i;
                continue;
            }
        }
        expanded.append(number);
    }
    text = expanded;
    if (!text.endsWith(QLatin1Char('\n')))
    {
        text.append(QLatin1Char('\n'));
    }
    return text.toUtf8();
}
