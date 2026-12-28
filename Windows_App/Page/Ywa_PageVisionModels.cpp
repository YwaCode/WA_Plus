#include "Ywa_PageVisionModels.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTimer>
#include <QVBoxLayout>

#include "ElaComboBox.h"
#include "ElaLineEdit.h"
#include "ElaMenu.h"
#include "ElaMessageBar.h"
#include "ElaPlainTextEdit.h"
#include "ElaProgressBar.h"
#include "ElaPushButton.h"
#include "ElaSpinBox.h"
#include "ElaTabWidget.h"
#include "ElaText.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_DatasetCrypto.h"
#include "Ywa_DatasetMaker.h"
#include "Ywa_ExternalVision.h"

namespace
{
constexpr int kControlHeight = 38;
constexpr int kMessageDisplayMsec = 3200;
constexpr const char* kDefaultYoloRepo = "D:/FuckingApp/yolo26/ultralytics-main";
constexpr const char* kDefaultYoloWeights = "D:/FuckingApp/yolo26/weights/yolo26n.pt";

QString workerScriptPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("yolo/ywa_yolo.py"));
}

// 从 YOLO 数据集的 data.yaml 中解析目标类别名称（names: [...] 行内列表 / names: 缩进列表 / 字典）
QStringList parseClassNamesFromYaml(const QString& yamlPath)
{
    QStringList names;
    QFile file(yamlPath);
    if (!file.open(QIODevice::ReadOnly))
    {
        return names;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    auto unquote = [](QString value) {
        value = value.trimmed();
        if (value.size() >= 2
            && ((value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\'')))
                || (value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"')))))
        {
            value = value.mid(1, value.size() - 2);
        }
        return value;
    };

    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\\r\\n]+")));
    bool inNamesBlock = false;
    for (const QString& line : lines)
    {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')))
        {
            continue;
        }
        const bool indented = line.startsWith(QLatin1Char(' ')) || line.startsWith(QLatin1Char('\t'));
        if (!inNamesBlock)
        {
            if (trimmed.startsWith(QStringLiteral("names:")))
            {
                QString rest = trimmed.mid(6).trimmed();
                if (rest.startsWith(QLatin1Char('#')))
                {
                    rest.clear();
                }
                if (!rest.isEmpty())
                {
                    // 行内列表：names: [a, b] / names: [0: a, 1: b] / names: {0: a, 1: b}
                    if (rest.startsWith(QLatin1Char('[')) && rest.endsWith(QLatin1Char(']')))
                    {
                        rest = rest.mid(1, rest.size() - 2);
                    }
                    else if (rest.startsWith(QLatin1Char('{')) && rest.endsWith(QLatin1Char('}')))
                    {
                        rest = rest.mid(1, rest.size() - 2);
                    }
                    const QStringList parts = rest.split(QLatin1Char(','), Qt::SkipEmptyParts);
                    for (QString part : parts)
                    {
                        const int colon = part.indexOf(QLatin1Char(':'));
                        if (colon >= 0)
                        {
                            part = part.mid(colon + 1);
                        }
                        const QString name = unquote(part);
                        if (!name.isEmpty())
                        {
                            names.append(name);
                        }
                    }
                }
                else
                {
                    inNamesBlock = true;
                }
                continue;
            }
            continue;
        }

        // names 块：遇到非缩进行说明块结束
        if (!indented)
        {
            inNamesBlock = false;
            continue;
        }
        QString item = trimmed;
        if (item.startsWith(QLatin1Char('-')))
        {
            item = item.mid(1).trimmed();
        }
        else
        {
            const int colon = item.indexOf(QLatin1Char(':'));
            if (colon >= 0)
            {
                item = item.mid(colon + 1).trimmed();
            }
        }
        const QString name = unquote(item);
        if (!name.isEmpty())
        {
            names.append(name);
        }
    }
    return names;
}
} // namespace

Ywa_PageVisionModels::Ywa_PageVisionModels(QWidget* parent)
    : QWidget(parent)
{
    _progressTimer = new QTimer(this);
    _progressTimer->setInterval(800);
    connect(_progressTimer, &QTimer::timeout, this, &Ywa_PageVisionModels::pollTrainingProgress);

    initUi();

    _stopButton->setEnabled(false);
    _exportButton->setEnabled(false);

    // 异步检测是否有可用 CUDA 显卡：有才显示 CPU / GPU 选择控件
    detectComputeDevice();
}

Ywa_PageVisionModels::~Ywa_PageVisionModels()
{
    if (_progressTimer)
    {
        _progressTimer->stop();
    }
    if (_process)
    {
        if (_process->state() != QProcess::NotRunning)
        {
            _process->kill();
            _process->waitForFinished(500);
        }
    }
}

/**
 * @brief 构建居中的训练面板：路径行 + 参数行 + 按钮行 + 进度 + 日志
 * @details 整体放在“模型训练 / 数据集制作”两个标签页里；训练页顶部右侧“制作数据集”按钮可切到数据集制作标签页
 */
void Ywa_PageVisionModels::initUi()
{
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(8, 8, 8, 8);
    outerLayout->setSpacing(0);

    _tabWidget = new ElaTabWidget(this);
    _tabWidget->setTabsClosable(false);
    _tabWidget->setMovable(false);
    outerLayout->addWidget(_tabWidget, 1);

    // ---------------- 标签页 1：模型训练（原有训练界面）
    auto* trainPage = new QWidget(_tabWidget);
    auto* rootLayout = new QVBoxLayout(trainPage);
    rootLayout->setContentsMargins(16, 12, 16, 16);
    rootLayout->setSpacing(0);

    // 顶部右侧“制作数据集”按钮：点击进入“数据集制作”标签页
    auto* topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->addStretch(1);
    auto* makeDatasetButton = new ElaPushButton(QStringLiteral("制作数据集"), trainPage);
    makeDatasetButton->setFixedSize(116, kControlHeight);
    makeDatasetButton->setBorderRadius(6);
    makeDatasetButton->setToolTip(QStringLiteral("进入数据集制作标签页：打开图片文件夹、画框标注并生成 YOLO 数据集"));
    connect(makeDatasetButton, &ElaPushButton::clicked, this, [this]() {
        if (_tabWidget)
        {
            _tabWidget->setCurrentIndex(1);
        }
    });
    topRow->addWidget(makeDatasetButton);
    rootLayout->addLayout(topRow);

    rootLayout->addStretch(1);

    auto* centerRow = new QHBoxLayout();
    centerRow->setSpacing(0);
    centerRow->addStretch(1);

    auto* card = new QWidget(trainPage);
    card->setMinimumWidth(640);
    card->setMaximumWidth(900);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(24, 20, 24, 20);
    cardLayout->setSpacing(14);

    auto addLabeledRow = [card, cardLayout](const QString& labelText, QWidget* editor) {
        auto* row = new QHBoxLayout();
        row->setSpacing(12);
        auto* label = new ElaText(labelText, card);
        label->setTextPixelSize(13);
        label->setFixedWidth(72);
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(label);
        row->addWidget(editor, 1);
        cardLayout->addLayout(row);
    };

    auto makePathRow = [card](ElaLineEdit*& edit, ElaPushButton*& button, const QString& placeholder,
                              const QString& tooltip) {
        auto* container = new QWidget(card);
        auto* layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(8);
        edit = new ElaLineEdit(container);
        edit->setFixedHeight(kControlHeight);
        edit->setReadOnly(true);
        edit->setPlaceholderText(placeholder);
        edit->setToolTip(tooltip);
        button = new ElaPushButton(QStringLiteral("选择"), container);
        button->setFixedSize(76, kControlHeight);
        button->setToolTip(tooltip);
        layout->addWidget(edit, 1);
        layout->addWidget(button);
        return container;
    };

    addLabeledRow(QStringLiteral("数据集"),
                  makePathRow(_datasetEdit, _datasetButton, QStringLiteral("选择数据集文件夹 / .ywa 文件"),
                              QStringLiteral("支持通用 YOLO 数据集文件夹（含 data.yaml）或本软件的 .ywa 加密数据集文件")));
    addLabeledRow(QStringLiteral("基础模型"),
                  makePathRow(_modelEdit, _modelButton, QStringLiteral("选择基础模型（.pt / .yaml）"),
                              QStringLiteral("预训练权重或模型配置，默认使用 yolo26n.pt")));
    addLabeledRow(QStringLiteral("保存目录"),
                  makePathRow(_saveDirEdit, _saveDirButton, QStringLiteral("选择训练输出目录"),
                              QStringLiteral("训练产生的权重、日志与结果全部保存在该目录")));

    auto* nameEdit = new ElaLineEdit(card);
    nameEdit->setFixedHeight(kControlHeight);
    nameEdit->setText(QStringLiteral("gesture_yolo"));
    nameEdit->setToolTip(QStringLiteral("本次训练的名称（输出子目录与导出默认文件名）"));
    _nameEdit = nameEdit;
    addLabeledRow(QStringLiteral("模型名称"), nameEdit);

    // 参数行：居中排列
    auto* paramsRow = new QHBoxLayout();
    paramsRow->setSpacing(22);
    auto makeParam = [card](const QString& labelText, QWidget* control, const QString& tooltip) {
        auto* group = new QWidget(card);
        auto* layout = new QHBoxLayout(group);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);
        auto* label = new ElaText(labelText, group);
        label->setTextPixelSize(13);
        control->setToolTip(tooltip);
        layout->addWidget(label);
        layout->addWidget(control);
        return group;
    };

    _epochsSpin = new ElaSpinBox(card);
    _epochsSpin->setFixedHeight(36);
    // ElaSpinBox 右侧上下按钮会占用约一个控件高度的宽度，留足宽度才能完整显示数字
    _epochsSpin->setFixedWidth(115);
    _epochsSpin->setRange(1, 1000);
    _epochsSpin->setValue(60);

    _imgszBox = new ElaComboBox(card);
    _imgszBox->setFixedHeight(36);
    _imgszBox->setFixedWidth(176);
    // 训练输入尺寸（长边像素）：内置常见电脑 / 摄像头分辨率对应的尺寸，文字标明实际分辨率便于选择
    _imgszBox->addItem(QStringLiteral("320 · 极速"), 320);
    _imgszBox->addItem(QStringLiteral("416 · 快速"), 416);
    _imgszBox->addItem(QStringLiteral("512 · 均衡"), 512);
    _imgszBox->addItem(QStringLiteral("640 · 480P VGA"), 640);
    _imgszBox->addItem(QStringLiteral("800 · 800×600"), 800);
    _imgszBox->addItem(QStringLiteral("1024 · 1024×768"), 1024);
    _imgszBox->addItem(QStringLiteral("1280 · 720P"), 1280);
    _imgszBox->addItem(QStringLiteral("1920 · 1080P（慢）"), 1920);
    _imgszBox->setCurrentIndex(3);

    _batchSpin = new ElaSpinBox(card);
    _batchSpin->setFixedHeight(36);
    _batchSpin->setFixedWidth(108);
    _batchSpin->setRange(1, 64);
    _batchSpin->setValue(8);

    paramsRow->addStretch(1);
    paramsRow->addWidget(makeParam(QStringLiteral("训练轮数"), _epochsSpin, QStringLiteral("训练 epoch 数量，越多越慢但更充分")));
    paramsRow->addWidget(makeParam(QStringLiteral("图像尺寸"), _imgszBox,
                                   QStringLiteral("训练 / 推理输入尺寸（长边像素，按正方形等比缩放）：已内置常见电脑分辨率 "
                                                  "640=640×480(VGA)、800=800×600、1024=1024×768、1280=1280×720(720P)、"
                                                  "1920=1920×1080(1080P)；越大越准但训练越慢，CPU 建议 640 及以下")));
    paramsRow->addWidget(makeParam(QStringLiteral("批次"), _batchSpin, QStringLiteral("每次迭代的图片数量，CPU 建议 4~8；检测到显卡并启用 GPU 加速后可适当增大到 16~32")));
    paramsRow->addStretch(1);
    cardLayout->addLayout(paramsRow);

    // 操作按钮行：居中
    auto* buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(12);
    buttonRow->addStretch(1);

    _startButton = new ElaPushButton(QStringLiteral("开始训练"), card);
    _startButton->setFixedSize(124, kControlHeight);
    _startButton->setBorderRadius(6);
    _startButton->setToolTip(QStringLiteral("按当前配置开始本地训练"));

    _stopButton = new ElaPushButton(QStringLiteral("停止"), card);
    _stopButton->setFixedSize(88, kControlHeight);
    _stopButton->setBorderRadius(6);
    _stopButton->setToolTip(QStringLiteral("停止当前训练"));

    _exportButton = new ElaPushButton(QStringLiteral("导出模型…"), card);
    _exportButton->setFixedSize(120, kControlHeight);
    _exportButton->setBorderRadius(6);
    _exportButton->setToolTip(QStringLiteral("把训练好的 best.pt 导出到自选路径（.onnx / .pt）"));

    // 训练设备选择：只有检测到可用 NVIDIA 显卡时才显示（默认隐藏，无显卡电脑界面保持原样）
    _deviceBox = new ElaComboBox(card);
    _deviceBox->setFixedHeight(36);
    _deviceBox->setFixedWidth(150);
    _deviceBox->addItem(QStringLiteral("CPU"), QStringLiteral("cpu"));
    _deviceBox->setToolTip(QStringLiteral("选择训练使用的计算设备：检测到可用显卡时可选 GPU 加速，否则自动使用 CPU"));
    _deviceGroup = makeParam(QStringLiteral("训练设备"), _deviceBox,
                             QStringLiteral("选择训练使用的计算设备：有可用 NVIDIA 显卡并已启用 CUDA 时可选 GPU（训练快很多），"
                                            "也可手动切回 CPU；没有显卡的电脑不显示此选项，自动使用 CPU"));
    _deviceGroup->hide();

    buttonRow->addStretch(1);
    buttonRow->addWidget(_deviceGroup);
    buttonRow->addWidget(_startButton);
    buttonRow->addWidget(_stopButton);
    buttonRow->addWidget(_exportButton);
    buttonRow->addStretch(1);
    cardLayout->addLayout(buttonRow);

    // 进度行：整行默认隐藏（不显示空进度条与“就绪”），只在训练 / 导出（模型加载处理）进行中显示
    _progressPanel = new QWidget(card);
    auto* progressRow = new QHBoxLayout(_progressPanel);
    progressRow->setContentsMargins(0, 0, 0, 0);
    progressRow->setSpacing(10);
    _progressBar = new ElaProgressBar(_progressPanel);
    _progressBar->setFixedHeight(12);
    _progressBar->setRange(0, 100);
    _progressBar->setValue(0);
    _progressBar->setToolTip(QStringLiteral("训练进度"));
    _statusText = new ElaText(QString(), _progressPanel);
    _statusText->setTextPixelSize(12);
    _statusText->setMinimumWidth(120);
    _statusText->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    progressRow->addWidget(_progressBar, 1);
    progressRow->addWidget(_statusText);
    cardLayout->addWidget(_progressPanel);
    _progressPanel->hide();

    // 日志
    _logEdit = new ElaPlainTextEdit(card);
    _logEdit->setReadOnly(true);
    _logEdit->setFixedHeight(180);
    _logEdit->setMaximumBlockCount(600);
    _logEdit->setToolTip(QStringLiteral("训练与导出输出日志"));
    cardLayout->addWidget(_logEdit);

    centerRow->addWidget(card, 12);
    centerRow->addStretch(1);
    rootLayout->addLayout(centerRow);
    rootLayout->addStretch(1);

    connect(_datasetButton, &ElaPushButton::clicked, this, &Ywa_PageVisionModels::browseDataset);
    connect(_modelButton, &ElaPushButton::clicked, this, &Ywa_PageVisionModels::browseBaseModel);
    connect(_saveDirButton, &ElaPushButton::clicked, this, &Ywa_PageVisionModels::browseSaveDir);
    connect(_startButton, &ElaPushButton::clicked, this, &Ywa_PageVisionModels::startTraining);
    connect(_stopButton, &ElaPushButton::clicked, this, &Ywa_PageVisionModels::stopTraining);
    connect(_exportButton, &ElaPushButton::clicked, this, &Ywa_PageVisionModels::exportModel);

    // 默认基础模型：已下载的 yolo26n.pt
    if (QFileInfo::exists(QString::fromLatin1(kDefaultYoloWeights)))
    {
        _modelEdit->setText(QString::fromLatin1(kDefaultYoloWeights));
    }

    _tabWidget->addTab(trainPage, QStringLiteral("模型训练"));

    // ---------------- 标签页 2：数据集制作
    _datasetMaker = new Ywa_DatasetMaker(_tabWidget);
    connect(_datasetMaker, &Ywa_DatasetMaker::datasetReady, this, [this](const QString& datasetDir) {
        if (_datasetEdit)
        {
            _datasetEdit->setText(QDir::toNativeSeparators(datasetDir));
        }
        if (_tabWidget)
        {
            _tabWidget->setCurrentIndex(0);
        }
        showMessage(true, QStringLiteral("数据集已生成"),
                    QStringLiteral("已生成加密数据集并填入训练页：%1").arg(QDir::toNativeSeparators(datasetDir)));
    });
    _tabWidget->addTab(_datasetMaker, QStringLiteral("数据集制作"));
    _tabWidget->setCurrentIndex(0);
}

QString Ywa_PageVisionModels::pythonExecutable() const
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

QString Ywa_PageVisionModels::ultralyticsRepo() const
{
    const QString repo = QString::fromLatin1(kDefaultYoloRepo);
    if (QFileInfo::exists(repo + QStringLiteral("/ultralytics/__init__.py")))
    {
        return repo;
    }
    return QString();
}

/**
 * @brief 在所选数据集文件夹中查找 data.yaml（支持 data.yml / dataset.yaml / 唯一 yaml）
 */
QString Ywa_PageVisionModels::datasetYamlFromDir(const QString& dir) const
{
    if (dir.isEmpty())
    {
        return {};
    }
    const QFileInfo info(dir);
    if (info.isFile() && (dir.endsWith(QStringLiteral(".yaml"), Qt::CaseInsensitive)
                          || dir.endsWith(QStringLiteral(".yml"), Qt::CaseInsensitive)))
    {
        return info.absoluteFilePath();
    }
    const QDir directory(dir);
    if (!directory.exists())
    {
        return {};
    }
    const QStringList names = {QStringLiteral("data.yaml"), QStringLiteral("data.yml"),
                               QStringLiteral("dataset.yaml"), QStringLiteral("dataset.yml")};
    for (const QString& name : names)
    {
        const QString path = directory.filePath(name);
        if (QFileInfo::exists(path))
        {
            return path;
        }
    }
    const QFileInfoList yamls = directory.entryInfoList({QStringLiteral("*.yaml"), QStringLiteral("*.yml")}, QDir::Files);
    if (yamls.size() == 1)
    {
        return yamls.first().absoluteFilePath();
    }
    return {};
}

void Ywa_PageVisionModels::browseDataset()
{
    // 选择导入方式：通用 YOLO 数据集文件夹 或 本软件的 .ywa 加密数据集文件
    ElaMenu menu(this);
    QAction* folderAction = menu.addAction(QStringLiteral("通用数据集文件夹…"));
    QAction* ywaAction = menu.addAction(QStringLiteral(".ywa 加密数据集文件…"));
    QAction* chosen = nullptr;
    if (_datasetButton)
    {
        chosen = menu.exec(_datasetButton->mapToGlobal(QPoint(0, _datasetButton->height())));
    }
    if (!chosen)
    {
        return;
    }

    if (chosen == folderAction)
    {
        const QString startDir = QFileInfo(_datasetEdit->text()).absolutePath();
        const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择数据集文件夹"), startDir,
                                                              QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
        if (dir.isEmpty())
        {
            return;
        }
        if (datasetYamlFromDir(dir).isEmpty())
        {
            showMessage(false, QStringLiteral("数据集无效"), QStringLiteral("所选文件夹中未找到 data.yaml"));
            return;
        }
        _datasetEdit->setText(QDir::toNativeSeparators(dir));
    }
    else if (chosen == ywaAction)
    {
        QString startDir = QFileInfo(_datasetEdit->text()).absolutePath();
        if (startDir.isEmpty() || !QDir(startDir).exists())
        {
            startDir = (_saveDirEdit && !_saveDirEdit->text().trimmed().isEmpty())
                ? _saveDirEdit->text().trimmed()
                : QDir::homePath();
        }
        const QString file = QFileDialog::getOpenFileName(this, QStringLiteral("选择 .ywa 加密数据集"), startDir,
                                                          QStringLiteral("YWA 加密数据集 (*.ywa)"));
        if (file.isEmpty())
        {
            return;
        }
        QString error;
        if (!Ywa_DatasetCrypto::isValidArchive(file, &error))
        {
            showMessage(false, QStringLiteral("无法导入"),
                        error.isEmpty() ? QStringLiteral("不是有效的 .ywa 数据集文件") : error);
            return;
        }
        _datasetEdit->setText(QDir::toNativeSeparators(file));
    }
}

void Ywa_PageVisionModels::browseBaseModel()
{
    QString startDir = QFileInfo(_modelEdit->text()).absolutePath();
    if (startDir.isEmpty() || !QDir(startDir).exists())
    {
        startDir = QStringLiteral("D:/FuckingApp/yolo26/weights");
    }
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("选择基础模型"), startDir,
                                                      QStringLiteral("YOLO 模型 (*.pt *.yaml *.yml);;所有文件 (*.*)"));
    if (path.isEmpty())
    {
        return;
    }
    _modelEdit->setText(QDir::toNativeSeparators(path));
}

void Ywa_PageVisionModels::browseSaveDir()
{
    const QString startDir = _saveDirEdit->text().trimmed();
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择训练保存目录"), startDir,
                                                          QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (dir.isEmpty())
    {
        return;
    }
    _saveDirEdit->setText(QDir::toNativeSeparators(dir));
}

/**
 * @brief 启动子进程并连接输出 / 结束信号
 */
void Ywa_PageVisionModels::startProcess(const QStringList& args, const QString& workDir, const QString& configDir)
{
    auto* process = new QProcess(this);
    _process = process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    env.insert(QStringLiteral("YOLO_CONFIG_DIR"), configDir);
    process->setProcessEnvironment(env);
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setWorkingDirectory(workDir);
    connect(process, &QProcess::readyReadStandardOutput, this, &Ywa_PageVisionModels::onReadyRead);
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &Ywa_PageVisionModels::onFinished);
    connect(process, &QProcess::errorOccurred, this, &Ywa_PageVisionModels::onErrorOccurred);
    process->start(pythonExecutable(), args);
}

/**
 * @brief 开始训练：校验输入 → 组装 ultralytics 训练参数 → 启动 Python 进程
 */
void Ywa_PageVisionModels::startTraining()
{
    if (_busy)
    {
        return;
    }
    const QString datasetInput = _datasetEdit->text().trimmed();
    QString yaml;
    if (Ywa_DatasetCrypto::isYwaFile(datasetInput))
    {
        // .ywa 加密数据集：先解密解包到视觉模型目录 unpacked/<名称>，再取其中的 data.yaml
        QString cryptoError;
        yaml = Ywa_DatasetCrypto::unpackToVisionDir(datasetInput, &cryptoError);
        if (yaml.isEmpty())
        {
            showMessage(false, QStringLiteral("加密数据集无法读取"),
                        cryptoError.isEmpty() ? QStringLiteral("请确认 .ywa 数据集文件完整") : cryptoError);
            return;
        }
    }
    else
    {
        yaml = datasetYamlFromDir(datasetInput);
    }
    if (yaml.isEmpty())
    {
        showMessage(false, QStringLiteral("数据集无效"),
                    QStringLiteral("请选择包含 data.yaml 的数据集文件夹或 .ywa 加密数据集文件"));
        return;
    }
    const QString modelPath = _modelEdit->text().trimmed();
    if (modelPath.isEmpty() || !QFileInfo::exists(modelPath))
    {
        showMessage(false, QStringLiteral("基础模型无效"), QStringLiteral("请选择存在的基础模型文件"));
        return;
    }
    const QString saveDir = _saveDirEdit->text().trimmed();
    if (saveDir.isEmpty())
    {
        showMessage(false, QStringLiteral("未选择保存目录"), QStringLiteral("请先选择训练结果保存目录"));
        return;
    }
    const QString script = workerScriptPath();
    if (!QFileInfo::exists(script))
    {
        showMessage(false, QStringLiteral("缺少驱动脚本"),
                    QStringLiteral("未找到 %1，请重新 CMake 配置后编译").arg(QDir::toNativeSeparators(script)));
        return;
    }

    QString name = _nameEdit->text().trimmed();
    if (name.isEmpty())
    {
        name = QStringLiteral("gesture_yolo");
    }
    name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\s]+")), QStringLiteral("_"));

    const int epochs = _epochsSpin->value();
    const int imgsz = _imgszBox->currentData().toInt();
    const QString saveDirAbs = QDir(saveDir).absolutePath();

    _outputBuffer.clear();
    _logEdit->clear();
    _bestModelPath.clear();
    _activeYaml = yaml;
    _runDir = QDir(saveDirAbs).filePath(name);
    _totalEpochs = epochs;
    _exporting = false;
    _stopRequested = false;
    _progressPanel->setVisible(true);
    _progressBar->setValue(0);
    _statusText->setText(QStringLiteral("训练中 0/%1").arg(epochs));

    QStringList args;
    args << script << QStringLiteral("--mode") << QStringLiteral("train")
         << QStringLiteral("--model") << modelPath
         << QStringLiteral("--data") << yaml
         << QStringLiteral("--project") << saveDirAbs
         << QStringLiteral("--name") << name
         << QStringLiteral("--epochs") << QString::number(epochs)
         << QStringLiteral("--imgsz") << QString::number(imgsz)
         << QStringLiteral("--batch") << QString::number(_batchSpin->value())
         << QStringLiteral("--device")
         << (_deviceBox ? _deviceBox->currentData().toString() : QStringLiteral("cpu"))
         << QStringLiteral("--config-dir") << QDir(saveDirAbs).filePath(QStringLiteral(".ultralytics"));
    const QString repo = ultralyticsRepo();
    if (!repo.isEmpty())
    {
        args << QStringLiteral("--repo") << repo;
    }

    setBusy(true);
    appendLog(QStringLiteral("> 开始训练：%1").arg(QDir::toNativeSeparators(modelPath)));
    startProcess(args, saveDirAbs, QDir(saveDirAbs).filePath(QStringLiteral(".ultralytics")));
    _progressTimer->start(800);
}

void Ywa_PageVisionModels::stopTraining()
{
    if (!_process || !_busy || _exporting)
    {
        return;
    }
    _stopRequested = true;
    _statusText->setText(QStringLiteral("正在停止…"));
    _process->kill();
}

/**
 * @brief 导出模型：选择保存路径 → 调用 Python 导出（.pt 直接复制，.onnx 由 ultralytics 导出）
 */
void Ywa_PageVisionModels::exportModel()
{
    if (_busy)
    {
        return;
    }
    if (_bestModelPath.isEmpty() || !QFileInfo::exists(_bestModelPath))
    {
        showMessage(false, QStringLiteral("无法导出"), QStringLiteral("请先完成一次训练"));
        return;
    }
    const QString script = workerScriptPath();
    if (!QFileInfo::exists(script))
    {
        showMessage(false, QStringLiteral("缺少驱动脚本"), QStringLiteral("未找到 yolo/ywa_yolo.py"));
        return;
    }

    QString base = _nameEdit->text().trimmed();
    if (base.isEmpty())
    {
        base = QStringLiteral("gesture_yolo");
    }
    base.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\s]+")), QStringLiteral("_"));
    const QString startDir = QFileInfo(_bestModelPath).absolutePath();
    QString output = QFileDialog::getSaveFileName(this, QStringLiteral("导出模型"),
                                                  QDir(startDir).filePath(base + QStringLiteral(".onnx")),
                                                  QStringLiteral("ONNX 模型 (*.onnx);;PyTorch 模型 (*.pt)"));
    if (output.isEmpty())
    {
        return;
    }
    if (!output.endsWith(QStringLiteral(".onnx"), Qt::CaseInsensitive)
        && !output.endsWith(QStringLiteral(".pt"), Qt::CaseInsensitive))
    {
        output += QStringLiteral(".onnx");
    }

    _outputBuffer.clear();
    _logEdit->clear();
    _exporting = true;
    _stopRequested = false;
    _progressPanel->setVisible(true);
    _progressBar->setValue(0);
    _statusText->setText(QStringLiteral("导出中…"));

    const QString workDir = QFileInfo(_bestModelPath).absolutePath();
    QStringList args;
    args << script << QStringLiteral("--mode") << QStringLiteral("export")
         << QStringLiteral("--model") << _bestModelPath
         << QStringLiteral("--output") << output
         << QStringLiteral("--imgsz") << QString::number(_imgszBox->currentData().toInt())
         << QStringLiteral("--config-dir") << QDir(workDir).filePath(QStringLiteral(".ultralytics"));
    const QString repo = ultralyticsRepo();
    if (!repo.isEmpty())
    {
        args << QStringLiteral("--repo") << repo;
    }

    setBusy(true);
    appendLog(QStringLiteral("> 导出模型到：%1").arg(QDir::toNativeSeparators(output)));
    startProcess(args, workDir, QDir(workDir).filePath(QStringLiteral(".ultralytics")));
}

void Ywa_PageVisionModels::onReadyRead()
{
    if (!_process)
    {
        return;
    }
    _outputBuffer.append(_process->readAllStandardOutput());
    while (true)
    {
        const int nl = _outputBuffer.indexOf('\n');
        const int cr = _outputBuffer.indexOf('\r');
        int cut = -1;
        if (nl >= 0 && cr >= 0)
        {
            cut = qMin(nl, cr);
        }
        else if (nl >= 0)
        {
            cut = nl;
        }
        else if (cr >= 0)
        {
            cut = cr;
        }
        if (cut < 0)
        {
            break;
        }
        const QString line = QString::fromUtf8(_outputBuffer.left(cut)).trimmed();
        _outputBuffer.remove(0, cut + 1);
        if (!line.isEmpty())
        {
            appendLog(line);
        }
    }
    if (_outputBuffer.size() > 65536)
    {
        _outputBuffer.clear();
    }
}

void Ywa_PageVisionModels::appendLog(const QString& text)
{
    if (!_logEdit)
    {
        return;
    }
    QString line = text;
    if (line.size() > 600)
    {
        line = line.left(600) + QStringLiteral("…");
    }
    _logEdit->appendPlainText(line);
}

/**
 * @brief 轮询 results.csv 以更新进度（每 800ms 一次）
 */
void Ywa_PageVisionModels::pollTrainingProgress()
{
    if (_exporting || _runDir.isEmpty() || _totalEpochs <= 0)
    {
        return;
    }
    QFile file(QDir(_runDir).filePath(QStringLiteral("results.csv")));
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
    {
        return;
    }
    int lines = 0;
    while (!file.atEnd())
    {
        if (!file.readLine().trimmed().isEmpty())
        {
            ++lines;
        }
    }
    file.close();
    const int done = qMax(0, lines - 1);
    const int percent = qBound(0, done * 100 / _totalEpochs, 99);
    _progressBar->setValue(percent);
    _statusText->setText(QStringLiteral("训练中 %1/%2").arg(qMin(done, _totalEpochs)).arg(_totalEpochs));
}

/**
 * @brief 进程结束：读取剩余日志、判断训练 / 导出结果；训练成功则登记 best.pt 到视觉模型列表
 */
void Ywa_PageVisionModels::onFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    if (!_process)
    {
        return;
    }
    _progressTimer->stop();
    _outputBuffer.append(_process->readAllStandardOutput());
    {
        const QString rest = QString::fromUtf8(_outputBuffer).trimmed();
        if (!rest.isEmpty())
        {
            const QStringList lines = rest.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
            for (const QString& line : lines)
            {
                appendLog(line.trimmed());
            }
        }
        _outputBuffer.clear();
    }
    _process->deleteLater();
    _process = nullptr;

    const bool wasExporting = _exporting;
    _exporting = false;
    const bool stopped = _stopRequested;
    _stopRequested = false;

    const bool normalExit = (exitStatus == QProcess::NormalExit && exitCode == 0);
    if (wasExporting)
    {
        if (normalExit)
        {
            _progressBar->setValue(100);
            _statusText->setText(QStringLiteral("导出完成"));
            showMessage(true, QStringLiteral("导出完成"), QStringLiteral("模型已保存到所选路径"));
        }
        else
        {
            _statusText->setText(QStringLiteral("导出失败"));
            showMessage(false, QStringLiteral("导出失败"),
                        QStringLiteral("详见日志输出（导出 ONNX 需在 Python 环境中安装 onnx 包）"));
        }
        setBusy(false);
        return;
    }

    // 训练结束：查找权重
    QString bestPath = QDir(_runDir).filePath(QStringLiteral("weights/best.pt"));
    if (!QFileInfo::exists(bestPath))
    {
        bestPath = QDir(_runDir).filePath(QStringLiteral("weights/last.pt"));
    }
    if (QFileInfo::exists(bestPath))
    {
        _bestModelPath = QDir::cleanPath(QFileInfo(bestPath).absoluteFilePath());
        registerTrainedModel(_bestModelPath);
        if (!stopped)
        {
            _progressBar->setValue(100);
            _statusText->setText(QStringLiteral("训练完成"));
        }
        else
        {
            _statusText->setText(QStringLiteral("已停止"));
        }
    }
    else
    {
        _statusText->setText(stopped ? QStringLiteral("已停止") : QStringLiteral("训练失败"));
    }
    setBusy(false);

    if (normalExit && !_bestModelPath.isEmpty() && !stopped)
    {
        showMessage(true, QStringLiteral("训练完成"),
                    QStringLiteral("权重已保存到 %1，可在“实时视觉识别”中选择该模型")
                        .arg(QDir::toNativeSeparators(_bestModelPath)));
    }
    else if (stopped)
    {
        showMessage(false, QStringLiteral("训练已停止"),
                    _bestModelPath.isEmpty() ? QStringLiteral("训练进程已终止")
                                             : QStringLiteral("已保留当前已生成的权重"));
    }
    else if (_bestModelPath.isEmpty())
    {
        showMessage(false, QStringLiteral("训练失败"), QStringLiteral("未生成 best.pt，详见日志输出"));
    }
}

void Ywa_PageVisionModels::onErrorOccurred(QProcess::ProcessError error)
{
    if (error != QProcess::FailedToStart)
    {
        return;
    }
    _progressTimer->stop();
    appendLog(QStringLiteral("无法启动 Python：%1").arg(pythonExecutable()));
    _statusText->setText(_exporting ? QStringLiteral("导出失败") : QStringLiteral("训练失败"));
    showMessage(false, QStringLiteral("无法启动训练进程"),
                QStringLiteral("请确认 Python 可执行文件存在：%1").arg(pythonExecutable()));
    if (_process)
    {
        _process->deleteLater();
        _process = nullptr;
    }
    _exporting = false;
    _stopRequested = false;
    setBusy(false);
}

/**
 * @brief 把训练得到的权重登记到视觉模型列表（fileName 保存绝对路径，不复制文件，不额外占用空间）
 */
void Ywa_PageVisionModels::registerTrainedModel(const QString& bestPath)
{
    const QString absPath = QDir::cleanPath(QFileInfo(bestPath).absoluteFilePath());
    QString name = _nameEdit->text().trimmed();
    if (name.isEmpty())
    {
        name = QStringLiteral("YOLO 模型");
    }
    const int imgsz = _imgszBox->currentData().toInt();
    const QString visionDir = Ywa_ConfigManager::instance()->visionDir();
    // 从本次训练使用的 data.yaml 读取目标类别名称，给每个类别生成默认发送指令
    const QStringList classNames = parseClassNamesFromYaml(_activeYaml);
    auto applyClasses = [&classNames](Ywa_VisionModelInfo& info) {
        if (!classNames.isEmpty())
        {
            info.classes = classNames;
        }
        for (const QString& className : info.classes)
        {
            if (className.isEmpty())
            {
                continue;
            }
            if (!info.classCommands.contains(className)
                || info.classCommands.value(className).trimmed().isEmpty())
            {
                info.classCommands.insert(className, QStringLiteral("CLASS: %1\\n").arg(className));
            }
        }
    };

    QVector<Ywa_VisionModelInfo> models;
    Ywa_ExternalVision::loadModels(models);
    bool found = false;
    for (Ywa_VisionModelInfo& info : models)
    {
        QString existing = info.fileName;
        if (!existing.isEmpty() && !QFileInfo(existing).isAbsolute())
        {
            existing = QDir(visionDir).filePath(existing);
        }
        if (!existing.isEmpty()
            && QDir::cleanPath(QFileInfo(existing).absoluteFilePath()).compare(absPath, Qt::CaseInsensitive) == 0)
        {
            info.name = name;
            info.fileName = absPath;
            info.inputWidth = imgsz;
            info.inputHeight = imgsz;
            info.thresholdPercent = 50;
            if (info.command.isEmpty())
            {
                info.command = QStringLiteral("CLASS: %\\n");
            }
            applyClasses(info);
            found = true;
            break;
        }
    }
    if (!found)
    {
        Ywa_VisionModelInfo info;
        info.id = Ywa_ExternalVision::makeModelId();
        info.name = name;
        info.fileName = absPath;
        info.inputWidth = imgsz;
        info.inputHeight = imgsz;
        info.thresholdPercent = 50;
        info.command = QStringLiteral("CLASS: %\\n");
        applyClasses(info);
        models.append(info);
    }
    Ywa_ExternalVision::saveModels(models);
}

void Ywa_PageVisionModels::setBusy(bool busy)
{
    _busy = busy;
    if (_startButton)
    {
        _startButton->setEnabled(!busy);
    }
    if (_stopButton)
    {
        _stopButton->setEnabled(busy && !_exporting);
    }
    if (_exportButton)
    {
        _exportButton->setEnabled(!busy && !_bestModelPath.isEmpty());
    }
    if (_datasetButton)
    {
        _datasetButton->setEnabled(!busy);
    }
    if (_modelButton)
    {
        _modelButton->setEnabled(!busy);
    }
    if (_saveDirButton)
    {
        _saveDirButton->setEnabled(!busy);
    }
    if (_epochsSpin)
    {
        _epochsSpin->setEnabled(!busy);
    }
    if (_imgszBox)
    {
        _imgszBox->setEnabled(!busy);
    }
    if (_batchSpin)
    {
        _batchSpin->setEnabled(!busy);
    }
    if (_deviceBox)
    {
        _deviceBox->setEnabled(!busy);
    }
    if (_nameEdit)
    {
        _nameEdit->setEnabled(!busy);
    }
    // 训练 / 导出结束后收起进度行，恢复默认的干净界面
    if (!busy && _progressPanel)
    {
        _progressPanel->setVisible(false);
        if (_statusText)
        {
            _statusText->clear();
        }
    }
}

/**
 * @brief 异步检测当前电脑是否有可用 CUDA 显卡
 * @details 用 Python 查询 torch.cuda.is_available() 与显卡名称：
 *          有显卡时在“训练设备”下拉中添加“GPU · 显卡名”选项并默认选中（同时保留 CPU 可手动切换）；
 *          没有显卡 / 查询失败时设备下拉保持隐藏，训练自动使用 CPU。
 */
void Ywa_PageVisionModels::detectComputeDevice()
{
    auto* proc = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    proc->setProcessEnvironment(env);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    const QString code = QStringLiteral(
        "import json\n"
        "try:\n"
        "    import torch\n"
        "    ok = bool(torch.cuda.is_available())\n"
        "    name = torch.cuda.get_device_name(0) if ok else ''\n"
        "except Exception:\n"
        "    ok = False\n"
        "    name = ''\n"
        "print('YWA_DEVICE ' + json.dumps({'gpu': ok, 'name': name}))\n");
    connect(proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, proc](int, QProcess::ExitStatus) {
                const QString output = QString::fromUtf8(proc->readAllStandardOutput());
                proc->deleteLater();
                bool hasGpu = false;
                QString gpuName;
                const QStringList lines = output.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
                for (const QString& line : lines)
                {
                    const QString trimmed = line.trimmed();
                    if (!trimmed.startsWith(QStringLiteral("YWA_DEVICE ")))
                    {
                        continue;
                    }
                    const QJsonDocument doc = QJsonDocument::fromJson(trimmed.mid(11).toUtf8());
                    if (doc.isObject())
                    {
                        const QJsonObject object = doc.object();
                        hasGpu = object.value(QStringLiteral("gpu")).toBool(false);
                        gpuName = object.value(QStringLiteral("name")).toString().trimmed();
                    }
                }
                if (!hasGpu || !_deviceBox || !_deviceGroup)
                {
                    return;
                }
                // 下拉里显示简短显卡名，完整名称放悬停提示
                QString shortName = gpuName;
                shortName.remove(QStringLiteral("NVIDIA "), Qt::CaseInsensitive);
                shortName.remove(QStringLiteral("GeForce "), Qt::CaseInsensitive);
                shortName.remove(QStringLiteral(" Laptop GPU"), Qt::CaseInsensitive);
                shortName = shortName.trimmed();
                if (shortName.isEmpty())
                {
                    shortName = QStringLiteral("GPU");
                }
                _deviceBox->addItem(QStringLiteral("GPU · %1").arg(shortName), QStringLiteral("0"));
                _deviceBox->setItemData(_deviceBox->count() - 1, gpuName, Qt::ToolTipRole);
                _deviceBox->setCurrentIndex(1);
                _deviceBox->setToolTip(QStringLiteral("当前可用显卡：%1\n选择 GPU 训练速度更快；选择 CPU 则强制使用处理器")
                                           .arg(gpuName));
                _deviceGroup->show();
            });
    connect(proc, &QProcess::errorOccurred, this, [proc](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
        {
            proc->deleteLater();
        }
    });
    proc->start(pythonExecutable(), QStringList() << QStringLiteral("-c") << code);
}

void Ywa_PageVisionModels::showMessage(bool success, const QString& title, const QString& text)
{
    if (success)
    {
        ElaMessageBar::success(ElaMessageBarType::TopRight, title, text, kMessageDisplayMsec, this);
    }
    else
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, title, text, 3600, this);
    }
}
