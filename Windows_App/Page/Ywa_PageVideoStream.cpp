#include "Ywa_PageVideoStream.h"

#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>

#include "ElaComboBox.h"
#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ElaToggleButton.h"
#include "Ywa_CameraStreamManager.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_TcpClientManager.h"
#include "Ywa_TcpServerManager.h"
#include "Ywa_UdpManager.h"
#include "Ywa_VerticalSplitter.h"
#include "Ywa_VideoView.h"

namespace
{
constexpr int kControlHeight = 32;
constexpr int kLabelPixelSize = 13;
constexpr int kMessageDisplayMsec = 2200;
} // namespace

Ywa_PageVideoStream::Ywa_PageVideoStream(Role role, QWidget* parent,
                                         Ywa_TcpClientManager* sharedClient,
                                         Ywa_TcpServerManager* sharedServer,
                                         Ywa_UdpManager* sharedUdp)
    : QWidget(parent)
    , _role(role)
    , _client(sharedClient)
    , _server(sharedServer)
    , _udp(sharedUdp)
{
    initUi();
    initBackend();
    initEndpointSync();
    refreshCameraList();
    refreshResolutionOptions();
    refreshAudioDeviceList();
    applyStreamOptions();

    // 摄像头切换：采集运行中时按新设备重启采集，并按新设备支持的最大分辨率刷新分辨率选项
    connect(_cameraBox, &QComboBox::currentIndexChanged, this, [this](int) {
        if (_stream && _stream->isCameraRunning())
        {
            _stream->stopCamera();
        }
        refreshResolutionOptions();
        applyStreamOptions();
        updateCameraState();
    });
    connect(_refreshCameraButton, &ElaPushButton::clicked, this, [this]() {
        refreshCameraList();
        refreshResolutionOptions();
        applyStreamOptions();
    });
    connect(_resolutionBox, &QComboBox::currentIndexChanged, this, [this](int) {
        applyStreamOptions();
    });
    connect(_fpsSpin, &QSpinBox::valueChanged, this, [this](int) {
        applyStreamOptions();
    });
    connect(_qualityBox, &QComboBox::currentIndexChanged, this, [this](int) {
        applyStreamOptions();
    });

    // 音频设备：刷新麦克风 / 扬声器列表；发送语音中切换麦克风按新设备重启采集
    connect(_refreshAudioButton, &ElaPushButton::clicked, this, &Ywa_PageVideoStream::refreshAudioDeviceList);
    connect(_micBox, &QComboBox::currentIndexChanged, this, [this](int) {
        if (_voiceSendOn && _isConnected)
        {
            if (!_audio || !_audio->startCapture(_micBox->currentData().toString()))
            {
                resetVoiceSend();
            }
        }
    });
    connect(_speakerBox, &QComboBox::currentIndexChanged, this, [this](int) {
        if (_audio)
        {
            _audio->setOutputDevice(_speakerBox->currentData().toString());
        }
    });

    connect(_previewButton, &ElaToggleButton::toggled, this, &Ywa_PageVideoStream::onPreviewToggled);
    connect(_sendButton, &ElaToggleButton::toggled, this, &Ywa_PageVideoStream::onSendToggled);
    connect(_voiceSendButton, &ElaToggleButton::toggled, this, &Ywa_PageVideoStream::onVoiceSendToggled);
    connect(_voiceReceiveButton, &ElaToggleButton::toggled, this, &Ywa_PageVideoStream::onVoiceReceiveToggled);
    connect(_connectButton, &ElaToggleButton::toggled, this, &Ywa_PageVideoStream::onConnectToggled);

    // 定时刷新状态文字（收发帧数统计）
    _statusTimer = new QTimer(this);
    _statusTimer->setInterval(500);
    connect(_statusTimer, &QTimer::timeout, this, &Ywa_PageVideoStream::updateStatusText);
    _statusTimer->start();
    updateStatusText();
}

Ywa_PageVideoStream::~Ywa_PageVideoStream()
{
    if (_stream)
    {
        _stream->stopCamera();
    }
}

/**
 * @brief 构建界面：上方视频区 + 可拖动分隔条 + 下方居中排列的配置控件行
 */
void Ywa_PageVideoStream::initUi()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(0);

    _splitter = new Ywa_VerticalSplitter(this);

    // 上半部分：视频显示区域（占满剩余高度）
    _videoView = new Ywa_VideoView(_splitter);
    _videoView->clearFrame(placeholderText());

    // 底部配置面板
    auto* bottomPanel = new QWidget(_splitter);
    auto* bottomLayout = new QVBoxLayout(bottomPanel);
    bottomLayout->setContentsMargins(0, 10, 0, 0);
    bottomLayout->setSpacing(10);

    // ------------------------------------------------------------ 第一行：连接配置
    auto* connectionRow = new QHBoxLayout();
    connectionRow->setContentsMargins(0, 0, 0, 0);
    connectionRow->setSpacing(12);

    // 连接配置
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    _hostEdit = new ElaLineEdit(bottomPanel);
    _hostEdit->setFixedHeight(kControlHeight);
    _hostEdit->setFixedWidth(170);

    _portSpin = new ElaSpinBox(bottomPanel);
    _portSpin->setFixedHeight(kControlHeight);
    _portSpin->setFixedWidth(110);
    _portSpin->setRange(1, 65535);
    if (_role == Role::Client)
    {
        _portSpin->setValue(config->tcpClientPort());
    }
    else if (_role == Role::Server)
    {
        _portSpin->setValue(config->tcpServerPort());
    }
    else
    {
        _portSpin->setValue(config->udpRemotePort());
    }

    QString connectButtonText;
    if (_role == Role::Client)
    {
        connectButtonText = QStringLiteral("连接");
    }
    else if (_role == Role::Server)
    {
        connectButtonText = QStringLiteral("启动监听");
    }
    else
    {
        connectButtonText = QStringLiteral("打开");
    }
    _connectButton = new ElaToggleButton(connectButtonText, bottomPanel);
    _connectButton->setFixedSize(112, kControlHeight);

    connectionRow->addStretch(1);
    if (_role == Role::Client)
    {
        _hostEdit->setText(config->tcpClientHost());
        _hostEdit->setPlaceholderText(QStringLiteral("远程 IP 或域名"));
        connectionRow->addWidget(createLabeledGroup(QStringLiteral("远程地址"), _hostEdit));
    }
    else if (_role == Role::Server)
    {
        _hostEdit->setText(config->tcpServerHost());
        _hostEdit->setPlaceholderText(QStringLiteral("本机监听 IP"));
        connectionRow->addWidget(createLabeledGroup(QStringLiteral("监听地址"), _hostEdit));
    }
    else
    {
        _hostEdit->setText(config->udpRemoteHost());
        _hostEdit->setPlaceholderText(QStringLiteral("对端 IP 或域名"));
        connectionRow->addWidget(createLabeledGroup(QStringLiteral("远程地址"), _hostEdit));
    }
    connectionRow->addWidget(createLabeledGroup(_role == Role::Udp ? QStringLiteral("远程端口") : QStringLiteral("端口"), _portSpin));
    if (_role == Role::Udp)
    {
        _localPortSpin = new ElaSpinBox(bottomPanel);
        _localPortSpin->setFixedHeight(kControlHeight);
        _localPortSpin->setFixedWidth(110);
        _localPortSpin->setRange(1, 65535);
        _localPortSpin->setValue(config->udpLocalPort());
        connectionRow->addWidget(createLabeledGroup(QStringLiteral("本地端口"), _localPortSpin));
    }
    connectionRow->addWidget(_connectButton);
    if (_role == Role::Server)
    {
        _clientCountText = new ElaText(QStringLiteral("客户端：0"), bottomPanel);
        _clientCountText->setTextPixelSize(kLabelPixelSize);
        _clientCountText->setWordWrap(false);
        connectionRow->addWidget(_clientCountText);
    }
    connectionRow->addStretch(1);
    bottomLayout->addLayout(connectionRow);

    // ------------------------------------------------------------ 第二行：摄像头与画面参数
    auto* cameraRow = new QHBoxLayout();
    cameraRow->setContentsMargins(0, 0, 0, 0);
    cameraRow->setSpacing(12);

    _cameraBox = new ElaComboBox(bottomPanel);
    _cameraBox->setFixedHeight(kControlHeight);
    _cameraBox->setFixedWidth(210);

    _refreshCameraButton = new ElaPushButton(QStringLiteral("刷新"), bottomPanel);
    _refreshCameraButton->setFixedSize(64, kControlHeight);

    _resolutionBox = new ElaComboBox(bottomPanel);
    _resolutionBox->setFixedHeight(kControlHeight);
    _resolutionBox->setFixedWidth(150);
    // 选项由 refreshResolutionOptions() 按当前摄像头支持的最大分辨率生成

    _fpsSpin = new ElaSpinBox(bottomPanel);
    _fpsSpin->setFixedHeight(kControlHeight);
    _fpsSpin->setFixedWidth(84);
    _fpsSpin->setRange(1, 30);
    _fpsSpin->setValue(15);
    _fpsSpin->setToolTip(QStringLiteral("视频流采集与发送帧率"));

    _qualityBox = new ElaComboBox(bottomPanel);
    _qualityBox->setFixedHeight(kControlHeight);
    _qualityBox->setFixedWidth(100);
    _qualityBox->addItem(QStringLiteral("流畅"), 45);
    _qualityBox->addItem(QStringLiteral("标准"), 70);
    _qualityBox->addItem(QStringLiteral("高清"), 88);
    _qualityBox->setCurrentIndex(1);

    cameraRow->addStretch(1);
    cameraRow->addWidget(createLabeledGroup(QStringLiteral("摄像头"), _cameraBox));
    cameraRow->addWidget(_refreshCameraButton);
    cameraRow->addWidget(createLabeledGroup(QStringLiteral("分辨率"), _resolutionBox));
    cameraRow->addWidget(createLabeledGroup(QStringLiteral("帧率"), _fpsSpin));
    cameraRow->addWidget(createLabeledGroup(QStringLiteral("画质"), _qualityBox));
    cameraRow->addStretch(1);
    bottomLayout->addLayout(cameraRow);

    // ------------------------------------------------------------ 第三行：音频设备选择
    auto* audioRow = new QHBoxLayout();
    audioRow->setContentsMargins(0, 0, 0, 0);
    audioRow->setSpacing(12);

    _micBox = new ElaComboBox(bottomPanel);
    _micBox->setFixedHeight(kControlHeight);
    _micBox->setFixedWidth(180);

    _speakerBox = new ElaComboBox(bottomPanel);
    _speakerBox->setFixedHeight(kControlHeight);
    _speakerBox->setFixedWidth(180);

    _refreshAudioButton = new ElaPushButton(QStringLiteral("刷新"), bottomPanel);
    _refreshAudioButton->setFixedSize(64, kControlHeight);

    audioRow->addStretch(1);
    audioRow->addWidget(createLabeledGroup(QStringLiteral("麦克风"), _micBox));
    audioRow->addWidget(createLabeledGroup(QStringLiteral("扬声器"), _speakerBox));
    audioRow->addWidget(_refreshAudioButton);
    audioRow->addStretch(1);
    bottomLayout->addLayout(audioRow);

    // ------------------------------------------------------------ 第四行：传输开关与状态
    auto* actionRow = new QHBoxLayout();
    actionRow->setContentsMargins(0, 0, 0, 0);
    actionRow->setSpacing(12);

    _previewButton = new ElaToggleButton(QStringLiteral("本地预览"), bottomPanel);
    _previewButton->setFixedSize(108, kControlHeight);

    // 摄像头 / 麦克风 / 扬声器三个传输开关相互独立，可任意组合，连接前即可预选
    _sendButton = new ElaToggleButton(QStringLiteral("发送画面"), bottomPanel);
    _sendButton->setFixedSize(108, kControlHeight);
    _sendButton->setToolTip(QStringLiteral("摄像头画面传输：开启后采集并发送本机摄像头画面"));

    _voiceSendButton = new ElaToggleButton(QStringLiteral("发送语音"), bottomPanel);
    _voiceSendButton->setFixedSize(108, kControlHeight);
    _voiceSendButton->setToolTip(QStringLiteral("麦克风语音传输：开启后采集并发送本机麦克风语音"));

    _voiceReceiveButton = new ElaToggleButton(QStringLiteral("接收语音"), bottomPanel);
    _voiceReceiveButton->setFixedSize(108, kControlHeight);
    _voiceReceiveButton->setToolTip(QStringLiteral("扬声器语音接收：开启后播放对端发来的语音"));

    _statusText = new ElaText(bottomPanel);
    _statusText->setTextPixelSize(kLabelPixelSize);
    _statusText->setAlignment(Qt::AlignCenter);
    _statusText->setFixedWidth(520);
    _statusText->setWordWrap(false);

    actionRow->addStretch(1);
    actionRow->addWidget(_previewButton);
    actionRow->addWidget(_sendButton);
    actionRow->addWidget(_voiceSendButton);
    actionRow->addWidget(_voiceReceiveButton);
    actionRow->addWidget(_statusText);
    actionRow->addStretch(1);
    bottomLayout->addLayout(actionRow);

    // 接收区占满剩余高度，底部配置区保持自身高度；中间可拖动调整
    _splitter->addWidget(_videoView);
    _splitter->addWidget(bottomPanel);
    _splitter->setStretchFactor(0, 1);
    _splitter->setStretchFactor(1, 0);
    _splitter->setSizes({1000, 220});
    rootLayout->addWidget(_splitter, 1);
}

/**
 * @brief 初始化后端：摄像头采集管理 + TCP 客户端 / 服务端传输
 */
void Ywa_PageVideoStream::initBackend()
{
    _stream = new Ywa_CameraStreamManager(this);
    _audio = new Ywa_AudioStreamManager(this);

    // 采集到的音频包交给当前网络连接发送；TCP 收到的音频包从 _stream 分发，UDP 从 _udp 分发
    connect(_audio, &Ywa_AudioStreamManager::audioFrameReady, this, &Ywa_PageVideoStream::onAudioFrameReady);
    connect(_stream, &Ywa_CameraStreamManager::audioPacketReceived, _audio, &Ywa_AudioStreamManager::playAudioPacket);
    connect(_audio, &Ywa_AudioStreamManager::audioError, this, [this](const QString& message) {
        ElaMessageBar::warning(ElaMessageBarType::TopRight,
                               QStringLiteral("语音异常"),
                               message,
                               kMessageDisplayMsec,
                               this);
        // 采集失败时回弹发送语音开关
        if (_voiceSendOn && _audio && !_audio->isCapturing())
        {
            resetVoiceSend();
        }
    });

    if (_role == Role::Client)
    {
        if (!_client)
        {
            _client = new Ywa_TcpClientManager(this);
        }

        connect(_client, &Ywa_TcpClientManager::connected, this, [this]() {
            _isConnected = true;
            _stream->resetReceiveBuffer();
            _hostEdit->setEnabled(false);
            _portSpin->setEnabled(false);
            {
                const QSignalBlocker blocker(_connectButton);
                _connectButton->setText(QStringLiteral("断开"));
                _connectButton->setIsToggled(true);
            }
            applyConnectedTransfers();
            updateStatusText();
            ElaMessageBar::success(ElaMessageBarType::TopRight,
                                   QStringLiteral("视频流已连接"),
                                   QStringLiteral("已连接 %1:%2").arg(_hostEdit->text()).arg(_portSpin->value()),
                                   kMessageDisplayMsec,
                                   this);
        });

        connect(_client, &Ywa_TcpClientManager::disconnected, this, [this]() {
            resetConnectionButton();
            ElaMessageBar::information(ElaMessageBarType::TopRight,
                                       QStringLiteral("视频流已断开"),
                                       QStringLiteral("与对端的连接已断开"),
                                       kMessageDisplayMsec,
                                       this);
        });

        connect(_client, &Ywa_TcpClientManager::dataReceived, this, &Ywa_PageVideoStream::onStreamNetworkData);

        connect(_client, &Ywa_TcpClientManager::errorOccurred, this, [this](const QString& message) {
            ElaMessageBar::warning(ElaMessageBarType::TopRight,
                                   QStringLiteral("视频流连接异常"),
                                   message,
                                   kMessageDisplayMsec,
                                   this);
            if (!_isConnected)
            {
                resetConnectionButton();
            }
        });
    }
    else if (_role == Role::Server)
    {
        if (!_server)
        {
            _server = new Ywa_TcpServerManager(this);
        }

        connect(_server, &Ywa_TcpServerManager::listening, this, [this]() {
            _isConnected = true;
            _stream->resetReceiveBuffer();
            _hostEdit->setEnabled(false);
            _portSpin->setEnabled(false);
            {
                const QSignalBlocker blocker(_connectButton);
                _connectButton->setText(QStringLiteral("停止监听"));
                _connectButton->setIsToggled(true);
            }
            applyConnectedTransfers();
            updateStatusText();
            ElaMessageBar::success(ElaMessageBarType::TopRight,
                                   QStringLiteral("视频流已开始监听"),
                                   QStringLiteral("监听地址 %1:%2").arg(_hostEdit->text()).arg(_portSpin->value()),
                                   kMessageDisplayMsec,
                                   this);
        });

        connect(_server, &Ywa_TcpServerManager::listenFailed, this, [this](const QString& message) {
            ElaMessageBar::warning(ElaMessageBarType::TopRight,
                                   QStringLiteral("监听失败"),
                                   message,
                                   kMessageDisplayMsec,
                                   this);
            resetConnectionButton();
        });

        connect(_server, &Ywa_TcpServerManager::stopped, this, [this]() {
            resetConnectionButton();
            ElaMessageBar::information(ElaMessageBarType::TopRight,
                                       QStringLiteral("已停止监听"),
                                       QStringLiteral("本地端口已释放"),
                                       kMessageDisplayMsec,
                                       this);
        });

        connect(_server, &Ywa_TcpServerManager::clientCountChanged, this, [this](int count) {
            if (_clientCountText)
            {
                _clientCountText->setText(QStringLiteral("客户端：%1").arg(count));
            }
            updateStatusText();
        });

        connect(_server, &Ywa_TcpServerManager::dataReceived, this, &Ywa_PageVideoStream::onStreamNetworkData);
    }
    else
    {
        if (!_udp)
        {
            _udp = new Ywa_UdpManager(this);
        }

        connect(_udp, &Ywa_UdpManager::bound, this, [this]() {
            _isConnected = true;
            _stream->resetReceiveBuffer();
            // 绑定期间不允许改本地端口，远程地址 / 端口仍可修改并立即生效
            _localPortSpin->setEnabled(false);
            applyUdpRemote();
            {
                const QSignalBlocker blocker(_connectButton);
                _connectButton->setText(QStringLiteral("关闭"));
                _connectButton->setIsToggled(true);
            }
            applyConnectedTransfers();
            updateStatusText();
            ElaMessageBar::success(ElaMessageBarType::TopRight,
                                   QStringLiteral("UDP 视频流已打开"),
                                   QStringLiteral("本地端口 %1 绑定成功").arg(_localPortSpin->value()),
                                   kMessageDisplayMsec,
                                   this);
        });

        connect(_udp, &Ywa_UdpManager::bindFailed, this, [this](const QString& message) {
            ElaMessageBar::warning(ElaMessageBarType::TopRight,
                                   QStringLiteral("视频流打开失败"),
                                   message,
                                   kMessageDisplayMsec,
                                   this);
            resetConnectionButton();
        });

        connect(_udp, &Ywa_UdpManager::closed, this, [this]() {
            resetConnectionButton();
            ElaMessageBar::information(ElaMessageBarType::TopRight,
                                       QStringLiteral("UDP 视频流已关闭"),
                                       QStringLiteral("本地端口已释放"),
                                       kMessageDisplayMsec,
                                       this);
        });

        connect(_udp, &Ywa_UdpManager::videoFrameReceived, this, &Ywa_PageVideoStream::onStreamNetworkData);
        // 兼容对端直接发送单包原始 JPEG 的 UDP 画面（非 YV 分片格式）
        connect(_udp, &Ywa_UdpManager::dataReceived, this, &Ywa_PageVideoStream::onStreamNetworkData);
        connect(_udp, &Ywa_UdpManager::audioPacketReceived, _audio, &Ywa_AudioStreamManager::playAudioPacket);
    }

    connect(_stream, &Ywa_CameraStreamManager::localFrameReady, this, &Ywa_PageVideoStream::onLocalFrame);
    connect(_stream, &Ywa_CameraStreamManager::remoteFrameReady, this, &Ywa_PageVideoStream::onRemoteFrame);
    connect(_stream, &Ywa_CameraStreamManager::encodedFrameReady, this, &Ywa_PageVideoStream::onEncodedFrame);
    connect(_stream, &Ywa_CameraStreamManager::cameraError, this, &Ywa_PageVideoStream::onCameraError);
}

/**
 * @brief 与 TCP 配置页共享地址 / 端口：本页修改时写入共享配置，配置页修改时同步回本页
 */
void Ywa_PageVideoStream::initEndpointSync()
{
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    if (_role == Role::Client)
    {
        connect(_hostEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
            Ywa_ConfigManager::instance()->setTcpClientEndpoint(text, _portSpin->value());
        });
        connect(_portSpin, &QSpinBox::valueChanged, this, [this](int value) {
            Ywa_ConfigManager::instance()->setTcpClientEndpoint(_hostEdit->text(), value);
        });
        connect(config, &Ywa_ConfigManager::tcpClientEndpointChanged, this, &Ywa_PageVideoStream::applyEndpoint);
        return;
    }

    if (_role == Role::Server)
    {
        connect(_hostEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
            Ywa_ConfigManager::instance()->setTcpServerEndpoint(text, _portSpin->value());
        });
        connect(_portSpin, &QSpinBox::valueChanged, this, [this](int value) {
            Ywa_ConfigManager::instance()->setTcpServerEndpoint(_hostEdit->text(), value);
        });
        connect(config, &Ywa_ConfigManager::tcpServerEndpointChanged, this, &Ywa_PageVideoStream::applyEndpoint);
        return;
    }

    // UDP：远程地址 / 远程端口 / 本地端口与 UDP 配置页共享
    connect(_hostEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        Ywa_ConfigManager::instance()->setUdpEndpoint(text, _portSpin->value(), _localPortSpin->value());
        if (_udp && _udp->isBound())
        {
            applyUdpRemote();
        }
    });
    connect(_portSpin, &QSpinBox::valueChanged, this, [this](int value) {
        Ywa_ConfigManager::instance()->setUdpEndpoint(_hostEdit->text(), value, _localPortSpin->value());
        if (_udp && _udp->isBound())
        {
            applyUdpRemote();
        }
    });
    connect(_localPortSpin, &QSpinBox::valueChanged, this, [this](int value) {
        Ywa_ConfigManager::instance()->setUdpEndpoint(_hostEdit->text(), _portSpin->value(), value);
    });
    connect(config, &Ywa_ConfigManager::udpEndpointChanged, this, &Ywa_PageVideoStream::applyUdpEndpoint);
}

/**
 * @brief 把共享的地址 / 端口写回界面控件（屏蔽信号，避免反向再次触发同步）
 */
void Ywa_PageVideoStream::applyEndpoint(const QString& host, int port)
{
    const QSignalBlocker hostBlocker(_hostEdit);
    const QSignalBlocker portBlocker(_portSpin);
    if (_hostEdit->text() != host)
    {
        _hostEdit->setText(host);
    }
    if (_portSpin->value() != port)
    {
        _portSpin->setValue(port);
    }
}

/**
 * @brief 把共享的 UDP 远程地址 / 远程端口 / 本地端口写回界面控件
 */
void Ywa_PageVideoStream::applyUdpEndpoint(const QString& host, int remotePort, int localPort)
{
    applyEndpoint(host, remotePort);

    const QSignalBlocker localPortBlocker(_localPortSpin);
    if (_localPortSpin->value() != localPort)
    {
        _localPortSpin->setValue(localPort);
    }
    // 已打开时同步后的远端地址 / 端口立即生效
    if (_udp && _udp->isBound())
    {
        applyUdpRemote();
    }
}

/**
 * @brief 把界面上的 UDP 远端地址与端口同步到 UDP 管理类
 */
void Ywa_PageVideoStream::applyUdpRemote()
{
    if (_udp)
    {
        _udp->setRemote(_hostEdit->text().trimmed(), static_cast<quint16>(_portSpin->value()));
    }
}

/**
 * @brief 刷新本地摄像头下拉列表（尽量保持原选中项）
 */
void Ywa_PageVideoStream::refreshCameraList()
{
    const QString currentId = _cameraBox->currentData().toString();
    const QSignalBlocker blocker(_cameraBox);
    _cameraBox->clear();

    const QList<Ywa_CameraStreamManager::CameraInfo> cameras = Ywa_CameraStreamManager::availableCameras();
    for (const Ywa_CameraStreamManager::CameraInfo& camera : cameras)
    {
        _cameraBox->addItem(camera.description, camera.id);
    }
    if (cameras.isEmpty())
    {
        _cameraBox->addItem(QStringLiteral("未检测到摄像头"), QString());
        return;
    }

    int index = _cameraBox->findData(currentId);
    if (index < 0)
    {
        index = 0;
    }
    _cameraBox->setCurrentIndex(index);
}

/**
 * @brief 按当前摄像头支持的最大分辨率刷新分辨率下拉选项
 * @details 常用档位只保留不超过设备最大分辨率的项，并把设备最大分辨率作为上限档位加入；
 *          未检测到摄像头（取不到最大分辨率）时保留全部常用档位；
 *          尽量保持原选中项，原选项超出新设备上限时回退到 640×480，再不可用则选最大分辨率
 */
void Ywa_PageVideoStream::refreshResolutionOptions()
{
    const QString cameraId = _cameraBox->currentData().toString();
    QSize maxResolution;
    const QList<Ywa_CameraStreamManager::CameraInfo> cameras = Ywa_CameraStreamManager::availableCameras();
    for (const Ywa_CameraStreamManager::CameraInfo& camera : cameras)
    {
        if (camera.id == cameraId)
        {
            maxResolution = camera.maxResolution;
            break;
        }
    }

    const QSize previous = _resolutionBox->currentData().toSize();
    const QSignalBlocker blocker(_resolutionBox);
    _resolutionBox->clear();

    // 常用档位：不超过设备最大分辨率才加入
    const QList<QSize> presets = {QSize(320, 240), QSize(640, 480), QSize(800, 600), QSize(1280, 720)};
    for (const QSize& preset : presets)
    {
        if (maxResolution.isValid()
            && (preset.width() > maxResolution.width() || preset.height() > maxResolution.height()))
        {
            continue;
        }
        _resolutionBox->addItem(QStringLiteral("%1×%2").arg(preset.width()).arg(preset.height()), preset);
    }

    // 设备最大分辨率作为上限档位（与已有档位重复时不重复添加）
    auto findResolutionIndex = [this](const QSize& size) {
        for (int i = 0; i < _resolutionBox->count(); ++i)
        {
            if (_resolutionBox->itemData(i).toSize() == size)
            {
                return i;
            }
        }
        return -1;
    };
    if (maxResolution.isValid() && findResolutionIndex(maxResolution) < 0)
    {
        _resolutionBox->addItem(QStringLiteral("%1×%2（最大）").arg(maxResolution.width()).arg(maxResolution.height()),
                                maxResolution);
    }

    // 恢复选中项：原选中项仍可用则保持，否则回退到 640×480，再不可用则选最大分辨率档位
    int index = previous.isValid() ? findResolutionIndex(previous) : -1;
    if (index < 0)
    {
        index = findResolutionIndex(QSize(640, 480));
    }
    if (index < 0 && _resolutionBox->count() > 0)
    {
        index = _resolutionBox->count() - 1;
    }
    if (index >= 0)
    {
        _resolutionBox->setCurrentIndex(index);
    }
}

/**
 * @brief 刷新麦克风 / 扬声器下拉列表（尽量保持原选中项）
 */
void Ywa_PageVideoStream::refreshAudioDeviceList()
{
    // 麦克风列表
    const QString currentMicId = _micBox->currentData().toString();
    {
        const QSignalBlocker blocker(_micBox);
        _micBox->clear();
        const QList<Ywa_AudioStreamManager::AudioDeviceInfo> inputs = Ywa_AudioStreamManager::availableInputs();
        for (const Ywa_AudioStreamManager::AudioDeviceInfo& device : inputs)
        {
            _micBox->addItem(device.description, device.id);
        }
        if (inputs.isEmpty())
        {
            _micBox->addItem(QStringLiteral("未检测到麦克风"), QString());
        }
        else
        {
            int index = _micBox->findData(currentMicId);
            if (index < 0)
            {
                index = 0;
            }
            _micBox->setCurrentIndex(index);
        }
    }

    // 扬声器列表
    const QString currentSpeakerId = _speakerBox->currentData().toString();
    {
        const QSignalBlocker blocker(_speakerBox);
        _speakerBox->clear();
        const QList<Ywa_AudioStreamManager::AudioDeviceInfo> outputs = Ywa_AudioStreamManager::availableOutputs();
        for (const Ywa_AudioStreamManager::AudioDeviceInfo& device : outputs)
        {
            _speakerBox->addItem(device.description, device.id);
        }
        if (outputs.isEmpty())
        {
            _speakerBox->addItem(QStringLiteral("未检测到扬声器"), QString());
        }
        else
        {
            int index = _speakerBox->findData(currentSpeakerId);
            if (index < 0)
            {
                index = 0;
            }
            _speakerBox->setCurrentIndex(index);
        }
    }

    // 刷新后把当前扬声器选择同步给音频管理类
    if (_audio)
    {
        _audio->setOutputDevice(_speakerBox->currentData().toString());
    }
}

/**
 * @brief 把界面上的分辨率 / 帧率 / 画质同步给采集管理类
 */
void Ywa_PageVideoStream::applyStreamOptions()
{
    if (!_stream)
    {
        return;
    }
    QSize resolution = _resolutionBox->currentData().toSize();
    if (!resolution.isValid())
    {
        resolution = QSize(640, 480);
    }
    _stream->setStreamOptions(resolution, _fpsSpin->value(), _qualityBox->currentData().toInt());
}

/**
 * @brief 根据“本地预览 / 发送画面”开关状态启停摄像头
 * @details 摄像头仅在本地预览开启，或已选中发送画面且当前连接可用时采集；
 *          采集运行时也会同步“是否编码发送”的状态
 */
void Ywa_PageVideoStream::updateCameraState()
{
    if (!_stream)
    {
        return;
    }

    const bool sendingActive = _sendOn && _isConnected;
    const bool needCamera = _previewOn || sendingActive;
    if (needCamera)
    {
        if (_stream->isCameraRunning())
        {
            _stream->setSending(sendingActive);
            updateStatusText();
            return;
        }
        const QString cameraId = _cameraBox->currentData().toString();
        if (cameraId.isEmpty())
        {
            onCameraError(QStringLiteral("未检测到可用的本地摄像头，请检查设备后点击“刷新”"));
            return;
        }
        applyStreamOptions();
        _stream->setSending(sendingActive);
        if (!_stream->startCamera(cameraId))
        {
            // startCamera 内部已发出 cameraError，这里兜底确保摄像头未残留运行
            if (_stream->isCameraRunning())
            {
                _stream->stopCamera();
            }
        }
        updateStatusText();
        return;
    }

    if (_stream->isCameraRunning())
    {
        _stream->stopCamera();
    }
    // 没有本地预览且没有远程画面时恢复占位提示
    if (!_lastRemoteFrameClock.isValid() || _lastRemoteFrameClock.elapsed() > 1000)
    {
        _videoView->clearFrame(placeholderText());
    }
    updateStatusText();
}

/**
 * @brief 关闭本地预览与发送开关（摄像头异常时回滚界面状态）
 */
void Ywa_PageVideoStream::resetPreviewAndSend()
{
    _previewOn = false;
    _sendOn = false;
    {
        const QSignalBlocker previewBlocker(_previewButton);
        _previewButton->setIsToggled(false);
        _previewButton->setText(QStringLiteral("本地预览"));

        const QSignalBlocker sendBlocker(_sendButton);
        _sendButton->setIsToggled(false);
        _sendButton->setText(QStringLiteral("发送画面"));
    }
    if (_stream)
    {
        _stream->setSending(false);
        if (_stream->isCameraRunning())
        {
            _stream->stopCamera();
        }
    }
    if (!_lastRemoteFrameClock.isValid() || _lastRemoteFrameClock.elapsed() > 1000)
    {
        _videoView->clearFrame(placeholderText());
    }
    updateStatusText();
}

void Ywa_PageVideoStream::onPreviewToggled(bool isToggled)
{
    _previewOn = isToggled;
    _previewButton->setText(isToggled ? QStringLiteral("关闭预览") : QStringLiteral("本地预览"));
    updateCameraState();
}

/**
 * @brief 发送画面开关：控制摄像头画面传输，可随时开关，与其他设备传输互不影响
 * @details 未连接时只记录选择，连接成功后由 applyConnectedTransfers() 自动开始发送
 */
void Ywa_PageVideoStream::onSendToggled(bool isToggled)
{
    _sendOn = isToggled;
    _sendButton->setText(isToggled ? QStringLiteral("停止发送") : QStringLiteral("发送画面"));
    updateCameraState();
    updateStatusText();
}

/**
 * @brief 发送语音开关：控制麦克风语音传输，可随时开关，与其他设备传输互不影响
 * @details 未连接时只记录选择，连接成功后由 applyConnectedTransfers() 自动开始采集发送
 */
void Ywa_PageVideoStream::onVoiceSendToggled(bool isToggled)
{
    _voiceSendOn = isToggled;
    if (!isToggled)
    {
        if (_audio)
        {
            _audio->stopCapture();
        }
        _voiceSendButton->setText(QStringLiteral("发送语音"));
        updateStatusText();
        return;
    }

    _voiceSendButton->setText(QStringLiteral("停止语音"));
    // 已连接时立即开始采集；未连接时仅记录选择
    if (_isConnected)
    {
        if (!_audio || !_audio->startCapture(_micBox->currentData().toString()))
        {
            resetVoiceSend();
            return;
        }
    }
    updateStatusText();
}

/**
 * @brief 连接 / 监听 / 绑定成功后，按已选中的摄像头、麦克风传输自动开始采集发送
 */
void Ywa_PageVideoStream::applyConnectedTransfers()
{
    updateCameraState();
    if (_voiceSendOn && _audio && !_audio->isCapturing())
    {
        if (!_audio->startCapture(_micBox->currentData().toString()))
        {
            resetVoiceSend();
        }
    }
    updateStatusText();
}

/**
 * @brief 接收语音开关：开启时按当前扬声器播放收到的语音，关闭时停止播放
 */
void Ywa_PageVideoStream::onVoiceReceiveToggled(bool isToggled)
{
    _voiceReceiveOn = isToggled;
    if (_audio)
    {
        if (isToggled)
        {
            _audio->setOutputDevice(_speakerBox->currentData().toString());
        }
        _audio->setPlaybackEnabled(isToggled);
    }
    _voiceReceiveButton->setText(isToggled ? QStringLiteral("停止接收") : QStringLiteral("接收语音"));
    updateStatusText();
}

/**
 * @brief 把发送语音开关恢复到未发送外观并停止麦克风采集
 */
void Ywa_PageVideoStream::resetVoiceSend()
{
    _voiceSendOn = false;
    if (_audio)
    {
        _audio->stopCapture();
    }
    {
        const QSignalBlocker blocker(_voiceSendButton);
        _voiceSendButton->setIsToggled(false);
        _voiceSendButton->setText(QStringLiteral("发送语音"));
    }
    updateStatusText();
}

/**
 * @brief 采集到一块音频包：按当前连接发出（TCP 加 4 字节长度头与视频帧区分，UDP 直接发一个数据报）
 */
void Ywa_PageVideoStream::onAudioFrameReady(const QByteArray& audioPacket)
{
    if (!_isConnected || !_voiceSendOn || audioPacket.isEmpty())
    {
        return;
    }

    if (_role == Role::Udp)
    {
        if (_udp && _udp->isBound())
        {
            _udp->sendData(audioPacket);
        }
        return;
    }

    QByteArray packet;
    const quint32 payloadSize = static_cast<quint32>(audioPacket.size());
    packet.reserve(4 + audioPacket.size());
    packet.append(static_cast<char>((payloadSize >> 24) & 0xFF));
    packet.append(static_cast<char>((payloadSize >> 16) & 0xFF));
    packet.append(static_cast<char>((payloadSize >> 8) & 0xFF));
    packet.append(static_cast<char>(payloadSize & 0xFF));
    packet.append(audioPacket);

    if (_role == Role::Client)
    {
        if (_client)
        {
            _client->sendData(packet);
        }
        return;
    }
    if (_server && _server->clientCount() > 0)
    {
        _server->sendData(packet);
    }
}

/**
 * @brief 连接开关：客户端连接 / 断开，服务端启动 / 停止监听，UDP 绑定 / 关闭本地端口
 */
void Ywa_PageVideoStream::onConnectToggled(bool isToggled)
{
    if (!isToggled)
    {
        if (_role == Role::Client)
        {
            if (_client)
            {
                _client->disconnectFromHost();
            }
            if (!_isConnected)
            {
                resetConnectionButton();
            }
        }
        else if (_role == Role::Server)
        {
            if (_server)
            {
                _server->stopListen();
            }
            else
            {
                resetConnectionButton();
            }
        }
        else
        {
            if (_udp)
            {
                _udp->closeSocket();
            }
            if (!_isConnected)
            {
                resetConnectionButton();
            }
        }
        return;
    }

    if (_stream)
    {
        _stream->resetReceiveBuffer();
    }

    if (_role == Role::Client)
    {
        const QString host = _hostEdit->text().trimmed();
        if (host.isEmpty())
        {
            resetConnectionButton();
            ElaMessageBar::warning(ElaMessageBarType::TopRight,
                                   QStringLiteral("无法连接"),
                                   QStringLiteral("请先填写远程地址"),
                                   kMessageDisplayMsec,
                                   this);
            return;
        }
        _client->connectToHost(host, static_cast<quint16>(_portSpin->value()));
        return;
    }

    if (_role == Role::Server)
    {
        const QString address = _hostEdit->text().trimmed();
        _server->startListen(address, static_cast<quint16>(_portSpin->value()));
        return;
    }

    // UDP：先按界面上的远端地址 / 端口设置目标，再绑定本地端口（失败由 bindFailed 统一提示并复位）
    if (_udp)
    {
        applyUdpRemote();
        _udp->bindLocalPort(static_cast<quint16>(_localPortSpin->value()));
    }
}

/**
 * @brief 把连接开关恢复到未连接外观，并停止画面发送
 */
void Ywa_PageVideoStream::resetConnectionButton()
{
    _isConnected = false;
    _hostEdit->setEnabled(true);
    _portSpin->setEnabled(true);
    if (_localPortSpin)
    {
        _localPortSpin->setEnabled(true);
    }
    {
        const QSignalBlocker blocker(_connectButton);
        if (_role == Role::Client)
        {
            _connectButton->setText(QStringLiteral("连接"));
        }
        else if (_role == Role::Server)
        {
            _connectButton->setText(QStringLiteral("启动监听"));
        }
        else
        {
            _connectButton->setText(QStringLiteral("打开"));
        }
        _connectButton->setIsToggled(false);
    }
    // 断开连接后停止画面与语音的采集发送，但保留摄像头 / 麦克风 / 扬声器的传输选择，重新连接后自动恢复
    if (_stream)
    {
        _stream->setSending(false);
    }
    if (_audio)
    {
        _audio->stopCapture();
    }
    if (_stream)
    {
        _stream->resetReceiveBuffer();
    }
    updateCameraState();
    updateStatusText();
}

/**
 * @brief 刷新底部状态文字（连接状态 / 预览 / 发送 / 收发帧数）
 */
void Ywa_PageVideoStream::updateStatusText()
{
    if (!_statusText)
    {
        return;
    }

    QStringList parts;
    if (_role == Role::Client)
    {
        parts << (_isConnected ? QStringLiteral("已连接") : QStringLiteral("未连接"));
    }
    else if (_role == Role::Server)
    {
        parts << (_isConnected ? QStringLiteral("监听中") : QStringLiteral("未监听"));
    }
    else
    {
        parts << (_isConnected ? QStringLiteral("已打开") : QStringLiteral("未打开"));
    }
    if (_previewOn)
    {
        parts << QStringLiteral("本地预览");
    }
    if (_sendOn && _isConnected)
    {
        parts << QStringLiteral("发送中");
    }
    if (_voiceSendOn && _isConnected)
    {
        parts << QStringLiteral("语音发送");
    }
    if (_voiceReceiveOn)
    {
        parts << QStringLiteral("语音接收");
    }
    parts << QStringLiteral("发送 %1 帧").arg(_sentFrames);
    parts << QStringLiteral("接收 %1 帧").arg(_receivedFrames);
    _statusText->setText(parts.join(QStringLiteral(" · ")));
}

/**
 * @brief 收到网络视频字节流：页面不可见时不做 JPEG 解码，避免后台隐藏页面抢占界面线程
 * @details 仍持续解析帧边界与音频包（语音接收不受影响），切回本页后下一帧即可正常显示
 */
void Ywa_PageVideoStream::onStreamNetworkData(const QByteArray& data)
{
    if (!_stream || data.isEmpty())
    {
        return;
    }
    _stream->setVideoDecodeEnabled(isVisible());
    _stream->appendReceivedData(data);
}

/**
 * @brief 本地摄像头画面：仅在开启预览且近期没有远程画面时显示
 */
void Ywa_PageVideoStream::onLocalFrame(const QImage& frame)
{
    if (!_previewOn)
    {
        return;
    }
    if (_lastRemoteFrameClock.isValid() && _lastRemoteFrameClock.elapsed() < 1000)
    {
        return;
    }
    _videoView->setFrame(frame);
}

/**
 * @brief 收到远程视频帧：优先显示远程画面并累计接收帧数
 */
void Ywa_PageVideoStream::onRemoteFrame(const QImage& frame)
{
    _lastRemoteFrameClock.restart();
    ++_receivedFrames;
    _videoView->setFrame(frame);
}

/**
 * @brief 采集到一帧已编码的视频包：通过当前 TCP 连接 / UDP 发出
 */
void Ywa_PageVideoStream::onEncodedFrame(const QByteArray& packet)
{
    if (!_isConnected || packet.isEmpty())
    {
        return;
    }
    if (_role == Role::Client)
    {
        if (_client)
        {
            _client->sendData(packet);
            ++_sentFrames;
        }
        return;
    }
    if (_role == Role::Server)
    {
        if (_server && _server->clientCount() > 0)
        {
            _server->sendData(packet);
            ++_sentFrames;
        }
        return;
    }
    if (_udp && _udp->isBound())
    {
        _udp->sendVideoFrame(packet);
        ++_sentFrames;
    }
}

/**
 * @brief 摄像头异常：提示原因并回滚预览 / 发送开关
 */
void Ywa_PageVideoStream::onCameraError(const QString& message)
{
    ElaMessageBar::warning(ElaMessageBarType::TopRight,
                           QStringLiteral("摄像头异常"),
                           message,
                           kMessageDisplayMsec,
                           this);
    resetPreviewAndSend();
}

QString Ywa_PageVideoStream::placeholderText() const
{
    if (_role == Role::Client)
    {
        return QStringLiteral("尚未接收到视频流\n连接服务端对端并开启“发送画面”后，远程实时视频会显示在这里\n开启“本地预览”可查看本地摄像头画面");
    }
    if (_role == Role::Server)
    {
        return QStringLiteral("尚未接收到视频流\n客户端连接并开启“发送画面”后，实时视频会显示在这里\n开启“本地预览”可查看本地摄像头画面");
    }
    return QStringLiteral("尚未接收到视频流\n对端打开 UDP 并开启“发送画面”后，实时视频会显示在这里\n开启“本地预览”可查看本地摄像头画面");
}

/**
 * @brief 把“标签 + 控件”打包成一个整体，便于整行居中且宽度随控件固定
 */
QWidget* Ywa_PageVideoStream::createLabeledGroup(const QString& label, QWidget* control)
{
    auto* group = new QWidget(this);
    auto* layout = new QHBoxLayout(group);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    auto* labelText = new ElaText(label, group);
    labelText->setTextPixelSize(kLabelPixelSize);
    labelText->setWordWrap(false);

    control->setFixedHeight(kControlHeight);
    layout->addWidget(labelText);
    layout->addWidget(control);
    return group;
}
