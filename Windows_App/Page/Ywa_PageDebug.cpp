#include "Ywa_PageDebug.h"

#include <QApplication>
#include <QCursor>
#include <QDrag>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QEvent>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRectF>
#include <QResizeEvent>
#include <QSaveFile>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTabBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QtMath>

#include "ElaComboBox.h"
#include "ElaContentDialog.h"
#include "ElaCustomTabWidget.h"
#include "ElaDef.h"
#include "ElaDockWidget.h"
#include "ElaIconButton.h"
#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaScrollArea.h"
#include "ElaSpinBox.h"
#include "ElaTabBar.h"
#include "ElaTabWidget.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaToggleButton.h"
#include "Ywa_BluetoothManager.h"
#include "Ywa_CameraStreamManager.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_DebugCanvas.h"
#include "Ywa_DebugDataEngine.h"
#include "Ywa_SerialManager.h"
#include "Ywa_TcpClientManager.h"
#include "Ywa_TcpServerManager.h"
#include "Ywa_UdpManager.h"
#include "Ywa_UserManager.h"

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

namespace
{
constexpr int kControlHeight = 32;
constexpr int kMessageDisplayMsec = 2000;
constexpr const char* kDebugConfigFormat = "ywa-debug-config";
constexpr const char* kDebugLayoutsFileName = "debug_layouts.json";
constexpr const char* kNormGeometryProperty = "ywaNormGeometry";
// 清除独立浮动窗口的原生 owner：主窗口最小化时浮动控件区 / 拖出标签页不跟着最小化或回去
void detachNativeWindowOwner(QWidget* widget)
{
#ifdef Q_OS_WIN
    if (!widget || !widget->isWindow())
    {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(widget->winId());
    if (!hwnd)
    {
        return;
    }
    if (::GetWindowLongPtr(hwnd, GWLP_HWNDPARENT) != 0)
    {
        ::SetWindowLongPtr(hwnd, GWLP_HWNDPARENT, 0);
    }
#else
    Q_UNUSED(widget);
#endif
}

// 判断是否为流媒体帧包：[4 字节大端长度 + JPEG]
bool isFramedJpegPacket(const QByteArray& data)
{
    if (data.size() <= 6)
    {
        return false;
    }
    const auto* bytes = reinterpret_cast<const uchar*>(data.constData());
    const quint32 payloadSize = (static_cast<quint32>(bytes[0]) << 24)
        | (static_cast<quint32>(bytes[1]) << 16)
        | (static_cast<quint32>(bytes[2]) << 8)
        | static_cast<quint32>(bytes[3]);
    return payloadSize == static_cast<quint32>(data.size() - 4)
        && bytes[4] == 0xFF && bytes[5] == 0xD8;
}

// 账号调试配置本地文件：<配置目录>/debug_layouts.json，按账号名分组，每个账号下按协议保存一份调试配置
QString debugLayoutsFilePath()
{
    return QDir(Ywa_ConfigManager::instance()->cacheDir()).filePath(QString::fromLatin1(kDebugLayoutsFileName));
}

QJsonObject loadDebugLayoutsRoot()
{
    QFile file(debugLayoutsFilePath());
    if (!file.open(QIODevice::ReadOnly))
    {
        return QJsonObject();
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    return doc.isObject() ? doc.object() : QJsonObject();
}

bool writeDebugLayoutsRoot(const QJsonObject& root)
{
    const QString path = debugLayoutsFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool saveAccountDebugConfig(const QString& username, const QString& protocolKey, const QJsonObject& config)
{
    if (username.isEmpty() || protocolKey.isEmpty())
    {
        return false;
    }
    QJsonObject root = loadDebugLayoutsRoot();
    QJsonObject users = root.value(QStringLiteral("users")).toObject();
    QJsonObject userConfigs = users.value(username).toObject();
    userConfigs.insert(protocolKey, config);
    users.insert(username, userConfigs);
    root.insert(QStringLiteral("users"), users);
    return writeDebugLayoutsRoot(root);
}

QJsonObject loadAccountDebugConfig(const QString& username, const QString& protocolKey)
{
    if (username.isEmpty() || protocolKey.isEmpty())
    {
        return QJsonObject();
    }
    const QJsonObject root = loadDebugLayoutsRoot();
    return root.value(QStringLiteral("users")).toObject().value(username).toObject()
        .value(protocolKey).toObject();
}

// 按归一化矩形（相对画布宽高 0~1）摆放控件；填充即 0,0,1,1，重新打开时仍铺满当前画布
void applyNormalizedGeometry(Ywa_DebugWidget* widget, QWidget* canvas, const QRectF& norm)
{
    if (!widget || !canvas || norm.isNull())
    {
        return;
    }
    const int canvasWidth = canvas->width();
    const int canvasHeight = canvas->height();
    if (canvasWidth <= 0 || canvasHeight <= 0)
    {
        return;
    }
    int w = qMax(widget->minimumWidth(), qRound(norm.width() * canvasWidth));
    int h = qMax(widget->minimumHeight(), qRound(norm.height() * canvasHeight));
    w = qMin(w, canvasWidth);
    h = qMin(h, canvasHeight);
    int x = qRound(norm.x() * canvasWidth);
    int y = qRound(norm.y() * canvasHeight);
    x = qBound(0, x, qMax(0, canvasWidth - w));
    y = qBound(0, y, qMax(0, canvasHeight - h));
    widget->setGeometry(x, y, w, h);
}

QString protocolDisplayName(const QString& protocolKey)
{
    if (protocolKey == QLatin1String("serial"))
    {
        return QStringLiteral("串口");
    }
    if (protocolKey == QLatin1String("tcpClient"))
    {
        return QStringLiteral("TCP 客户端");
    }
    if (protocolKey == QLatin1String("tcpServer"))
    {
        return QStringLiteral("TCP 服务端");
    }
    if (protocolKey == QLatin1String("udp"))
    {
        return QStringLiteral("UDP");
    }
    if (protocolKey == QLatin1String("bluetooth"))
    {
        return QStringLiteral("蓝牙");
    }
    return QStringLiteral("未知协议");
}

// ==================== .yb 调试配置文件加密 / 解密（本软件专属格式） ====================
constexpr char kDebugConfigMagic[4] = {'Y', 'W', 'B', '1'};
constexpr int kDebugConfigHeaderSize = 8;

QByteArray debugConfigKey()
{
    return QByteArray::fromHex("6f3a1c9d84b7e2055ac3f0198d6e4b72c1a9f03d");
}

void appendConfigU32(QByteArray& out, quint32 value)
{
    out.append(static_cast<char>(value & 0xff));
    out.append(static_cast<char>((value >> 8) & 0xff));
    out.append(static_cast<char>((value >> 16) & 0xff));
    out.append(static_cast<char>((value >> 24) & 0xff));
}

bool readConfigU32(const QByteArray& data, int& pos, quint32& value)
{
    if (pos < 0 || pos + 4 > data.size())
    {
        return false;
    }
    const auto byteAt = [&data](int i) {
        return static_cast<quint32>(static_cast<unsigned char>(data.at(i)));
    };
    value = byteAt(pos) | (byteAt(pos + 1) << 8) | (byteAt(pos + 2) << 16) | (byteAt(pos + 3) << 24);
    pos += 4;
    return true;
}

void rc4ConfigCrypt(QByteArray& data, const QByteArray& key)
{
    if (key.isEmpty() || data.isEmpty())
    {
        return;
    }
    unsigned char s[256];
    for (int i = 0; i < 256; ++i)
    {
        s[i] = static_cast<unsigned char>(i);
    }
    int j = 0;
    for (int i = 0; i < 256; ++i)
    {
        j = (j + s[i] + static_cast<unsigned char>(key.at(i % key.size()))) & 0xff;
        const unsigned char tmp = s[i];
        s[i] = s[j];
        s[j] = tmp;
    }
    int i = 0;
    j = 0;
    for (int k = 0; k < data.size(); ++k)
    {
        i = (i + 1) & 0xff;
        j = (j + s[i]) & 0xff;
        const unsigned char tmp = s[i];
        s[i] = s[j];
        s[j] = tmp;
        const unsigned char keyByte = s[(s[i] + s[j]) & 0xff];
        data[k] = static_cast<char>(static_cast<unsigned char>(data.at(k)) ^ keyByte);
    }
}

// 把配置 JSON 编码为 .yb 文件内容：魔数 YWB1 + 明文长度 + RC4 加密内容
QByteArray encodeDebugConfig(const QByteArray& json)
{
    QByteArray encrypted = json;
    rc4ConfigCrypt(encrypted, debugConfigKey());
    QByteArray out(kDebugConfigMagic, 4);
    appendConfigU32(out, static_cast<quint32>(json.size()));
    out.append(encrypted);
    return out;
}

// 校验并解码 .yb 文件内容；非本软件导出的文件（魔数 / 长度 / 结构不符）一律拒绝
bool decodeDebugConfig(const QByteArray& raw, QByteArray& json, QString* errorMessage)
{
    if (raw.size() < kDebugConfigHeaderSize || raw.left(4) != QByteArray(kDebugConfigMagic, 4))
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral("这不是有效的 .yb 调试配置文件（只能导入本软件导出的 .yb 文件）");
        }
        return false;
    }
    quint32 plainSize = 0;
    int pos = 4;
    if (!readConfigU32(raw, pos, plainSize) || raw.size() - kDebugConfigHeaderSize != static_cast<int>(plainSize))
    {
        if (errorMessage)
        {
            *errorMessage = QStringLiteral(".yb 调试配置文件不完整或已损坏");
        }
        return false;
    }
    json = raw.mid(kDebugConfigHeaderSize);
    rc4ConfigCrypt(json, debugConfigKey());
    return true;
}

/**
 * @brief 控件箱条目：按控件类型绘制迷你示意图（波形图 / 按键 / 滑动条），按住可拖到标签页或下方控件区
 */
class Ywa_DebugToolItem : public QWidget
{
public:
    Ywa_DebugToolItem(const QString& widgetType, const QString& title, QWidget* parent = nullptr)
        : QWidget(parent)
        , _widgetType(widgetType)
        , _title(title)
    {
        setFixedSize(132, 74);
        setCursor(Qt::OpenHandCursor);
        setToolTip(QStringLiteral("按住拖到标签页或下方控件区"));
        setAttribute(Qt::WA_Hover, true);
    }

protected:
    void enterEvent(QEnterEvent* event) override
    {
        _hovered = true;
        update();
        QWidget::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        _hovered = false;
        update();
        QWidget::leaveEvent(event);
    }

    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);

        const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();
        const QColor baseColor = ElaThemeColor(themeMode, BasicBase);
        const QColor hoverColor = ElaThemeColor(themeMode, BasicHover);
        const QColor borderColor = ElaThemeColor(themeMode, BasicBorder);
        const QColor textColor = ElaThemeColor(themeMode, BasicText);
        const QColor accentColor = ElaThemeColor(themeMode, PrimaryNormal);

        QPainter painter(this);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

        // 卡片背景
        const QRectF background = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(QPen(borderColor, 1.0));
        painter.setBrush(_hovered ? hoverColor : baseColor);
        painter.drawRoundedRect(background, 6.0, 6.0);

        // 迷你控件示意图
        const QRectF preview(14.0, 8.0, width() - 28.0, 34.0);
        if (_widgetType == QLatin1String("waveform"))
        {
            painter.setPen(QPen(borderColor, 1.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(preview, 3.0, 3.0);
            painter.setPen(QPen(borderColor, 1.0, Qt::DotLine));
            painter.drawLine(QPointF(preview.left() + 4.0, preview.center().y()),
                             QPointF(preview.right() - 4.0, preview.center().y()));
            painter.drawLine(QPointF(preview.center().x(), preview.top() + 3.0),
                             QPointF(preview.center().x(), preview.bottom() - 3.0));
            QPainterPath path;
            const int points = 24;
            for (int i = 0; i <= points; ++i)
            {
                const double t = static_cast<double>(i) / points;
                const double x = preview.left() + 5.0 + t * (preview.width() - 10.0);
                const double y = preview.center().y() - qSin(t * 6.28318) * (preview.height() * 0.28);
                if (i == 0)
                {
                    path.moveTo(x, y);
                }
                else
                {
                    path.lineTo(x, y);
                }
            }
            painter.setPen(QPen(accentColor, 1.6));
            painter.drawPath(path);
        }
        else if (_widgetType == QLatin1String("button"))
        {
            const QRectF buttonRect(preview.left() + 18.0, preview.top() + 4.0,
                                    preview.width() - 36.0, preview.height() - 8.0);
            painter.setPen(QPen(borderColor, 1.0));
            painter.setBrush(hoverColor);
            painter.drawRoundedRect(buttonRect, 5.0, 5.0);
            QFont buttonFont = font();
            buttonFont.setPixelSize(11);
            painter.setFont(buttonFont);
            painter.setPen(textColor);
            painter.drawText(buttonRect, Qt::AlignCenter, QStringLiteral("按键"));
        }
        else if (_widgetType == QLatin1String("slider"))
        {
            const double centerY = preview.center().y();
            painter.setPen(QPen(borderColor, 3.0, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(QPointF(preview.left() + 6.0, centerY), QPointF(preview.right() - 6.0, centerY));
            const double knobX = preview.left() + preview.width() * 0.55;
            painter.setPen(QPen(accentColor, 2.0));
            painter.drawLine(QPointF(preview.left() + 6.0, centerY), QPointF(knobX, centerY));
            painter.setPen(Qt::NoPen);
            painter.setBrush(accentColor);
            painter.drawEllipse(QPointF(knobX, centerY), 6.0, 6.0);
        }
        else if (_widgetType == QLatin1String("stream"))
        {
            // 流媒体：监控屏 + 播放三角
            const QRectF screenRect = preview.adjusted(11.0, 2.0, -11.0, -2.0);
            painter.setPen(QPen(accentColor, 1.3));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(screenRect, 4.0, 4.0);
            const QPointF center = screenRect.center();
            QPainterPath play;
            play.moveTo(center.x() - 3.5, center.y() - 5.0);
            play.lineTo(center.x() + 6.0, center.y());
            play.lineTo(center.x() - 3.5, center.y() + 5.0);
            play.closeSubpath();
            painter.setPen(Qt::NoPen);
            painter.setBrush(accentColor);
            painter.drawPath(play);
        }
        else
        {
            // 3D 视图：等轴测立方体线框
            const QPointF center = preview.center();
            const double rx = preview.width() * 0.20;
            const double ry = preview.height() * 0.34;
            const QPointF top(center.x(), center.y() - ry);
            const QPointF upperRight(center.x() + rx, center.y() - ry * 0.5);
            const QPointF lowerRight(center.x() + rx, center.y() + ry * 0.5);
            const QPointF bottom(center.x(), center.y() + ry);
            const QPointF lowerLeft(center.x() - rx, center.y() + ry * 0.5);
            const QPointF upperLeft(center.x() - rx, center.y() - ry * 0.5);

            QPolygonF hexagon;
            hexagon << top << upperRight << lowerRight << bottom << lowerLeft << upperLeft;
            painter.setPen(QPen(accentColor, 1.4));
            painter.setBrush(Qt::NoBrush);
            painter.drawPolygon(hexagon);

            // 内部棱线，呈现立方体投影
            const QPointF inner(center.x(), center.y() + ry * 0.5);
            painter.setPen(QPen(accentColor, 1.2));
            painter.drawLine(upperLeft, inner);
            painter.drawLine(upperRight, inner);
            painter.drawLine(bottom, inner);
        }

        // 名称
        QFont titleFont = font();
        titleFont.setPixelSize(12);
        painter.setFont(titleFont);
        painter.setPen(_hovered ? accentColor : textColor);
        painter.drawText(QRectF(0.0, 46.0, width(), 22.0), Qt::AlignCenter, _title);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            _pressPos = event->globalPosition().toPoint();
            _dragging = false;
            setCursor(Qt::ClosedHandCursor);
        }
        QWidget::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        setCursor(Qt::OpenHandCursor);
        QWidget::mouseReleaseEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!(event->buttons() & Qt::LeftButton))
        {
            return;
        }
        if (!_dragging
            && (event->globalPosition().toPoint() - _pressPos).manhattanLength() >= QApplication::startDragDistance())
        {
            _dragging = true;
            auto* drag = new QDrag(this);
            auto* mimeData = new QMimeData();
            mimeData->setData(QStringLiteral("application/x-ywa-debug-widget"), _widgetType.toUtf8());
            drag->setMimeData(mimeData);
            drag->exec(Qt::CopyAction);
            _dragging = false;
            setCursor(Qt::OpenHandCursor);
        }
    }

private:
    QString _widgetType;
    QString _title;
    QPoint _pressPos;
    bool _dragging{false};
    bool _hovered{false};
};
} // namespace

Ywa_PageDebug::Ywa_PageDebug(Protocol protocol, QWidget* parent)
    : QWidget(parent)
    , _protocol(protocol)
{
    initDataEngine();
    initProtocolBar();
    initUpperArea();
    initLowerArea();

    // 默认清空标签页（不预建任何标签）：标签页由用户点“+ 新建”或在无标签时直接拖入控件自动新建

    // 全局键盘事件过滤：用于按键控件的键盘绑定（按住发送 / 松开停止）
    qApp->installEventFilter(this);

    // 调试配置自动保存（仅登录账号后生效）与登录状态同步
    _autoSaveTimer = new QTimer(this);
    _autoSaveTimer->setSingleShot(true);
    _autoSaveTimer->setInterval(600);
    connect(_autoSaveTimer, &QTimer::timeout, this, [this]() { saveToAccount(false); });
    connect(Ywa_UserManager::instance(), &Ywa_UserManager::loginStateChanged, this,
            &Ywa_PageDebug::onLoginStateChanged);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]() {
        if (Ywa_UserManager::instance()->isLoggedIn() && !_suppressAutoSave)
        {
            saveToAccount(false);
        }
    });
    QTimer::singleShot(0, this, &Ywa_PageDebug::restoreAccountConfigIfNeeded);
}

Ywa_PageDebug::~Ywa_PageDebug()
{
    qApp->removeEventFilter(this);
    if (_controlDock)
    {
        _controlDock->hide();
        _controlDock->deleteLater();
    }
    if (_rightDock)
    {
        _rightDock->hide();
        _rightDock->deleteLater();
    }
}

/**
 * @brief 初始化数据解析引擎（默认 FireWater 文本格式）
 */
void Ywa_PageDebug::initDataEngine()
{
    _engine = new Ywa_DebugDataEngine(this);
}

/**
 * @brief 构建调试页首行工具栏（保存控件 / 导出配置 / 导入配置）与主体布局
 * @details 串口 / TCP / UDP 的端口选择、基本配置与打开连接都在对应的配置页 / 通信面板，
 *          调试页只复用它们的连接收发数据，不再重复显示连接与端口控件。
 */
void Ywa_PageDebug::initProtocolBar()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 12, 16, 12);
    rootLayout->setSpacing(10);

    // 第一行：保存控件 / 导出配置 / 导入配置
    auto* configBar = new QHBoxLayout();
    configBar->setContentsMargins(0, 0, 0, 0);
    configBar->setSpacing(8);

    _saveButton = new ElaPushButton(QStringLiteral("保存控件"), this);
    _saveButton->setFixedSize(92, 30);
    _saveButton->setBorderRadius(6);
    _saveButton->setToolTip(QStringLiteral("登录账号后保存当前调试布局到该账号（之后修改会自动保存，下次登录自动恢复）；"
                                           "未登录时保存无效，请先登录账号或使用“导出配置”保存为文件"));
    connect(_saveButton, &ElaPushButton::clicked, this, &Ywa_PageDebug::saveControlsButtonClicked);
    configBar->addWidget(_saveButton);

    _exportButton = new ElaPushButton(QStringLiteral("导出配置"), this);
    _exportButton->setFixedSize(92, 30);
    _exportButton->setBorderRadius(6);
    _exportButton->setToolTip(QStringLiteral("把当前调试页面的全部内容导出为 .yb 调试配置文件：标签页 / 控件区里的控件、"
                                             "位置大小、填充、发送命令、按键绑定、回显通道、数据类型与范围、3D 皮肤与通道绑定等"));
    connect(_exportButton, &ElaPushButton::clicked, this, &Ywa_PageDebug::exportDebugConfig);
    configBar->addWidget(_exportButton);

    _importButton = new ElaPushButton(QStringLiteral("导入配置"), this);
    _importButton->setFixedSize(92, 30);
    _importButton->setBorderRadius(6);
    _importButton->setToolTip(QStringLiteral("选择之前导出的 .yb 调试配置文件，把当前调试页面恢复成文件里的布局"));
    connect(_importButton, &ElaPushButton::clicked, this, &Ywa_PageDebug::importDebugConfig);
    configBar->addWidget(_importButton);
    configBar->addStretch(1);
    rootLayout->addLayout(configBar);

    // 主体：左侧控件箱一列，右侧为标签页画布区域（控件拖放区移到底部停靠面板）
    auto* bodyLayout = new QHBoxLayout();
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(10);
    rootLayout->addLayout(bodyLayout, 1);

    bodyLayout->addWidget(createToolbox());
    _rightPanel = new QWidget(this);
    _rightLayout = new QVBoxLayout(_rightPanel);
    _rightLayout->setContentsMargins(0, 0, 0, 0);
    _rightLayout->setSpacing(0);
    bodyLayout->addWidget(_rightPanel, 1);
}

/**
 * @brief 控件箱：一列展示可拖动控件（按控件类型绘制迷你示意图）
 */
QWidget* Ywa_PageDebug::createToolbox()
{
    auto* container = new QWidget(this);
    container->setFixedWidth(158);
    auto* containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(0);

    // 竖向滚动条：控件较少 / 区域够高时不显示，放不下时自动出现，保证所有控件都能滚出来
    auto* scrollArea = new ElaScrollArea(container);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;border:none;}"));

    auto* content = new QWidget(scrollArea);
    content->setStyleSheet(QStringLiteral("background:transparent;"));
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(8);

    auto* title = new ElaText(QStringLiteral("控件箱"), content);
    title->setTextPixelSize(13);
    layout->addWidget(title);
    layout->addWidget(new Ywa_DebugToolItem(QStringLiteral("waveform"), QStringLiteral("波形图"), content));
    layout->addWidget(new Ywa_DebugToolItem(QStringLiteral("button"), QStringLiteral("按键"), content));
    layout->addWidget(new Ywa_DebugToolItem(QStringLiteral("slider"), QStringLiteral("滑动条"), content));
    layout->addWidget(new Ywa_DebugToolItem(QStringLiteral("three"), QStringLiteral("3D 视图"), content));
    // 流媒体控件用于 TCP 客户端 / 服务端 / UDP 调试页（串口 / 蓝牙调试页不显示）
    if (_protocol != Protocol::Serial && _protocol != Protocol::Bluetooth)
    {
        layout->addWidget(new Ywa_DebugToolItem(QStringLiteral("stream"), QStringLiteral("流媒体"), content));
    }
    layout->addStretch(1);

    scrollArea->setWidget(content);
    containerLayout->addWidget(scrollArea);
    return container;
}

/**
 * @brief 构建上部区域：Ela 标签页（可新建 / 关闭，删完为空，拖入控件时自动新建）
 */
void Ywa_PageDebug::initUpperArea()
{
    auto* upper = new QWidget(_rightPanel);
    auto* upperLayout = new QVBoxLayout(upper);
    upperLayout->setContentsMargins(0, 0, 0, 0);
    upperLayout->setSpacing(0);

    _tabWidget = new ElaTabWidget(upper);
    _tabWidget->setTabsClosable(true);
    _tabWidget->setMovable(true);
    // 标签页删完后也接收控件拖放：拖入时自动新建标签页
    _tabWidget->setAcceptDrops(true);
    _tabWidget->installEventFilter(this);
    // 关闭标签由 ElaTabWidget 内部统一处理（removeTab + deleteLater），这里不再重复连接 tabCloseRequested
    // 标签增删 / 切换 / 拖动排序后自动保存调试配置（仅登录账号生效）
    connect(_tabWidget, &QTabWidget::tabCloseRequested, this, [this](int) { scheduleAutoSave(); });
    connect(_tabWidget, &QTabWidget::currentChanged, this, [this](int) { scheduleAutoSave(); });
    if (_tabWidget->tabBar())
    {
        connect(_tabWidget->tabBar(), &QTabBar::tabMoved, this, [this](int, int) { scheduleAutoSave(); });
    }

    auto* addTabButton = new ElaPushButton(QStringLiteral("+ 新建"), _tabWidget);
    addTabButton->setFixedSize(72, 28);
    connect(addTabButton, &ElaPushButton::clicked, this, &Ywa_PageDebug::addNewTab);
    _tabWidget->setCornerWidget(addTabButton, Qt::TopRightCorner);
    upperLayout->addWidget(_tabWidget, 1);

    if (_rightLayout)
    {
        _rightLayout->addWidget(upper, 1);
    }
}

/**
 * @brief 下部区域：控件拖放画布，放入主窗口底部的 ElaDockWidget 停靠面板（默认收起，悬停/点击右下角标签浮出）
 */
void Ywa_PageDebug::initLowerArea()
{
    createControlDock();
}

/**
 * @brief 创建底部与右侧可停靠控件区（ElaDockWidget，标题都只叫“控件区”）
 * @details 两个面板默认显示在调试页底部和右侧；可拖动停靠、拖出成独立窗口，拖回底部 / 右侧自动重新停靠；
 *          离开调试页时自动隐藏，只在调试界面生效。
 */
void Ywa_PageDebug::createControlDock()
{
    _lowerCanvas = new Ywa_DebugCanvas(this);
    _lowerCanvas->setDataEngine(_engine);
    connect(_lowerCanvas, &Ywa_DebugCanvas::sendRequested, this, &Ywa_PageDebug::sendBytes);
    connect(_lowerCanvas, &Ywa_DebugCanvas::fillRequested, this, &Ywa_PageDebug::onFillRequested);
    connect(_lowerCanvas, &Ywa_DebugCanvas::configChanged, this, &Ywa_PageDebug::scheduleAutoSave);
    connect(_lowerCanvas, &Ywa_DebugCanvas::widgetAdded, this, &Ywa_PageDebug::bindStreamWidget);

    _rightCanvas = new Ywa_DebugCanvas(this);
    _rightCanvas->setDataEngine(_engine);
    connect(_rightCanvas, &Ywa_DebugCanvas::sendRequested, this, &Ywa_PageDebug::sendBytes);
    connect(_rightCanvas, &Ywa_DebugCanvas::fillRequested, this, &Ywa_PageDebug::onFillRequested);
    connect(_rightCanvas, &Ywa_DebugCanvas::configChanged, this, &Ywa_PageDebug::scheduleAutoSave);
    connect(_rightCanvas, &Ywa_DebugCanvas::widgetAdded, this, &Ywa_PageDebug::bindStreamWidget);

    const QDockWidget::DockWidgetFeatures dockFeatures = QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable;

    // 隐藏标题栏右侧的浮动 / 关闭按钮（默认隐藏，标题栏只显示“控件区”字样）；
    // 面板仍然支持拖动标题栏停靠 / 拖出为独立窗口（Floatable | Movable 特性保持不变）
    auto hideDockTitleButtons = [](QDockWidget* dock) {
        if (QWidget* titleBar = dock->titleBarWidget())
        {
            const QList<ElaIconButton*> buttons = titleBar->findChildren<ElaIconButton*>();
            for (ElaIconButton* button : buttons)
            {
                button->hide();
            }
        }
    };

    // 底部控件区（默认显示，可拖出为独立窗口，拖回底部 / 左右边缘自动停靠）
    _controlDock = new ElaDockWidget(QStringLiteral("控件区"), this);
    _controlDock->setObjectName(QStringLiteral("YwaDebugBottomDock_%1").arg(static_cast<int>(_protocol)));
    _controlDock->setAllowedAreas(Qt::BottomDockWidgetArea | Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    _controlDock->setFeatures(dockFeatures);
    hideDockTitleButtons(_controlDock);
    _controlDock->setWidget(_lowerCanvas);
    _controlDock->setMinimumHeight(150);

    // 右侧控件区（默认显示，可拖出为独立窗口，拖回右侧 / 底部边缘自动停靠）
    _rightDock = new ElaDockWidget(QStringLiteral("控件区"), this);
    _rightDock->setObjectName(QStringLiteral("YwaDebugRightDock_%1").arg(static_cast<int>(_protocol)));
    _rightDock->setAllowedAreas(Qt::RightDockWidgetArea | Qt::LeftDockWidgetArea | Qt::BottomDockWidgetArea);
    _rightDock->setFeatures(dockFeatures);
    hideDockTitleButtons(_rightDock);
    _rightDock->setWidget(_rightCanvas);
    _rightDock->setMinimumWidth(200);

    if (auto* mainWindow = qobject_cast<QMainWindow*>(window()))
    {
        mainWindow->addDockWidget(Qt::BottomDockWidgetArea, _controlDock);
        mainWindow->addDockWidget(Qt::RightDockWidgetArea, _rightDock);
        mainWindow->resizeDocks({_controlDock}, {190}, Qt::Vertical);
        mainWindow->resizeDocks({_rightDock}, {260}, Qt::Horizontal);
    }
    else
    {
        _controlDock->setFloating(true);
        _rightDock->setFloating(true);
    }
    _controlDock->hide();
    _rightDock->hide();

    // 控件区拖出为独立窗口后，清除主窗口 owner：主窗口最小化/切换页面时浮动控件区保持不变，
    // 只有用户自己关闭或拖回停靠才会收回。
#ifdef Q_OS_WIN
    auto keepFloatingIndependent = [this](ElaDockWidget* dock) {
        if (!dock)
        {
            return;
        }
        connect(dock, &QDockWidget::topLevelChanged, this, [this, dock](bool floating) {
            if (!floating)
            {
                return;
            }
            detachNativeWindowOwner(dock);
            QPointer<ElaDockWidget> safeDock(dock);
            QTimer::singleShot(0, this, [safeDock]() {
                if (safeDock)
                {
                    detachNativeWindowOwner(safeDock);
                }
            });
            QTimer::singleShot(80, this, [safeDock]() {
                if (safeDock)
                {
                    detachNativeWindowOwner(safeDock);
                }
            });
        });
    };
    keepFloatingIndependent(_controlDock);
    keepFloatingIndependent(_rightDock);
#else
    Q_UNUSED(&detachNativeWindowOwner);
#endif
}

void Ywa_PageDebug::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    // 进入调试页：只显示仍停靠的控件区；已拖出的独立控件区窗口保持用户自己的显示/最小化/关闭状态
    if (_controlDock && !_controlDock->isFloating())
    {
        _controlDock->show();
    }
    if (_rightDock && !_rightDock->isFloating())
    {
        _rightDock->show();
    }
    // 首次显示后控件区完成布局，把登录恢复 / 导入时暂存的归一化位置尺寸套用到实际画布大小
    QTimer::singleShot(120, this, &Ywa_PageDebug::applyDeferredGeometry);
}

void Ywa_PageDebug::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    // 离开调试页：只隐藏停靠着的控件区；已拖出的独立窗口继续保留，直到用户自行操作
    if (_controlDock && !_controlDock->isFloating())
    {
        _controlDock->hide();
    }
    if (_rightDock && !_rightDock->isFloating())
    {
        _rightDock->hide();
    }
}

/**
 * @brief 绑定串口通信面板的串口连接：调试页复用已打开的串口（只监听接收、发送时走同一连接）
 */
void Ywa_PageDebug::attachSerialBackend(Ywa_SerialManager* serial)
{
    if (!serial || _protocol != Protocol::Serial || _serial == serial)
    {
        return;
    }
    _serial = serial;
    connect(_serial, &Ywa_SerialManager::dataReceived, this, &Ywa_PageDebug::onDataReceived);
    connect(_serial, &Ywa_SerialManager::portClosed, this, [this]() { stopAllTransfers(); });
}

/**
 * @brief 绑定 TCP 客户端通信面板的连接
 */
void Ywa_PageDebug::attachTcpClientBackend(Ywa_TcpClientManager* client)
{
    if (!client || _protocol != Protocol::TcpClient || _tcpClient == client)
    {
        return;
    }
    _tcpClient = client;
    connect(_tcpClient, &Ywa_TcpClientManager::dataReceived, this, &Ywa_PageDebug::onDataReceived);
    connect(_tcpClient, &Ywa_TcpClientManager::dataReceived, this, &Ywa_PageDebug::streamDataReceived);
    connect(_tcpClient, &Ywa_TcpClientManager::disconnected, this, [this]() { stopAllTransfers(); });
}

/**
 * @brief 绑定 TCP 服务端通信面板的监听连接
 */
void Ywa_PageDebug::attachTcpServerBackend(Ywa_TcpServerManager* server)
{
    if (!server || _protocol != Protocol::TcpServer || _tcpServer == server)
    {
        return;
    }
    _tcpServer = server;
    connect(_tcpServer, &Ywa_TcpServerManager::dataReceived, this, &Ywa_PageDebug::onDataReceived);
    connect(_tcpServer, &Ywa_TcpServerManager::dataReceived, this, &Ywa_PageDebug::streamDataReceived);
    connect(_tcpServer, &Ywa_TcpServerManager::stopped, this, [this]() { stopAllTransfers(); });
}

/**
 * @brief 绑定 UDP 通信面板的连接
 */
void Ywa_PageDebug::attachUdpBackend(Ywa_UdpManager* udp)
{
    if (!udp || _protocol != Protocol::Udp || _udp == udp)
    {
        return;
    }
    _udp = udp;
    connect(_udp, &Ywa_UdpManager::dataReceived, this, &Ywa_PageDebug::onDataReceived);
    connect(_udp, &Ywa_UdpManager::dataReceived, this, &Ywa_PageDebug::streamDataReceived);
    connect(_udp, &Ywa_UdpManager::videoFrameReceived, this, &Ywa_PageDebug::streamDataReceived);
    connect(_udp, &Ywa_UdpManager::closed, this, [this]() { stopAllTransfers(); });
}

/**
 * @brief 绑定蓝牙通信面板的连接：调试页复用同一条蓝牙串口连接
 */
void Ywa_PageDebug::attachBluetoothBackend(Ywa_BluetoothManager* bluetooth)
{
    if (!bluetooth || _protocol != Protocol::Bluetooth || _bluetooth == bluetooth)
    {
        return;
    }
    _bluetooth = bluetooth;
    connect(_bluetooth, &Ywa_BluetoothManager::dataReceived, this, &Ywa_PageDebug::onDataReceived);
    connect(_bluetooth, &Ywa_BluetoothManager::disconnected, this, [this]() { stopAllTransfers(); });
    connect(_bluetooth, &Ywa_BluetoothManager::errorOccurred, this, [this]() { stopAllTransfers(); });
}

/**
 * @brief 给新建的流媒体控件接入调试页接收到的视频字节流（共享 TCP 客户端 / 服务端连接的数据）
 */
void Ywa_PageDebug::bindStreamWidget(Ywa_DebugWidget* widget)
{
    if (!widget || !widget->isStreamWidget())
    {
        return;
    }
    connect(this, &Ywa_PageDebug::streamDataReceived, widget, &Ywa_DebugWidget::appendStreamData,
            Qt::UniqueConnection);
}

/**
 * @brief 查找属于本调试页、被拖出为独立窗口的标签页窗口
 */
QList<ElaCustomTabWidget*> Ywa_PageDebug::detachedTabWindows() const
{
    QList<ElaCustomTabWidget*> result;
    const QWidgetList topLevels = QApplication::topLevelWidgets();
    for (QWidget* top : topLevels)
    {
        auto* custom = qobject_cast<ElaCustomTabWidget*>(top);
        if (!custom)
        {
            continue;
        }
        ElaTabWidget* inner = custom->getCustomTabWidget();
        if (!inner)
        {
            continue;
        }
        for (int i = 0; i < inner->count(); ++i)
        {
            QWidget* page = inner->widget(i);
            if (page && page->property("ywaDebugPage").value<QObject*>() == this)
            {
                result.append(custom);
                break;
            }
        }
    }
    return result;
}

/**
 * @brief 停止所有画布内控件的持续发送（按键松开 / 断开连接）
 */
void Ywa_PageDebug::stopAllTransfers()
{
    if (_tabWidget)
    {
        for (int i = 0; i < _tabWidget->count(); ++i)
        {
            if (auto* canvas = qobject_cast<Ywa_DebugCanvas*>(_tabWidget->widget(i)))
            {
                canvas->stopAllContinuousSend();
            }
        }
    }
    if (_lowerCanvas)
    {
        _lowerCanvas->stopAllContinuousSend();
    }
}

/**
 * @brief 收到对端数据：送入数据引擎解析为多通道数值帧（不再显示原始文本）
 */
void Ywa_PageDebug::onDataReceived(const QByteArray& data)
{
    // 视频帧 / 音频帧是二进制数据，不是调试数值文本：跳过解析，避免共享连接时每帧做大量无用字符串处理
    if (_engine && !YwaMedia::looksLikeVideoData(data))
    {
        _engine->feedData(data);
    }
}

/**
 * @brief 按当前协议把字节发出去
 */
void Ywa_PageDebug::sendBytes(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }

    // 说明：本地回显由按键 / 滑动条控件在发送时按各自的回显通道直接写入数据引擎，
    // 这里只负责把命令字节真正发出去
    switch (_protocol)
    {
    case Protocol::Serial:
        if (_serial && _serial->isOpen())
        {
            _serial->sendData(data);
        }
        break;
    case Protocol::TcpClient:
        if (_tcpClient && _tcpClient->isConnected())
        {
            _tcpClient->sendData(data);
        }
        break;
    case Protocol::TcpServer:
        if (_tcpServer && _tcpServer->clientCount() > 0)
        {
            _tcpServer->sendData(data);
        }
        break;
    case Protocol::Udp:
        if (_udp && _udp->isBound())
        {
            if (isFramedJpegPacket(data))
            {
                // 与实时视频流界面保持同一套 UDP 视频帧分片协议，保证两端互通
                _udp->sendVideoFrame(data);
            }
            else
            {
                _udp->sendData(data);
            }
        }
        break;
    case Protocol::Bluetooth:
        if (_bluetooth && _bluetooth->isConnected())
        {
            _bluetooth->sendData(data);
        }
        break;
    }
}

/**
 * @brief 新建波形 / 控件调试标签页（画布），可选择预置一个波形图
 */
int Ywa_PageDebug::addCanvasTab(const QString& title, bool withDefaultWaveform)
{
    auto* canvas = new Ywa_DebugCanvas(_tabWidget);
    // 标记归属，拖出为独立标签页窗口后仍能按调试页找到并纳入配置保存 / 清空
    canvas->setProperty("ywaDebugPage", QVariant::fromValue<QObject*>(this));
    canvas->setDataEngine(_engine);
    connect(canvas, &Ywa_DebugCanvas::sendRequested, this, &Ywa_PageDebug::sendBytes);
    connect(canvas, &Ywa_DebugCanvas::fillRequested, this, &Ywa_PageDebug::onFillRequested);
    connect(canvas, &Ywa_DebugCanvas::configChanged, this, &Ywa_PageDebug::scheduleAutoSave);
    connect(canvas, &Ywa_DebugCanvas::widgetAdded, this, &Ywa_PageDebug::bindStreamWidget);
    const int index = _tabWidget->addTab(canvas, title);
    scheduleAutoSave();

    if (withDefaultWaveform)
    {
        // 延迟到画布完成布局后再放置默认波形图，保证位置与大小合适
        QTimer::singleShot(0, canvas, [canvas]() {
            Ywa_DebugWidget* widget = canvas->addWidgetByType(QStringLiteral("waveform"), QPoint(24, 20));
            if (!widget)
            {
                return;
            }
            widget->resize(qMax(200, qMin(620, canvas->width() - 48)), qMax(140, qMin(400, canvas->height() - 44)));
            widget->move(qBound(0, 24, qMax(0, canvas->width() - widget->width())),
                         qBound(0, 20, qMax(0, canvas->height() - widget->height())));
        });
    }
    return index;
}

/**
 * @brief 点击“+ 新建”：直接新建一个空标签页（不再选择类型，控件由用户从控件箱拖入）
 */
void Ywa_PageDebug::addNewTab()
{
    const int index = addCanvasTab(QStringLiteral("标签页 %1").arg(_tabWidget->count() + 1), false);
    _tabWidget->setCurrentIndex(index);
}

/**
 * @brief 控件右键“填充”：把控件移动 / 拉伸到占满整个上半部分（当前标签页画布）或下半部分（控件拖放区）
 * @details 控件不在目标区域时先迁移父画布（保留原有数据引擎与信号连接），再铺满目标画布矩形
 */
void Ywa_PageDebug::onFillRequested(Ywa_DebugWidget* widget, int region)
{
    if (!widget)
    {
        return;
    }

    // 标记为“跟随画布铺满”：之后标签页 / 控件区大小变化时继续铺满并保持画面等比例
    widget->setProperty("ywaFillFollowCanvas", true);

    Ywa_DebugCanvas* targetCanvas = nullptr;
    if (region == 0)
    {
        // 中间：优先占满控件当前所在的那个标签页画布（主标签页或拖出的独立标签页都适用）；
        // 控件不在标签页里（比如在底部 / 右侧控件区）时才回到主标签页区域，没有标签页则自动新建
        if (auto* ownerCanvas = qobject_cast<Ywa_DebugCanvas*>(widget->parentWidget());
            ownerCanvas && ownerCanvas != _lowerCanvas && ownerCanvas != _rightCanvas)
        {
            targetCanvas = ownerCanvas;
        }
        else
        {
            if (_tabWidget->count() == 0)
            {
                const int index = addCanvasTab(QStringLiteral("标签页 1"), false);
                _tabWidget->setCurrentIndex(index);
            }
            targetCanvas = qobject_cast<Ywa_DebugCanvas*>(_tabWidget->currentWidget());
        }
    }
    else if (region == 2)
    {
        // 右边：右侧控件区（确保面板可见再铺满）
        if (_rightDock)
        {
            _rightDock->show();
            _rightDock->raise();
        }
        targetCanvas = _rightCanvas;
    }
    else
    {
        // 下边：底部控件区（停靠在主窗口底部，确保面板可见再铺满）
        if (_controlDock)
        {
            _controlDock->show();
            _controlDock->raise();
        }
        targetCanvas = _lowerCanvas;
    }
    if (!targetCanvas)
    {
        return;
    }

    if (widget->parentWidget() != targetCanvas)
    {
        targetCanvas->adoptWidget(widget);
    }
    widget->setGeometry(0, 0, targetCanvas->width(), targetCanvas->height());
    widget->raise();
    targetCanvas->update();
    scheduleAutoSave();
    if (region != 0)
    {
        // 面板刚显示时布局尚未完成，下一拍按最终尺寸再铺满一次（同时铺满后重算位置）
        QPointer<Ywa_DebugWidget> safeWidget(widget);
        QPointer<Ywa_DebugCanvas> safeCanvas(targetCanvas);
        QTimer::singleShot(0, this, [this, safeWidget, safeCanvas]() {
            if (safeWidget && safeCanvas)
            {
                safeWidget->setGeometry(0, 0, safeCanvas->width(), safeCanvas->height());
                scheduleAutoSave();
            }
        });
    }
}

/**
 * @brief 当前焦点是否在文本输入类控件上（此时不触发键盘绑定，避免打字误触）
 */
bool Ywa_PageDebug::isTextInputFocused() const
{
    QWidget* focus = QApplication::focusWidget();
    if (!focus)
    {
        return false;
    }
    return focus->inherits("QLineEdit") || focus->inherits("QAbstractSpinBox")
        || focus->inherits("QPlainTextEdit") || focus->inherits("QTextEdit");
}

/**
 * @brief 全局事件过滤：串口下拉刷新；标签页区域拖放自动新建标签页；键盘按下 / 松开触发绑定按键的控件
 */
bool Ywa_PageDebug::eventFilter(QObject* watched, QEvent* event)
{
    // 浮动控件区每次显示后再次清除原生 owner，避免 Qt 重新显示窗口时把 owner 挂回主窗口
    if ((watched == _controlDock || watched == _rightDock) && event->type() == QEvent::Show)
    {
        auto* dock = static_cast<ElaDockWidget*>(watched);
        if (dock && dock->isFloating())
        {
            detachNativeWindowOwner(dock);
        }
    }

    // 标签页区域接收控件拖放：没有标签页时自动新建一个标签页再放入控件
    if (watched == _tabWidget && _tabWidget)
    {
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove)
        {
            auto* dragEvent = static_cast<QDragMoveEvent*>(event);
            if (dragEvent->mimeData() && dragEvent->mimeData()->hasFormat(QStringLiteral("application/x-ywa-debug-widget")))
            {
                dragEvent->acceptProposedAction();
                return true;
            }
        }
        else if (event->type() == QEvent::Drop)
        {
            auto* dropEvent = static_cast<QDropEvent*>(event);
            const QMimeData* mimeData = dropEvent->mimeData();
            if (mimeData && mimeData->hasFormat(QStringLiteral("application/x-ywa-debug-widget")))
            {
                const QString type = QString::fromUtf8(mimeData->data(QStringLiteral("application/x-ywa-debug-widget")));
                if (_tabWidget->count() == 0)
                {
                    const int index = addCanvasTab(QStringLiteral("标签页 1"), false);
                    _tabWidget->setCurrentIndex(index);
                }
                if (auto* canvas = qobject_cast<Ywa_DebugCanvas*>(_tabWidget->currentWidget()))
                {
                    const QPoint pos = canvas->mapFrom(_tabWidget, dropEvent->position().toPoint());
                    canvas->addWidgetByType(type, pos);
                }
                dropEvent->acceptProposedAction();
                return true;
            }
        }
    }

    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (isVisible() && _tabWidget && QApplication::activeWindow() == window()
            && !isTextInputFocused() && !keyEvent->isAutoRepeat())
        {
            const bool pressed = (event->type() == QEvent::KeyPress);
            const int key = keyEvent->key();
            bool handled = false;

            // Delete 键：快捷删除当前激活（最后点击 / 右键）的调试控件
            if (pressed && key == Qt::Key_Delete)
            {
                if (Ywa_DebugWidget* active = Ywa_DebugWidget::activeWidget())
                {
                    if (active->isVisible() && active->window() == window())
                    {
                        active->deleteLater();
                        return true;
                    }
                }
            }

            // 当前标签页画布与下方控件区里的按键控件都参与键盘绑定
            QList<Ywa_DebugWidget*> buttonWidgets;
            if (auto* canvas = qobject_cast<Ywa_DebugCanvas*>(_tabWidget->currentWidget()))
            {
                buttonWidgets.append(canvas->widgets());
            }
            if (_lowerCanvas)
            {
                buttonWidgets.append(_lowerCanvas->widgets());
            }
            for (Ywa_DebugWidget* widget : buttonWidgets)
            {
                if (widget && widget->widgetType() == Ywa_DebugWidget::Type::Button
                    && key != 0 && widget->boundKey() == key)
                {
                    widget->triggerBoundKey(pressed);
                    handled = true;
                }
            }
            if (handled)
            {
                return true;
            }
        }
    }

    return QWidget::eventFilter(watched, event);
}

// ============================================================================
// 调试配置：保存控件 / 导出配置 / 导入配置 / 登录账号自动保存与恢复
// ============================================================================

QString Ywa_PageDebug::protocolKey() const
{
    switch (_protocol)
    {
    case Protocol::Serial:
        return QStringLiteral("serial");
    case Protocol::TcpClient:
        return QStringLiteral("tcpClient");
    case Protocol::TcpServer:
        return QStringLiteral("tcpServer");
    case Protocol::Udp:
        return QStringLiteral("udp");
    case Protocol::Bluetooth:
        return QStringLiteral("bluetooth");
    }
    return QStringLiteral("serial");
}

/**
 * @brief 构建当前页面完整调试配置（标签页与控件区里的全部控件 / 位置尺寸 / 停靠栏尺寸）
 */
QJsonObject Ywa_PageDebug::buildDebugConfig() const
{
    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kDebugConfigFormat));
    root.insert(QStringLiteral("version"), 2);
    root.insert(QStringLiteral("protocol"), protocolKey());
    root.insert(QStringLiteral("dataFormat"),
                _engine ? static_cast<int>(_engine->format()) : 0);

    auto canvasToJson = [](Ywa_DebugCanvas* canvas) -> QJsonObject {
        QJsonObject out;
        QJsonArray array;
        if (canvas)
        {
            const int canvasWidth = qMax(1, canvas->width());
            const int canvasHeight = qMax(1, canvas->height());
            const QList<Ywa_DebugWidget*> list = canvas->widgets();
            for (Ywa_DebugWidget* widget : list)
            {
                if (!widget)
                {
                    continue;
                }
                QJsonObject widgetJson = widget->saveConfig();
                const QRect geometry = widget->geometry();
                QJsonObject geom;
                geom.insert(QStringLiteral("x"), static_cast<double>(geometry.x()) / canvasWidth);
                geom.insert(QStringLiteral("y"), static_cast<double>(geometry.y()) / canvasHeight);
                geom.insert(QStringLiteral("w"), static_cast<double>(geometry.width()) / canvasWidth);
                geom.insert(QStringLiteral("h"), static_cast<double>(geometry.height()) / canvasHeight);
                geom.insert(QStringLiteral("filled"),
                            geometry.x() <= 0 && geometry.y() <= 0
                                && geometry.width() >= canvasWidth && geometry.height() >= canvasHeight);
                widgetJson.insert(QStringLiteral("geometry"), geom);
                array.append(widgetJson);
            }
        }
        out.insert(QStringLiteral("widgets"), array);
        return out;
    };

    root.insert(QStringLiteral("currentTab"), _tabWidget ? _tabWidget->currentIndex() : 0);
    QJsonArray tabs;
    if (_tabWidget)
    {
        for (int i = 0; i < _tabWidget->count(); ++i)
        {
            QJsonObject tab;
            tab.insert(QStringLiteral("title"), _tabWidget->tabText(i));
            Ywa_DebugCanvas* canvas = qobject_cast<Ywa_DebugCanvas*>(_tabWidget->widget(i));
            tab.insert(QStringLiteral("widgets"), canvasToJson(canvas).value(QStringLiteral("widgets")));
            tabs.append(tab);
        }
    }
    root.insert(QStringLiteral("tabs"), tabs);

    // 拖出为独立窗口的标签页也一并保存（窗口位置尺寸 + 每个标签页里的控件配置、位置与填充）
    QJsonArray floatingWindows;
    const QList<ElaCustomTabWidget*> customWindows = detachedTabWindows();
    for (ElaCustomTabWidget* custom : customWindows)
    {
        if (!custom)
        {
            continue;
        }
        ElaTabWidget* inner = custom ? custom->getCustomTabWidget() : nullptr;
        if (!inner)
        {
            continue;
        }
        QJsonArray winTabs;
        for (int i = 0; i < inner->count(); ++i)
        {
            QWidget* page = inner->widget(i);
            if (!page || page->property("ywaDebugPage").value<QObject*>() != this)
            {
                continue;
            }
            QJsonObject tab;
            tab.insert(QStringLiteral("title"), inner->tabText(i));
            Ywa_DebugCanvas* canvas = qobject_cast<Ywa_DebugCanvas*>(page);
            tab.insert(QStringLiteral("widgets"), canvasToJson(canvas).value(QStringLiteral("widgets")));
            winTabs.append(tab);
        }
        if (winTabs.isEmpty())
        {
            continue;
        }
        QJsonObject windowObject;
        const QRect geometry = custom->geometry();
        QJsonObject geometryObject;
        geometryObject.insert(QStringLiteral("x"), geometry.x());
        geometryObject.insert(QStringLiteral("y"), geometry.y());
        geometryObject.insert(QStringLiteral("w"), geometry.width());
        geometryObject.insert(QStringLiteral("h"), geometry.height());
        windowObject.insert(QStringLiteral("geometry"), geometryObject);
        windowObject.insert(QStringLiteral("tabs"), winTabs);
        floatingWindows.append(windowObject);
    }
    root.insert(QStringLiteral("floatingWindows"), floatingWindows);

    root.insert(QStringLiteral("bottom"), canvasToJson(_lowerCanvas));
    root.insert(QStringLiteral("right"), canvasToJson(_rightCanvas));
    if (_controlDock && !_controlDock->isFloating() && _controlDock->height() > 0)
    {
        root.insert(QStringLiteral("bottomDockHeight"), _controlDock->height());
    }
    if (_rightDock && !_rightDock->isFloating() && _rightDock->width() > 0)
    {
        root.insert(QStringLiteral("rightDockWidth"), _rightDock->width());
    }
    return root;
}

/**
 * @brief 清空当前调试区全部内容（标签页画布、底部控件区、右侧控件区）
 */
void Ywa_PageDebug::clearAllDebugContent()
{
    const bool previousSuppress = _suppressAutoSave;
    _suppressAutoSave = true;

    // 拖出的独立标签页窗口：把内部画布标记回主标签页后销毁窗口，再由下面的清空逻辑统一删除
    const QList<ElaCustomTabWidget*> floatingTabs = detachedTabWindows();
    for (ElaCustomTabWidget* custom : floatingTabs)
    {
        ElaTabWidget* inner = custom ? custom->getCustomTabWidget() : nullptr;
        if (inner)
        {
            for (int i = 0; i < inner->count(); ++i)
            {
                QWidget* page = inner->widget(i);
                if (!page)
                {
                    continue;
                }
                page->setProperty("ElaOriginTabWidget", QVariant::fromValue<ElaTabWidget*>(_tabWidget));
                page->setProperty("TabText", inner->tabText(i));
                page->setProperty("TabIcon", inner->tabIcon(i));
            }
        }
        if (custom)
        {
            custom->hide();
            delete custom;
        }
    }

    if (_tabWidget)
    {
        while (_tabWidget->count() > 0)
        {
            QWidget* page = _tabWidget->widget(0);
            _tabWidget->removeTab(0);
            delete page;
        }
    }
    if (_lowerCanvas)
    {
        _lowerCanvas->clearWidgets();
    }
    if (_rightCanvas)
    {
        _rightCanvas->clearWidgets();
    }
    _suppressAutoSave = previousSuppress;
}

/**
 * @brief 用配置替换当前调试区内容（导入文件 / 登录账号恢复共用）
 */
void Ywa_PageDebug::applyDebugConfig(const QJsonObject& config)
{
    if (config.isEmpty())
    {
        return;
    }
    const bool previousSuppress = _suppressAutoSave;
    _suppressAutoSave = true;

    clearAllDebugContent();

    // 数据格式保存在配置中，但界面不再显示控制项（默认 FireWater 文本）
    if (_engine && config.contains(QStringLiteral("dataFormat")))
    {
        const int formatValue = config.value(QStringLiteral("dataFormat")).toInt(0);
        _engine->setFormat(formatValue == static_cast<int>(Ywa_DebugDataEngine::Format::KeyValue)
                               ? Ywa_DebugDataEngine::Format::KeyValue
                               : Ywa_DebugDataEngine::Format::FireWater);
    }

    auto restoreWidgets = [this](Ywa_DebugCanvas* canvas, const QJsonArray& array) {
        if (!canvas)
        {
            return;
        }
        for (const QJsonValue& value : array)
        {
            const QJsonObject object = value.toObject();
            const QString type = object.value(QStringLiteral("type")).toString();
            if (type.isEmpty())
            {
                continue;
            }
            // 流媒体控件不出现在串口 / 蓝牙调试页，导入配置时跳过
            if (type == QLatin1String("stream")
                && (_protocol == Protocol::Serial || _protocol == Protocol::Bluetooth))
            {
                continue;
            }
            Ywa_DebugWidget* widget = canvas->addWidgetByType(type, QPoint(60, 60));
            if (!widget)
            {
                continue;
            }
            widget->loadConfig(object);
            const QJsonObject geometry = object.value(QStringLiteral("geometry")).toObject();
            const bool filled = geometry.value(QStringLiteral("filled")).toBool(false);
            widget->setProperty("ywaFillFollowCanvas", filled);
            const QRectF norm(geometry.value(QStringLiteral("x")).toDouble(0.0),
                              geometry.value(QStringLiteral("y")).toDouble(0.0),
                              geometry.value(QStringLiteral("w")).toDouble(0.1),
                              geometry.value(QStringLiteral("h")).toDouble(0.1));
            if (canvas->isVisible() && canvas->width() > 0 && canvas->height() > 0)
            {
                applyNormalizedGeometry(widget, canvas, norm);
            }
            else
            {
                // 画布尚未显示（如登录恢复时页面隐藏）：先记录归一化位置，显示后按实际画布大小套用
                widget->setProperty(kNormGeometryProperty, norm);
            }
            widget->show();
            widget->raise();
        }
    };

    if (_tabWidget)
    {
        const QJsonArray tabs = config.value(QStringLiteral("tabs")).toArray();
        for (int i = 0; i < tabs.size(); ++i)
        {
            const QJsonObject tab = tabs.at(i).toObject();
            QString title = tab.value(QStringLiteral("title")).toString().trimmed();
            if (title.isEmpty())
            {
                title = QStringLiteral("标签页 %1").arg(i + 1);
            }
            const int index = addCanvasTab(title, false);
            Ywa_DebugCanvas* canvas = qobject_cast<Ywa_DebugCanvas*>(_tabWidget->widget(index));
            restoreWidgets(canvas, tab.value(QStringLiteral("widgets")).toArray());
        }
        if (_tabWidget->count() > 0)
        {
            const int current = qBound(0, config.value(QStringLiteral("currentTab")).toInt(0), _tabWidget->count() - 1);
            _tabWidget->setCurrentIndex(current);
        }
    }

    // 恢复导出 / 保存时拖出的独立标签页窗口（窗口位置尺寸 + 内部标签页及控件）
    const QJsonArray floatingWindows = config.value(QStringLiteral("floatingWindows")).toArray();
    for (const QJsonValue& windowValue : floatingWindows)
    {
        const QJsonObject windowObject = windowValue.toObject();
        const QJsonArray windowTabs = windowObject.value(QStringLiteral("tabs")).toArray();
        if (windowTabs.isEmpty() || !_tabWidget)
        {
            continue;
        }
        ElaCustomTabWidget* custom = nullptr;
        for (int i = 0; i < windowTabs.size(); ++i)
        {
            const QJsonObject tab = windowTabs.at(i).toObject();
            QString title = tab.value(QStringLiteral("title")).toString().trimmed();
            if (title.isEmpty())
            {
                title = QStringLiteral("标签页 %1").arg(i + 1);
            }
            const int index = addCanvasTab(title, false);
            Ywa_DebugCanvas* canvas = qobject_cast<Ywa_DebugCanvas*>(_tabWidget->widget(index));
            if (!canvas)
            {
                continue;
            }
            _tabWidget->removeTab(index);
            if (!custom)
            {
                custom = new ElaCustomTabWidget(nullptr);
            }
            canvas->setProperty("ElaOriginTabWidget", QVariant::fromValue<ElaTabWidget*>(_tabWidget));
            canvas->setProperty("TabText", title);
            canvas->setProperty("TabIcon", QIcon());
            canvas->setProperty("CurrentCustomBar",
                                QVariant::fromValue<ElaTabBar*>(custom->getCustomTabBar()));
            custom->addTab(canvas, QIcon(), title);
            restoreWidgets(canvas, tab.value(QStringLiteral("widgets")).toArray());
        }
        if (custom)
        {
            const QJsonObject geomObj = windowObject.value(QStringLiteral("geometry")).toObject();
            const int width = geomObj.value(QStringLiteral("w")).toInt(0);
            const int height = geomObj.value(QStringLiteral("h")).toInt(0);
            if (width >= 320 && height >= 240)
            {
                custom->resize(width, height);
            }
            else
            {
                custom->resize(700, 500);
            }
            if (geomObj.contains(QStringLiteral("x")) && geomObj.contains(QStringLiteral("y")))
            {
                custom->move(geomObj.value(QStringLiteral("x")).toInt(0),
                             geomObj.value(QStringLiteral("y")).toInt(0));
            }
            custom->show();
        }
    }
    if (!floatingWindows.isEmpty())
    {
        // 独立窗口刚显示完成布局后，把暂存的控件归一化位置尺寸套用到实际画布大小
        QTimer::singleShot(0, this, &Ywa_PageDebug::applyDeferredGeometry);
        QTimer::singleShot(120, this, &Ywa_PageDebug::applyDeferredGeometry);
    }
    restoreWidgets(_lowerCanvas, config.value(QStringLiteral("bottom")).toObject().value(QStringLiteral("widgets")).toArray());
    restoreWidgets(_rightCanvas, config.value(QStringLiteral("right")).toObject().value(QStringLiteral("widgets")).toArray());

    // 停靠的控件区尺寸也一并恢复（浮动窗口尺寸由用户手动拖动，不强制改）
    if (auto* mainWindow = qobject_cast<QMainWindow*>(window()))
    {
        const int bottomHeight = config.value(QStringLiteral("bottomDockHeight")).toInt(0);
        if (bottomHeight > 0 && _controlDock && !_controlDock->isFloating())
        {
            QTimer::singleShot(60, this, [this, mainWindow, bottomHeight]() {
                if (_controlDock && !_controlDock->isFloating())
                {
                    mainWindow->resizeDocks({_controlDock}, {bottomHeight}, Qt::Vertical);
                }
            });
        }
        const int rightWidth = config.value(QStringLiteral("rightDockWidth")).toInt(0);
        if (rightWidth > 0 && _rightDock && !_rightDock->isFloating())
        {
            QTimer::singleShot(60, this, [this, mainWindow, rightWidth]() {
                if (_rightDock && !_rightDock->isFloating())
                {
                    mainWindow->resizeDocks({_rightDock}, {rightWidth}, Qt::Horizontal);
                }
            });
        }
    }

    _suppressAutoSave = previousSuppress;
    scheduleAutoSave();
}

/**
 * @brief 登录账号后恢复该账号保存过的本页调试配置；未登录时不恢复（下次启动为空）
 */
void Ywa_PageDebug::restoreAccountConfigIfNeeded()
{
    Ywa_UserManager* manager = Ywa_UserManager::instance();
    if (!manager->isLoggedIn())
    {
        return;
    }
    const QString username = manager->currentUsername();
    if (username.isEmpty() || username == _loadedAccount)
    {
        return;
    }
    _loadedAccount = username;
    const QJsonObject saved = loadAccountDebugConfig(username, protocolKey());
    if (!saved.isEmpty())
    {
        _suppressAutoSave = true;
        applyDebugConfig(saved);
        _suppressAutoSave = false;
    }
    else
    {
        // 该账号还没有保存过本页配置：保留当前内容并立即保存到该账号
        saveToAccount(false);
    }
}

/**
 * @brief 登录状态变化：登录后恢复该账号配置；退出登录清空调试区（避免串号 / 未登录状态残留）
 */
void Ywa_PageDebug::onLoginStateChanged()
{
    Ywa_UserManager* manager = Ywa_UserManager::instance();
    if (manager->isLoggedIn())
    {
        restoreAccountConfigIfNeeded();
        return;
    }
    _loadedAccount.clear();
    if (_autoSaveTimer)
    {
        _autoSaveTimer->stop();
    }
    _suppressAutoSave = true;
    clearAllDebugContent();
    _suppressAutoSave = false;
}

/**
 * @brief 调试布局 / 控件配置变化后防抖自动保存到当前登录账号（未登录不保存）
 */
void Ywa_PageDebug::scheduleAutoSave()
{
    if (_suppressAutoSave || !_autoSaveTimer)
    {
        return;
    }
    if (!Ywa_UserManager::instance()->isLoggedIn())
    {
        return;
    }
    _autoSaveTimer->start();
}

/**
 * @brief 保存当前页面调试配置到登录账号（notify=true 时弹出成功 / 失败提示）
 */
void Ywa_PageDebug::saveToAccount(bool notify)
{
    if (_suppressAutoSave)
    {
        return;
    }
    Ywa_UserManager* manager = Ywa_UserManager::instance();
    if (!manager->isLoggedIn())
    {
        if (notify)
        {
            ElaMessageBar::warning(
                ElaMessageBarType::TopRight, QStringLiteral("保存无效：未登录账号"),
                QStringLiteral("请先登录账号（登录后自动保存到该账号），或使用“导出配置”保存为文件；未登录时下次打开软件会清空调试区"),
                4800, this);
        }
        return;
    }
    const QString username = manager->currentUsername();
    if (username.isEmpty())
    {
        return;
    }
    const bool ok = saveAccountDebugConfig(username, protocolKey(), buildDebugConfig());
    if (!notify)
    {
        return;
    }
    if (ok)
    {
        ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("已保存控件"),
                               QStringLiteral("已保存到账号「%1」，之后修改会自动保存，下次登录自动恢复").arg(username),
                               2800, this);
    }
    else
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("保存失败"),
                               QStringLiteral("无法写入调试配置文件：%1")
                                   .arg(QDir::toNativeSeparators(debugLayoutsFilePath())),
                               3400, this);
    }
}

/**
 * @brief “保存控件”按钮：登录账号时立即保存；未登录时提示保存无效并引导登录或导出配置
 */
void Ywa_PageDebug::saveControlsButtonClicked()
{
    saveToAccount(true);
}

/**
 * @brief 导出调试配置到用户自选文件（.yb 专属加密格式，仅本软件可导入解码）
 */
void Ywa_PageDebug::exportDebugConfig()
{
    QString defaultName = QStringLiteral("%1调试配置-%2.yb")
                              .arg(protocolDisplayName(protocolKey()),
                                   QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    const QString startDir = Ywa_ConfigManager::instance()->appDir();
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出调试配置"), QDir(startDir).filePath(defaultName),
        QStringLiteral("YWA 调试配置文件 (*.yb)"));
    if (path.isEmpty())
    {
        return;
    }
    if (QFileInfo(path).suffix().compare(QStringLiteral("yb"), Qt::CaseInsensitive) != 0)
    {
        path += QStringLiteral(".yb");
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("导出失败"),
                               QStringLiteral("无法写入文件：%1").arg(QDir::toNativeSeparators(path)), 3200, this);
        return;
    }
    // 配置 JSON 先编码为专属 .yb 内容（魔数 + 长度 + RC4 加密），只能由本软件识别解码
    const QByteArray encoded = encodeDebugConfig(
        QJsonDocument(buildDebugConfig()).toJson(QJsonDocument::Compact));
    file.write(encoded);
    if (!file.commit())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("导出失败"),
                               QStringLiteral("保存文件失败：%1").arg(QDir::toNativeSeparators(path)), 3200, this);
        return;
    }
    // 已登录时同步保存到账号
    if (Ywa_UserManager::instance()->isLoggedIn())
    {
        saveToAccount(false);
    }
    ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("已导出调试配置"),
                           QStringLiteral("已保存为 .yb 文件：%1（下次用“导入配置”恢复）")
                               .arg(QDir::toNativeSeparators(path)),
                           3200, this);
}

/**
 * @brief 导入本软件导出的 .yb 调试配置文件并确认替换当前调试区
 */
void Ywa_PageDebug::importDebugConfig()
{
    const QString startDir = Ywa_ConfigManager::instance()->appDir();
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入调试配置"), startDir,
        QStringLiteral("YWA 调试配置文件 (*.yb)"));
    if (path.isEmpty())
    {
        return;
    }
    if (QFileInfo(path).suffix().compare(QStringLiteral("yb"), Qt::CaseInsensitive) != 0)
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("导入失败"),
                               QStringLiteral("只能导入本软件导出的 .yb 调试配置文件"), 3200, this);
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("导入失败"),
                               QStringLiteral("无法读取文件：%1").arg(QDir::toNativeSeparators(path)), 3200, this);
        return;
    }
    const QByteArray raw = file.readAll();
    file.close();
    QByteArray jsonBytes;
    QString decodeError;
    if (!decodeDebugConfig(raw, jsonBytes, &decodeError))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("导入失败"),
                               decodeError.isEmpty()
                                   ? QStringLiteral("这不是有效的 .yb 调试配置文件")
                                   : decodeError.left(220),
                               3400, this);
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(jsonBytes);
    if (!document.isObject()
        || document.object().value(QStringLiteral("format")).toString() != QLatin1String(kDebugConfigFormat))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("导入失败"),
                               QStringLiteral("这不是有效的 .yb 调试配置文件"), 3200, this);
        return;
    }
    const QJsonObject config = document.object();
    const QString fileProtocol = protocolDisplayName(config.value(QStringLiteral("protocol")).toString());

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("导入并替换"));
    auto* content = new QWidget(dialog);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(18, 18, 18, 12);
    layout->setSpacing(12);

    auto* title = new ElaText(QStringLiteral("导入调试配置"), content);
    title->setTextPixelSize(16);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);

    auto* desc = new ElaText(
        QStringLiteral("将用该 .yb 文件（%1）替换当前调试页面的全部内容：标签页与控件区里的控件、位置大小、填充、"
                       "发送命令、按键绑定、回显通道、3D 皮肤等。\n当前未导出 / 未登录保存的布局会被替换。")
            .arg(fileProtocol),
        content);
    desc->setTextPixelSize(13);
    desc->setWordWrap(true);
    desc->setAlignment(Qt::AlignCenter);
    layout->addWidget(desc);
    layout->addStretch(1);

    dialog->setCentralWidget(content);
    dialog->resize(460, 250);
    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, dialog, config]() {
        dialog->close();
        applyDebugConfig(config);
        ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("调试配置已导入"),
                               QStringLiteral("已恢复文件中的标签页、控件区布局与全部控件设置"), 2800, this);
    });
    dialog->show();
}

/**
 * @brief 把恢复时暂存的归一化位置尺寸按当前画布大小套用（页面显示后调用一次）
 */
void Ywa_PageDebug::applyDeferredGeometry()
{
    const bool previousSuppress = _suppressAutoSave;
    _suppressAutoSave = true;
    auto applyCanvas = [](Ywa_DebugCanvas* canvas) {
        if (!canvas || canvas->width() <= 0 || canvas->height() <= 0)
        {
            return;
        }
        const QList<Ywa_DebugWidget*> list = canvas->widgets();
        for (Ywa_DebugWidget* widget : list)
        {
            if (!widget)
            {
                continue;
            }
            const QVariant value = widget->property(kNormGeometryProperty);
            if (!value.isValid())
            {
                continue;
            }
            applyNormalizedGeometry(widget, canvas, value.toRectF());
            widget->setProperty(kNormGeometryProperty, QVariant());
        }
    };
    applyCanvas(_lowerCanvas);
    applyCanvas(_rightCanvas);
    if (_tabWidget)
    {
        for (int i = 0; i < _tabWidget->count(); ++i)
        {
            applyCanvas(qobject_cast<Ywa_DebugCanvas*>(_tabWidget->widget(i)));
        }
    }
    // 拖出的独立标签页窗口里的画布也一并套用暂存位置尺寸
    const QList<ElaCustomTabWidget*> customWindows = detachedTabWindows();
    for (ElaCustomTabWidget* custom : customWindows)
    {
        ElaTabWidget* inner = custom ? custom->getCustomTabWidget() : nullptr;
        if (!inner)
        {
            continue;
        }
        for (int i = 0; i < inner->count(); ++i)
        {
            applyCanvas(qobject_cast<Ywa_DebugCanvas*>(inner->widget(i)));
        }
    }
    _suppressAutoSave = previousSuppress;
    scheduleAutoSave();
}
