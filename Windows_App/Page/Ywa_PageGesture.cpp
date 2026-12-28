#include <QEvent>

#include "Ywa_PageGesture.h"

#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QPointer>
#include <QScrollArea>
#include <QSharedPointer>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaComboBox.h"
#include "ElaContentDialog.h"
#include "ElaDef.h"
#include "ElaLineEdit.h"
#include "ElaMenu.h"
#include "ElaMessageBar.h"
#include "ElaMultiSelectComboBox.h"
#include "ElaPushButton.h"
#include "ElaScrollArea.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ElaToggleButton.h"
#include "Ywa_CameraStreamManager.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_SerialManager.h"
#include "Ywa_TcpClientManager.h"
#include "Ywa_TcpServerManager.h"
#include "Ywa_UdpManager.h"
#include "Ywa_VerticalSplitter.h"
#include "Ywa_VideoView.h"

namespace
{
constexpr int kControlHeight = 32;
constexpr int kMessageDisplayMsec = 2200;
// 识别防抖：连续多少帧目标一致才认为稳定
constexpr int kStableFrameCount = 4;
// 连续多少帧未检测到目标就清空当前目标（允许同一目标再次触发）
constexpr int kNoHandResetFrames = 20;
// 同一目标最短重发间隔
constexpr qint64 kSameGestureCooldownMs = 1800;

QColor detectionColor(int classIndex)
{
    static const QColor colors[] = {
        QColor(0xff, 0x5a, 0x5a), QColor(0x36, 0xc8, 0x6a), QColor(0x4e, 0x9b, 0xff),
        QColor(0xff, 0xb8, 0x4d), QColor(0xb4, 0x7e, 0xff), QColor(0x36, 0xd1, 0xdc),
        QColor(0xff, 0x7a, 0xc8), QColor(0xa0, 0xd9, 0x11)
    };
    const int count = static_cast<int>(sizeof(colors) / sizeof(colors[0]));
    return colors[(classIndex >= 0 ? classIndex : 0) % count];
}

void clearLayoutItems(QLayout* layout)
{
    while (QLayoutItem* item = layout->takeAt(0))
    {
        if (QWidget* widget = item->widget())
        {
            widget->deleteLater();
        }
        delete item;
    }
}
} // namespace

Ywa_PageGesture::Ywa_PageGesture(QWidget* parent)
    : QWidget(parent)
{
    initUi();
    initBackend();
    refreshCameraList();
    refreshModelList();
    applyProtocol(LinkType::Serial);
    refreshTargetFilterButton();
}

Ywa_PageGesture::~Ywa_PageGesture()
{
    if (_camera)
    {
        _camera->stopCamera();
    }
    disconnectCurrent();
}

/**
 * @brief 构建界面：上方视频显示区 + 可拖动分隔条 + 下方通信 / 摄像头 / 手势绑定
 */
void Ywa_PageGesture::initUi()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(0);

    _splitter = new Ywa_VerticalSplitter(this);

    // 上半部分：实时画面显示
    _videoView = new Ywa_VideoView(_splitter);
    _videoView->clearFrame(QStringLiteral("请选择本地摄像头并点击“开始识别”"));

    // 下半部分：控制区，两行控件贴着上半部分（顶部）水平居中排列
    auto* bottomPanel = new QWidget(_splitter);
    auto* bottomLayout = new QVBoxLayout(bottomPanel);
    bottomLayout->setContentsMargins(0, 12, 0, 0);
    bottomLayout->setSpacing(12);
    bottomLayout->setAlignment(Qt::AlignTop);

    // 第一行：通信方式 + 参数 + 连接按钮
    auto* connectionRow = new QHBoxLayout();
    connectionRow->setSpacing(8);

    _protocolBox = new ElaComboBox(bottomPanel);
    _protocolBox->setFixedHeight(kControlHeight);
    _protocolBox->setFixedWidth(112);
    _protocolBox->addItem(QStringLiteral("串口"), static_cast<int>(LinkType::Serial));
    _protocolBox->addItem(QStringLiteral("TCP 客户端"), static_cast<int>(LinkType::TcpClient));
    _protocolBox->addItem(QStringLiteral("TCP 服务端"), static_cast<int>(LinkType::TcpServer));
    _protocolBox->addItem(QStringLiteral("UDP"), static_cast<int>(LinkType::Udp));
    connectionRow->addWidget(createLabeledGroup(QStringLiteral("通信方式"), _protocolBox));

    _paramWidget = new QWidget(bottomPanel);
    _paramLayout = new QHBoxLayout(_paramWidget);
    _paramLayout->setContentsMargins(0, 0, 0, 0);
    _paramLayout->setSpacing(8);
    connectionRow->addWidget(_paramWidget);

    _connectButton = new ElaToggleButton(QStringLiteral("连接"), bottomPanel);
    _connectButton->setFixedSize(96, kControlHeight);
    connect(_connectButton, &ElaToggleButton::toggled, this, &Ywa_PageGesture::onConnectToggled);
    connectionRow->addWidget(_connectButton);

    _clientCountText = new ElaText(QStringLiteral("客户端：0"), bottomPanel);
    _clientCountText->setTextPixelSize(13);
    _clientCountText->setVisible(false);
    connectionRow->addWidget(_clientCountText);

    auto* connectionWrap = new QHBoxLayout();
    connectionWrap->setContentsMargins(0, 0, 0, 0);
    connectionWrap->setSpacing(0);
    connectionWrap->addStretch(1);
    connectionWrap->addLayout(connectionRow);
    connectionWrap->addStretch(1);
    bottomLayout->addLayout(connectionWrap);

    // 第二行：摄像头 + 识别模型 + 开始识别
    auto* cameraRow = new QHBoxLayout();
    cameraRow->setSpacing(8);

    _cameraBox = new ElaComboBox(bottomPanel);
    _cameraBox->setFixedHeight(kControlHeight);
    _cameraBox->setFixedWidth(150);
    connect(_cameraBox, &QComboBox::currentIndexChanged, this, [this](int) { refreshResolutionOptions(); });
    cameraRow->addWidget(createLabeledGroup(QStringLiteral("摄像头"), _cameraBox));

    _refreshCameraButton = new ElaPushButton(QStringLiteral("刷新"), bottomPanel);
    _refreshCameraButton->setFixedHeight(kControlHeight);
    _refreshCameraButton->setFixedWidth(68);
    connect(_refreshCameraButton, &ElaPushButton::clicked, this, &Ywa_PageGesture::refreshCameraList);
    cameraRow->addWidget(_refreshCameraButton);

    _modelBox = new ElaComboBox(bottomPanel);
    _modelBox->setFixedHeight(kControlHeight);
    _modelBox->setFixedWidth(170);
    _modelBox->setToolTip(QStringLiteral("选择用于实时识别的 YOLO 模型（来自 yolo模型训练 中训练 / 导入的模型）"));
    connect(_modelBox, &QComboBox::currentIndexChanged, this, [this](int index) {
        onModelSelectionChanged(index);
    });
    cameraRow->addWidget(createLabeledGroup(QStringLiteral("识别模型"), _modelBox));

    _importModelButton = new ElaPushButton(QStringLiteral("导入模型"), bottomPanel);
    _importModelButton->setFixedSize(92, kControlHeight);
    _importModelButton->setToolTip(QStringLiteral("从本地导入 YOLO 模型（.pt）：复制到视觉模型目录，并自动读取模型类别与尺寸写入配置"));
    connect(_importModelButton, &ElaPushButton::clicked, this, &Ywa_PageGesture::importLocalModel);
    cameraRow->addWidget(_importModelButton);

    _recognizeButton = new ElaToggleButton(QStringLiteral("开始识别"), bottomPanel);
    _recognizeButton->setFixedSize(104, kControlHeight);
    connect(_recognizeButton, &ElaToggleButton::toggled, this, &Ywa_PageGesture::onRecognizeToggled);
    cameraRow->addWidget(_recognizeButton);

    auto* cameraWrap = new QHBoxLayout();
    cameraWrap->setContentsMargins(0, 0, 0, 0);
    cameraWrap->setSpacing(0);
    cameraWrap->addStretch(1);
    cameraWrap->addLayout(cameraRow);
    cameraWrap->addStretch(1);
    bottomLayout->addLayout(cameraWrap);

    // 第三行：显示目标（多选下拉开关键：勾选画面中显示识别框的目标对象） + 目标指令（每个目标类别各自的发送指令）
    auto* targetRow = new QHBoxLayout();
    targetRow->setSpacing(8);

    _targetFilterBox = new ElaMultiSelectComboBox(bottomPanel);
    _targetFilterBox->setFixedHeight(kControlHeight);
    _targetFilterBox->setFixedWidth(180);
    _targetFilterBox->setToolTip(QStringLiteral("勾选画面中要显示识别框的目标对象（可多选，取消勾选则隐藏该目标的框）"));
    connect(_targetFilterBox, &ElaMultiSelectComboBox::itemSelectionChanged, this,
            [this](const QVector<bool>& selection) {
                _hiddenClasses.clear();
                for (int i = 0; i < _targetFilterNames.size(); ++i)
                {
                    if (i >= selection.size() || !selection.at(i))
                    {
                        _hiddenClasses.insert(_targetFilterNames.at(i));
                    }
                }
                if (!_lastPreviewFrame.isNull())
                {
                    renderPreview(_lastPreviewFrame);
                }
            });
    targetRow->addWidget(_targetFilterBox);

    _targetCommandButton = new ElaPushButton(QStringLiteral("目标指令"), bottomPanel);
    _targetCommandButton->setFixedHeight(kControlHeight);
    _targetCommandButton->setFixedWidth(120);
    _targetCommandButton->setToolTip(QStringLiteral("为每个识别目标单独编辑通过串口 / TCP / UDP 发送的指令"));
    connect(_targetCommandButton, &ElaPushButton::clicked, this, &Ywa_PageGesture::editTargetCommands);
    targetRow->addWidget(_targetCommandButton);

    _fpsToggle = new ElaToggleButton(QStringLiteral("帧率显示"), bottomPanel);
    _fpsToggle->setFixedSize(104, kControlHeight);
    _fpsToggle->setToolTip(QStringLiteral("显示 / 隐藏画面右上角的实时帧率"));
    _fpsToggle->setIsToggled(true);
    connect(_fpsToggle, &ElaToggleButton::toggled, this, [this](bool checked) {
        _showFps = checked;
        if (!_lastPreviewFrame.isNull())
        {
            renderPreview(_lastPreviewFrame);
        }
    });
    targetRow->addWidget(_fpsToggle);

    auto* targetWrap = new QHBoxLayout();
    targetWrap->setContentsMargins(0, 0, 0, 0);
    targetWrap->setSpacing(0);
    targetWrap->addStretch(1);
    targetWrap->addLayout(targetRow);
    targetWrap->addStretch(1);
    bottomLayout->addLayout(targetWrap);

    // 第四行：采集 / 识别参数（开始识别时读取生效，重新开始识别后应用）
    auto* paramRow = new QHBoxLayout();
    paramRow->setSpacing(8);

    _resolutionBox = new ElaComboBox(bottomPanel);
    _resolutionBox->setFixedHeight(kControlHeight);
    _resolutionBox->setFixedWidth(112);
    _resolutionBox->setToolTip(QStringLiteral("摄像头采集分辨率（开始识别时生效，重新开始识别后应用）"));
    paramRow->addWidget(createLabeledGroup(QStringLiteral("分辨率"), _resolutionBox));

    _fpsBox = new ElaComboBox(bottomPanel);
    _fpsBox->setFixedHeight(kControlHeight);
    _fpsBox->setFixedWidth(76);
    _fpsBox->addItem(QStringLiteral("15"), 15);
    _fpsBox->addItem(QStringLiteral("24"), 24);
    _fpsBox->addItem(QStringLiteral("30"), 30);
    _fpsBox->setCurrentIndex(2);
    _fpsBox->setToolTip(QStringLiteral("摄像头采集帧率（开始识别时生效，帧率越高越流畅但更占 CPU）"));
    paramRow->addWidget(createLabeledGroup(QStringLiteral("帧率"), _fpsBox));

    _qualityBox = new ElaComboBox(bottomPanel);
    _qualityBox->setFixedHeight(kControlHeight);
    _qualityBox->setFixedWidth(86);
    _qualityBox->addItem(QStringLiteral("低"), 50);
    _qualityBox->addItem(QStringLiteral("中"), 65);
    _qualityBox->addItem(QStringLiteral("高"), 80);
    _qualityBox->addItem(QStringLiteral("超高"), 95);
    _qualityBox->setCurrentIndex(2);
    _qualityBox->setToolTip(QStringLiteral("画面编码画质（开始识别时生效）"));
    paramRow->addWidget(createLabeledGroup(QStringLiteral("画质"), _qualityBox));

    _inferSizeBox = new ElaComboBox(bottomPanel);
    _inferSizeBox->setFixedHeight(kControlHeight);
    _inferSizeBox->setFixedWidth(86);
    _inferSizeBox->addItem(QStringLiteral("320"), 320);
    _inferSizeBox->addItem(QStringLiteral("416"), 416);
    _inferSizeBox->addItem(QStringLiteral("512"), 512);
    _inferSizeBox->addItem(QStringLiteral("640"), 640);
    _inferSizeBox->setCurrentIndex(1);
    _inferSizeBox->setToolTip(QStringLiteral("模型推理尺寸：越小越快、越大越准（开始识别时生效）"));
    paramRow->addWidget(createLabeledGroup(QStringLiteral("推理尺寸"), _inferSizeBox));

    _confSpin = new ElaSpinBox(bottomPanel);
    _confSpin->setFixedHeight(kControlHeight);
    _confSpin->setFixedWidth(100);
    _confSpin->setRange(5, 95);
    _confSpin->setValue(50);
    _confSpin->setToolTip(QStringLiteral("置信度阈值（%）：低于该值的识别结果忽略（开始识别时生效）"));
    paramRow->addWidget(createLabeledGroup(QStringLiteral("置信度 %"), _confSpin));

    auto* paramWrap = new QHBoxLayout();
    paramWrap->setContentsMargins(0, 0, 0, 0);
    paramWrap->setSpacing(0);
    paramWrap->addStretch(1);
    paramWrap->addLayout(paramRow);
    paramWrap->addStretch(1);
    bottomLayout->addLayout(paramWrap);
    bottomLayout->addStretch(1);

    _splitter->addWidget(_videoView);
    _splitter->addWidget(bottomPanel);
    _splitter->setStretchFactor(0, 1);
    _splitter->setStretchFactor(1, 0);
    _splitter->setSizes({1000, 210});

    rootLayout->addWidget(_splitter, 1);

    connect(_protocolBox, &QComboBox::currentIndexChanged, this, [this](int index) {
        applyProtocol(static_cast<LinkType>(_protocolBox->itemData(index).toInt()));
    });
}

/**
 * @brief 创建“标签 + 控件”组合
 */
QWidget* Ywa_PageGesture::createLabeledGroup(const QString& label, QWidget* control)
{
    auto* group = new QWidget(this);
    auto* layout = new QHBoxLayout(group);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    auto* labelText = new ElaText(label, group);
    labelText->setTextPixelSize(13);
    labelText->setWordWrap(false);
    layout->addWidget(labelText);
    layout->addWidget(control);
    return group;
}

/**
 * @brief 初始化后端管理对象并连接信号
 */
void Ywa_PageGesture::initBackend()
{
    _camera = new Ywa_CameraStreamManager(this);
    connect(_camera, &Ywa_CameraStreamManager::localFrameReady, this, &Ywa_PageGesture::onLocalFrame);
    connect(_camera, &Ywa_CameraStreamManager::cameraError, this, [this](const QString& message) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("摄像头异常"), message, kMessageDisplayMsec, this);
        if (_recognizeButton)
        {
            const QSignalBlocker blocker(_recognizeButton);
            _recognizeButton->setIsToggled(false);
            _recognizeButton->setText(QStringLiteral("开始识别"));
        }
        _recognizing = false;
    });


    _serial = new Ywa_SerialManager(this);
    connect(_serial, &Ywa_SerialManager::portOpened, this, [this](const QString& name, qint32 baud) {
        updateConnectionState(true);
        ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("串口已连接"),
                               QStringLiteral("%1 打开成功，波特率 %2").arg(name).arg(baud), kMessageDisplayMsec, this);
    });
    connect(_serial, &Ywa_SerialManager::portClosed, this, [this]() {
        updateConnectionState(false);
    });
    connect(_serial, &Ywa_SerialManager::errorOccurred, this, [this](const QString& message) {
        if (_linkType == LinkType::Serial)
        {
            updateConnectionState(false);
            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("串口异常"), message, kMessageDisplayMsec, this);
        }
    });

    _client = new Ywa_TcpClientManager(this);
    connect(_client, &Ywa_TcpClientManager::connected, this, [this]() {
        updateConnectionState(true);
        ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("TCP 已连接"),
                               QStringLiteral("已连接服务端"), kMessageDisplayMsec, this);
    });
    connect(_client, &Ywa_TcpClientManager::disconnected, this, [this]() { updateConnectionState(false); });
    connect(_client, &Ywa_TcpClientManager::errorOccurred, this, [this](const QString& message) {
        if (_linkType == LinkType::TcpClient)
        {
            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("TCP 连接异常"), message, kMessageDisplayMsec, this);
            if (!_client->isConnected())
            {
                updateConnectionState(false);
            }
        }
    });

    _server = new Ywa_TcpServerManager(this);
    connect(_server, &Ywa_TcpServerManager::listening, this, [this]() {
        updateConnectionState(true);
        ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("已开始监听"),
                               QStringLiteral("等待客户端连接"), kMessageDisplayMsec, this);
    });
    connect(_server, &Ywa_TcpServerManager::listenFailed, this, [this](const QString& message) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("监听失败"), message, kMessageDisplayMsec, this);
        updateConnectionState(false);
    });
    connect(_server, &Ywa_TcpServerManager::stopped, this, [this]() { updateConnectionState(false); });
    connect(_server, &Ywa_TcpServerManager::clientCountChanged, this, [this](int count) {
        if (_clientCountText)
        {
            _clientCountText->setText(QStringLiteral("客户端：%1").arg(count));
        }
    });

    _udp = new Ywa_UdpManager(this);
    connect(_udp, &Ywa_UdpManager::bound, this, [this]() {
        updateConnectionState(true);
        ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("UDP 已打开"),
                               QStringLiteral("本地端口绑定成功"), kMessageDisplayMsec, this);
    });
    connect(_udp, &Ywa_UdpManager::bindFailed, this, [this](const QString& message) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("UDP 打开失败"), message, kMessageDisplayMsec, this);
        updateConnectionState(false);
    });
    connect(_udp, &Ywa_UdpManager::closed, this, [this]() { updateConnectionState(false); });

    // TCP/UDP 端点与配置页 / 调试页共享，双向同步
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    connect(config, &Ywa_ConfigManager::tcpClientEndpointChanged, this, [this](const QString& host, int port) {
        if (_linkType != LinkType::TcpClient)
        {
            return;
        }
        const QSignalBlocker hostBlocker(_hostEdit);
        const QSignalBlocker portBlocker(_portSpin);
        if (_hostEdit && _hostEdit->text() != host)
        {
            _hostEdit->setText(host);
        }
        if (_portSpin && _portSpin->value() != port)
        {
            _portSpin->setValue(port);
        }
    });
    connect(config, &Ywa_ConfigManager::tcpServerEndpointChanged, this, [this](const QString& host, int port) {
        if (_linkType != LinkType::TcpServer)
        {
            return;
        }
        const QSignalBlocker hostBlocker(_hostEdit);
        const QSignalBlocker portBlocker(_portSpin);
        if (_hostEdit && _hostEdit->text() != host)
        {
            _hostEdit->setText(host);
        }
        if (_portSpin && _portSpin->value() != port)
        {
            _portSpin->setValue(port);
        }
    });
    connect(config, &Ywa_ConfigManager::udpEndpointChanged, this, [this](const QString& host, int remotePort, int localPort) {
        if (_linkType != LinkType::Udp)
        {
            return;
        }
        const QSignalBlocker hostBlocker(_hostEdit);
        const QSignalBlocker remotePortBlocker(_portSpin);
        const QSignalBlocker localPortBlocker(_localPortSpin);
        if (_hostEdit && _hostEdit->text() != host)
        {
            _hostEdit->setText(host);
        }
        if (_portSpin && _portSpin->value() != remotePort)
        {
            _portSpin->setValue(remotePort);
        }
        if (_localPortSpin && _localPortSpin->value() != localPort)
        {
            _localPortSpin->setValue(localPort);
        }
    });
}

/**
 * @brief 切换通信方式：按协议重建参数控件（串口端口 / 波特率 或 地址 / 端口）
 */
void Ywa_PageGesture::applyProtocol(LinkType type)
{
    _linkType = type;

    // 切换协议前断开旧连接
    if (_connected || (_connectButton && _connectButton->getIsToggled()))
    {
        if (_connectButton)
        {
            const QSignalBlocker blocker(_connectButton);
            _connectButton->setIsToggled(false);
        }
        disconnectCurrent();
        updateConnectionState(false);
    }

    if (_paramLayout)
    {
        clearLayoutItems(_paramLayout);
    }
    _serialPortBox = nullptr;
    _baudBox = nullptr;
    _hostEdit = nullptr;
    _portSpin = nullptr;
    _localPortSpin = nullptr;

    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    if (type == LinkType::Serial)
    {
        _serialPortBox = new ElaComboBox(_paramWidget);
        _serialPortBox->setFixedHeight(kControlHeight);
        _serialPortBox->setFixedWidth(200);
        _serialPortBox->installEventFilter(this);
        refreshSerialPorts();
        _paramLayout->addWidget(createLabeledGroup(QStringLiteral("串口"), _serialPortBox));

        _baudBox = new ElaComboBox(_paramWidget);
        _baudBox->setFixedHeight(kControlHeight);
        _baudBox->setFixedWidth(100);
        const QList<qint32> baudRates = Ywa_SerialManager::standardBaudRates();
        for (const qint32 rate : baudRates)
        {
            _baudBox->addItem(QString::number(rate), rate);
        }
        const int defaultIndex = _baudBox->findData(115200);
        if (defaultIndex >= 0)
        {
            _baudBox->setCurrentIndex(defaultIndex);
        }
        _paramLayout->addWidget(createLabeledGroup(QStringLiteral("波特率"), _baudBox));
    }
    else if (type == LinkType::TcpClient || type == LinkType::TcpServer)
    {
        const bool isClient = (type == LinkType::TcpClient);
        _hostEdit = new ElaLineEdit(_paramWidget);
        _hostEdit->setFixedHeight(kControlHeight);
        _hostEdit->setFixedWidth(144);
        _hostEdit->setText(isClient ? config->tcpClientHost() : config->tcpServerHost());
        _hostEdit->setPlaceholderText(isClient ? QStringLiteral("远程 IP 或域名") : QStringLiteral("监听 IP"));

        _portSpin = new ElaSpinBox(_paramWidget);
        _portSpin->setFixedHeight(kControlHeight);
        _portSpin->setFixedWidth(104);
        _portSpin->setRange(1, 65535);
        _portSpin->setValue(isClient ? config->tcpClientPort() : config->tcpServerPort());

        if (isClient)
        {
            connect(_hostEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
                Ywa_ConfigManager::instance()->setTcpClientEndpoint(text, _portSpin ? _portSpin->value() : 8080);
            });
            connect(_portSpin, &QSpinBox::valueChanged, this, [this](int value) {
                Ywa_ConfigManager::instance()->setTcpClientEndpoint(_hostEdit ? _hostEdit->text() : QString(), value);
            });
        }
        else
        {
            connect(_hostEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
                Ywa_ConfigManager::instance()->setTcpServerEndpoint(text, _portSpin ? _portSpin->value() : 8080);
            });
            connect(_portSpin, &QSpinBox::valueChanged, this, [this](int value) {
                Ywa_ConfigManager::instance()->setTcpServerEndpoint(_hostEdit ? _hostEdit->text() : QString(), value);
            });
        }

        _paramLayout->addWidget(createLabeledGroup(isClient ? QStringLiteral("远程地址") : QStringLiteral("监听地址"), _hostEdit));
        _paramLayout->addWidget(createLabeledGroup(QStringLiteral("端口"), _portSpin));
    }
    else
    {
        // UDP
        _hostEdit = new ElaLineEdit(_paramWidget);
        _hostEdit->setFixedHeight(kControlHeight);
        _hostEdit->setFixedWidth(122);
        _hostEdit->setText(config->udpRemoteHost());

        _portSpin = new ElaSpinBox(_paramWidget);
        _portSpin->setFixedHeight(kControlHeight);
        _portSpin->setFixedWidth(104);
        _portSpin->setRange(1, 65535);
        _portSpin->setValue(config->udpRemotePort());

        _localPortSpin = new ElaSpinBox(_paramWidget);
        _localPortSpin->setFixedHeight(kControlHeight);
        _localPortSpin->setFixedWidth(104);
        _localPortSpin->setRange(1, 65535);
        _localPortSpin->setValue(config->udpLocalPort());

        connect(_hostEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
            Ywa_ConfigManager::instance()->setUdpEndpoint(text, _portSpin ? _portSpin->value() : 1346,
                                                          _localPortSpin ? _localPortSpin->value() : 1347);
        });
        connect(_portSpin, &QSpinBox::valueChanged, this, [this](int value) {
            Ywa_ConfigManager::instance()->setUdpEndpoint(_hostEdit ? _hostEdit->text() : QString(), value,
                                                          _localPortSpin ? _localPortSpin->value() : 1347);
        });
        connect(_localPortSpin, &QSpinBox::valueChanged, this, [this](int value) {
            Ywa_ConfigManager::instance()->setUdpEndpoint(_hostEdit ? _hostEdit->text() : QString(),
                                                          _portSpin ? _portSpin->value() : 1346, value);
        });

        _paramLayout->addWidget(createLabeledGroup(QStringLiteral("远程地址"), _hostEdit));
        _paramLayout->addWidget(createLabeledGroup(QStringLiteral("远程端口"), _portSpin));
        _paramLayout->addWidget(createLabeledGroup(QStringLiteral("本地端口"), _localPortSpin));
    }

    if (_clientCountText)
    {
        _clientCountText->setVisible(type == LinkType::TcpServer);
    }
    updateConnectButtonText();
}

void Ywa_PageGesture::updateConnectButtonText()
{
    if (!_connectButton)
    {
        return;
    }
    QString idleText = QStringLiteral("连接");
    if (_linkType == LinkType::Serial)
    {
        idleText = QStringLiteral("打开串口");
    }
    else if (_linkType == LinkType::TcpServer)
    {
        idleText = QStringLiteral("启动监听");
    }
    else if (_linkType == LinkType::Udp)
    {
        idleText = QStringLiteral("打开");
    }
    _connectButton->setText(_connected ? QStringLiteral("断开") : idleText);
    if (_linkType == LinkType::Serial)
    {
        _connectButton->setText(_connected ? QStringLiteral("关闭串口") : QStringLiteral("打开串口"));
    }
    else if (_linkType == LinkType::TcpServer)
    {
        _connectButton->setText(_connected ? QStringLiteral("停止监听") : QStringLiteral("启动监听"));
    }
    else if (_linkType == LinkType::Udp)
    {
        _connectButton->setText(_connected ? QStringLiteral("关闭") : QStringLiteral("打开"));
    }
}

/**
 * @brief 刷新本地摄像头列表
 */
void Ywa_PageGesture::refreshCameraList()
{
    if (!_cameraBox)
    {
        return;
    }
    const QString currentId = _cameraBox->currentData().toString();
    const QSignalBlocker blocker(_cameraBox);
    _cameraBox->clear();
    const QList<Ywa_CameraStreamManager::CameraInfo> cameras = Ywa_CameraStreamManager::availableCameras();
    for (int i = 0; i < cameras.size(); ++i)
    {
        const Ywa_CameraStreamManager::CameraInfo& info = cameras.at(i);
        // 下拉只显示简写名称（设备描述），过长的描述截断；完整设备描述与设备 ID 放在悬停提示里
        QString shortName = info.description.trimmed();
        if (shortName.isEmpty())
        {
            shortName = QStringLiteral("摄像头 %1").arg(i + 1);
        }
        if (shortName.size() > 18)
        {
            shortName = shortName.left(17) + QStringLiteral("…");
        }
        _cameraBox->addItem(shortName, info.id);
        const QString tooltip = info.description.isEmpty()
            ? info.id
            : QStringLiteral("%1\n%2").arg(info.description, info.id);
        _cameraBox->setItemData(_cameraBox->count() - 1, tooltip, Qt::ToolTipRole);
    }
    if (cameras.isEmpty())
    {
        _cameraBox->addItem(QStringLiteral("未检测到摄像头"));
    }
    else
    {
        const int index = _cameraBox->findData(currentId);
        if (index >= 0)
        {
            _cameraBox->setCurrentIndex(index);
        }
    }
    refreshResolutionOptions();
}

/**
 * @brief 按当前摄像头支持的最大分辨率刷新“分辨率”下拉档位（保持原选中项，默认 640×480）
 */
void Ywa_PageGesture::refreshResolutionOptions()
{
    if (!_resolutionBox)
    {
        return;
    }
    const QSize previous = _resolutionBox->currentData().toSize();
    QSize maxResolution;
    const QString cameraId = _cameraBox ? _cameraBox->currentData().toString() : QString();
    const QList<Ywa_CameraStreamManager::CameraInfo> cameras = Ywa_CameraStreamManager::availableCameras();
    for (const Ywa_CameraStreamManager::CameraInfo& info : cameras)
    {
        if (info.id == cameraId)
        {
            maxResolution = info.maxResolution;
            break;
        }
    }

    const QList<QSize> commonOptions = {
        QSize(320, 240), QSize(640, 480), QSize(800, 600), QSize(1280, 720), QSize(1920, 1080)
    };
    const QSignalBlocker blocker(_resolutionBox);
    _resolutionBox->clear();
    for (const QSize& option : commonOptions)
    {
        if (maxResolution.isValid()
            && (option.width() > maxResolution.width() || option.height() > maxResolution.height()))
        {
            continue;
        }
        _resolutionBox->addItem(QStringLiteral("%1 × %2").arg(option.width()).arg(option.height()), option);
    }
    if (maxResolution.isValid() && _resolutionBox->findData(maxResolution) < 0)
    {
        _resolutionBox->addItem(QStringLiteral("%1 × %2（最大）").arg(maxResolution.width()).arg(maxResolution.height()),
                                maxResolution);
    }
    if (_resolutionBox->count() == 0)
    {
        _resolutionBox->addItem(QStringLiteral("640 × 480"), QSize(640, 480));
    }
    int index = _resolutionBox->findData(previous);
    if (index < 0)
    {
        index = _resolutionBox->findData(QSize(640, 480));
    }
    if (index < 0)
    {
        index = _resolutionBox->count() - 1;
    }
    _resolutionBox->setCurrentIndex(index);
}

/**
 * @brief 页面显示时刷新识别模型下拉（外部模型库可能刚导入 / 删除模型）
 */
void Ywa_PageGesture::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshModelList();
}

/**
 * @brief 刷新“识别模型”下拉：视觉模型目录中训练 / 导入的 YOLO 模型（保持原选中项）
 */
void Ywa_PageGesture::refreshModelList()
{
    if (!_modelBox)
    {
        return;
    }
    const QString previousId = _modelBox->currentData().toString();
    {
        const QSignalBlocker blocker(_modelBox);
        _modelBox->clear();
        _externalModels.clear();
        Ywa_ExternalVision::loadModels(_externalModels);
        if (_externalModels.isEmpty())
        {
            _modelBox->addItem(QStringLiteral("未导入模型"), QString());
        }
        else
        {
            for (const Ywa_VisionModelInfo& info : _externalModels)
            {
                _modelBox->addItem(info.name, info.id);
            }
        }
        int index = _modelBox->findData(previousId);
        if (index < 0 && !_externalModels.isEmpty())
        {
            index = 0;
        }
        _modelBox->setCurrentIndex(index);
        _modelBox->setEnabled(!_externalModels.isEmpty());
    }

    _activeExternalIndex = -1;
    const QString selectedId = _modelBox->currentData().toString();
    for (int i = 0; i < _externalModels.size(); ++i)
    {
        if (_externalModels.at(i).id == selectedId)
        {
            _activeExternalIndex = i;
            break;
        }
    }
    if (selectedId != previousId && _recognizing)
    {
        if (_recognizeButton)
        {
            const QSignalBlocker blocker(_recognizeButton);
            _recognizeButton->setIsToggled(false);
        }
        onRecognizeToggled(false);
    }
    _lastResult = Ywa_ExternalModelRunner::Result();
    _hiddenClasses.clear();
    refreshTargetFilterButton();
    if (_confSpin && !_recognizing && _activeExternalIndex >= 0 && _activeExternalIndex < _externalModels.size())
    {
        _confSpin->setValue(qBound(5, _externalModels.at(_activeExternalIndex).thresholdPercent, 95));
    }
}

/**
 * @brief 切换识别模型：更新选中模型索引；若正在识别则先停止
 */
void Ywa_PageGesture::onModelSelectionChanged(int index)
{
    Q_UNUSED(index);
    const QString modelId = _modelBox ? _modelBox->currentData().toString() : QString();
    _activeExternalIndex = -1;
    for (int i = 0; i < _externalModels.size(); ++i)
    {
        if (_externalModels.at(i).id == modelId)
        {
            _activeExternalIndex = i;
            break;
        }
    }
    if (_recognizing)
    {
        if (_recognizeButton)
        {
            const QSignalBlocker blocker(_recognizeButton);
            _recognizeButton->setIsToggled(false);
        }
        onRecognizeToggled(false);
    }
    _lastResult = Ywa_ExternalModelRunner::Result();
    _hiddenClasses.clear();
    refreshTargetFilterButton();
    if (_confSpin && !_recognizing && _activeExternalIndex >= 0 && _activeExternalIndex < _externalModels.size())
    {
        _confSpin->setValue(qBound(5, _externalModels.at(_activeExternalIndex).thresholdPercent, 95));
    }
}

/**
 * @brief 导入本地 YOLO 模型（.pt）
 * @details 流程：选择 .pt 文件 → 复制到视觉模型目录（可迁移 / 可清空）→ 用 Python 工作进程读取模型类别与推理尺寸 →
 *          把模型条目（名称 / 文件 / 输入尺寸 / 阈值 / 默认指令 / 每个类别的指令）写入 vision_models.json →
 *          刷新“识别模型”下拉并选中新导入的模型，同步“显示目标”与置信度控件
 */
void Ywa_PageGesture::importLocalModel()
{
    const QString sourcePath = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入本地模型"), QString(),
        QStringLiteral("YOLO 模型 (*.pt);;所有文件 (*.*)"));
    if (sourcePath.isEmpty())
    {
        return;
    }
    QString error;
    if (!Ywa_ExternalVision::validateModelFile(sourcePath, &error))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法导入模型"), error,
                               kMessageDisplayMsec, this);
        return;
    }
    if (QFileInfo(sourcePath).suffix().compare(QStringLiteral("pt"), Qt::CaseInsensitive) != 0)
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("不支持的模型格式"),
                               QStringLiteral("请选择 YOLO 权重文件（.pt）"), kMessageDisplayMsec, this);
        return;
    }

    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    const QString visionDir = QDir::cleanPath(QDir(config->visionDir()).absolutePath());

    QApplication::setOverrideCursor(Qt::WaitCursor);
    // 1) 复制模型文件到视觉模型目录（源文件已在目录内或已有同名同内容文件时直接复用）
    const QString savedName = Ywa_ExternalVision::saveModelFile(sourcePath);
    if (savedName.isEmpty())
    {
        QApplication::restoreOverrideCursor();
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("导入失败"),
                               QStringLiteral("无法把模型文件复制到视觉模型目录：%1").arg(visionDir),
                               kMessageDisplayMsec, this);
        return;
    }
    const QString savedPath = QDir(visionDir).filePath(savedName);
    // 2) 读取模型类别名称与建议推理尺寸（同时校验模型文件能否被正常加载）
    QStringList classes;
    int imgsz = 0;
    QString inspectError;
    const bool inspected = Ywa_ExternalVision::inspectModel(savedPath, &classes, &imgsz, &inspectError);
    QApplication::restoreOverrideCursor();

    // 读取现有模型列表（用于判断是否为已登记模型 / 清理刚复制但校验失败的残留文件）
    QVector<Ywa_VisionModelInfo> models;
    Ywa_ExternalVision::loadModels(models);
    auto resolveModelPath = [&visionDir](const QString& fileName) {
        if (fileName.isEmpty())
        {
            return QString();
        }
        if (QFileInfo(fileName).isAbsolute())
        {
            return QDir::cleanPath(QFileInfo(fileName).absoluteFilePath());
        }
        return QDir::cleanPath(QDir(visionDir).filePath(fileName));
    };
    const QString savedAbsPath = QDir::cleanPath(QFileInfo(savedPath).absoluteFilePath());
    int existingIndex = -1;
    for (int i = 0; i < models.size(); ++i)
    {
        if (resolveModelPath(models.at(i).fileName).compare(savedAbsPath, Qt::CaseInsensitive) == 0)
        {
            existingIndex = i;
            break;
        }
    }
    if (!inspected)
    {
        // 校验失败：刚复制进来的文件若未被任何模型条目引用，则删除，避免留下无效文件
        if (existingIndex < 0
            && QDir(QFileInfo(sourcePath).absolutePath()).absolutePath().compare(visionDir, Qt::CaseInsensitive) != 0)
        {
            QFile::remove(savedPath);
        }
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("模型校验失败"),
                               inspectError.isEmpty() ? QStringLiteral("无法读取模型信息，请确认是有效的 YOLO 模型（.pt）")
                                                      : inspectError,
                               3600, this);
        return;
    }

    const int modelSize = qBound(160, imgsz > 0 ? imgsz : 416, 640);
    const QString modelName = QFileInfo(savedName).completeBaseName();
    QString importedId;
    QString importedName;
    if (existingIndex >= 0)
    {
        // 同一模型文件已登记：更新文件位置 / 名称 / 尺寸 / 类别，保留用户已配置的指令与阈值
        Ywa_VisionModelInfo& existing = models[existingIndex];
        existing.name = modelName;
        existing.fileName = savedName;
        if (imgsz > 0)
        {
            existing.inputWidth = modelSize;
            existing.inputHeight = modelSize;
        }
        if (existing.thresholdPercent <= 0 || existing.thresholdPercent > 100)
        {
            existing.thresholdPercent = 50;
        }
        if (existing.command.trimmed().isEmpty())
        {
            existing.command = QStringLiteral("CLASS: %\\n");
        }
        for (const QString& className : classes)
        {
            if (!existing.classes.contains(className) && !existing.excludedClasses.contains(className))
            {
                existing.classes.append(className);
            }
            if (!existing.classCommands.contains(className)
                || existing.classCommands.value(className).trimmed().isEmpty())
            {
                existing.classCommands.insert(className, QStringLiteral("CLASS: %1\\n").arg(className));
            }
        }
        importedId = existing.id;
        importedName = existing.name;
    }
    else
    {
        Ywa_VisionModelInfo imported;
        imported.id = Ywa_ExternalVision::makeModelId();
        imported.name = modelName;
        imported.fileName = savedName;
        imported.inputWidth = modelSize;
        imported.inputHeight = modelSize;
        imported.thresholdPercent = 50;
        imported.command = QStringLiteral("CLASS: %\\n");
        imported.classes = classes;
        for (const QString& className : classes)
        {
            imported.classCommands.insert(className, QStringLiteral("CLASS: %1\\n").arg(className));
        }
        importedId = imported.id;
        importedName = imported.name;
        models.append(imported);
    }

    if (!Ywa_ExternalVision::saveModels(models))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("导入失败"),
                               QStringLiteral("模型配置文件保存失败：%1").arg(Ywa_ExternalVision::modelsFilePath()),
                               3600, this);
        return;
    }

    // 3) 刷新模型下拉并选中新导入的模型（同步“显示目标 / 目标指令 / 置信度”）
    refreshModelList();
    if (_modelBox)
    {
        const int index = _modelBox->findData(importedId);
        if (index >= 0)
        {
            if (index != _modelBox->currentIndex())
            {
                _modelBox->setCurrentIndex(index);
            }
            else
            {
                onModelSelectionChanged(index);
            }
        }
    }
    ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("模型已导入"),
                           classes.isEmpty()
                               ? QStringLiteral("%1（未读取到类别信息，识别时将自动补充）").arg(importedName)
                               : QStringLiteral("%1（%2 个目标类别）").arg(importedName).arg(classes.size()),
                           2600, this);
}

/**
 * @brief 刷新串口下拉列表（保持原选中项）
 */
void Ywa_PageGesture::refreshSerialPorts()
{
    if (!_serialPortBox)
    {
        return;
    }
    const QString currentPort = _serialPortBox->currentData().toString();
    const QSignalBlocker blocker(_serialPortBox);
    _serialPortBox->clear();
    const QList<Ywa_SerialManager::PortInfo> ports = Ywa_SerialManager::availablePorts();
    for (const Ywa_SerialManager::PortInfo& port : ports)
    {
        const QString text = port.description.isEmpty()
            ? port.portName
            : QStringLiteral("%1 (%2)").arg(port.portName, port.description);
        _serialPortBox->addItem(text, port.portName);
    }
    if (ports.isEmpty())
    {
        _serialPortBox->addItem(QStringLiteral("未检测到串口"));
    }
    else
    {
        const int index = _serialPortBox->findData(currentPort);
        if (index >= 0)
        {
            _serialPortBox->setCurrentIndex(index);
        }
    }
}

/**
 * @brief 连接开关：按当前通信方式建立连接
 */
void Ywa_PageGesture::onConnectToggled(bool toggled)
{
    if (!toggled)
    {
        disconnectCurrent();
        updateConnectionState(false);
        return;
    }

    if (_linkType == LinkType::Serial)
    {
        const QString portName = _serialPortBox ? _serialPortBox->currentData().toString() : QString();
        if (portName.isEmpty())
        {
            updateConnectionState(false);
            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法打开串口"),
                                   QStringLiteral("请先选择串口"), kMessageDisplayMsec, this);
            return;
        }
        _serial->openPort(portName, _baudBox ? _baudBox->currentData().toInt() : 115200,
                          QSerialPort::Data8, QSerialPort::NoParity, QSerialPort::OneStop, QSerialPort::NoFlowControl);
        return;
    }
    if (_linkType == LinkType::TcpClient)
    {
        const QString host = _hostEdit ? _hostEdit->text().trimmed() : QString();
        if (host.isEmpty())
        {
            updateConnectionState(false);
            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法连接"),
                                   QStringLiteral("请先填写远程地址"), kMessageDisplayMsec, this);
            return;
        }
        _client->connectToHost(host, static_cast<quint16>(_portSpin ? _portSpin->value() : 8080));
        return;
    }
    if (_linkType == LinkType::TcpServer)
    {
        _server->startListen(_hostEdit ? _hostEdit->text().trimmed() : QString(),
                             static_cast<quint16>(_portSpin ? _portSpin->value() : 8080));
        return;
    }
    // UDP
    if (_udp && _hostEdit && _portSpin)
    {
        _udp->setRemote(_hostEdit->text().trimmed(), static_cast<quint16>(_portSpin->value()));
    }
    _udp->bindLocalPort(static_cast<quint16>(_localPortSpin ? _localPortSpin->value() : 1347));
}

/**
 * @brief 断开当前协议连接
 */
void Ywa_PageGesture::disconnectCurrent()
{
    if (_linkType == LinkType::Serial && _serial && _serial->isOpen())
    {
        _serial->closePort();
    }
    else if (_linkType == LinkType::TcpClient && _client && _client->isConnected())
    {
        _client->disconnectFromHost();
    }
    else if (_linkType == LinkType::TcpServer && _server)
    {
        _server->stopListen();
    }
    else if (_linkType == LinkType::Udp && _udp && _udp->isBound())
    {
        _udp->closeSocket();
    }
}

void Ywa_PageGesture::updateConnectionState(bool connected)
{
    _connected = connected;
    if (_connectButton)
    {
        const QSignalBlocker blocker(_connectButton);
        _connectButton->setIsToggled(connected);
    }
    if (_serialPortBox)
    {
        _serialPortBox->setEnabled(!connected);
    }
    if (_baudBox)
    {
        _baudBox->setEnabled(!connected);
    }
    if (_hostEdit)
    {
        _hostEdit->setEnabled(!connected || _linkType == LinkType::Udp);
    }
    if (_portSpin)
    {
        _portSpin->setEnabled(!connected || _linkType == LinkType::Udp);
    }
    if (_localPortSpin)
    {
        _localPortSpin->setEnabled(!connected);
    }
    updateConnectButtonText();
}

/**
 * @brief 开始 / 停止摄像头识别
 */
void Ywa_PageGesture::onRecognizeToggled(bool toggled)
{
    if (!toggled)
    {
        _recognizing = false;
        if (_camera)
        {
            _camera->stopCamera();
        }
        _extLastClass = -1;
        _extStableFrames = 0;
        _extActiveClass = -1;
        _extLastTriggerMs.clear();
        _lastResult = Ywa_ExternalModelRunner::Result();
        _lastPreviewFrame = QImage();
        _lastResultFrameSize = QSize();
        _currentFps = 0.0;
        _fpsFrameCount = 0;
        _fpsClock.invalidate();
        // 停止识别时关闭 YOLO 推理工作进程，释放内存
        _extRunner.unload();
        if (_recognizeButton)
        {
            _recognizeButton->setText(QStringLiteral("开始识别"));
        }
        _videoView->clearFrame(QStringLiteral("请选择本地摄像头并点击“开始识别”"));
        return;
    }

    const QString cameraId = _cameraBox ? _cameraBox->currentData().toString() : QString();
    if (cameraId.isEmpty())
    {
        if (_recognizeButton)
        {
            const QSignalBlocker blocker(_recognizeButton);
            _recognizeButton->setIsToggled(false);
            _recognizeButton->setText(QStringLiteral("开始识别"));
        }
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法开始识别"),
                               QStringLiteral("请先选择本地摄像头"), kMessageDisplayMsec, this);
        return;
    }

    if (_activeExternalIndex < 0 || _activeExternalIndex >= _externalModels.size())
    {
        if (_recognizeButton)
        {
            const QSignalBlocker blocker(_recognizeButton);
            _recognizeButton->setIsToggled(false);
            _recognizeButton->setText(QStringLiteral("开始识别"));
        }
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("未选择识别模型"),
                               QStringLiteral("请先在“yolo模型训练”中训练或导入模型，并在“识别模型”中选择"), 3200, this);
        return;
    }

    // 开始识别前按界面参数加载所选 YOLO 模型（推理尺寸 / 置信度阈值可由用户在界面调节）
    Ywa_VisionModelInfo loadInfo = _externalModels.at(_activeExternalIndex);
    if (_inferSizeBox)
    {
        const int inferSize = _inferSizeBox->currentData().toInt();
        if (inferSize > 0)
        {
            loadInfo.inputWidth = inferSize;
            loadInfo.inputHeight = inferSize;
        }
    }
    if (_confSpin)
    {
        loadInfo.thresholdPercent = qBound(1, _confSpin->value(), 100);
    }
    QString modelError;
    if (!_extRunner.load(loadInfo, &modelError))
    {
        if (_recognizeButton)
        {
            const QSignalBlocker blocker(_recognizeButton);
            _recognizeButton->setIsToggled(false);
            _recognizeButton->setText(QStringLiteral("开始识别"));
        }
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法加载识别模型"), modelError, 3600, this);
        return;
    }
    _extLastClass = -1;
    _extStableFrames = 0;
    _extActiveClass = -1;
    _extLastTriggerMs.clear();
    _noHandFrames = 0;
    _lastResult = Ywa_ExternalModelRunner::Result();
    _lastPreviewFrame = QImage();
    _lastResultFrameSize = QSize();

    if (_recognizeButton)
    {
        _recognizeButton->setText(QStringLiteral("停止识别"));
    }
    // 摄像头采集参数：分辨率 / 帧率 / 画质（界面可调，开始识别时读取）
    QSize streamResolution(640, 480);
    if (_resolutionBox)
    {
        const QSize selectedResolution = _resolutionBox->currentData().toSize();
        if (selectedResolution.isValid())
        {
            streamResolution = selectedResolution;
        }
    }
    const int streamFps = _fpsBox ? qBound(1, _fpsBox->currentData().toInt(), 30) : 30;
    const int streamQuality = _qualityBox ? qBound(10, _qualityBox->currentData().toInt(), 100) : 80;
    _camera->setStreamOptions(streamResolution, streamFps, streamQuality);
    if (!_camera->startCamera(cameraId))
    {
        _recognizing = false;
        _extRunner.unload();
        if (_recognizeButton)
        {
            const QSignalBlocker blocker(_recognizeButton);
            _recognizeButton->setIsToggled(false);
            _recognizeButton->setText(QStringLiteral("开始识别"));
        }
        return;
    }
    _recognizing = true;
    _lastRecognizeMs = 0;
    _recognizeClock.restart();
    _currentFps = 0.0;
    _fpsFrameCount = 0;
    _fpsClock.restart();
}

/**
 * @brief 处理摄像头画面：立即显示当前帧（预览不阻塞），同时把最新帧异步提交给 YOLO 推理
 */
void Ywa_PageGesture::onLocalFrame(const QImage& frame)
{
    if (!_recognizing || frame.isNull())
    {
        return;
    }
    // 实时帧率统计：每 500ms 根据实际到达的预览帧数计算一次
    ++_fpsFrameCount;
    if (!_fpsClock.isValid())
    {
        _fpsClock.start();
    }
    else if (_fpsClock.elapsed() >= 500)
    {
        const qint64 elapsed = _fpsClock.elapsed();
        _currentFps = static_cast<double>(_fpsFrameCount) * 1000.0 / static_cast<double>(qMax<qint64>(1, elapsed));
        _fpsFrameCount = 0;
        _fpsClock.restart();
    }
    _lastPreviewFrame = frame;
    // 1) 立即显示当前画面 + 最近一次识别框，不等待推理返回（保证摄像头预览流畅）
    renderPreview(frame);
    // 2) 异步提交推理：推理忙时自动丢弃，只推理最新画面
    if (_extRunner.isLoaded() && _activeExternalIndex >= 0 && _activeExternalIndex < _externalModels.size())
    {
        submitInference(frame);
    }
}

/**
 * @brief 异步提交一帧到推理线程：已有推理任务在跑时直接跳过本帧
 */
void Ywa_PageGesture::submitInference(const QImage& frame)
{
    if (_extRunner.isBusy())
    {
        return;
    }
    QPointer<Ywa_PageGesture> self(this);
    _extRunner.classifyAsync(frame, [self](const Ywa_ExternalModelRunner::Result& result) {
        if (self)
        {
            self->onInferenceResult(result);
        }
    });
}

/**
 * @brief 推理结果回到界面线程：更新稳定判定 / 按目标类别发送指令，并用最新画面重绘识别框
 */
void Ywa_PageGesture::onInferenceResult(const Ywa_ExternalModelRunner::Result& result)
{
    if (!_recognizing || _activeExternalIndex < 0 || _activeExternalIndex >= _externalModels.size())
    {
        return;
    }
    // 动态记录检测到的目标类别（旧模型没有类别信息时也能自动补全，供“显示目标 / 目标指令”使用）
    for (const Ywa_ExternalModelRunner::Detection& det : result.detections)
    {
        ensureClassKnown(det.className);
    }
    const Ywa_VisionModelInfo info = _externalModels.at(_activeExternalIndex);
    _lastResult = result;
    _lastResultFrameSize = _lastPreviewFrame.isNull() ? QSize() : _lastPreviewFrame.size();

    const bool valid = result.valid && result.classIndex >= 0;
    const int classIndex = valid ? result.classIndex : -1;
    if (valid)
    {
        _noHandFrames = 0;
        if (classIndex == _extLastClass)
        {
            ++_extStableFrames;
        }
        else
        {
            _extLastClass = classIndex;
            _extStableFrames = 1;
        }
        if (_extStableFrames >= kStableFrameCount && classIndex != _extActiveClass)
        {
            _extActiveClass = classIndex;
            const qint64 triggerMs = _recognizeClock.isValid() ? _recognizeClock.elapsed() : 0;
            // 同一目标最短重发间隔：保持识别到同一目标时不会反复发送同一条指令
            const bool held = _extLastTriggerMs.contains(classIndex)
                && (triggerMs - _extLastTriggerMs.value(classIndex) < kSameGestureCooldownMs);
            if (held)
            {
                _lastSentCommand = QStringLiteral("（同一目标保持中，未重复发送）");
            }
            else if (_connected)
            {
                // 优先使用该目标类别自己的发送指令；未单独配置时用模型默认指令
                QString format = info.classCommands.value(result.className);
                if (format.trimmed().isEmpty())
                {
                    format = info.command;
                }
                const QByteArray bytes = Ywa_ExternalModelRunner::expandCommand(format, classIndex,
                                                                                info.name, result.confidence);
                sendBytes(bytes);
                ++_sentCount;
                _lastSentCommand = QString::fromUtf8(bytes).trimmed();
                _extLastTriggerMs.insert(classIndex, triggerMs);
            }
            else
            {
                _lastSentCommand = QStringLiteral("（未连接，未发送）");
            }
        }
    }
    else
    {
        _extLastClass = -1;
        _extStableFrames = 0;
        if (++_noHandFrames >= kNoHandResetFrames && _extActiveClass != -1)
        {
            _extActiveClass = -1;
        }
    }

    // 推理结果到达后立刻用最新原始画面重绘叠加层（识别框立即更新，无需等待下一帧）
    if (!_lastPreviewFrame.isNull())
    {
        renderPreview(_lastPreviewFrame);
    }
    refreshTargetFilterButton();
}

/**
 * @brief 把原始画面 + 最近一次识别结果（按“显示目标”过滤）绘制到视频视图
 */
void Ywa_PageGesture::renderPreview(const QImage& frame)
{
    if (frame.isNull())
    {
        return;
    }
    QImage display = (frame.format() == QImage::Format_RGB32)
        ? frame.copy()
        : frame.convertToFormat(QImage::Format_RGB32);
    QPainter painter(&display);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    QFont font = painter.font();
    font.setPixelSize(14);
    painter.setFont(font);
    const QFontMetrics fm(font);
    const QRect imageBounds(0, 0, display.width(), display.height());

    const QSize resultSize = _lastResultFrameSize.isValid() ? _lastResultFrameSize : frame.size();
    const double scaleX = static_cast<double>(display.width()) / qMax(1, resultSize.width());
    const double scaleY = static_cast<double>(display.height()) / qMax(1, resultSize.height());

    for (const Ywa_ExternalModelRunner::Detection& det : _lastResult.detections)
    {
        // 只显示勾选的目标类别；被隐藏的目标不画框
        if (!det.className.isEmpty() && _hiddenClasses.contains(det.className))
        {
            continue;
        }
        if (det.box.width() <= 0.0 || det.box.height() <= 0.0)
        {
            continue;
        }
        const QRectF mapped(det.box.x() * scaleX, det.box.y() * scaleY,
                            det.box.width() * scaleX, det.box.height() * scaleY);
        const QRect box = mapped.toAlignedRect().intersected(imageBounds);
        if (box.isEmpty())
        {
            continue;
        }
        const QColor color = detectionColor(det.classIndex);
        painter.setPen(QPen(color, 3));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(box);

        const QString name = det.className.isEmpty()
            ? QStringLiteral("目标 #%1").arg(det.classIndex)
            : det.className;
        const QString label = QStringLiteral("%1 %2%").arg(name).arg(qRound(det.confidence * 100.0f));
        const QSize textSize(fm.horizontalAdvance(label) + 12, fm.height() + 6);
        QRect tag(box.left(), box.top() - textSize.height(), textSize.width(), textSize.height());
        if (tag.top() < 0)
        {
            tag.moveTop(box.top());
        }
        tag.moveLeft(qBound(0, tag.left(), qMax(0, display.width() - tag.width())));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRect(tag);
        painter.setPen(Qt::white);
        painter.drawText(tag, Qt::AlignCenter, label);
    }

    // 右上角实时帧率（通过视频视图的叠加文字显示，不受画面裁剪影响；由“帧率显示”开关控制）
    const QString fpsText = _currentFps > 0.5
        ? QStringLiteral("FPS %1").arg(qRound(_currentFps))
        : QStringLiteral("FPS --");
    painter.end();
    _videoView->setTopRightText(_showFps ? fpsText : QString());
    _videoView->setFrame(display);
}

/**
 * @brief 当前模型已知的目标类别名称（模型类别列表 + 最近识别到的类别）
 */
QStringList Ywa_PageGesture::knownClassNames() const
{
    QStringList names;
    if (_activeExternalIndex >= 0 && _activeExternalIndex < _externalModels.size())
    {
        names = _externalModels.at(_activeExternalIndex).classes;
    }
    for (const Ywa_ExternalModelRunner::Detection& det : _lastResult.detections)
    {
        if (!det.className.isEmpty() && !names.contains(det.className))
        {
            names.append(det.className);
        }
    }
    return names;
}

/**
 * @brief 记录检测到的新目标类别（写入模型条目并持久化，供“显示目标 / 目标指令”列出）
 * @details 用户已主动删除（excludedClasses）的目标类别不会自动补回
 */
void Ywa_PageGesture::ensureClassKnown(const QString& className)
{
    if (className.isEmpty() || _activeExternalIndex < 0 || _activeExternalIndex >= _externalModels.size())
    {
        return;
    }
    Ywa_VisionModelInfo& info = _externalModels[_activeExternalIndex];
    if (info.classes.contains(className) || info.excludedClasses.contains(className))
    {
        return;
    }
    info.classes.append(className);
    if (!info.classCommands.contains(className))
    {
        info.classCommands.insert(className, QStringLiteral("CLASS: %1\\n").arg(className));
    }
    Ywa_ExternalVision::saveModels(_externalModels);
}

/**
 * @brief 刷新“显示目标”多选下拉：按模型/识别到的目标类别重建选项，保持已勾选（显示）状态
 */
void Ywa_PageGesture::refreshTargetFilterButton()
{
    if (!_targetFilterBox)
    {
        return;
    }
    const QStringList names = knownClassNames();
    bool needRebuild = false;
    if (names != _targetFilterNames)
    {
        _targetFilterNames = names;
        // 清理已不存在的隐藏项
        QStringList stale;
        for (const QString& hidden : _hiddenClasses)
        {
            if (!names.contains(hidden))
            {
                stale.append(hidden);
            }
        }
        for (const QString& name : stale)
        {
            _hiddenClasses.remove(name);
        }
        const QSignalBlocker blocker(_targetFilterBox);
        _targetFilterBox->clear();
        for (const QString& name : names)
        {
            _targetFilterBox->addItem(name);
        }
        needRebuild = true;
    }

    QStringList visibleNames;
    for (const QString& name : names)
    {
        if (!_hiddenClasses.contains(name))
        {
            visibleNames.append(name);
        }
    }
    if (needRebuild || _targetFilterBox->getCurrentSelection() != visibleNames)
    {
        const QSignalBlocker blocker(_targetFilterBox);
        if (needRebuild)
        {
            // 先触发一次空选择，让控件内部的选中状态数组按新项目数对齐（类别较多时避免越界）
            _targetFilterBox->setCurrentSelection(QList<int>());
        }
        _targetFilterBox->setCurrentSelection(visibleNames);
    }
    _targetFilterBox->setEnabled(!names.isEmpty());
}

/**
 * @brief 编辑当前模型每个目标类别的发送指令
 * @details 每行 = 识别目标按钮（点击选择目标类别）+ 指令输入框 + 删除按钮；支持“+ 添加目标”；
 *          目标较多时使用 ElaScrollArea 滚动展示；保存时按当前行重建目标列表，被删除的目标记入排除列表
 */
void Ywa_PageGesture::editTargetCommands()
{
    if (_activeExternalIndex < 0 || _activeExternalIndex >= _externalModels.size())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("未选择识别模型"),
                               QStringLiteral("请先在“识别模型”中选择一个模型"), kMessageDisplayMsec, this);
        return;
    }
    const Ywa_VisionModelInfo model = _externalModels.at(_activeExternalIndex);
    // 初始行：模型类别 + 已配置指令的类别 + 最近识别到的类别（排除用户已删除的目标）
    QStringList names = model.classes;
    for (auto it = model.classCommands.constBegin(); it != model.classCommands.constEnd(); ++it)
    {
        if (!names.contains(it.key()))
        {
            names.append(it.key());
        }
    }
    for (const Ywa_ExternalModelRunner::Detection& det : _lastResult.detections)
    {
        if (!det.className.isEmpty() && !names.contains(det.className)
            && !model.excludedClasses.contains(det.className))
        {
            names.append(det.className);
        }
    }

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("保存"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(24, 20, 24, 14);
    layout->setSpacing(12);

    // Ela 滚动区域（自带 Ela 滚动条）：目标指令行较多时可滚动查看
    auto* scroll = new ElaScrollArea(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setMinimumHeight(280);
    auto* listWidget = new QWidget(scroll);
    listWidget->setStyleSheet(QStringLiteral("background:transparent;"));
    auto* form = new QVBoxLayout(listWidget);
    form->setContentsMargins(2, 2, 10, 2);
    form->setSpacing(10);
    scroll->setWidget(listWidget);
    layout->addWidget(scroll, 1);

    auto* emptyText = new ElaText(QStringLiteral("暂无识别目标，点击下方“+ 添加目标”选择或输入目标名称"), listWidget);
    emptyText->setTextPixelSize(13);
    emptyText->setAlignment(Qt::AlignCenter);
    emptyText->setWordWrap(true);
    form->addWidget(emptyText);
    form->addStretch(1);

    struct CommandRow
    {
        QString className;
        ElaPushButton* targetButton{nullptr};
        ElaLineEdit* edit{nullptr};
        QWidget* rowWidget{nullptr};
    };
    auto rows = QSharedPointer<QVector<CommandRow>>::create();
    auto updateEmptyState = [rows, emptyText]() { emptyText->setVisible(rows->isEmpty()); };

    // 添加一行：识别目标按钮 + 指令输入框 + 删除按钮
    auto addRowFunc = QSharedPointer<std::function<void(const QString&, const QString&)>>::create();
    *addRowFunc = [this, dialog, form, listWidget, rows, updateEmptyState, addRowFunc](const QString& className,
                                                                                      const QString& commandText) {
        auto* rowWidget = new QWidget(listWidget);
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(10);

        auto* targetButton = new ElaPushButton(className, rowWidget);
        targetButton->setFixedHeight(38);
        targetButton->setFixedWidth(130);
        targetButton->setToolTip(QStringLiteral("点击选择这一行要绑定的识别目标"));

        auto* edit = new ElaLineEdit(rowWidget);
        edit->setFixedHeight(38);
        edit->setText(commandText);
        edit->setPlaceholderText(QStringLiteral("例如 CLASS: %1\\n（支持 \\n 换行，自动追加换行）").arg(className));
        edit->setToolTip(QStringLiteral("识别到该目标时通过串口 / TCP / UDP 发送的指令（支持 \\n \\r \\t 转义）"));

        auto* deleteButton = new ElaPushButton(QStringLiteral("删除"), rowWidget);
        deleteButton->setFixedHeight(38);
        deleteButton->setFixedWidth(64);
        deleteButton->setToolTip(QStringLiteral("删除这一行的目标指令"));

        rowLayout->addWidget(targetButton);
        rowLayout->addWidget(edit, 1);
        rowLayout->addWidget(deleteButton);

        rows->append({className, targetButton, edit, rowWidget});
        // 插在尾部弹性空白之前
        form->insertWidget(form->count() - 1, rowWidget);
        updateEmptyState();

        // 点击目标按钮：弹出菜单为该行选择识别目标类别
        connect(targetButton, &ElaPushButton::clicked, dialog, [this, dialog, rows, targetButton]() {
            int rowIndex = -1;
            for (int i = 0; i < rows->size(); ++i)
            {
                if (rows->at(i).targetButton == targetButton)
                {
                    rowIndex = i;
                    break;
                }
            }
            if (rowIndex < 0)
            {
                return;
            }
            QStringList candidates = _targetFilterNames;
            if (_activeExternalIndex >= 0 && _activeExternalIndex < _externalModels.size())
            {
                const Ywa_VisionModelInfo& info = _externalModels.at(_activeExternalIndex);
                for (const QString& name : info.classes)
                {
                    if (!candidates.contains(name))
                    {
                        candidates.append(name);
                    }
                }
                for (const QString& name : info.excludedClasses)
                {
                    if (!candidates.contains(name))
                    {
                        candidates.append(name);
                    }
                }
            }
            for (const CommandRow& row : *rows)
            {
                if (!row.className.isEmpty() && !candidates.contains(row.className))
                {
                    candidates.append(row.className);
                }
            }
            for (const Ywa_ExternalModelRunner::Detection& det : _lastResult.detections)
            {
                if (!det.className.isEmpty() && !candidates.contains(det.className))
                {
                    candidates.append(det.className);
                }
            }

            auto* menu = new ElaMenu(dialog);
            menu->setAttribute(Qt::WA_DeleteOnClose);
            const QString currentName = rows->at(rowIndex).className;
            for (const QString& name : candidates)
            {
                QAction* action = menu->addAction(name);
                action->setCheckable(true);
                action->setChecked(name == currentName);
                connect(action, &QAction::triggered, dialog, [this, dialog, rows, targetButton, name]() {
                    int index = -1;
                    for (int i = 0; i < rows->size(); ++i)
                    {
                        if (rows->at(i).targetButton == targetButton)
                        {
                            index = i;
                            break;
                        }
                    }
                    if (index < 0)
                    {
                        return;
                    }
                    for (int i = 0; i < rows->size(); ++i)
                    {
                        if (i != index && rows->at(i).className == name)
                        {
                            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("目标重复"),
                                                   QStringLiteral("“%1”已在目标指令列表中").arg(name),
                                                   kMessageDisplayMsec, dialog);
                            return;
                        }
                    }
                    CommandRow& row = (*rows)[index];
                    const QString oldDefault = QStringLiteral("CLASS: %1\\n").arg(row.className);
                    row.className = name;
                    if (row.targetButton)
                    {
                        row.targetButton->setText(name);
                    }
                    if (row.edit)
                    {
                        // 原指令为空或仍是默认模板时，自动同步成新目标的默认指令
                        const QString currentText = row.edit->text().trimmed();
                        if (currentText.isEmpty() || currentText == oldDefault)
                        {
                            row.edit->setText(QStringLiteral("CLASS: %1\\n").arg(name));
                        }
                        row.edit->setPlaceholderText(
                            QStringLiteral("例如 CLASS: %1\\n（支持 \\n 换行，自动追加换行）").arg(name));
                    }
                });
            }
            menu->popup(targetButton->mapToGlobal(QPoint(0, targetButton->height())));
        });

        // 删除这一行
        connect(deleteButton, &ElaPushButton::clicked, dialog, [rows, rowWidget, updateEmptyState]() {
            for (int i = 0; i < rows->size(); ++i)
            {
                if (rows->at(i).rowWidget == rowWidget)
                {
                    rows->removeAt(i);
                    break;
                }
            }
            rowWidget->deleteLater();
            updateEmptyState();
        });
    };

    for (const QString& name : names)
    {
        QString command = model.classCommands.value(name);
        if (command.trimmed().isEmpty())
        {
            command = QStringLiteral("CLASS: %1\\n").arg(name);
        }
        (*addRowFunc)(name, command);
    }
    updateEmptyState();

    // 底部：添加目标（从已知类别中选择，或手动输入新的目标名称）
    auto* addRowLayout = new QHBoxLayout();
    addRowLayout->setSpacing(8);
    auto* addButton = new ElaPushButton(QStringLiteral("+ 添加目标"), content);
    addButton->setFixedSize(116, 34);
    addButton->setToolTip(QStringLiteral("添加一个目标指令行：可选择已有类别或手动输入目标名称"));
    addRowLayout->addWidget(addButton);
    addRowLayout->addStretch(1);
    layout->addLayout(addRowLayout);

    connect(addButton, &ElaPushButton::clicked, dialog, [this, dialog, rows, addRowFunc, addButton]() {
        // 候选类别 = 模型 / 最近识别的类别中尚未出现在当前行里的
        QStringList candidates = _targetFilterNames;
        if (_activeExternalIndex >= 0 && _activeExternalIndex < _externalModels.size())
        {
            const Ywa_VisionModelInfo& info = _externalModels.at(_activeExternalIndex);
            for (const QString& name : info.classes)
            {
                if (!candidates.contains(name))
                {
                    candidates.append(name);
                }
            }
            for (const QString& name : info.excludedClasses)
            {
                if (!candidates.contains(name))
                {
                    candidates.append(name);
                }
            }
        }
        for (const Ywa_ExternalModelRunner::Detection& det : _lastResult.detections)
        {
            if (!det.className.isEmpty() && !candidates.contains(det.className))
            {
                candidates.append(det.className);
            }
        }
        QStringList available;
        for (const QString& name : candidates)
        {
            bool exists = false;
            for (const CommandRow& row : *rows)
            {
                if (row.className == name)
                {
                    exists = true;
                    break;
                }
            }
            if (!exists && !name.isEmpty())
            {
                available.append(name);
            }
        }

        auto* menu = new ElaMenu(dialog);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        for (const QString& name : available)
        {
            QAction* action = menu->addAction(name);
            connect(action, &QAction::triggered, dialog, [addRowFunc, name]() {
                (*addRowFunc)(name, QStringLiteral("CLASS: %1\\n").arg(name));
            });
        }
        if (!available.isEmpty())
        {
            menu->addSeparator();
        }
        QAction* manualAction = menu->addAction(QStringLiteral("手动输入目标名称…"));
        connect(manualAction, &QAction::triggered, dialog, [dialog, rows, addRowFunc]() {
            auto* inputDialog = new ElaContentDialog(dialog);
            inputDialog->setAttribute(Qt::WA_DeleteOnClose);
            inputDialog->setLeftButtonText(QStringLiteral("取消"));
            inputDialog->setMiddleButtonVisible(false);
            inputDialog->setRightButtonText(QStringLiteral("添加"));

            auto* inputContent = new QWidget(inputDialog);
            auto* inputLayout = new QVBoxLayout(inputContent);
            inputLayout->setContentsMargins(26, 24, 26, 16);
            inputLayout->setSpacing(12);
            auto* label = new ElaText(QStringLiteral("目标名称"), inputContent);
            label->setTextPixelSize(14);
            auto* edit = new ElaLineEdit(inputContent);
            edit->setFixedHeight(38);
            edit->setPlaceholderText(QStringLiteral("例如 头、手掌、fire"));
            inputLayout->addWidget(label);
            inputLayout->addWidget(edit);
            inputLayout->addStretch(1);
            inputDialog->setCentralWidget(inputContent);
            inputDialog->resize(420, 200);

            connect(inputDialog, &ElaContentDialog::rightButtonClicked, inputDialog,
                    [inputDialog, edit, rows, addRowFunc]() {
                        const QString name = edit->text().trimmed();
                        if (!name.isEmpty())
                        {
                            bool exists = false;
                            for (const CommandRow& row : *rows)
                            {
                                if (row.className == name)
                                {
                                    exists = true;
                                    break;
                                }
                            }
                            if (!exists)
                            {
                                (*addRowFunc)(name, QStringLiteral("CLASS: %1\\n").arg(name));
                            }
                        }
                        inputDialog->close();
                    });
            inputDialog->show();
        });
        menu->popup(addButton->mapToGlobal(QPoint(0, addButton->height())));
    });

    // 保存：按当前行重建目标类别与指令；被删除的目标加入排除列表（识别到也不再自动补回）
    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, dialog, rows]() {
        if (_activeExternalIndex < 0 || _activeExternalIndex >= _externalModels.size())
        {
            dialog->close();
            return;
        }
        Ywa_VisionModelInfo& current = _externalModels[_activeExternalIndex];
        const QStringList oldClasses = current.classes;
        const QMap<QString, QString> oldCommands = current.classCommands;

        QStringList newClasses;
        QMap<QString, QString> newCommands;
        for (const CommandRow& row : *rows)
        {
            const QString className = row.className.trimmed();
            if (className.isEmpty() || newClasses.contains(className))
            {
                continue;
            }
            QString command = row.edit ? row.edit->text().trimmed() : QString();
            if (command.isEmpty())
            {
                command = QStringLiteral("CLASS: %1\\n").arg(className);
            }
            newClasses.append(className);
            newCommands.insert(className, command);
        }

        QStringList removed;
        for (const QString& oldName : oldClasses)
        {
            if (!newClasses.contains(oldName))
            {
                removed.append(oldName);
            }
        }
        for (auto it = oldCommands.constBegin(); it != oldCommands.constEnd(); ++it)
        {
            if (!newClasses.contains(it.key()) && !removed.contains(it.key()))
            {
                removed.append(it.key());
            }
        }
        current.classes = newClasses;
        current.classCommands = newCommands;
        for (const QString& name : removed)
        {
            if (!current.excludedClasses.contains(name))
            {
                current.excludedClasses.append(name);
            }
        }
        for (const QString& name : newClasses)
        {
            current.excludedClasses.removeAll(name);
        }
        Ywa_ExternalVision::saveModels(_externalModels);
        dialog->close();
        for (const QString& name : removed)
        {
            _hiddenClasses.remove(name);
        }
        refreshTargetFilterButton();
        if (!_lastPreviewFrame.isNull())
        {
            renderPreview(_lastPreviewFrame);
        }
        ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("目标指令已保存"),
                               QStringLiteral("共 %1 个目标对象").arg(newClasses.size()), kMessageDisplayMsec, this);
    });

    dialog->setCentralWidget(content);
    dialog->resize(660, 500);
    dialog->show();
}

/**
 * @brief 把指令文本转义后按当前协议发送
 */
void Ywa_PageGesture::sendBytes(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }
    switch (_linkType)
    {
    case LinkType::Serial:
        if (_serial && _serial->isOpen())
        {
            _serial->sendData(data);
        }
        break;
    case LinkType::TcpClient:
        if (_client && _client->isConnected())
        {
            _client->sendData(data);
        }
        break;
    case LinkType::TcpServer:
        if (_server && _server->clientCount() > 0)
        {
            _server->sendData(data);
        }
        break;
    case LinkType::Udp:
        if (_udp && _udp->isBound())
        {
            _udp->sendData(data);
        }
        break;
    }
}

/**
 * @brief 事件过滤：串口下拉点击前刷新列表
 */
bool Ywa_PageGesture::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == _serialPortBox && event->type() == QEvent::MouseButtonPress)
    {
        refreshSerialPorts();
    }
    return QWidget::eventFilter(watched, event);
}
