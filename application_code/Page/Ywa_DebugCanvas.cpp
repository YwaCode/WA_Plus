#include "Ywa_DebugCanvas.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QKeySequence>

#include "ElaCheckBox.h"
#include "ElaColorDialog.h"
#include "ElaComboBox.h"
#include "ElaContentDialog.h"
#include "ElaDef.h"
#include "ElaDoubleSpinBox.h"
#include "ElaKeyBinder.h"
#include "ElaLineEdit.h"
#include "ElaMenu.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaSlider.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "Ywa_CameraStreamManager.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_DebugDataEngine.h"
#include "Ywa_ThreeView.h"
#include "Ywa_VideoView.h"
#include "Ywa_WaveformWidget.h"

namespace
{
// 内容区四周留白（大于缩放感应带宽度，保证鼠标在边缘拖动缩放时不被内容控件挡住）
constexpr int kContentInset = 9;
// 边缘缩放感应带宽度（左键落在控件四边 / 四角 8px 内即可拖动缩放）
constexpr int kEdgeMargin = 8;
constexpr int kDirLeft = 1;
constexpr int kDirRight = 2;
constexpr int kDirTop = 4;
constexpr int kDirBottom = 8;

// Windows 虚拟键码 -> Qt::Key（覆盖常用字母 / 数字 / F1~F12 / 控制键）
int vkToQtKey(quint32 vk)
{
    if (vk >= 0x41 && vk <= 0x5A)
    {
        return Qt::Key_A + static_cast<int>(vk - 0x41);
    }
    if (vk >= 0x30 && vk <= 0x39)
    {
        return Qt::Key_0 + static_cast<int>(vk - 0x30);
    }
    if (vk >= 0x70 && vk <= 0x7B)
    {
        return Qt::Key_F1 + static_cast<int>(vk - 0x70);
    }
    switch (vk)
    {
    case 0x20: return Qt::Key_Space;
    case 0x0D: return Qt::Key_Return;
    case 0x1B: return Qt::Key_Escape;
    case 0x09: return Qt::Key_Tab;
    case 0x08: return Qt::Key_Backspace;
    case 0x25: return Qt::Key_Left;
    case 0x26: return Qt::Key_Up;
    case 0x27: return Qt::Key_Right;
    case 0x28: return Qt::Key_Down;
    default: return 0;
    }
}

// Qt::Key -> Windows 虚拟键码（用于 ElaKeyBinder 初始化显示）
quint32 qtKeyToVk(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        return static_cast<quint32>(0x41 + (key - Qt::Key_A));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        return static_cast<quint32>(0x30 + (key - Qt::Key_0));
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
    {
        return static_cast<quint32>(0x70 + (key - Qt::Key_F1));
    }
    switch (key)
    {
    case Qt::Key_Space: return 0x20;
    case Qt::Key_Return: return 0x0D;
    case Qt::Key_Enter: return 0x0D;
    case Qt::Key_Escape: return 0x1B;
    case Qt::Key_Tab: return 0x09;
    case Qt::Key_Backspace: return 0x08;
    case Qt::Key_Left: return 0x25;
    case Qt::Key_Up: return 0x26;
    case Qt::Key_Right: return 0x27;
    case Qt::Key_Down: return 0x28;
    default: return 0;
    }
}

QString keyDisplayText(int qtKey)
{
    if (qtKey == 0)
    {
        return QStringLiteral("未绑定");
    }
    const QString text = QKeySequence(qtKey).toString(QKeySequence::NativeText);
    return text.isEmpty() ? QStringLiteral("未绑定") : text;
}
} // namespace

// ============================================================================
// Ywa_DebugWidget
// ============================================================================

QPointer<Ywa_DebugWidget> Ywa_DebugWidget::s_activeWidget;

/**
 * @brief 当前激活的调试控件（最后点击 / 右键的控件），供 Delete 键快捷删除
 */
Ywa_DebugWidget* Ywa_DebugWidget::activeWidget()
{
    return s_activeWidget.data();
}

Ywa_DebugWidget::Ywa_DebugWidget(Type type, QWidget* parent)
    : QWidget(parent)
    , _type(type)
{
    setMouseTracking(true);

    if (_type == Type::Waveform)
    {
        _title = QStringLiteral("波形图");
        setMinimumSize(200, 140);
        resize(480, 280);
        setToolTip(QStringLiteral("左键拖动平移 · 滚轮缩放时间轴 · 双击复位 · Alt+左键拖动移动控件 · 右键菜单"));
    }
    else if (_type == Type::Button)
    {
        _title = QStringLiteral("按键");
        // 默认命令按 FireWater 数据格式书写：前缀任意 + 冒号 + 逗号分隔的多通道数值 + 换行，
        // 这样按钮发出的内容本身就是一帧合法数据（配合“本地回显”可直接驱动波形图 / 3D 视图）
        _formatText = QStringLiteral("samples: 1.1, 3.2, -0.6, -0.9\\n");
        _sendIntervalMs = 100;
        setMinimumSize(110, 50);
        resize(170, 68);
        setToolTip(QStringLiteral("左键点击 / 按住发送命令 · Alt+左键拖动移动控件 · 右键菜单"));
    }
    else if (_type == Type::Slider)
    {
        _title = QStringLiteral("滑动条");
        // 默认命令：FireWater 数据格式，% 替换为滑动条实时数值，输出 3 个通道（X=滑块值，Y/Z=0）
        _formatText = QStringLiteral("samples: %, 0, 0\\n");
        _sendIntervalMs = 50;
        setMinimumSize(210, 76);
        resize(280, 100);
        setToolTip(QStringLiteral("左键拖动滑杆调整数值 · Alt+左键拖动移动控件 · 右键菜单"));
    }
    else if (_type == Type::ThreeView)
    {
        _title = QStringLiteral("3D 视图");
        setMinimumSize(240, 180);
        resize(440, 300);
        setToolTip(QStringLiteral("左键拖动旋转视角 · 滚轮缩放 · Alt+左键拖动移动控件 · 右键菜单"));
    }
    else
    {
        _title = QStringLiteral("流媒体");
        setMinimumSize(260, 210);
        resize(480, 300);
        setToolTip(QStringLiteral("左键查看画面 · Alt+左键拖动移动控件 · 右键菜单：本地预览 / 发送画面 / 接收画面 / 摄像头 / 分辨率 / 帧率 / 画质"));
    }

    // 全局事件过滤：让波形图 / 3D 视图等子控件内部也能通过 Alt+左键或鼠标中键拖动整个控件
    qApp->installEventFilter(this);

    // 按键持续发送定时器
    _sendTimer = new QTimer(this);
    _sendTimer->setSingleShot(false);
    connect(_sendTimer, &QTimer::timeout, this, &Ywa_DebugWidget::sendCurrentText);

    // 滑动条发送节流定时器（单次，间隔内多次滑动只发最后一次）
    _sliderSendTimer = new QTimer(this);
    _sliderSendTimer->setSingleShot(true);
    connect(_sliderSendTimer, &QTimer::timeout, this, &Ywa_DebugWidget::sendSliderValue);

    buildContent();
    updateContentGeometry();

    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { update(); });
}

Ywa_DebugWidget::~Ywa_DebugWidget()
{
    qApp->removeEventFilter(this);
    // 控件销毁时注销自己的本地回显通道
    if (_echoEnabled && _engine && !_echoChannelName.isEmpty())
    {
        _engine->unregisterEchoChannel(_echoChannelName);
    }
    if (_stream)
    {
        _stream->setSending(false);
        _stream->stopCamera();
    }
    stopContinuousSend();
}

/**
 * @brief 按控件类型创建内部内容控件
 */
void Ywa_DebugWidget::buildContent()
{
    if (_type == Type::Waveform)
    {
        _waveform = new Ywa_WaveformWidget(this);
        _waveform->setToolTip(toolTip());
        return;
    }

    if (_type == Type::Stream)
    {
        _videoView = new Ywa_VideoView(this);
        _videoView->setToolTip(toolTip());
        _stream = new Ywa_CameraStreamManager(this);
        connect(_stream, &Ywa_CameraStreamManager::localFrameReady, this, &Ywa_DebugWidget::onStreamLocalFrame);
        connect(_stream, &Ywa_CameraStreamManager::remoteFrameReady, this, &Ywa_DebugWidget::onStreamRemoteFrame);
        connect(_stream, &Ywa_CameraStreamManager::encodedFrameReady, this, &Ywa_DebugWidget::onStreamEncodedFrame);
        connect(_stream, &Ywa_CameraStreamManager::cameraError, this, &Ywa_DebugWidget::onStreamError);
        applyStreamOptions();
        updateStreamPlaceholder();
        return;
    }

    if (_type == Type::ThreeView)
    {
        _threeView = new Ywa_ThreeView(this);
        _threeView->setToolTip(toolTip());
        // 3D 画面内右键：由 Ywa_ThreeView 拦截 WebEngine 右键后发信号，走统一的右键请求入口
        connect(_threeView, &Ywa_ThreeView::contextMenuRequested, this, &Ywa_DebugWidget::requestContextMenu);
        return;
    }

    if (_type == Type::Button)
    {
        _button = new ElaPushButton(_title, this);
        _button->setToolTip(toolTip());
        connect(_button, &QPushButton::pressed, this, &Ywa_DebugWidget::startContinuousSend);
        connect(_button, &QPushButton::released, this, &Ywa_DebugWidget::stopContinuousSend);
        return;
    }

    // 滑动条名称：紧贴滑动条正上方居中显示，可通过右键“控件名称…”自定义
    _nameLabel = new ElaText(_title, this);
    _nameLabel->setTextPixelSize(13);
    _nameLabel->setAlignment(Qt::AlignCenter);
    _nameLabel->setToolTip(toolTip());

    _slider = new ElaSlider(Qt::Horizontal, this);
    _slider->setRange(0, 1000);
    _slider->setValue(0);
    _slider->setMouseTracking(true);
    _slider->setToolTip(toolTip());

    // 数值角标：平时隐藏，鼠标悬停在滑动条上或拖动滑杆时实时显示当前值
    _valueBubble = new QLabel(this);
    _valueBubble->setAttribute(Qt::WA_TransparentForMouseEvents);
    _valueBubble->setAlignment(Qt::AlignCenter);
    _valueBubble->setStyleSheet(QStringLiteral(
        "QLabel{background-color:rgba(18,24,36,215);color:#ffffff;border-radius:6px;padding:2px 9px;font-size:12px;font-weight:bold;}"));
    _valueBubble->hide();

    _bubbleHideTimer = new QTimer(this);
    _bubbleHideTimer->setSingleShot(true);
    _bubbleHideTimer->setInterval(900);
    connect(_bubbleHideTimer, &QTimer::timeout, this, [this]() {
        if (!_sliderHovered && !_sliderDragging)
        {
            hideValueBubble();
        }
    });

    connect(_slider, &QSlider::valueChanged, this, [this](int) {
        updateSliderValueText();
        if (_sliderSendTimer)
        {
            _sliderSendTimer->start(_sendIntervalMs);
        }
    });
    connect(_slider, &QSlider::sliderPressed, this, [this]() {
        _sliderDragging = true;
        showValueBubble();
        updateContentGeometry();
    });
    connect(_slider, &QSlider::sliderReleased, this, [this]() {
        _sliderDragging = false;
        if (_bubbleHideTimer)
        {
            _bubbleHideTimer->start();
        }
        updateContentGeometry();
    });
    updateSliderValueText();
}

void Ywa_DebugWidget::setDataEngine(Ywa_DebugDataEngine* engine)
{
    _engine = engine;
    if (!_engine)
    {
        return;
    }
    // 若控件已开启本地回显（例如从其它画布迁移过来后重新绑定引擎），补注册通道
    if (_echoEnabled && (_type == Type::Button || _type == Type::Slider) && !_echoChannelName.isEmpty())
    {
        _engine->registerEchoChannel(_echoChannelName);
    }
    if (_waveform)
    {
        connect(_engine, &Ywa_DebugDataEngine::frameParsed, _waveform, &Ywa_WaveformWidget::appendFrame);
        connect(_engine, &Ywa_DebugDataEngine::channelNamesChanged, _waveform, &Ywa_WaveformWidget::setChannelNames);
        if (!_engine->channelNames().isEmpty())
        {
            _waveform->setChannelNames(_engine->channelNames());
        }
        return;
    }
    if (_threeView)
    {
        // 3D 视图：按右键“数据绑定通道”里绑定的通道取 X / Y / Z 轴旋转角度（度），默认取前 3 个通道
        Ywa_ThreeView* view = _threeView;
        connect(_engine, &Ywa_DebugDataEngine::frameParsed, this, [this, view](const QVector<double>& values) {
            if (values.isEmpty())
            {
                return;
            }
            auto pick = [&values](int index) {
                return (index >= 0 && index < values.size()) ? values.at(index) : 0.0;
            };
            view->setAngles(pick(_threeChannelX), pick(_threeChannelY), pick(_threeChannelZ));
        });
    }
}

/**
 * @brief 流媒体控件：把连接收到的字节流送入视频解码器（自动识别常见 TCP/UDP 视频格式）
 */
void Ywa_DebugWidget::appendStreamData(const QByteArray& data)
{
    if (_type != Type::Stream || !_stream || !_streamReceiveOn || data.isEmpty())
    {
        return;
    }
    // 控件不可见（页面 / 标签页被切走、控件区收起等）时只做帧边界解析、不解码画面，
    // 避免后台隐藏控件与当前界面争夺界面线程；切回可见后画面立即恢复
    _stream->setVideoDecodeEnabled(isVisible());
    _stream->appendReceivedData(data);
}

void Ywa_DebugWidget::applyStreamOptions()
{
    if (_stream)
    {
        _stream->setStreamOptions(_streamResolution, _streamFps, _streamQuality);
    }
}

void Ywa_DebugWidget::updateStreamPlaceholder()
{
    if (!_videoView)
    {
        return;
    }
    QStringList lines;
    lines << QStringLiteral("流媒体");
    if (_streamPreviewOn || _streamSendOn)
    {
        lines << (_streamSendOn ? QStringLiteral("正在发送画面…") : QStringLiteral("正在本地预览…"));
    }
    else
    {
        lines << QStringLiteral("右键菜单可开启“本地预览 / 发送画面 / 接收画面”");
    }
    if (_streamReceiveOn)
    {
        lines << QStringLiteral("等待接收画面（自动识别原始 JPEG、MJPEG 分段流、长度前缀 JPEG）");
    }
    else
    {
        lines << QStringLiteral("发送画面与接收画面默认关闭");
    }
    _videoView->clearFrame(lines.join(QLatin1Char('\n')));
}

/**
 * @brief 同步摄像头运行状态：只要本地预览或发送画面任一开启就启动摄像头，全部关闭则释放摄像头
 */
void Ywa_DebugWidget::updateStreamState()
{
    if (!_stream)
    {
        return;
    }
    applyStreamOptions();
    const bool needCamera = _streamPreviewOn || _streamSendOn;
    if (!needCamera)
    {
        _stream->setSending(false);
        _stream->stopCamera();
        _lastStreamRemoteClock.invalidate();
        _streamFpsCounter = 0;
        _streamDisplayedFps = 0;
        updateStreamPlaceholder();
        return;
    }
    if (!_stream->isCameraRunning())
    {
        if (!_stream->startCamera(_streamCameraId))
        {
            _streamPreviewOn = false;
            _streamSendOn = false;
            _stream->setSending(false);
            updateStreamPlaceholder();
            Q_EMIT configChanged();
            return;
        }
    }
    _stream->setSending(_streamSendOn);
    updateStreamPlaceholder();
}

void Ywa_DebugWidget::setStreamPreview(bool enabled)
{
    if (_type != Type::Stream || _streamPreviewOn == enabled)
    {
        return;
    }
    _streamPreviewOn = enabled;
    updateStreamState();
    Q_EMIT configChanged();
}

void Ywa_DebugWidget::setStreamSending(bool enabled)
{
    if (_type != Type::Stream || _streamSendOn == enabled)
    {
        return;
    }
    _streamSendOn = enabled;
    updateStreamState();
    Q_EMIT configChanged();
}

void Ywa_DebugWidget::setStreamReceiveEnabled(bool enabled)
{
    if (_type != Type::Stream || _streamReceiveOn == enabled)
    {
        return;
    }
    _streamReceiveOn = enabled;
    if (_stream)
    {
        _stream->resetReceiveBuffer();
    }
    if (!enabled)
    {
        _streamFpsCounter = 0;
        _streamDisplayedFps = 0;
        updateStreamPlaceholder();
    }
    Q_EMIT configChanged();
}

void Ywa_DebugWidget::setStreamShowFps(bool enabled)
{
    if (_type != Type::Stream || _streamShowFps == enabled)
    {
        return;
    }
    _streamShowFps = enabled;
    if (_videoView)
    {
        if (!enabled)
        {
            _videoView->setTopRightText(QString());
        }
        else if (_streamDisplayedFps > 0)
        {
            _videoView->setTopRightText(QStringLiteral("接收 %1 FPS").arg(_streamDisplayedFps));
        }
    }
    Q_EMIT configChanged();
}

void Ywa_DebugWidget::onStreamLocalFrame(const QImage& frame)
{
    if (_type != Type::Stream || !_streamPreviewOn || !_videoView || frame.isNull())
    {
        return;
    }
    // 正在接收远程画面时优先显示远程画面（避免本地预览把接收画面盖掉）
    if (_streamReceiveOn && _lastStreamRemoteClock.isValid() && _lastStreamRemoteClock.elapsed() < 1000)
    {
        return;
    }
    _videoView->setFrame(frame);
    _videoView->setTopRightText(_streamShowFps ? QStringLiteral("本地预览") : QString());
}

void Ywa_DebugWidget::onStreamRemoteFrame(const QImage& frame)
{
    if (_type != Type::Stream || !_streamReceiveOn || !_videoView || frame.isNull())
    {
        return;
    }
    _lastStreamRemoteClock.restart();
    ++_streamReceivedFrames;
    _videoView->setFrame(frame);

    if (_streamShowFps)
    {
        if (!_streamFpsClock.isValid())
        {
            _streamFpsClock.start();
        }
        ++_streamFpsCounter;
        const qint64 elapsed = _streamFpsClock.elapsed();
        if (elapsed >= 500)
        {
            _streamDisplayedFps = qRound(_streamFpsCounter * 1000.0 / elapsed);
            _streamFpsCounter = 0;
            _streamFpsClock.restart();
            _videoView->setTopRightText(QStringLiteral("接收 %1 FPS").arg(_streamDisplayedFps));
        }
    }
    else
    {
        _videoView->setTopRightText(QString());
    }
}

void Ywa_DebugWidget::onStreamEncodedFrame(const QByteArray& packet)
{
    if (_type != Type::Stream || !_streamSendOn || packet.isEmpty())
    {
        return;
    }
    // 交给调试页通过当前共享 TCP 连接发出（TCP 客户端 / 服务端）
    Q_EMIT sendRequested(packet);
}

void Ywa_DebugWidget::onStreamError(const QString& message)
{
    if (_type != Type::Stream)
    {
        return;
    }
    _streamPreviewOn = false;
    _streamSendOn = false;
    if (_stream)
    {
        _stream->setSending(false);
    }
    updateStreamPlaceholder();
    Q_EMIT configChanged();
    ElaMessageBar::warning(ElaMessageBarType::TopRight,
                           QStringLiteral("流媒体摄像头异常"),
                           message.isEmpty() ? QStringLiteral("无法打开本地摄像头") : message,
                           3000, this);
}

/**
 * @brief 导出当前调试控件的全部配置（名称 / 命令 / 绑定 / 回显 / 数据类型与范围 / 通道 / 皮肤 / 波形颜色等）
 */
QJsonObject Ywa_DebugWidget::saveConfig() const
{
    QJsonObject config;
    QString type = QStringLiteral("waveform");
    if (_type == Type::Button)
    {
        type = QStringLiteral("button");
    }
    else if (_type == Type::Slider)
    {
        type = QStringLiteral("slider");
    }
    else if (_type == Type::ThreeView)
    {
        type = QStringLiteral("three");
    }
    else if (_type == Type::Stream)
    {
        type = QStringLiteral("stream");
    }
    config.insert(QStringLiteral("type"), type);
    config.insert(QStringLiteral("title"), _title);
    if (_type == Type::Waveform && _waveform)
    {
        const QColor fillColor = _waveform->fillColor();
        config.insert(QStringLiteral("fillColor"),
                      fillColor.isValid() ? fillColor.name(QColor::HexArgb) : QString());
        QJsonArray hiddenChannels;
        const int channelTotal = qMax(_waveform->channelCount(), _engine ? _engine->channelCount() : 0);
        for (int i = 0; i < channelTotal; ++i)
        {
            if (!_waveform->isChannelVisible(i))
            {
                hiddenChannels.append(i);
            }
        }
        config.insert(QStringLiteral("hiddenChannels"), hiddenChannels);
    }
    else if (_type == Type::Button || _type == Type::Slider)
    {
        config.insert(QStringLiteral("formatText"), _formatText);
        config.insert(QStringLiteral("appendNewLine"), _appendNewLine);
        config.insert(QStringLiteral("sendIntervalMs"), _sendIntervalMs);
        config.insert(QStringLiteral("echoEnabled"), _echoEnabled);
        config.insert(QStringLiteral("echoChannelName"), _echoChannelName);
        if (_type == Type::Button)
        {
            config.insert(QStringLiteral("boundKey"), _boundKey);
        }
        else
        {
            config.insert(QStringLiteral("valueType"), _valueType);
            config.insert(QStringLiteral("minValue"), _minValue);
            config.insert(QStringLiteral("maxValue"), _maxValue);
            config.insert(QStringLiteral("step"), _step);
        }
    }
    else if (_type == Type::ThreeView)
    {
        config.insert(QStringLiteral("channelX"), _threeChannelX);
        config.insert(QStringLiteral("channelY"), _threeChannelY);
        config.insert(QStringLiteral("channelZ"), _threeChannelZ);
        config.insert(QStringLiteral("skin"), _threeView ? _threeView->currentModelName() : QString());
    }
    else if (_type == Type::Stream)
    {
        config.insert(QStringLiteral("cameraId"), _streamCameraId);
        config.insert(QStringLiteral("resolution"),
                      QStringLiteral("%1x%2").arg(_streamResolution.width()).arg(_streamResolution.height()));
        config.insert(QStringLiteral("fps"), _streamFps);
        config.insert(QStringLiteral("quality"), _streamQuality);
        config.insert(QStringLiteral("preview"), _streamPreviewOn);
        config.insert(QStringLiteral("send"), _streamSendOn);
        config.insert(QStringLiteral("receive"), _streamReceiveOn);
        config.insert(QStringLiteral("showFps"), _streamShowFps);
    }
    return config;
}

/**
 * @brief 应用调试配置（由导入文件或账号自动恢复调用）
 */
void Ywa_DebugWidget::loadConfig(const QJsonObject& config)
{
    if (config.isEmpty())
    {
        return;
    }
    const QString title = config.value(QStringLiteral("title")).toString().trimmed();
    if (!title.isEmpty())
    {
        _title = title;
    }
    if (_type == Type::Waveform && _waveform)
    {
        const QString colorText = config.value(QStringLiteral("fillColor")).toString();
        const QColor fillColor(colorText);
        _waveform->setFillColor(colorText.isEmpty() || !fillColor.isValid() ? QColor() : fillColor);
        const QJsonArray hiddenChannels = config.value(QStringLiteral("hiddenChannels")).toArray();
        for (const QJsonValue& value : hiddenChannels)
        {
            const int index = value.toInt(-1);
            if (index >= 0)
            {
                _waveform->setChannelVisible(index, false);
            }
        }
    }
    else if (_type == Type::Button || _type == Type::Slider)
    {
        _formatText = config.value(QStringLiteral("formatText")).toString(_formatText);
        _appendNewLine = config.value(QStringLiteral("appendNewLine")).toBool(_appendNewLine);
        _sendIntervalMs = qBound(10, config.value(QStringLiteral("sendIntervalMs")).toInt(_sendIntervalMs), 10000);
        if (_type == Type::Button)
        {
            _boundKey = config.value(QStringLiteral("boundKey")).toInt(0);
            if (_button)
            {
                _button->setText(_title);
            }
        }
        else
        {
            _valueType = config.value(QStringLiteral("valueType")).toInt(0) == 1 ? 1 : 0;
            _minValue = config.value(QStringLiteral("minValue")).toDouble(0.0);
            _maxValue = config.value(QStringLiteral("maxValue")).toDouble(100.0);
            if (_maxValue <= _minValue)
            {
                _maxValue = _minValue + 1.0;
            }
            _step = config.value(QStringLiteral("step")).toDouble(_valueType == 0 ? 1.0 : 0.1);
            if (_step <= 0.0)
            {
                _step = _valueType == 0 ? 1.0 : 0.1;
            }
            if (_nameLabel)
            {
                _nameLabel->setText(_title);
            }
            updateSliderValueText();
        }
        // 本地回显：先撤销旧通道注册，再按配置恢复
        if (_echoEnabled && _engine && !_echoChannelName.isEmpty())
        {
            _engine->unregisterEchoChannel(_echoChannelName);
        }
        _echoEnabled = config.value(QStringLiteral("echoEnabled")).toBool(false);
        const QString wantName = config.value(QStringLiteral("echoChannelName")).toString().trimmed();
        if (!wantName.isEmpty())
        {
            _echoChannelName = wantName;
        }
        if (_echoEnabled && _echoChannelName.isEmpty() && _engine)
        {
            _echoChannelName = _engine->uniqueEchoChannelName(_type == Type::Button ? QStringLiteral("按键")
                                                                                     : QStringLiteral("滑动条"));
        }
        if (_echoEnabled && _engine && !_echoChannelName.isEmpty())
        {
            _engine->registerEchoChannel(_echoChannelName);
        }
    }
    else if (_type == Type::ThreeView)
    {
        _threeChannelX = qMax(0, config.value(QStringLiteral("channelX")).toInt(0));
        _threeChannelY = qMax(0, config.value(QStringLiteral("channelY")).toInt(1));
        _threeChannelZ = qMax(0, config.value(QStringLiteral("channelZ")).toInt(2));
        if (_threeView)
        {
            const QString skin = config.value(QStringLiteral("skin")).toString().trimmed();
            if (skin.isEmpty())
            {
                if (!_threeView->currentModelName().isEmpty())
                {
                    _threeView->resetModel();
                }
            }
            else
            {
                const QString modelPath = QDir(Ywa_ConfigManager::instance()->modelDir()).filePath(skin);
                if (QFileInfo::exists(modelPath) && _threeView->currentModelName() != skin)
                {
                    _threeView->loadModelFile(modelPath);
                }
            }
        }
    }
    else if (_type == Type::Stream)
    {
        _streamCameraId = config.value(QStringLiteral("cameraId")).toString();
        const QStringList resParts = config.value(QStringLiteral("resolution")).toString().split(QLatin1Char('x'));
        if (resParts.size() == 2)
        {
            const int w = resParts.at(0).toInt();
            const int h = resParts.at(1).toInt();
            if (w >= 160 && h >= 120 && w <= 3840 && h <= 2160)
            {
                _streamResolution = QSize(w, h);
            }
        }
        _streamFps = qBound(1, config.value(QStringLiteral("fps")).toInt(15), 30);
        _streamQuality = qBound(10, config.value(QStringLiteral("quality")).toInt(70), 100);
        _streamPreviewOn = config.value(QStringLiteral("preview")).toBool(false);
        _streamSendOn = config.value(QStringLiteral("send")).toBool(false);
        _streamReceiveOn = config.value(QStringLiteral("receive")).toBool(false);
        _streamShowFps = config.value(QStringLiteral("showFps")).toBool(true);
        applyStreamOptions();
        if (_stream)
        {
            _stream->resetReceiveBuffer();
        }
        updateStreamState();
    }
    update();
}

/**
 * @brief 键盘绑定按键触发：按下开始持续发送，松开停止
 */
void Ywa_DebugWidget::triggerBoundKey(bool pressed)
{
    if (_type != Type::Button)
    {
        return;
    }
    if (pressed)
    {
        startContinuousSend();
    }
    else
    {
        stopContinuousSend();
    }
}

void Ywa_DebugWidget::startContinuousSend()
{
    if (_type != Type::Button || !_sendTimer)
    {
        return;
    }
    // 本地回显：按键按下时自己的通道值为 1
    if (_echoEnabled && _engine && !_echoChannelName.isEmpty())
    {
        _engine->setEchoChannelValue(_echoChannelName, 1.0);
    }
    // 按下立即发送一次，之后按间隔持续发送
    sendCurrentText();
    _sendTimer->start(_sendIntervalMs);
}

void Ywa_DebugWidget::stopContinuousSend()
{
    if (_sendTimer)
    {
        _sendTimer->stop();
    }
    if (_sliderSendTimer)
    {
        _sliderSendTimer->stop();
    }
    // 本地回显：按键松开时自己的通道值回到 0
    if (_type == Type::Button && _echoEnabled && _engine && !_echoChannelName.isEmpty())
    {
        _engine->setEchoChannelValue(_echoChannelName, 0.0);
    }
}

void Ywa_DebugWidget::sendCurrentText()
{
    Q_EMIT sendRequested(encodeFormatText(_formatText));
}

/**
 * @brief 滑动条当前值（按精度步长量化，限制在 [最小值, 最大值] 内）
 */
double Ywa_DebugWidget::quantizedSliderValue() const
{
    if (!_slider)
    {
        return _minValue;
    }
    const double ratio = static_cast<double>(_slider->value()) / 1000.0;
    double value = _minValue + (_maxValue - _minValue) * ratio;
    if (_step > 0.0)
    {
        value = _minValue + static_cast<double>(qRound64((value - _minValue) / _step)) * _step;
    }
    return qBound(_minValue, value, _maxValue);
}

/**
 * @brief 滑动条当前值按配置格式发送：支持 "%1" 或 "%" 作为实时数值占位符
 */
void Ywa_DebugWidget::sendSliderValue()
{
    if (!_slider)
    {
        return;
    }
    const double value = quantizedSliderValue();
    // 本地回显：滑动条实时数值写入自己的通道
    if (_echoEnabled && _engine && !_echoChannelName.isEmpty())
    {
        _engine->setEchoChannelValue(_echoChannelName, value);
    }
    const QString valueText = (_valueType == 0)
        ? QString::number(qRound64(value))
        : QString::number(value, 'f', 2);

    QString text = _formatText;
    if (text.contains(QStringLiteral("%1")))
    {
        text = text.arg(valueText);
    }
    else if (text.contains(QLatin1Char('%')))
    {
        text.replace(QLatin1Char('%'), valueText);
    }
    else
    {
        text += valueText;
    }
    Q_EMIT sendRequested(encodeFormatText(text));
}

/**
 * @brief 更新滑动条数值角标文本（角标仅在悬停 / 拖动时显示，不再常驻显示文字）
 */
void Ywa_DebugWidget::updateSliderValueText()
{
    if (!_slider || !_valueBubble)
    {
        return;
    }
    const double value = quantizedSliderValue();
    const QString valueText = (_valueType == 0)
        ? QString::number(qRound64(value))
        : QString::number(value, 'f', 2);
    _valueBubble->setText(valueText);
    if (_valueBubble->isVisible())
    {
        updateValueBubbleGeometry();
    }
}

/**
 * @brief 显示滑动条数值角标（悬停 / 拖动时）
 */
void Ywa_DebugWidget::showValueBubble()
{
    if (!_slider || !_valueBubble)
    {
        return;
    }
    if (_bubbleHideTimer)
    {
        _bubbleHideTimer->stop();
    }
    updateSliderValueText();
    _valueBubble->adjustSize();
    updateValueBubbleGeometry();
    _valueBubble->show();
    _valueBubble->raise();
}

void Ywa_DebugWidget::hideValueBubble()
{
    if (_valueBubble)
    {
        _valueBubble->hide();
    }
}

/**
 * @brief 把数值角标定位到滑杆上方（跟随滑块水平位置，限制在控件范围内）
 */
void Ywa_DebugWidget::updateValueBubbleGeometry()
{
    if (!_slider || !_valueBubble)
    {
        return;
    }
    _valueBubble->adjustSize();
    const int bubbleWidth = _valueBubble->width();
    const int bubbleHeight = _valueBubble->height();
    const int minValue = _slider->minimum();
    const int maxValue = _slider->maximum();
    const double ratio = (maxValue > minValue)
        ? static_cast<double>(_slider->value() - minValue) / static_cast<double>(maxValue - minValue)
        : 0.0;
    const int handleWidth = 20;
    const int trackLeft = _slider->x() + handleWidth / 2;
    const int trackWidth = qMax(1, _slider->width() - handleWidth);
    const int knobCenterX = trackLeft + static_cast<int>(ratio * trackWidth);
    const int x = qBound(2, knobCenterX - bubbleWidth / 2, qMax(2, width() - bubbleWidth - 2));
    const int y = qMax(2, _slider->y() - bubbleHeight + 4);
    _valueBubble->move(x, y);
}


/**
 * @brief 切换滑动条数据类型（整型 / 浮点），并重置默认步长
 */
void Ywa_DebugWidget::setSliderValueType(int valueType)
{
    if (_type != Type::Slider || _valueType == valueType)
    {
        return;
    }
    _valueType = valueType;
    _step = (valueType == 0) ? 1.0 : 0.1;
    updateSliderValueText();
    Q_EMIT configChanged();
}

/**
 * @brief 设置滑动条精度步长
 */
void Ywa_DebugWidget::setSliderStep(double step)
{
    if (step <= 0.0)
    {
        return;
    }
    _step = step;
    updateSliderValueText();
    Q_EMIT configChanged();
}

/**
 * @brief 把配置文本里的 \n \r \t 转义还原，并按需追加换行后转为 UTF-8 字节
 */
QByteArray Ywa_DebugWidget::encodeFormatText(const QString& text) const
{
    QString result = text;
    result.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
    result.replace(QStringLiteral("\\r"), QStringLiteral("\r"));
    result.replace(QStringLiteral("\\t"), QStringLiteral("\t"));
    if (_appendNewLine && !result.endsWith(QLatin1Char('\n')))
    {
        result.append(QLatin1Char('\n'));
    }
    return result.toUtf8();
}

/**
 * @brief 配置对话框：按键可配置发送格式 / 间隔 / 绑定键，滑动条可配置类型 / 范围 / 格式 / 间隔
 */
void Ywa_DebugWidget::openConfigDialog()
{
    if (_type != Type::Button && _type != Type::Slider)
    {
        return;
    }

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("确定"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 12);
    layout->setSpacing(10);

    auto addRow = [content, layout](const QString& label, QWidget* editor) {
        auto* row = new QHBoxLayout();
        row->setSpacing(10);
        auto* labelText = new ElaText(label, content);
        labelText->setTextPixelSize(13);
        labelText->setFixedWidth(84);
        labelText->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(labelText);
        row->addWidget(editor, 1);
        layout->addLayout(row);
    };

    auto* nameEdit = new ElaLineEdit(content);
    nameEdit->setFixedHeight(30);
    nameEdit->setText(_title);
    addRow(QStringLiteral("名称"), nameEdit);

    auto* formatEdit = new ElaLineEdit(content);
    formatEdit->setFixedHeight(30);
    formatEdit->setText(_formatText);
    formatEdit->setPlaceholderText(_type == Type::Slider
                                       ? QStringLiteral("例如 samples: %, 0, 0\\n（% 为数值占位）")
                                       : QStringLiteral("例如 samples: 1.1, 3.2, -0.6\\n（FireWater 格式）"));
    addRow(QStringLiteral("发送格式"), formatEdit);

    auto* intervalSpin = new ElaSpinBox(content);
    intervalSpin->setFixedHeight(30);
    intervalSpin->setRange(10, 10000);
    intervalSpin->setValue(_sendIntervalMs);
    intervalSpin->setSuffix(QStringLiteral(" ms"));
    addRow(QStringLiteral("发送间隔"), intervalSpin);

    auto* newLineCheck = new ElaCheckBox(QStringLiteral("自动追加换行"), content);
    newLineCheck->setChecked(_appendNewLine);
    layout->addWidget(newLineCheck);

    ElaComboBox* typeBox = nullptr;
    ElaDoubleSpinBox* minSpin = nullptr;
    ElaDoubleSpinBox* maxSpin = nullptr;
    ElaKeyBinder* keyBinder = nullptr;

    if (_type == Type::Slider)
    {
        typeBox = new ElaComboBox(content);
        typeBox->setFixedHeight(30);
        typeBox->addItem(QStringLiteral("整型 (int)"), 0);
        typeBox->addItem(QStringLiteral("浮点 (float)"), 1);
        typeBox->setCurrentIndex(_valueType);
        addRow(QStringLiteral("数据类型"), typeBox);

        minSpin = new ElaDoubleSpinBox(content);
        minSpin->setFixedHeight(30);
        minSpin->setRange(-1000000.0, 1000000.0);
        minSpin->setDecimals(2);
        minSpin->setValue(_minValue);
        addRow(QStringLiteral("最小值"), minSpin);

        maxSpin = new ElaDoubleSpinBox(content);
        maxSpin->setFixedHeight(30);
        maxSpin->setRange(-1000000.0, 1000000.0);
        maxSpin->setDecimals(2);
        maxSpin->setValue(_maxValue);
        addRow(QStringLiteral("最大值"), maxSpin);
    }
    else
    {
        keyBinder = new ElaKeyBinder(content);
        keyBinder->setNativeVirtualBinderKey(qtKeyToVk(_boundKey));
        keyBinder->setBinderKeyText(keyDisplayText(_boundKey));
        addRow(QStringLiteral("绑定按键"), keyBinder);
    }

    auto* tipText = new ElaText(_type == Type::Slider
                                    ? QStringLiteral("拖动滑动条时按“发送格式”发送当前值，%1 会被替换为数值")
                                    : QStringLiteral("按住按键（或按住绑定的键盘按键）按发送间隔持续发送，松开停止"),
                                content);
    tipText->setTextPixelSize(12);
    tipText->setWordWrap(true);
    layout->addWidget(tipText);
    layout->addStretch(1);

    dialog->setCentralWidget(content);
    dialog->resize(470, _type == Type::Slider ? 400 : 340);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [=]() {
        const QString newTitle = nameEdit->text().trimmed();
        if (!newTitle.isEmpty())
        {
            _title = newTitle;
        }
        _formatText = formatEdit->text();
        _sendIntervalMs = intervalSpin->value();
        _appendNewLine = newLineCheck->isChecked();

        if (_type == Type::Slider)
        {
            const int newType = typeBox->currentData().toInt();
            if (newType != _valueType)
            {
                _step = (newType == 0) ? 1.0 : 0.1;
                _valueType = newType;
            }
            double newMin = minSpin->value();
            double newMax = maxSpin->value();
            if (newMax <= newMin)
            {
                newMax = newMin + 1.0;
            }
            _minValue = newMin;
            _maxValue = newMax;
            updateSliderValueText();
        }
        else
        {
            _boundKey = vkToQtKey(keyBinder->getNativeVirtualBinderKey());
            if (_button)
            {
                _button->setText(_title);
            }
        }
        if (_nameLabel)
        {
            _nameLabel->setText(_title);
        }
        update();
        Q_EMIT configChanged();
        dialog->close();
    });

    dialog->show();
}

/**
 * @brief 不绘制任何卡片底色 / 边框 / 标题文字：容器完全透明，只直接展示控件本身
 */
void Ywa_DebugWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
}

/**
 * @brief 检测鼠标位置命中的缩放边缘（左 / 右 / 上 / 下可组合成四角）
 */
int Ywa_DebugWidget::edgeHitTest(const QPoint& pos) const
{
    int directions = 0;
    if (pos.x() <= kEdgeMargin)
    {
        directions |= kDirLeft;
    }
    if (pos.x() >= width() - kEdgeMargin)
    {
        directions |= kDirRight;
    }
    if (pos.y() <= kEdgeMargin)
    {
        directions |= kDirTop;
    }
    if (pos.y() >= height() - kEdgeMargin)
    {
        directions |= kDirBottom;
    }
    return directions;
}

/**
 * @brief 按命中的边缘方向切换鼠标形状
 */
void Ywa_DebugWidget::updateResizeCursor(int directions)
{
    if (directions == (kDirLeft | kDirTop) || directions == (kDirRight | kDirBottom))
    {
        setCursor(Qt::SizeFDiagCursor);
    }
    else if (directions == (kDirRight | kDirTop) || directions == (kDirLeft | kDirBottom))
    {
        setCursor(Qt::SizeBDiagCursor);
    }
    else if (directions & (kDirLeft | kDirRight))
    {
        setCursor(Qt::SizeHorCursor);
    }
    else if (directions & (kDirTop | kDirBottom))
    {
        setCursor(Qt::SizeVerCursor);
    }
    else
    {
        unsetCursor();
    }
}

/**
 * @brief 拖动 / 缩放 3D 控件前：用轻量占位块盖住并隐藏 WebEngine 画面
 * @details QWebEngineView 在移动 / 缩放过程中被频繁重排容易导致画面消失或进程崩溃，
 *          拖动期间只移动占位块，松手后再恢复显示 3D 画面
 */
void Ywa_DebugWidget::beginHeavyDrag()
{
    if (!_threeView)
    {
        return;
    }
    if (!_dragGhost)
    {
        _dragGhost = new QLabel(this);
        _dragGhost->setAttribute(Qt::WA_TransparentForMouseEvents);
        _dragGhost->setAlignment(Qt::AlignCenter);
        _dragGhost->setStyleSheet(QStringLiteral(
            "QLabel{background-color:#0f1420;color:#9fb0c8;border-radius:4px;font-size:13px;}"));
        _dragGhost->setText(QStringLiteral("3D 视图"));
    }
    _dragGhost->setGeometry(_threeView->geometry());
    _dragGhost->show();
    _dragGhost->raise();
    _threeView->hide();
}

/**
 * @brief 拖动 / 缩放结束：延迟一拍恢复显示 3D 画面（避免在当前事件处理栈内重入 WebEngine）
 */
void Ywa_DebugWidget::endHeavyDrag()
{
    if (!_threeView)
    {
        return;
    }
    if (_dragGhost)
    {
        _dragGhost->hide();
    }
    QTimer::singleShot(0, this, [this]() {
        if (_dragGhost)
        {
            _dragGhost->hide();
        }
        if (_threeView)
        {
            updateContentGeometry();
            _threeView->show();
        }
    });
}

/**
 * @brief 延迟到下一轮事件循环再按鼠标全局坐标移动控件，并在移动前切换到占位块保护 3D 画面
 * @details 鼠标拖到中间标签页 / 底部控件区 / 右侧控件区的另一个可见画布上时，自动把控件迁移到该画布
 *          （保持鼠标在控件内的抓取偏移不变），实现三个区域之间自由拖动
 */
void Ywa_DebugWidget::scheduleDragMove(const QPoint& globalPos)
{
    _pendingDragGlobal = globalPos;
    if (_moveScheduled)
    {
        return;
    }
    _moveScheduled = true;
    QTimer::singleShot(0, this, [this]() {
        _moveScheduled = false;
        if (!_freeDragging)
        {
            return;
        }
        beginHeavyDrag();
        // 跨区域：鼠标移到另一个画布（中间标签页 / 底部控件区 / 右侧控件区）时迁移过去
        Ywa_DebugCanvas* targetCanvas = canvasAtGlobal(_pendingDragGlobal);
        if (targetCanvas && targetCanvas != parentWidget())
        {
            QPoint newPos = targetCanvas->mapFromGlobal(_pendingDragGlobal) - _dragGrabOffset;
            newPos = clampInParent(targetCanvas, newPos);
            targetCanvas->adoptWidget(this);
            move(newPos);
            // 重置拖动基准，后续继续按位移跟随鼠标
            _freeDragStartGlobal = _pendingDragGlobal;
            _freeDragStartPos = newPos;
            return;
        }
        QPoint newPos = _freeDragStartPos + (_pendingDragGlobal - _freeDragStartGlobal);
        newPos = clampInParent(parentWidget(), newPos);
        move(newPos);
    });
}

/**
 * @brief 查找鼠标全局坐标所在的可见调试画布（中间标签页 / 底部控件区 / 右侧控件区）
 * @details 按顶层窗口命中再在该窗口内匹配可见画布，避免被拖动控件自身遮挡导致找不准目标
 */
Ywa_DebugCanvas* Ywa_DebugWidget::canvasAtGlobal(const QPoint& globalPos) const
{
    QWidget* top = QApplication::topLevelAt(globalPos);
    if (!top)
    {
        return nullptr;
    }
    const QList<Ywa_DebugCanvas*> canvases = top->findChildren<Ywa_DebugCanvas*>();
    for (Ywa_DebugCanvas* canvas : canvases)
    {
        if (!canvas || !canvas->isVisible())
        {
            continue;
        }
        const QRect area(canvas->mapToGlobal(QPoint(0, 0)), canvas->size());
        if (area.contains(globalPos))
        {
            return canvas;
        }
    }
    return nullptr;
}

/**
 * @brief 把控件目标位置限制在指定父画布可见范围内
 */
QPoint Ywa_DebugWidget::clampInParent(const QWidget* parent, const QPoint& pos) const
{
    if (!parent)
    {
        return pos;
    }
    QPoint clamped = pos;
    clamped.setX(qBound(0, clamped.x(), qMax(0, parent->width() - width())));
    clamped.setY(qBound(0, clamped.y(), qMax(0, parent->height() - height())));
    return clamped;
}

/**
 * @brief 空白边距左键拖动时：鼠标进入另一个可见画布则迁移过去并保持抓取偏移不变
 */
bool Ywa_DebugWidget::relocateToCanvasAt(const QPoint& globalPos, const QPoint& grabOffset)
{
    Ywa_DebugCanvas* targetCanvas = canvasAtGlobal(globalPos);
    if (!targetCanvas || targetCanvas == parentWidget())
    {
        return false;
    }
    QPoint newPos = targetCanvas->mapFromGlobal(globalPos) - grabOffset;
    newPos = clampInParent(targetCanvas, newPos);
    targetCanvas->adoptWidget(this);
    move(newPos);
    // 迁移过程会隐藏控件，重新抓取鼠标保证后续拖动 / 松开事件继续送达
    grabMouse();
    return true;
}

void Ywa_DebugWidget::mousePressEvent(QMouseEvent* event)
{
    const QPoint pos = event->position().toPoint();
    if (event->button() == Qt::LeftButton)
    {
        // 边缘 / 四角拖动改变大小
        const int directions = edgeHitTest(pos);
        if (directions != 0)
        {
            // 用户主动缩放后不再自动铺满画布
            setProperty("ywaFillFollowCanvas", false);
            _resizing = true;
            _resizeDirections = directions;
            _resizeStartGlobal = event->globalPosition().toPoint();
            _resizeStartGeometry = geometry();
            beginHeavyDrag();
            event->accept();
            return;
        }
        // 控件空白边距处按住左键拖动移动
        setProperty("ywaFillFollowCanvas", false);
        _dragging = true;
        _dragOffset = pos;
        raise();
        beginHeavyDrag();
        // 显式抓取鼠标：跨画布迁移父控件后仍能继续收到移动 / 松开事件
        grabMouse();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

/**
 * @brief 全局事件过滤：区分“查看 / 操作”与“移动控件”，并统一接管右键属性菜单与悬停提示
 * @details 左键默认完全交给子控件（3D 拖动旋转 / 滚轮缩放、波形图平移、按键发送、滑动条调值）；
 *          移动控件用 Alt + 左键拖动或鼠标中键拖动；右键在任意内容位置弹出统一属性菜单。
 */
bool Ywa_DebugWidget::eventFilter(QObject* watched, QEvent* event)
{
    const QEvent::Type type = event->type();

    // 正在拖动移动时，鼠标可能移出控件范围，移动 / 松开事件仍需由本控件接管
    if (_freeDragging)
    {
        if (type == QEvent::MouseMove)
        {
            auto* mouseEvent = static_cast<QMouseEvent*>(event);
            // 延迟到事件栈外再移动（并在移动前隐藏 WebEngine 画面）：支持跨画布拖动
            scheduleDragMove(mouseEvent->globalPosition().toPoint());
            return true;
        }
        if (type == QEvent::MouseButtonRelease)
        {
            _freeDragging = false;
            endHeavyDrag();
            return true;
        }
    }

    QWidget* widget = qobject_cast<QWidget*>(watched);
    if (!widget || (widget != this && !isAncestorOf(widget)))
    {
        return QWidget::eventFilter(watched, event);
    }
    // 弹出菜单（独立弹窗）上的事件不参与本控件的拖动 / 右键拦截，避免菜单内右键再次弹出菜单
    if (widget != this && widget->window() != window())
    {
        return QWidget::eventFilter(watched, event);
    }

    // 鼠标在控件（含子控件）内按下即标记为当前激活控件，按 Delete 键可快捷删除
    if (type == QEvent::MouseButtonPress)
    {
        s_activeWidget = this;
    }

    // 滑动条悬停时加粗并显示数值角标
    if (type == QEvent::Enter)
    {
        if (widget == _slider && _type == Type::Slider)
        {
            _sliderHovered = true;
            showValueBubble();
            updateContentGeometry();
        }
    }
    else if (type == QEvent::Leave)
    {
        if (widget == _slider && _type == Type::Slider)
        {
            _sliderHovered = false;
            if (_bubbleHideTimer)
            {
                _bubbleHideTimer->start();
            }
            updateContentGeometry();
        }
    }

    const bool insideThreeView = _threeView
        && (widget == _threeView || _threeView->isAncestorOf(widget));

    if (type == QEvent::MouseButtonPress)
    {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        const bool altLeft = mouseEvent->button() == Qt::LeftButton
            && (mouseEvent->modifiers() & Qt::AltModifier);
        const bool middle = mouseEvent->button() == Qt::MiddleButton;
        if (altLeft || middle)
        {
            // 用户主动移动控件后不再自动铺满画布
            setProperty("ywaFillFollowCanvas", false);
            // Alt + 左键拖动 / 鼠标中键拖动：移动整个控件（任意内容位置均可用，可跨画布自由拖动）
            _freeDragging = true;
            _freeDragStartGlobal = mouseEvent->globalPosition().toPoint();
            _freeDragStartPos = pos();
            _dragGrabOffset = mapFromGlobal(_freeDragStartGlobal);
            raise();
            return true;
        }
        if (mouseEvent->button() == Qt::RightButton && widget != this && widget != _waveform && !insideThreeView)
        {
            // 按键 / 滑动条等子控件上右键直接弹出属性菜单
            // （波形图保留图例右键换色，3D 画面由下面的 ContextMenu 事件统一处理）
            _contextMenuConsumeNext = true;
            QTimer::singleShot(500, this, [this]() { _contextMenuConsumeNext = false; });
            requestContextMenu(mouseEvent->globalPosition().toPoint());
            return true;
        }
    }
    else if (type == QEvent::ContextMenu && widget != this)
    {
        if (_contextMenuConsumeNext && !insideThreeView)
        {
            _contextMenuConsumeNext = false;
            return true;
        }
        // 子控件（含波形图、WebEngine 内部视图）上的右键上下文菜单事件统一弹出本控件的属性菜单
        auto* contextEvent = static_cast<QContextMenuEvent*>(event);
        requestContextMenu(contextEvent->globalPos());
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void Ywa_DebugWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (_resizing)
    {
        const QPoint delta = event->globalPosition().toPoint() - _resizeStartGlobal;
        QRect geometry = _resizeStartGeometry;
        if (_resizeDirections & kDirLeft)
        {
            geometry.setLeft(geometry.left() + delta.x());
        }
        if (_resizeDirections & kDirRight)
        {
            geometry.setRight(geometry.right() + delta.x());
        }
        if (_resizeDirections & kDirTop)
        {
            geometry.setTop(geometry.top() + delta.y());
        }
        if (_resizeDirections & kDirBottom)
        {
            geometry.setBottom(geometry.bottom() + delta.y());
        }

        // 最小尺寸约束（向被拖动的边回推）
        if (geometry.width() < minimumWidth())
        {
            if (_resizeDirections & kDirLeft)
            {
                geometry.setLeft(geometry.right() - minimumWidth() + 1);
            }
            else
            {
                geometry.setRight(geometry.left() + minimumWidth() - 1);
            }
        }
        if (geometry.height() < minimumHeight())
        {
            if (_resizeDirections & kDirTop)
            {
                geometry.setTop(geometry.bottom() - minimumHeight() + 1);
            }
            else
            {
                geometry.setBottom(geometry.top() + minimumHeight() - 1);
            }
        }
        // 限制在父控件范围内
        if (parentWidget())
        {
            if (geometry.left() < 0)
            {
                geometry.setLeft(0);
            }
            if (geometry.top() < 0)
            {
                geometry.setTop(0);
            }
            if (geometry.right() >= parentWidget()->width())
            {
                geometry.setRight(parentWidget()->width() - 1);
            }
            if (geometry.bottom() >= parentWidget()->height())
            {
                geometry.setBottom(parentWidget()->height() - 1);
            }
        }
        setGeometry(geometry);
        event->accept();
        return;
    }
    if (_dragging)
    {
        const QPoint globalPos = event->globalPosition().toPoint();
        // 跨区域拖动：鼠标进入另一个可见画布（中间标签页 / 底部控件区 / 右侧控件区）时迁移过去
        if (relocateToCanvasAt(globalPos, _dragOffset))
        {
            event->accept();
            return;
        }
        QPoint newPos = mapToParent(event->position().toPoint() - _dragOffset);
        newPos = clampInParent(parentWidget(), newPos);
        move(newPos);
        event->accept();
        return;
    }
    // 无按键移动时根据边缘位置切换缩放光标
    updateResizeCursor(edgeHitTest(event->position().toPoint()));
    QWidget::mouseMoveEvent(event);
}

void Ywa_DebugWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        const bool wasDragging = _dragging;
        const bool wasMovingOrResizing = _dragging || _resizing;
        _dragging = false;
        _resizing = false;
        _resizeDirections = 0;
        if (wasDragging)
        {
            releaseMouse();
        }
        updateResizeCursor(edgeHitTest(event->position().toPoint()));
        if (wasMovingOrResizing)
        {
            endHeavyDrag();
            Q_EMIT configChanged();
        }
    }
    QWidget::mouseReleaseEvent(event);
}

void Ywa_DebugWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    // 没有标题栏后，双击控件空白边距同样可打开配置对话框（按键 / 滑动条）
    if (event->button() == Qt::LeftButton
        && (_type == Type::Button || _type == Type::Slider))
    {
        openConfigDialog();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

/**
 * @brief 右键菜单：按控件类型展示全部属性项与删除控件
 */
void Ywa_DebugWidget::contextMenuEvent(QContextMenuEvent* event)
{
    s_activeWidget = this;
    requestContextMenu(event->globalPos());
    event->accept();
}

/**
 * @brief 统一的右键菜单请求入口：短时间重复触发去重，并延迟到下一轮事件循环再弹出菜单
 * @details 3D 画面内右键来自 WebEngine 的回调栈，直接 popup 可能重入崩溃，延迟一拍可彻底避开
 */
void Ywa_DebugWidget::requestContextMenu(const QPoint& globalPos)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - _lastContextMenuRequestMs < 250)
    {
        return;
    }
    _lastContextMenuRequestMs = now;
    QTimer::singleShot(0, this, [this, globalPos]() {
        showContextMenu(globalPos);
    });
}

void Ywa_DebugWidget::showContextMenu(const QPoint& globalPos)
{
    auto* menu = new ElaMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    if (_type == Type::Waveform && _waveform)
    {
        QAction* fillAction = menu->addAction(QStringLiteral("填充画面颜色…"));
        connect(fillAction, &QAction::triggered, this, &Ywa_DebugWidget::pickWaveformFillColor);

        // 数据绑定通道：只显示当前实际存在的通道（解析数据通道 + 已开启本地回显的控件通道），
        // 默认 0 个通道时不显示任何通道项，有通道后才按数量显示。
        const QStringList names = _waveform->channelNameList();
        const int engineCount = _engine ? _engine->channelCount() : 0;
        const int slotCount = qMax(names.size(), engineCount);
        ElaMenu* channelMenu = menu->addMenu(QStringLiteral("数据绑定通道"));
        if (slotCount <= 0)
        {
            QAction* emptyAction = channelMenu->addAction(QStringLiteral("暂无通道（在按键 / 滑动条右键开启本地回显）"));
            emptyAction->setEnabled(false);
        }
        for (int i = 0; i < slotCount; ++i)
        {
            const QString label = (i < names.size() && !names.at(i).isEmpty())
                ? names.at(i)
                : QStringLiteral("通道 %1").arg(i + 1);
            QAction* channelAction = channelMenu->addAction(label);
            channelAction->setCheckable(true);
            channelAction->setChecked(_waveform->isChannelVisible(i));
            connect(channelAction, &QAction::toggled, this, [this, i](bool checked) {
                if (_waveform)
                {
                    _waveform->setChannelVisible(i, checked);
                    Q_EMIT configChanged();
                }
            });
        }
        if (slotCount > 0)
        {
            channelMenu->addSeparator();
            QAction* showAllAction = channelMenu->addAction(QStringLiteral("显示全部通道"));
            connect(showAllAction, &QAction::triggered, this, [this, slotCount]() {
                if (!_waveform)
                {
                    return;
                }
                const int count = qMax(slotCount, _waveform->channelCount());
                for (int i = 0; i < count; ++i)
                {
                    _waveform->setChannelVisible(i, true);
                }
                Q_EMIT configChanged();
            });
        }
    }
    else if (_type == Type::Button)
    {
        QAction* bindAction = menu->addAction(QStringLiteral("绑定键盘按键…"));
        connect(bindAction, &QAction::triggered, this, &Ywa_DebugWidget::openConfigDialog);
        QAction* commandAction = menu->addAction(QStringLiteral("更改发送命令…"));
        connect(commandAction, &QAction::triggered, this, &Ywa_DebugWidget::editCommand);
        QAction* displayNameAction = menu->addAction(QStringLiteral("控件名称…（当前：%1）").arg(_title));
        connect(displayNameAction, &QAction::triggered, this, &Ywa_DebugWidget::editDisplayName);

        // 本地回显：每个按键是一个独立通道，默认不勾选；可单独命名通道名
        QAction* echoAction = menu->addAction(QStringLiteral("本地回显（作为独立通道接入波形 / 3D）"));
        echoAction->setCheckable(true);
        echoAction->setChecked(_echoEnabled);
        connect(echoAction, &QAction::toggled, this, &Ywa_DebugWidget::setEchoEnabled);
        const QString echoNameText = _echoChannelName.isEmpty() ? QStringLiteral("未命名") : _echoChannelName;
        QAction* nameAction = menu->addAction(QStringLiteral("回显通道名称…（当前：%1）").arg(echoNameText));
        connect(nameAction, &QAction::triggered, this, &Ywa_DebugWidget::editEchoChannelName);
    }
    else if (_type == Type::Slider)
    {
        // 数据类型：整型 / 浮点
        ElaMenu* typeMenu = menu->addMenu(QStringLiteral("数据类型"));
        QAction* intAction = typeMenu->addAction(QStringLiteral("整型 (int)"));
        intAction->setCheckable(true);
        intAction->setChecked(_valueType == 0);
        QAction* floatAction = typeMenu->addAction(QStringLiteral("浮点 (float)"));
        floatAction->setCheckable(true);
        floatAction->setChecked(_valueType == 1);
        connect(intAction, &QAction::triggered, this, [this]() { setSliderValueType(0); });
        connect(floatAction, &QAction::triggered, this, [this]() { setSliderValueType(1); });

        QAction* rangeAction = menu->addAction(QStringLiteral("数字范围…"));
        connect(rangeAction, &QAction::triggered, this, &Ywa_DebugWidget::editRange);

        // 精度步长：0.1 / 1 / 自定义
        ElaMenu* stepMenu = menu->addMenu(QStringLiteral("精度步长"));
        QAction* step01Action = stepMenu->addAction(QStringLiteral("0.1"));
        QAction* step1Action = stepMenu->addAction(QStringLiteral("1"));
        QAction* stepCustomAction = stepMenu->addAction(QStringLiteral("自定义…"));
        connect(step01Action, &QAction::triggered, this, [this]() { setSliderStep(0.1); });
        connect(step1Action, &QAction::triggered, this, [this]() { setSliderStep(1.0); });
        connect(stepCustomAction, &QAction::triggered, this, &Ywa_DebugWidget::editStep);

        QAction* commandAction = menu->addAction(QStringLiteral("更改发送命令…"));
        connect(commandAction, &QAction::triggered, this, &Ywa_DebugWidget::editCommand);

        // 控件名称：显示在滑动条正上方，可右键自定义
        QAction* displayNameAction = menu->addAction(QStringLiteral("控件名称…（当前：%1）").arg(_title));
        connect(displayNameAction, &QAction::triggered, this, &Ywa_DebugWidget::editDisplayName);

        // 本地回显：每个滑动条是一个独立通道，默认不勾选；可单独命名通道名
        QAction* echoAction = menu->addAction(QStringLiteral("本地回显（作为独立通道接入波形 / 3D）"));
        echoAction->setCheckable(true);
        echoAction->setChecked(_echoEnabled);
        connect(echoAction, &QAction::toggled, this, &Ywa_DebugWidget::setEchoEnabled);
        const QString echoNameText = _echoChannelName.isEmpty() ? QStringLiteral("未命名") : _echoChannelName;
        QAction* nameAction = menu->addAction(QStringLiteral("回显通道名称…（当前：%1）").arg(echoNameText));
        connect(nameAction, &QAction::triggered, this, &Ywa_DebugWidget::editEchoChannelName);
    }
    else if (_type == Type::ThreeView)
    {
        // 数据绑定通道：为 X / Y / Z 轴各选一个数据通道（默认通道 1→X、通道 2→Y、通道 3→Z），
        // 只列出当前实际存在的通道（解析数据通道 + 已开启本地回显的控件通道），默认 0 个通道时不显示通道项
        const QStringList engineNames = _engine ? _engine->channelNames() : QStringList();
        const int slotCount = engineNames.size();
        auto axisChannel = [this](int axis) {
            return axis == 0 ? _threeChannelX : (axis == 1 ? _threeChannelY : _threeChannelZ);
        };
        auto setAxisChannel = [this](int axis, int index) {
            if (axis == 0)
            {
                _threeChannelX = index;
            }
            else if (axis == 1)
            {
                _threeChannelY = index;
            }
            else
            {
                _threeChannelZ = index;
            }
        };
        ElaMenu* bindMenu = menu->addMenu(QStringLiteral("数据绑定通道"));
        if (slotCount <= 0)
        {
            QAction* emptyAction = bindMenu->addAction(QStringLiteral("暂无通道（在按键 / 滑动条右键开启本地回显）"));
            emptyAction->setEnabled(false);
        }
        else
        {
            const QStringList axisTitles = {QStringLiteral("X 轴通道"), QStringLiteral("Y 轴通道"), QStringLiteral("Z 轴通道")};
            for (int axis = 0; axis < 3; ++axis)
            {
                ElaMenu* axisMenu = bindMenu->addMenu(axisTitles.at(axis));
                for (int i = 0; i < slotCount; ++i)
                {
                    const QString label = !engineNames.at(i).isEmpty()
                        ? engineNames.at(i)
                        : QStringLiteral("通道 %1").arg(i + 1);
                    QAction* action = axisMenu->addAction(label);
                    action->setCheckable(true);
                    action->setChecked(axisChannel(axis) == i);
                    connect(action, &QAction::triggered, this, [this, setAxisChannel, axis, i]() {
                        setAxisChannel(axis, i);
                        Q_EMIT configChanged();
                    });
                }
            }
            QAction* resetBindAction = bindMenu->addAction(QStringLiteral("恢复默认（通道 1→X，2→Y，3→Z）"));
            connect(resetBindAction, &QAction::triggered, this, [this, setAxisChannel]() {
                setAxisChannel(0, 0);
                setAxisChannel(1, 1);
                setAxisChannel(2, 2);
                Q_EMIT configChanged();
            });
        }

        // 皮肤：列出模型目录里已导入的所有 3D 模型文件，可随时挑选当前 3D 控件展示哪个模型
        ElaMenu* skinMenu = menu->addMenu(QStringLiteral("皮肤"));
        Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
        const QStringList skinFilters = {QStringLiteral("*.obj"), QStringLiteral("*.gltf"),
                                         QStringLiteral("*.glb"), QStringLiteral("*.json")};
        const QFileInfoList skinInfos = QDir(config->modelDir())
            .entryInfoList(skinFilters, QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
        const QString currentSkin = _threeView ? _threeView->currentModelName() : QString();
        QAction* defaultSkinAction = skinMenu->addAction(QStringLiteral("默认模型（奶蛙）"));
        defaultSkinAction->setCheckable(true);
        defaultSkinAction->setChecked(currentSkin.isEmpty());
        connect(defaultSkinAction, &QAction::triggered, this, [this]() {
            if (_threeView)
            {
                _threeView->resetModel();
                Q_EMIT configChanged();
            }
        });
        if (skinInfos.isEmpty())
        {
            QAction* emptySkinAction = skinMenu->addAction(QStringLiteral("暂无已导入的模型（先用“导入 3D 文件…”添加）"));
            emptySkinAction->setEnabled(false);
        }
        else
        {
            skinMenu->addSeparator();
            for (const QFileInfo& info : skinInfos)
            {
                const QString fileName = info.fileName();
                QAction* skinAction = skinMenu->addAction(fileName);
                skinAction->setCheckable(true);
                skinAction->setChecked(currentSkin == fileName);
                connect(skinAction, &QAction::triggered, this, [this, config, fileName]() {
                    if (_threeView)
                    {
                        // 模型文件已在模型目录内，saveModelFile 会直接复用不重复复制
                        _threeView->loadModelFile(QDir(config->modelDir()).filePath(fileName));
                        Q_EMIT configChanged();
                    }
                });
            }
        }

        QAction* importAction = menu->addAction(QStringLiteral("导入 3D 文件…"));
        connect(importAction, &QAction::triggered, this, &Ywa_DebugWidget::import3DModel);
        QAction* resetAction = menu->addAction(QStringLiteral("恢复默认模型（奶蛙）"));
        connect(resetAction, &QAction::triggered, this, [this]() {
            if (_threeView)
            {
                _threeView->resetModel();
                Q_EMIT configChanged();
            }
        });
    }
    else if (_type == Type::Stream && _stream)
    {
        // 流媒体控件：本地预览、发送画面、接收画面、摄像头、分辨率、帧率、画质（不含麦克风 / 语音）
        QAction* previewAction = menu->addAction(QStringLiteral("本地预览"));
        previewAction->setCheckable(true);
        previewAction->setChecked(_streamPreviewOn);
        connect(previewAction, &QAction::toggled, this, &Ywa_DebugWidget::setStreamPreview);

        QAction* sendAction = menu->addAction(QStringLiteral("发送画面"));
        sendAction->setCheckable(true);
        sendAction->setChecked(_streamSendOn);
        connect(sendAction, &QAction::toggled, this, &Ywa_DebugWidget::setStreamSending);

        QAction* receiveAction = menu->addAction(QStringLiteral("接收画面"));
        receiveAction->setCheckable(true);
        receiveAction->setChecked(_streamReceiveOn);
        connect(receiveAction, &QAction::toggled, this, &Ywa_DebugWidget::setStreamReceiveEnabled);

        QAction* showFpsAction = menu->addAction(QStringLiteral("显示接收帧率"));
        showFpsAction->setCheckable(true);
        showFpsAction->setChecked(_streamShowFps);
        connect(showFpsAction, &QAction::toggled, this, &Ywa_DebugWidget::setStreamShowFps);

        // 摄像头选择
        ElaMenu* cameraMenu = menu->addMenu(QStringLiteral("摄像头"));
        const QList<Ywa_CameraStreamManager::CameraInfo> cameras = Ywa_CameraStreamManager::availableCameras();
        if (cameras.isEmpty())
        {
            QAction* emptyAction = cameraMenu->addAction(QStringLiteral("未检测到可用摄像头"));
            emptyAction->setEnabled(false);
        }
        else
        {
            for (int i = 0; i < cameras.size(); ++i)
            {
                const Ywa_CameraStreamManager::CameraInfo camera = cameras.at(i);
                QAction* cameraAction = cameraMenu->addAction(camera.description);
                cameraAction->setCheckable(true);
                cameraAction->setChecked(!camera.id.isEmpty()
                                         && (_streamCameraId == camera.id || (_streamCameraId.isEmpty() && i == 0)));
                connect(cameraAction, &QAction::triggered, this, [this, camera]() {
                    if (_streamCameraId == camera.id)
                    {
                        return;
                    }
                    _streamCameraId = camera.id;
                    if (_stream && _stream->isCameraRunning())
                    {
                        _stream->stopCamera();
                    }
                    updateStreamState();
                    Q_EMIT configChanged();
                });
            }
        }

        // 分辨率预设
        ElaMenu* resolutionMenu = menu->addMenu(QStringLiteral("分辨率"));
        const QList<QSize> resolutionPresets = {
            QSize(320, 240), QSize(640, 480), QSize(800, 600), QSize(1280, 720), QSize(1920, 1080)};
        for (const QSize& preset : resolutionPresets)
        {
            QAction* resAction = resolutionMenu->addAction(QStringLiteral("%1×%2").arg(preset.width()).arg(preset.height()));
            resAction->setCheckable(true);
            resAction->setChecked(_streamResolution == preset);
            connect(resAction, &QAction::triggered, this, [this, preset]() {
                if (_streamResolution == preset)
                {
                    return;
                }
                _streamResolution = preset;
                applyStreamOptions();
                Q_EMIT configChanged();
            });
        }

        // 采集 / 发送帧率
        ElaMenu* fpsMenu = menu->addMenu(QStringLiteral("帧率"));
        const QList<int> fpsPresets = {5, 10, 15, 20, 25, 30};
        for (int fpsValue : fpsPresets)
        {
            QAction* fpsAction = fpsMenu->addAction(QStringLiteral("%1 FPS").arg(fpsValue));
            fpsAction->setCheckable(true);
            fpsAction->setChecked(_streamFps == fpsValue);
            connect(fpsAction, &QAction::triggered, this, [this, fpsValue]() {
                if (_streamFps == fpsValue)
                {
                    return;
                }
                _streamFps = fpsValue;
                applyStreamOptions();
                Q_EMIT configChanged();
            });
        }

        // 画面画质（JPEG 质量）
        ElaMenu* qualityMenu = menu->addMenu(QStringLiteral("画质"));
        const QList<QPair<QString, int>> qualityPresets = {
            qMakePair(QStringLiteral("流畅"), 45),
            qMakePair(QStringLiteral("标准"), 70),
            qMakePair(QStringLiteral("高清"), 88)};
        for (const QPair<QString, int>& preset : qualityPresets)
        {
            QAction* qualityAction = qualityMenu->addAction(preset.first);
            qualityAction->setCheckable(true);
            qualityAction->setChecked(_streamQuality == preset.second);
            connect(qualityAction, &QAction::triggered, this, [this, preset]() {
                if (_streamQuality == preset.second)
                {
                    return;
                }
                _streamQuality = preset.second;
                applyStreamOptions();
                Q_EMIT configChanged();
            });
        }

        QAction* resetReceiveAction = menu->addAction(QStringLiteral("重置视频接收缓冲"));
        connect(resetReceiveAction, &QAction::triggered, this, [this]() {
            if (_stream)
            {
                _stream->resetReceiveBuffer();
            }
        });
    }

    menu->addSeparator();

    menu->addSeparator();

    // 填充：让控件占满中间（标签页区域）/ 下边（底部控件区）/ 右边（右侧控件区）
    ElaMenu* fillMenu = menu->addMenu(QStringLiteral("填充"));
    QAction* fillCenterAction = fillMenu->addAction(QStringLiteral("填满中间（标签页区域）"));
    connect(fillCenterAction, &QAction::triggered, this, [this]() {
        Q_EMIT fillRequested(this, 0);
    });
    QAction* fillBottomAction = fillMenu->addAction(QStringLiteral("填满下边（底部控件区）"));
    connect(fillBottomAction, &QAction::triggered, this, [this]() {
        Q_EMIT fillRequested(this, 1);
    });
    QAction* fillRightAction = fillMenu->addAction(QStringLiteral("填满右边（右侧控件区）"));
    connect(fillRightAction, &QAction::triggered, this, [this]() {
        Q_EMIT fillRequested(this, 2);
    });

    menu->addSeparator();
    QAction* deleteAction = menu->addAction(QStringLiteral("删除控件\tDel"));
    connect(deleteAction, &QAction::triggered, this, [this]() {
        stopContinuousSend();
        deleteLater();
    });

    menu->popup(globalPos);
}

/**
 * @brief 更改发送命令格式：滑动条用 % 作为实时数值占位符，按键支持 \n \r \t 转义
 */
void Ywa_DebugWidget::editCommand()
{
    if (_type != Type::Button && _type != Type::Slider)
    {
        return;
    }

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("确定"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 12);
    layout->setSpacing(10);

    auto* label = new ElaText(_type == Type::Slider ? QStringLiteral("发送命令格式（% 会替换为滑动条实时数值）")
                                                    : QStringLiteral("发送命令格式（支持 \\n \\r \\t 转义）"),
                              content);
    label->setTextPixelSize(13);
    layout->addWidget(label);

    auto* edit = new ElaLineEdit(content);
    edit->setFixedHeight(32);
    edit->setText(_formatText);
    edit->setPlaceholderText(_type == Type::Slider ? QStringLiteral("例如 samples: %, 0, 0\\n 或 ch0=%,ch1=0\\n")
                                                   : QStringLiteral("例如 samples: 1.1, 3.2, -0.6\\n 或 ch0=1.1,ch1=3.2\\n"));
    layout->addWidget(edit);

    auto* tip = new ElaText(_type == Type::Slider ? QStringLiteral("示例：P=%  →  滑动条为 12 时发送 P=12")
                                                  : QStringLiteral("按住按键时按发送间隔持续发送该命令"),
                            content);
    tip->setTextPixelSize(12);
    tip->setWordWrap(true);
    layout->addWidget(tip);
    layout->addStretch(1);

    dialog->setCentralWidget(content);
    dialog->resize(440, 220);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, dialog, edit]() {
        const QString text = edit->text();
        if (!text.isEmpty())
        {
            _formatText = text;
        }
        Q_EMIT configChanged();
        dialog->close();
    });
    dialog->show();
}

/**
 * @brief 开关当前按键 / 滑动条的本地回显（开启时注册为引擎的一个独立通道，默认未勾选）
 */
void Ywa_DebugWidget::setEchoEnabled(bool enabled)
{
    if (_type != Type::Button && _type != Type::Slider)
    {
        return;
    }
    if (enabled && _echoChannelName.isEmpty() && _engine)
    {
        // 首次开启且未命名时自动生成不重复的默认通道名（如“按键1”“滑动条2”）
        _echoChannelName = _engine->uniqueEchoChannelName(_type == Type::Button ? QStringLiteral("按键")
                                                                                 : QStringLiteral("滑动条"));
    }
    _echoEnabled = enabled;
    if (!_engine || _echoChannelName.isEmpty())
    {
        Q_EMIT configChanged();
        return;
    }
    if (enabled)
    {
        _engine->registerEchoChannel(_echoChannelName);
    }
    else
    {
        _engine->unregisterEchoChannel(_echoChannelName);
    }
    Q_EMIT configChanged();
}

/**
 * @brief 自定义按键 / 滑动条的显示名称（滑动条名称紧贴显示在滑动条正上方）
 */
void Ywa_DebugWidget::editDisplayName()
{
    if (_type != Type::Button && _type != Type::Slider)
    {
        return;
    }

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("确定"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 12);
    layout->setSpacing(10);

    auto* label = new ElaText(_type == Type::Slider
                                  ? QStringLiteral("滑动条名称（紧贴显示在滑动条正上方）")
                                  : QStringLiteral("按键名称（显示在按键上）"),
                              content);
    label->setTextPixelSize(13);
    layout->addWidget(label);

    auto* edit = new ElaLineEdit(content);
    edit->setFixedHeight(32);
    edit->setText(_title);
    edit->setPlaceholderText(_type == Type::Slider ? QStringLiteral("例如 速度、音量、角度") : QStringLiteral("例如 启动、停止"));
    layout->addWidget(edit);
    layout->addStretch(1);

    dialog->setCentralWidget(content);
    dialog->resize(420, 190);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, dialog, edit]() {
        const QString newName = edit->text().trimmed();
        if (!newName.isEmpty())
        {
            _title = newName;
            if (_button)
            {
                _button->setText(_title);
            }
            if (_nameLabel)
            {
                _nameLabel->setText(_title);
            }
        }
        Q_EMIT configChanged();
        dialog->close();
    });
    dialog->show();
}

/**
 * @brief 为当前按键 / 滑动条的回显通道命名（每个控件可独立命名）
 */
void Ywa_DebugWidget::editEchoChannelName()
{
    if (_type != Type::Button && _type != Type::Slider)
    {
        return;
    }

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("确定"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 12);
    layout->setSpacing(10);

    auto* label = new ElaText(QStringLiteral("通道名称（波形图 / 3D 的“数据绑定通道”里会显示该名称）"), content);
    label->setTextPixelSize(13);
    layout->addWidget(label);

    auto* edit = new ElaLineEdit(content);
    edit->setFixedHeight(32);
    edit->setText(_echoChannelName);
    edit->setPlaceholderText(QStringLiteral("例如 X、Y、Z 或 温度、转速"));
    layout->addWidget(edit);

    auto* tip = new ElaText(
        QStringLiteral("每个按键 / 滑动条都是一个独立通道：勾选右键“本地回显”后，它的数值会以该通道名送入波形图 / 3D。"),
        content);
    tip->setTextPixelSize(12);
    tip->setWordWrap(true);
    layout->addWidget(tip);
    layout->addStretch(1);

    dialog->setCentralWidget(content);
    dialog->resize(440, 220);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, dialog, edit]() {
        const QString newName = edit->text().trimmed();
        if (!newName.isEmpty() && newName != _echoChannelName)
        {
            // 已开启回显时，避免与其它控件的通道名重复
            if (_echoEnabled && _engine && _engine->echoChannels().contains(newName))
            {
                dialog->close();
                return;
            }
            if (_echoEnabled && _engine)
            {
                if (_echoChannelName.isEmpty())
                {
                    _engine->registerEchoChannel(newName);
                }
                else
                {
                    _engine->renameEchoChannel(_echoChannelName, newName);
                }
            }
            _echoChannelName = newName;
            Q_EMIT configChanged();
        }
        dialog->close();
    });
    dialog->show();
}

/**
 * @brief 设置滑动条数字范围
 */
void Ywa_DebugWidget::editRange()
{
    if (_type != Type::Slider)
    {
        return;
    }

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("确定"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 12);
    layout->setSpacing(10);

    auto addRow = [content, layout](const QString& labelText, QWidget* editor) {
        auto* row = new QHBoxLayout();
        row->setSpacing(10);
        auto* label = new ElaText(labelText, content);
        label->setTextPixelSize(13);
        label->setFixedWidth(72);
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(label);
        row->addWidget(editor, 1);
        layout->addLayout(row);
    };

    auto* minSpin = new ElaDoubleSpinBox(content);
    minSpin->setFixedHeight(30);
    minSpin->setRange(-1000000.0, 1000000.0);
    minSpin->setDecimals(2);
    minSpin->setValue(_minValue);
    addRow(QStringLiteral("最小值"), minSpin);

    auto* maxSpin = new ElaDoubleSpinBox(content);
    maxSpin->setFixedHeight(30);
    maxSpin->setRange(-1000000.0, 1000000.0);
    maxSpin->setDecimals(2);
    maxSpin->setValue(_maxValue);
    addRow(QStringLiteral("最大值"), maxSpin);
    layout->addStretch(1);

    dialog->setCentralWidget(content);
    dialog->resize(420, 210);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, dialog, minSpin, maxSpin]() {
        double newMin = minSpin->value();
        double newMax = maxSpin->value();
        if (newMax <= newMin)
        {
            newMax = newMin + 1.0;
        }
        _minValue = newMin;
        _maxValue = newMax;
        updateSliderValueText();
        Q_EMIT configChanged();
        dialog->close();
    });
    dialog->show();
}

/**
 * @brief 自定义滑动条精度步长
 */
void Ywa_DebugWidget::editStep()
{
    if (_type != Type::Slider)
    {
        return;
    }

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("确定"));

    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 12);
    layout->setSpacing(10);

    auto* label = new ElaText(QStringLiteral("每次调整的精度步长（例如 1、0.1、0.01）"), content);
    label->setTextPixelSize(13);
    layout->addWidget(label);

    auto* stepSpin = new ElaDoubleSpinBox(content);
    stepSpin->setFixedHeight(32);
    stepSpin->setRange(0.001, 100000.0);
    stepSpin->setDecimals(3);
    stepSpin->setValue(_step);
    layout->addWidget(stepSpin);
    layout->addStretch(1);

    dialog->setCentralWidget(content);
    dialog->resize(400, 190);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, dialog, stepSpin]() {
        setSliderStep(stepSpin->value());
        dialog->close();
    });
    dialog->show();
}

/**
 * @brief 选择波形图背景填充颜色
 */
void Ywa_DebugWidget::pickWaveformFillColor()
{
    if (!_waveform)
    {
        return;
    }
    auto* dialog = new ElaColorDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    if (_waveform->fillColor().isValid())
    {
        dialog->setCurrentColor(_waveform->fillColor());
    }
    connect(dialog, &ElaColorDialog::colorSelected, this, [this](const QColor& color) {
        if (_waveform)
        {
            _waveform->setFillColor(color);
            Q_EMIT configChanged();
        }
    });
    dialog->exec();
}

/**
 * @brief 为 3D 控件导入外部 3D 模型文件
 */
void Ywa_DebugWidget::import3DModel()
{
    if (!_threeView)
    {
        return;
    }
    const QString filePath = QFileDialog::getOpenFileName(
        window(),
        QStringLiteral("导入 3D 模型"),
        QString(),
        QStringLiteral("3D 模型 (*.obj *.gltf *.glb *.json);;所有文件 (*.*)"));
    if (!filePath.isEmpty())
    {
        _threeView->loadModelFile(filePath);
        Q_EMIT configChanged();
    }
}

/**
 * @brief 内容控件随容器大小自适应（底部与右下角留出缩放手柄区域）
 */
void Ywa_DebugWidget::updateContentGeometry()
{
    // 没有标题栏：内容直接铺满控件，仅在四周留出 kContentInset 的透明边距用于边缘缩放
    const int inset = kContentInset;
    const int contentWidth = qMax(10, width() - inset * 2);
    const int contentHeight = qMax(10, height() - inset * 2);

    if (_waveform)
    {
        _waveform->setGeometry(inset, inset, contentWidth, contentHeight);
    }
    else if (_threeView)
    {
        _threeView->setGeometry(inset, inset, contentWidth, contentHeight);
    }
    else if (_videoView)
    {
        // 流媒体画面随控件大小变化，由 Ywa_VideoView 等比例完整显示（不裁剪不拉伸）
        _videoView->setGeometry(inset, inset, contentWidth, contentHeight);
    }
    else if (_button)
    {
        _button->setGeometry(inset + 2, inset + 2, qMax(10, contentWidth - 4), qMax(10, contentHeight - 4));
    }
    else if (_slider)
    {
        // 名称紧贴滑动条上方居中显示，滑动条在剩余区域垂直居中；悬停 / 拖动时加粗
        const int nameHeight = _nameLabel ? 20 : 0;
        const int nameTop = inset;
        if (_nameLabel)
        {
            _nameLabel->setGeometry(inset + 2, nameTop, qMax(10, contentWidth - 4), nameHeight);
        }
        const int sliderAreaTop = nameTop + nameHeight + 2;
        const int sliderAreaHeight = qMax(10, height() - inset - sliderAreaTop);
        const bool thick = _sliderHovered || _sliderDragging;
        const int sliderHeight = thick ? qMin(sliderAreaHeight, 46) : qMin(sliderAreaHeight, 28);
        const int sliderY = sliderAreaTop + (sliderAreaHeight - sliderHeight) / 2;
        _slider->setGeometry(inset + 4, sliderY, qMax(10, contentWidth - 8), qMax(10, sliderHeight));
        if (_valueBubble && _valueBubble->isVisible())
        {
            updateValueBubbleGeometry();
        }
    }
    // 3D 占位块跟随 3D 内容区域大小（缩放时占位块同步变化）
    if (_dragGhost && _threeView && _dragGhost->isVisible())
    {
        _dragGhost->setGeometry(_threeView->geometry());
        _dragGhost->raise();
    }
}

void Ywa_DebugWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateContentGeometry();
}

// ============================================================================
// Ywa_DebugCanvas
// ============================================================================

Ywa_DebugCanvas::Ywa_DebugCanvas(QWidget* parent)
    : QWidget(parent)
{
    setAcceptDrops(true);
    setMinimumSize(280, 180);
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { update(); });
}

void Ywa_DebugCanvas::setDataEngine(Ywa_DebugDataEngine* engine)
{
    _engine = engine;
    const QList<Ywa_DebugWidget*> list = widgets();
    for (Ywa_DebugWidget* widget : list)
    {
        widget->setDataEngine(engine);
    }
}

/**
 * @brief 按类型在画布上创建可拖动控件
 */
Ywa_DebugWidget* Ywa_DebugCanvas::addWidgetByType(const QString& type, const QPoint& pos)
{
    Ywa_DebugWidget::Type widgetType = Ywa_DebugWidget::Type::Waveform;
    if (type == QLatin1String("button"))
    {
        widgetType = Ywa_DebugWidget::Type::Button;
    }
    else if (type == QLatin1String("slider"))
    {
        widgetType = Ywa_DebugWidget::Type::Slider;
    }
    else if (type == QLatin1String("three"))
    {
        widgetType = Ywa_DebugWidget::Type::ThreeView;
    }
    else if (type == QLatin1String("stream"))
    {
        widgetType = Ywa_DebugWidget::Type::Stream;
    }

    auto* widget = new Ywa_DebugWidget(widgetType, this);
    widget->setDataEngine(_engine);
    connect(widget, &Ywa_DebugWidget::sendRequested, this, &Ywa_DebugCanvas::sendRequested);
    connect(widget, &Ywa_DebugWidget::fillRequested, this, &Ywa_DebugCanvas::fillRequested);
    connect(widget, &Ywa_DebugWidget::configChanged, this, &Ywa_DebugCanvas::configChanged);
    connect(widget, &QObject::destroyed, this, [this]() { Q_EMIT configChanged(); });

    QPoint topLeft(pos.x() - 24, pos.y() - 12);
    topLeft.setX(qBound(0, topLeft.x(), qMax(0, width() - widget->width())));
    topLeft.setY(qBound(0, topLeft.y(), qMax(0, height() - widget->height())));
    widget->move(topLeft);
    widget->show();
    widget->raise();
    _widgets.append(widget);
    update();
    Q_EMIT widgetAdded(widget);
    Q_EMIT configChanged();
    return widget;
}

/**
 * @brief 纳入从其它画布迁移过来的已有控件（信号连接保持不变，仅登记到本画布列表）
 */
void Ywa_DebugCanvas::adoptWidget(Ywa_DebugWidget* widget)
{
    if (!widget)
    {
        return;
    }
    QWidget* oldParent = widget->parentWidget();
    if (oldParent != this)
    {
        widget->setParent(this);
    }
    if (!_widgets.contains(widget))
    {
        _widgets.append(widget);
    }
    connect(widget, &Ywa_DebugWidget::configChanged, this, &Ywa_DebugCanvas::configChanged, Qt::UniqueConnection);
    connect(widget, &QObject::destroyed, this, [this]() { Q_EMIT configChanged(); });
    widget->show();
    // 跨画布迁移后清理旧画布里的残留引用并重绘（恢复空状态提示）
    if (oldParent != this)
    {
        if (auto* oldCanvas = qobject_cast<Ywa_DebugCanvas*>(oldParent))
        {
            oldCanvas->_widgets.removeAll(QPointer<Ywa_DebugWidget>(widget));
            oldCanvas->update();
        }
    }
    update();
    Q_EMIT configChanged();
}

/**
 * @brief 立即销毁本画布内全部控件（控件析构时自动注销回显通道），用于清空布局 / 导入配置
 */
void Ywa_DebugCanvas::clearWidgets()
{
    const QList<Ywa_DebugWidget*> list = widgets();
    _widgets.clear();
    for (Ywa_DebugWidget* widget : list)
    {
        if (widget)
        {
            widget->stopContinuousSend();
            delete widget;
        }
    }
    update();
}

QList<Ywa_DebugWidget*> Ywa_DebugCanvas::widgets() const
{
    QList<Ywa_DebugWidget*> list;
    for (const QPointer<Ywa_DebugWidget>& pointer : _widgets)
    {
        // 只统计当前仍属于本画布的控件（跨区域“填充”迁移后旧画布不再包含它）
        if (!pointer.isNull() && pointer->parentWidget() == this)
        {
            list.append(pointer.data());
        }
    }
    return list;
}

/**
 * @brief 画布大小变化：让之前“填充”铺满本区域的控件跟随铺满（视频画面随之等比例自适应）
 */
void Ywa_DebugCanvas::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const QList<Ywa_DebugWidget*> list = widgets();
    for (Ywa_DebugWidget* widget : list)
    {
        if (widget && widget->property("ywaFillFollowCanvas").toBool())
        {
            widget->setGeometry(0, 0, width(), height());
        }
    }
}

void Ywa_DebugCanvas::stopAllContinuousSend()
{
    const QList<Ywa_DebugWidget*> list = widgets();
    for (Ywa_DebugWidget* widget : list)
    {
        widget->stopContinuousSend();
    }
}

void Ywa_DebugCanvas::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData() && event->mimeData()->hasFormat(QStringLiteral("application/x-ywa-debug-widget")))
    {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void Ywa_DebugCanvas::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData() && event->mimeData()->hasFormat(QStringLiteral("application/x-ywa-debug-widget")))
    {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragMoveEvent(event);
}

void Ywa_DebugCanvas::dropEvent(QDropEvent* event)
{
    const QMimeData* mimeData = event->mimeData();
    if (!mimeData || !mimeData->hasFormat(QStringLiteral("application/x-ywa-debug-widget")))
    {
        return;
    }
    const QString type = QString::fromUtf8(mimeData->data(QStringLiteral("application/x-ywa-debug-widget")));
    addWidgetByType(type, event->position().toPoint());
    event->acceptProposedAction();
}

void Ywa_DebugCanvas::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();
    const QColor baseColor = ElaThemeColor(themeMode, BasicBase);
    const QColor borderColor = ElaThemeColor(themeMode, BasicBorder);
    const QColor detailColor = ElaThemeColor(themeMode, BasicDetailsText);

    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    const QRectF area = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    painter.setPen(Qt::NoPen);
    painter.setBrush(baseColor);
    painter.drawRoundedRect(area, 6.0, 6.0);

    QPen dashedPen(borderColor, 1.0, Qt::DashLine);
    painter.setPen(dashedPen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(area, 6.0, 6.0);

    if (widgets().isEmpty())
    {
        painter.setPen(detailColor);
        painter.drawText(area, Qt::AlignCenter,
                         QStringLiteral("从左侧控件箱拖动 波形图 / 按键 / 滑动条 / 3D 视图 到此处\n"
                                        "左键拖动查看 / 操作控件，Alt+左键拖动或鼠标中键拖动移动，拖动边缘调整大小，右键配置属性 / 填充 / 删除"));
    }
}
