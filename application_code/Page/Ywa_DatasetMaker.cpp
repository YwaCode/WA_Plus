#include "Ywa_DatasetMaker.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHash>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStyle>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "ElaComboBox.h"
#include "ElaContentDialog.h"
#include "ElaDef.h"
#include "ElaLineEdit.h"
#include "ElaMenu.h"
#include "ElaMessageBar.h"
#include "ElaProgressBar.h"
#include "ElaPushButton.h"
#include "ElaSpinBox.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaTreeView.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_DatasetCrypto.h"
#include "Ywa_ExternalVision.h"

namespace
{
constexpr int kControlHeight = 32;
constexpr int kMessageDisplayMsec = 2400;

bool isImageFile(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg")
        || suffix == QLatin1String("png") || suffix == QLatin1String("bmp")
        || suffix == QLatin1String("webp") || suffix == QLatin1String("tif")
        || suffix == QLatin1String("tiff");
}

bool isVideoFile(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("mp4") || suffix == QLatin1String("avi")
        || suffix == QLatin1String("mov") || suffix == QLatin1String("mkv")
        || suffix == QLatin1String("wmv") || suffix == QLatin1String("flv")
        || suffix == QLatin1String("webm") || suffix == QLatin1String("m4v")
        || suffix == QLatin1String("mpg") || suffix == QLatin1String("mpeg")
        || suffix == QLatin1String("ts") || suffix == QLatin1String("mts")
        || suffix == QLatin1String("m2ts") || suffix == QLatin1String("3gp");
}

QColor classColorFor(int classId)
{
    static const QColor colors[] = {
        QColor(0xff, 0x5a, 0x5a), QColor(0x36, 0xc8, 0x6a), QColor(0x4e, 0x9b, 0xff),
        QColor(0xff, 0xb8, 0x4d), QColor(0xb4, 0x7e, 0xff), QColor(0x36, 0xd1, 0xdc),
        QColor(0xff, 0x7a, 0xc8), QColor(0xa0, 0xd9, 0x11)
    };
    const int count = static_cast<int>(sizeof(colors) / sizeof(colors[0]));
    return colors[(classId >= 0 ? classId : 0) % count];
}

// 辅助标注：路径统一为干净的正斜杠路径作为记录键
QString normalizedPathKey(const QString& path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

// 标注文件内容 hash（空文件 / 不存在返回空字符串），用于区分“人工标注”与“人工未改动的辅助标注”
QString labelContentHash(const QString& labelPath)
{
    QFile file(labelPath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
    {
        return QString();
    }
    const QByteArray content = file.readAll().trimmed();
    file.close();
    if (content.isEmpty())
    {
        return QString();
    }
    return QString::fromLatin1(QCryptographicHash::hash(content, QCryptographicHash::Md5).toHex());
}

// 辅助标注记录（visionDir/assist_labels.json）：图片路径 -> 上次辅助标注写入的标注内容 hash
// 值为空字符串表示：曾由辅助标注写入、但被人工清空，之后不再自动标注该图片
QHash<QString, QString> loadAssistManifest(const QString& path)
{
    QHash<QString, QString> manifest;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return manifest;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isObject())
    {
        return manifest;
    }
    const QJsonObject object = document.object();
    for (auto it = object.constBegin(); it != object.constEnd(); ++it)
    {
        manifest.insert(it.key(), it.value().toString());
    }
    return manifest;
}

void saveAssistManifest(const QString& path, const QHash<QString, QString>& manifest)
{
    QJsonObject object;
    for (auto it = manifest.constBegin(); it != manifest.constEnd(); ++it)
    {
        object.insert(it.key(), it.value());
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
        file.close();
    }
}
} // namespace

// ============================================================================
// Ywa_AnnotationCanvas
// ============================================================================

Ywa_AnnotationCanvas::Ywa_AnnotationCanvas(QWidget* parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumHeight(300);
    setToolTip(QStringLiteral("滚轮缩放 · 中键拖动或 Alt+左键拖动平移 · 左键拖动画框 / 拖动已有框移动 / 拖动白色手柄改变大小 · 右键框改类别或删除 · Delete 删除选中"));
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { update(); });
}

void Ywa_AnnotationCanvas::setClasses(const QStringList& classNames)
{
    _classes = classNames;
    update();
}

void Ywa_AnnotationCanvas::setCurrentClassId(int classId)
{
    _currentClass = classId;
}

void Ywa_AnnotationCanvas::setImage(const QImage& image, const QString& imageName)
{
    _image = image;
    _imageName = imageName;
    _selected = -1;
    _drawing = false;
    _moving = false;
    _moveChanged = false;
    _resizing = false;
    _resizeHandle = HandleNone;
    _resizeChanged = false;
    _panning = false;
    _zoom = 1.0;
    _pan = QPointF();
    unsetCursor();
    update();
}

void Ywa_AnnotationCanvas::setAnnotations(const QVector<Box>& boxes)
{
    _boxes = boxes;
    _selected = -1;
    _drawing = false;
    _moving = false;
    _moveChanged = false;
    _resizing = false;
    _resizeHandle = HandleNone;
    _resizeChanged = false;
    update();
}

void Ywa_AnnotationCanvas::removeSelected()
{
    if (_selected < 0 || _selected >= _boxes.size())
    {
        return;
    }
    _boxes.removeAt(_selected);
    _selected = -1;
    update();
    Q_EMIT annotationsChanged();
}

void Ywa_AnnotationCanvas::clearAnnotations()
{
    if (_boxes.isEmpty())
    {
        return;
    }
    _boxes.clear();
    _selected = -1;
    update();
    Q_EMIT annotationsChanged();
}

QRectF Ywa_AnnotationCanvas::baseImageRect() const
{
    const QRectF area = QRectF(rect()).adjusted(8.0, 8.0, -8.0, -8.0);
    if (_image.isNull() || area.width() <= 0.0 || area.height() <= 0.0)
    {
        return area;
    }
    const double iw = static_cast<double>(_image.width());
    const double ih = static_cast<double>(_image.height());
    const double scale = qMin(area.width() / iw, area.height() / ih);
    const double dw = iw * scale;
    const double dh = ih * scale;
    return QRectF(area.center().x() - dw / 2.0, area.center().y() - dh / 2.0, dw, dh);
}

QRectF Ywa_AnnotationCanvas::imageRect() const
{
    const QRectF base = baseImageRect();
    if (_image.isNull() || base.width() <= 0.0 || base.height() <= 0.0)
    {
        return base;
    }
    const double w = base.width() * _zoom;
    const double h = base.height() * _zoom;
    const QPointF center = base.center() + _pan;
    return QRectF(center.x() - w / 2.0, center.y() - h / 2.0, w, h);
}

void Ywa_AnnotationCanvas::clampPan()
{
    if (_image.isNull())
    {
        _pan = QPointF();
        return;
    }
    const QRectF base = baseImageRect();
    const QRectF area = QRectF(rect()).adjusted(8.0, 8.0, -8.0, -8.0);
    const double w = base.width() * _zoom;
    const double h = base.height() * _zoom;
    const double maxX = qMax(0.0, (w - area.width()) / 2.0);
    const double maxY = qMax(0.0, (h - area.height()) / 2.0);
    _pan.setX(qBound(-maxX, _pan.x(), maxX));
    _pan.setY(qBound(-maxY, _pan.y(), maxY));
}

void Ywa_AnnotationCanvas::resetView()
{
    _zoom = 1.0;
    _pan = QPointF();
    update();
}

QRectF Ywa_AnnotationCanvas::normToPixel(const QRectF& norm) const
{
    const QRectF area = imageRect();
    return QRectF(area.left() + norm.x() * area.width(), area.top() + norm.y() * area.height(),
                  norm.width() * area.width(), norm.height() * area.height());
}

QRectF Ywa_AnnotationCanvas::pixelToNorm(const QRectF& pixels) const
{
    const QRectF area = imageRect();
    if (area.width() <= 0.0 || area.height() <= 0.0)
    {
        return QRectF();
    }
    const QRectF clipped = pixels.intersected(area);
    return QRectF((clipped.left() - area.left()) / area.width(),
                  (clipped.top() - area.top()) / area.height(),
                  clipped.width() / area.width(), clipped.height() / area.height());
}

int Ywa_AnnotationCanvas::boxAt(const QPointF& pos) const
{
    for (int i = _boxes.size() - 1; i >= 0; --i)
    {
        const QRectF boxRect = normToPixel(_boxes.at(i).norm).adjusted(-2.0, -2.0, 2.0, 2.0);
        if (boxRect.contains(pos))
        {
            return i;
        }
    }
    return -1;
}

/**
 * @brief 8 个缩放手柄在控件像素坐标中的位置（四角 + 四边中点）
 */
QPointF Ywa_AnnotationCanvas::handlePoint(const QRectF& pixelRect, int handle) const
{
    switch (handle)
    {
    case HandleTopLeft:
        return pixelRect.topLeft();
    case HandleTop:
        return QPointF(pixelRect.center().x(), pixelRect.top());
    case HandleTopRight:
        return pixelRect.topRight();
    case HandleRight:
        return QPointF(pixelRect.right(), pixelRect.center().y());
    case HandleBottomRight:
        return pixelRect.bottomRight();
    case HandleBottom:
        return QPointF(pixelRect.center().x(), pixelRect.bottom());
    case HandleBottomLeft:
        return pixelRect.bottomLeft();
    case HandleLeft:
        return QPointF(pixelRect.left(), pixelRect.center().y());
    default:
        return QPointF();
    }
}

/**
 * @brief 判断鼠标位置是否落在某个标注框的缩放手柄上（命中范围随手柄大小放宽，小框自动收窄避免挡住移动操作）
 */
int Ywa_AnnotationCanvas::handleAt(int boxIndex, const QPointF& pos) const
{
    if (boxIndex < 0 || boxIndex >= _boxes.size())
    {
        return HandleNone;
    }
    const QRectF r = normToPixel(_boxes.at(boxIndex).norm);
    const double shortSide = qMin(r.width(), r.height());
    const double tolerance = qBound(5.0, shortSide * 0.3, 9.0);
    int best = HandleNone;
    double bestDist = tolerance + 0.0001;
    for (int h = HandleTopLeft; h <= HandleLeft; ++h)
    {
        const QPointF pt = handlePoint(r, h);
        const double dist = qMax(qAbs(pos.x() - pt.x()), qAbs(pos.y() - pt.y()));
        if (dist <= tolerance && dist < bestDist)
        {
            bestDist = dist;
            best = h;
        }
    }
    return best;
}

Qt::CursorShape Ywa_AnnotationCanvas::cursorForHandle(int handle) const
{
    switch (handle)
    {
    case HandleTopLeft:
    case HandleBottomRight:
        return Qt::SizeFDiagCursor;
    case HandleTopRight:
    case HandleBottomLeft:
        return Qt::SizeBDiagCursor;
    case HandleTop:
    case HandleBottom:
        return Qt::SizeVerCursor;
    case HandleLeft:
    case HandleRight:
        return Qt::SizeHorCursor;
    default:
        return Qt::ArrowCursor;
    }
}

/**
 * @brief 按鼠标位移缩放当前选中的标注框：被拖动的边 / 角跟随鼠标，对边（角）保持不动，限制在图片范围内并保留最小尺寸
 */
void Ywa_AnnotationCanvas::applyResize(const QPointF& pos)
{
    if (!_resizing || _selected < 0 || _selected >= _boxes.size())
    {
        return;
    }
    const QRectF imgRect = imageRect();
    if (imgRect.width() <= 0.0 || imgRect.height() <= 0.0)
    {
        return;
    }
    const double dx = (pos.x() - _resizeStartPos.x()) / imgRect.width();
    const double dy = (pos.y() - _resizeStartPos.y()) / imgRect.height();
    const double minW = qMax(3.0 / imgRect.width(), 0.002);
    const double minH = qMax(3.0 / imgRect.height(), 0.002);

    double left = _resizeStartNorm.left();
    double top = _resizeStartNorm.top();
    double right = _resizeStartNorm.right();
    double bottom = _resizeStartNorm.bottom();

    const bool moveLeft = (_resizeHandle == HandleTopLeft || _resizeHandle == HandleLeft
                           || _resizeHandle == HandleBottomLeft);
    const bool moveRight = (_resizeHandle == HandleTopRight || _resizeHandle == HandleRight
                            || _resizeHandle == HandleBottomRight);
    const bool moveTop = (_resizeHandle == HandleTopLeft || _resizeHandle == HandleTop
                          || _resizeHandle == HandleTopRight);
    const bool moveBottom = (_resizeHandle == HandleBottomLeft || _resizeHandle == HandleBottom
                             || _resizeHandle == HandleBottomRight);

    if (moveLeft)
    {
        left = qMax(0.0, qMin(_resizeStartNorm.left() + dx, qMax(0.0, right - minW)));
    }
    if (moveRight)
    {
        right = qMin(1.0, qMax(left + minW, _resizeStartNorm.right() + dx));
    }
    if (moveTop)
    {
        top = qMax(0.0, qMin(_resizeStartNorm.top() + dy, qMax(0.0, bottom - minH)));
    }
    if (moveBottom)
    {
        bottom = qMin(1.0, qMax(top + minH, _resizeStartNorm.bottom() + dy));
    }

    const QRectF norm(left, top, right - left, bottom - top);
    if (norm != _boxes.at(_selected).norm)
    {
        _boxes[_selected].norm = norm;
        _resizeChanged = true;
        update();
    }
}

/**
 * @brief 无按键移动鼠标时更新光标：手柄处显示对应的缩放光标，框内显示移动光标（方便用户知道哪里能拖）
 */
void Ywa_AnnotationCanvas::updateHoverCursor(const QPointF& pos)
{
    if (_image.isNull() || _panning)
    {
        unsetCursor();
        return;
    }
    if (_selected >= 0)
    {
        const int handle = handleAt(_selected, pos);
        if (handle != HandleNone)
        {
            setCursor(cursorForHandle(handle));
            return;
        }
    }
    const int hit = boxAt(pos);
    if (hit >= 0)
    {
        const int handle = handleAt(hit, pos);
        setCursor(handle != HandleNone ? cursorForHandle(handle) : Qt::SizeAllCursor);
        return;
    }
    unsetCursor();
}

void Ywa_AnnotationCanvas::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);

    const QRectF area = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    painter.setPen(QPen(ElaThemeColor(themeMode, BasicBorder), 1.0));
    painter.setBrush(ElaThemeColor(themeMode, BasicBase));
    painter.drawRoundedRect(area, 6.0, 6.0);

    if (_image.isNull())
    {
        painter.setPen(ElaThemeColor(themeMode, BasicDetailsText));
        painter.drawText(area, Qt::AlignCenter, QStringLiteral("在左侧选择图片开始标注"));
        return;
    }

    const QRectF imgRect = imageRect();
    painter.drawImage(imgRect, _image);

    painter.save();
    painter.setClipRect(imgRect);
    QFont font = painter.font();
    font.setPixelSize(12);
    painter.setFont(font);
    const QFontMetrics fm(font);

    // 已有标注框
    for (int i = 0; i < _boxes.size(); ++i)
    {
        const Box& box = _boxes.at(i);
        const QRectF r = normToPixel(box.norm);
        const QColor color = classColorFor(box.classId);
        const bool selected = (i == _selected);

        painter.setPen(QPen(color, selected ? 3.0 : 1.8));
        if (selected)
        {
            painter.setBrush(QColor(color.red(), color.green(), color.blue(), 40));
        }
        else
        {
            painter.setBrush(Qt::NoBrush);
        }
        painter.drawRect(r);

        const QString name = (box.classId >= 0 && box.classId < _classes.size())
            ? _classes.at(box.classId)
            : QStringLiteral("类别 %1").arg(box.classId);
        const QSizeF tagSize(fm.horizontalAdvance(name) + 10.0, fm.height() + 2.0);
        QRectF tag(r.left(), r.top() - tagSize.height(), tagSize.width(), tagSize.height());
        if (tag.top() < imgRect.top())
        {
            tag.moveTop(r.top());
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRect(tag);
        painter.setPen(Qt::white);
        painter.drawText(tag, Qt::AlignCenter, name);
    }

    // 正在绘制的新框
    if (_drawing)
    {
        const QRectF r = _drawCurrent.normalized();
        painter.setPen(QPen(classColorFor(_currentClass), 1.5, Qt::DashLine));
        painter.setBrush(QColor(255, 255, 255, 30));
        painter.drawRect(r);
    }
    painter.restore();

    // 选中框的 8 个缩放手柄：不裁剪，贴着图片边缘时也能完整显示并方便鼠标拖动改变大小
    if (_selected >= 0 && _selected < _boxes.size())
    {
        const Box& box = _boxes.at(_selected);
        const QRectF r = normToPixel(box.norm);
        const QColor color = classColorFor(box.classId);
        const double s = 8.0;
        painter.setPen(QPen(color, 1.5));
        painter.setBrush(Qt::white);
        for (int h = HandleTopLeft; h <= HandleLeft; ++h)
        {
            const QPointF pt = handlePoint(r, h);
            painter.drawRect(QRectF(pt.x() - s / 2.0, pt.y() - s / 2.0, s, s));
        }
    }
}

void Ywa_AnnotationCanvas::mousePressEvent(QMouseEvent* event)
{
    setFocus();
    // 放大后可按住鼠标中键或 Alt+左键拖动平移图片，便于标注局部细节
    const bool altLeft = (event->button() == Qt::LeftButton) && (event->modifiers() & Qt::AltModifier);
    if ((event->button() == Qt::MiddleButton || altLeft) && !_image.isNull() && _zoom > 1.0)
    {
        _panning = true;
        _panStartMouse = event->position();
        _panStartOffset = _pan;
        _drawing = false;
        _moving = false;
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && !_image.isNull())
    {
        const QPointF pos = event->position();
        // 先检查选中框的缩放手柄（命中范围略超出框外，点起来更轻松）；否则再看是否点在某个框内
        int hit = -1;
        int handle = HandleNone;
        if (_selected >= 0 && _selected < _boxes.size())
        {
            handle = handleAt(_selected, pos);
            if (handle != HandleNone)
            {
                hit = _selected;
            }
        }
        if (hit < 0)
        {
            hit = boxAt(pos);
            if (hit >= 0)
            {
                handle = handleAt(hit, pos);
            }
        }
        if (hit >= 0 && hit < _boxes.size())
        {
            _selected = hit;
            _drawing = false;
            if (handle != HandleNone)
            {
                // 拖动手柄改变标注框大小
                _resizing = true;
                _resizeHandle = handle;
                _resizeChanged = false;
                _resizeStartPos = pos;
                _resizeStartNorm = _boxes.at(hit).norm;
                _moving = false;
                setCursor(cursorForHandle(handle));
                update();
                event->accept();
                return;
            }
            _moving = true;
            _moveChanged = false;
            _moveStartPos = pos;
            _moveStartNorm = _boxes.at(hit).norm;
            update();
            event->accept();
            return;
        }
        // 空白处按下：开始画新框（需已有类别）
        if (!_classes.isEmpty() && _currentClass >= 0 && imageRect().contains(pos))
        {
            _selected = -1;
            _drawing = true;
            _drawStart = pos;
            _drawCurrent = QRectF(pos, pos);
            _moving = false;
            update();
        }
        else
        {
            _selected = -1;
            update();
        }
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void Ywa_AnnotationCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (_panning)
    {
        _pan = _panStartOffset + (event->position() - _panStartMouse);
        clampPan();
        update();
        event->accept();
        return;
    }
    if (_resizing)
    {
        applyResize(event->position());
        event->accept();
        return;
    }
    const QRectF imgRect = imageRect();
    if (_drawing && !_image.isNull())
    {
        const QPointF p(qBound(imgRect.left(), event->position().x(), imgRect.right()),
                        qBound(imgRect.top(), event->position().y(), imgRect.bottom()));
        _drawCurrent = QRectF(_drawStart, p).normalized();
        update();
        event->accept();
        return;
    }
    if (_moving && _selected >= 0 && _selected < _boxes.size() && imgRect.width() > 0.0 && imgRect.height() > 0.0)
    {
        const QPointF delta = event->position() - _moveStartPos;
        QRectF norm = _moveStartNorm;
        norm.moveLeft(qBound(0.0, _moveStartNorm.x() + delta.x() / imgRect.width(),
                             1.0 - _moveStartNorm.width()));
        norm.moveTop(qBound(0.0, _moveStartNorm.y() + delta.y() / imgRect.height(),
                            1.0 - _moveStartNorm.height()));
        if (norm != _boxes.at(_selected).norm)
        {
            _boxes[_selected].norm = norm;
            _moveChanged = true;
            update();
        }
        event->accept();
        return;
    }
    if (event->buttons() == Qt::NoButton)
    {
        updateHoverCursor(event->position());
    }
    QWidget::mouseMoveEvent(event);
}

void Ywa_AnnotationCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (_panning && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton))
    {
        _panning = false;
        unsetCursor();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton)
    {
        if (_resizing)
        {
            _resizing = false;
            _resizeHandle = HandleNone;
            if (_resizeChanged)
            {
                _resizeChanged = false;
                Q_EMIT annotationsChanged();
            }
            updateHoverCursor(event->position());
            event->accept();
            return;
        }
        if (_drawing)
        {
            _drawing = false;
            const QRectF px = _drawCurrent.normalized();
            if (px.width() >= 3.0 && px.height() >= 3.0 && _currentClass >= 0)
            {
                Box box;
                box.classId = _currentClass;
                box.norm = pixelToNorm(px);
                if (box.norm.width() > 0.001 && box.norm.height() > 0.001)
                {
                    _boxes.append(box);
                    _selected = _boxes.size() - 1;
                    update();
                    Q_EMIT annotationsChanged();
                }
            }
            update();
            event->accept();
            return;
        }
        if (_moving)
        {
            _moving = false;
            if (_moveChanged)
            {
                _moveChanged = false;
                Q_EMIT annotationsChanged();
            }
            event->accept();
            return;
        }
    }
    QWidget::mouseReleaseEvent(event);
}

void Ywa_AnnotationCanvas::contextMenuEvent(QContextMenuEvent* event)
{
    const int hit = boxAt(event->pos());
    auto* menu = new ElaMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    if (hit >= 0)
    {
        _selected = hit;
        update();
        const int classId = _boxes.at(hit).classId;
        if (!_classes.isEmpty())
        {
            ElaMenu* classMenu = menu->addMenu(QStringLiteral("更改类别"));
            for (int i = 0; i < _classes.size(); ++i)
            {
                QAction* action = classMenu->addAction(_classes.at(i));
                action->setCheckable(true);
                action->setChecked(i == classId);
                connect(action, &QAction::triggered, this, [this, hit, i]() {
                    if (hit >= 0 && hit < _boxes.size())
                    {
                        _boxes[hit].classId = i;
                        update();
                        Q_EMIT annotationsChanged();
                    }
                });
            }
        }
        QAction* deleteAction = menu->addAction(QStringLiteral("删除该标注"));
        connect(deleteAction, &QAction::triggered, this, [this, hit]() {
            if (hit >= 0 && hit < _boxes.size())
            {
                _boxes.removeAt(hit);
                if (_selected == hit)
                {
                    _selected = -1;
                }
                else if (_selected > hit)
                {
                    --_selected;
                }
                update();
                Q_EMIT annotationsChanged();
            }
        });
    }
    else if (!_boxes.isEmpty())
    {
        QAction* clearAction = menu->addAction(QStringLiteral("清除全部标注"));
        connect(clearAction, &QAction::triggered, this, &Ywa_AnnotationCanvas::clearAnnotations);
    }

    if (_zoom > 1.001 || _pan.manhattanLength() > 0.5)
    {
        if (!menu->isEmpty())
        {
            menu->addSeparator();
        }
        QAction* resetAction = menu->addAction(QStringLiteral("适应窗口（重置缩放）"));
        connect(resetAction, &QAction::triggered, this, &Ywa_AnnotationCanvas::resetView);
    }

    if (!menu->isEmpty())
    {
        menu->popup(event->globalPos());
    }
    else
    {
        delete menu;
    }
    event->accept();
}

void Ywa_AnnotationCanvas::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)
    {
        removeSelected();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void Ywa_AnnotationCanvas::wheelEvent(QWheelEvent* event)
{
    if (_image.isNull())
    {
        QWidget::wheelEvent(event);
        return;
    }
    const int delta = event->angleDelta().y();
    if (delta == 0)
    {
        return;
    }
    const QRectF oldRect = imageRect();
    if (oldRect.width() <= 0.0 || oldRect.height() <= 0.0)
    {
        return;
    }
    const double factor = (delta > 0) ? 1.15 : (1.0 / 1.15);
    const double newZoom = qBound(1.0, _zoom * factor, 12.0);
    if (qFuzzyCompare(newZoom, _zoom))
    {
        event->accept();
        return;
    }
    // 以鼠标位置为锚点缩放：缩放前后鼠标下的图片内容保持不动
    const QPointF pos = event->position();
    const double nx = (pos.x() - oldRect.left()) / oldRect.width();
    const double ny = (pos.y() - oldRect.top()) / oldRect.height();
    const QRectF base = baseImageRect();
    _zoom = newZoom;
    const double newW = base.width() * _zoom;
    const double newH = base.height() * _zoom;
    const QPointF newTopLeft(pos.x() - nx * newW, pos.y() - ny * newH);
    const QPointF newCenter(newTopLeft.x() + newW / 2.0, newTopLeft.y() + newH / 2.0);
    _pan = newCenter - base.center();
    clampPan();
    update();
    event->accept();
}

void Ywa_AnnotationCanvas::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    clampPan();
}

// ============================================================================
// Ywa_DatasetMaker
// ============================================================================

Ywa_DatasetMaker::Ywa_DatasetMaker(QWidget* parent)
    : QWidget(parent)
{
    initUi();

    // 恢复上次打开的数据集文件夹（记录在视觉模型目录下，随清空模型数据一并清理）
    QFile record(lastRootFile());
    if (record.open(QIODevice::ReadOnly))
    {
        const QString dir = QString::fromUtf8(record.readAll()).trimmed();
        record.close();
        if (!dir.isEmpty() && QDir(dir).exists())
        {
            setRootFolder(dir);
        }
    }
}

Ywa_DatasetMaker::~Ywa_DatasetMaker()
{
    if (_videoProcess && _videoProcess->state() != QProcess::NotRunning)
    {
        _videoProcess->kill();
        _videoProcess->waitForFinished(500);
    }
    if (_assistProcess && _assistProcess->state() != QProcess::NotRunning)
    {
        _assistProcess->kill();
        _assistProcess->waitForFinished(500);
    }
    if (!_assistTempDir.isEmpty())
    {
        QDir(_assistTempDir).removeRecursively();
    }
    if (_assistDialog)
    {
        _assistDialog->deleteLater();
        _assistDialog = nullptr;
    }
}

bool Ywa_DatasetMaker::eventFilter(QObject* watched, QEvent* event)
{
    // 辅助标注进行中不允许关闭进度弹窗（Alt+F4 等）：等进程结束由代码关闭
    if (watched == _assistDialog && event->type() == QEvent::Close && _assistRunning)
    {
        event->ignore();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

QString Ywa_DatasetMaker::lastRootFile() const
{
    return QDir(Ywa_ConfigManager::instance()->visionDir()).filePath(QStringLiteral("dataset_root.txt"));
}

void Ywa_DatasetMaker::initUi()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 12, 16, 16);
    rootLayout->setSpacing(10);

    // 顶部工具栏：打开文件夹 + 当前路径 + 生成数据集
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(10);

    _openButton = new ElaPushButton(QStringLiteral("打开文件夹"), this);
    _openButton->setFixedSize(116, kControlHeight);
    _openButton->setBorderRadius(6);
    _openButton->setToolTip(QStringLiteral("选择本地图片文件夹，在左侧树状图中展开并点击图片进行标注"));
    connect(_openButton, &ElaPushButton::clicked, this, &Ywa_DatasetMaker::openFolder);
    topRow->addWidget(_openButton);

    // 固定显示在顶部工具栏：按自定义张数把视频均匀抽帧为图片集（不随是否检测到视频而显隐）
    _videoButton = new ElaPushButton(QStringLiteral("视频转图片集"), this);
    _videoButton->setFixedSize(128, kControlHeight);
    _videoButton->setBorderRadius(6);
    _videoButton->setToolTip(QStringLiteral("把视频按指定张数均匀抽帧为图片，保存到自选文件夹（默认列出当前文件夹中的视频，没有时可自行选择本地视频）"));
    connect(_videoButton, &ElaPushButton::clicked, this, &Ywa_DatasetMaker::convertVideoToFrames);
    topRow->addWidget(_videoButton);

    topRow->addStretch(1);

    // 辅助标注：用当前已人工标注的图片快速训练一个辅助模型，自动标注剩余未标注图片
    _assistButton = new ElaPushButton(QStringLiteral("辅助标注"), this);
    _assistButton->setFixedSize(104, kControlHeight);
    _assistButton->setBorderRadius(6);
    _assistButton->setToolTip(QStringLiteral("用人工标注图片快速生成辅助模型，自动标注未标注图片（人工标注未变化时复用缓存模型，速度更快；绝不改动人工标注，只刷新人工未改动过的辅助标注）"));
    _assistButton->setEnabled(false);
    connect(_assistButton, &ElaPushButton::clicked, this, &Ywa_DatasetMaker::assistLabel);
    topRow->addWidget(_assistButton);

    _generateButton = new ElaPushButton(QStringLiteral("生成数据集"), this);
    _generateButton->setFixedSize(116, kControlHeight);
    _generateButton->setBorderRadius(6);
    _generateButton->setToolTip(QStringLiteral("把所有已标注图片打包加密为 .ywa 数据集（保存位置自选），并自动填到训练页"));
    connect(_generateButton, &ElaPushButton::clicked, this, &Ywa_DatasetMaker::generateDataset);
    topRow->addWidget(_generateButton);
    rootLayout->addLayout(topRow);

    // 主体：左侧目录树 + 右侧标注工作区
    auto* bodyLayout = new QHBoxLayout();
    bodyLayout->setSpacing(10);

    _treeView = new ElaTreeView(this);
    _treeView->setHeaderHidden(true);
    _treeView->setMinimumWidth(200);
    _treeView->setMaximumWidth(280);
    _treeView->setIconSize(QSize(16, 16));
    _treeModel = new QStandardItemModel(_treeView);
    _treeView->setModel(_treeModel);
    connect(_treeView, &QTreeView::clicked, this, &Ywa_DatasetMaker::onTreeClicked);
    bodyLayout->addWidget(_treeView, 0);

    auto* rightColumn = new QVBoxLayout();
    rightColumn->setSpacing(8);

    auto* toolRow = new QHBoxLayout();
    toolRow->setSpacing(8);
    auto* classLabel = new ElaText(QStringLiteral("类别"), this);
    classLabel->setTextPixelSize(13);
    classLabel->setFixedWidth(32);
    classLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    toolRow->addWidget(classLabel);

    _classBox = new ElaComboBox(this);
    _classBox->setFixedHeight(kControlHeight);
    _classBox->setFixedWidth(120);
    _classBox->setToolTip(QStringLiteral("当前画框使用的类别"));
    connect(_classBox, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (_canvas)
        {
            _canvas->setCurrentClassId(index);
        }
    });
    toolRow->addWidget(_classBox);

    _classEdit = new ElaLineEdit(this);
    _classEdit->setFixedHeight(kControlHeight);
    _classEdit->setFixedWidth(120);
    _classEdit->setPlaceholderText(QStringLiteral("新类别名称"));
    _classEdit->setToolTip(QStringLiteral("输入类别名称后点击“添加类别”"));
    toolRow->addWidget(_classEdit);

    _addClassButton = new ElaPushButton(QStringLiteral("添加类别"), this);
    _addClassButton->setFixedHeight(kControlHeight);
    _addClassButton->setFixedWidth(92);
    _addClassButton->setToolTip(QStringLiteral("添加类别（保存在数据集文件夹的 classes.txt）"));
    connect(_addClassButton, &ElaPushButton::clicked, this, &Ywa_DatasetMaker::addClass);
    toolRow->addWidget(_addClassButton);

    _deleteBoxButton = new ElaPushButton(QStringLiteral("删除选中框"), this);
    _deleteBoxButton->setFixedHeight(kControlHeight);
    _deleteBoxButton->setFixedWidth(104);
    _deleteBoxButton->setToolTip(QStringLiteral("删除当前选中的标注框（也可在画布上按 Delete 键或右键框删除）"));
    connect(_deleteBoxButton, &ElaPushButton::clicked, this, [this]() {
        if (_canvas)
        {
            _canvas->removeSelected();
        }
    });
    toolRow->addWidget(_deleteBoxButton);

    toolRow->addStretch(1);
    rightColumn->addLayout(toolRow);

    _canvas = new Ywa_AnnotationCanvas(this);
    connect(_canvas, &Ywa_AnnotationCanvas::annotationsChanged, this, [this]() {
        saveCurrentAnnotation();
    });
    rightColumn->addWidget(_canvas, 1);

    bodyLayout->addLayout(rightColumn, 1);
    rootLayout->addLayout(bodyLayout, 1);
}

void Ywa_DatasetMaker::openFolder()
{
    const QString startDir = _rootDir.isEmpty() ? QDir::homePath() : _rootDir;
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择图片文件夹"), startDir,
                                                          QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (dir.isEmpty())
    {
        return;
    }
    setRootFolder(dir);
}

void Ywa_DatasetMaker::setRootFolder(const QString& dir)
{
    saveCurrentAnnotation();
    _rootDir = QDir::cleanPath(dir);
    _currentImagePath.clear();
    _imageFiles.clear();
    _videoFiles.clear();

    // 记住上次打开的文件夹（放在视觉模型目录，清空模型数据时一并删除）
    QFile record(lastRootFile());
    if (record.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        record.write(_rootDir.toUtf8());
        record.close();
    }

    // 读取已有类别（classes.txt）
    _classNames.clear();
    QFile classFile(QDir(_rootDir).filePath(QStringLiteral("classes.txt")));
    if (classFile.open(QIODevice::ReadOnly))
    {
        const QStringList lines = QString::fromUtf8(classFile.readAll())
                                      .split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
        for (const QString& line : lines)
        {
            const QString name = line.trimmed();
            if (!name.isEmpty() && !_classNames.contains(name))
            {
                _classNames.append(name);
            }
        }
        classFile.close();
    }
    refreshClassUi();

    buildTree();
    _canvas->setImage(QImage());
    _canvas->setAnnotations({});

    if (_imageFiles.isEmpty())
    {
        // 仅检测到视频时不弹提示：顶部固定的“视频转图片集”按钮可把视频抽帧为图片
        if (_videoFiles.isEmpty())
        {
            ElaMessageBar::information(ElaMessageBarType::TopRight, QStringLiteral("没有图片"),
                                       QStringLiteral("所选文件夹中没有可标注的图片文件"), kMessageDisplayMsec, this);
        }
        return;
    }
    loadImage(_imageFiles.first());
}

void Ywa_DatasetMaker::buildTree()
{
    if (!_treeModel)
    {
        return;
    }
    _treeModel->clear();
    _imageFiles.clear();
    _videoFiles.clear();
    if (_rootDir.isEmpty())
    {
        refreshVideoButton();
        refreshAssistButton();
        return;
    }
    addDirectoryItems(_treeModel->invisibleRootItem(), _rootDir);
    _treeView->expandToDepth(1);
    refreshVideoButton();
    refreshAssistButton();
}

void Ywa_DatasetMaker::addDirectoryItems(QStandardItem* parent, const QString& dirPath)
{
    const QFileInfoList entries = QDir(dirPath).entryInfoList(
        QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
        QDir::DirsFirst | QDir::Name);
    for (const QFileInfo& info : entries)
    {
        if (info.isDir())
        {
            // 跳过程序生成的 dataset 目录，避免导出后的图片重复出现在树中
            if (info.fileName().compare(QStringLiteral("dataset"), Qt::CaseInsensitive) == 0)
            {
                continue;
            }
            auto* dirItem = new QStandardItem(QApplication::style()->standardIcon(QStyle::SP_DirIcon), info.fileName());
            dirItem->setEditable(false);
            dirItem->setData(info.absoluteFilePath(), Qt::UserRole);
            addDirectoryItems(dirItem, info.absoluteFilePath());
            if (dirItem->rowCount() > 0)
            {
                parent->appendRow(dirItem);
            }
            else
            {
                delete dirItem;
            }
        }
        else if (isImageFile(info.fileName()))
        {
            auto* fileItem = new QStandardItem(QApplication::style()->standardIcon(QStyle::SP_FileIcon), info.fileName());
            fileItem->setEditable(false);
            fileItem->setData(info.absoluteFilePath(), Qt::UserRole);
            fileItem->setToolTip(info.absoluteFilePath());
            parent->appendRow(fileItem);
            _imageFiles.append(info.absoluteFilePath());
        }
        else if (isVideoFile(info.fileName()))
        {
            // 视频文件不在左侧树显示，只记录用于“视频转图片集”
            _videoFiles.append(info.absoluteFilePath());
        }
    }
}

void Ywa_DatasetMaker::onTreeClicked(const QModelIndex& index)
{
    if (!index.isValid())
    {
        return;
    }
    const QString path = index.data(Qt::UserRole).toString();
    if (path.isEmpty())
    {
        return;
    }
    if (QFileInfo(path).isDir())
    {
        _treeView->setExpanded(index, !_treeView->isExpanded(index));
        return;
    }
    if (isImageFile(path))
    {
        loadImage(path);
    }
}

void Ywa_DatasetMaker::loadImage(const QString& imagePath)
{
    if (imagePath.isEmpty())
    {
        return;
    }
    saveCurrentAnnotation();

    QImage image(imagePath);
    if (image.isNull())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法打开图片"),
                               QStringLiteral("文件不存在或格式不支持：%1").arg(QFileInfo(imagePath).fileName()),
                               kMessageDisplayMsec, this);
        return;
    }

    _currentImagePath = imagePath;
    QVector<Ywa_AnnotationCanvas::Box> boxes;
    loadAnnotation(imagePath, boxes);
    _canvas->setImage(image, QFileInfo(imagePath).fileName());
    _canvas->setAnnotations(boxes);
}

QString Ywa_DatasetMaker::labelPathForImage(const QString& imagePath) const
{
    const QFileInfo info(imagePath);
    if (!_rootDir.isEmpty())
    {
        const QString rel = QDir(_rootDir).relativeFilePath(info.absoluteFilePath());
        // 标准 YOLO 结构：<root>/images/... 对应的标注保存到 <root>/labels/...
        if (rel.startsWith(QStringLiteral("images/"), Qt::CaseInsensitive))
        {
            const QString tail = rel.mid(QStringLiteral("images/").size());
            const QFileInfo tailInfo(tail);
            const QString subDir = (tailInfo.path() == QStringLiteral("."))
                ? QString()
                : tailInfo.path() + QLatin1Char('/');
            return QDir(_rootDir).filePath(QStringLiteral("labels/") + subDir
                                           + tailInfo.completeBaseName() + QStringLiteral(".txt"));
        }
    }
    // 普通图片文件夹：标注与图片同目录同名 .txt（YOLO 通用格式）
    return QDir(info.absolutePath()).filePath(info.completeBaseName() + QStringLiteral(".txt"));
}

void Ywa_DatasetMaker::loadAnnotation(const QString& imagePath, QVector<Ywa_AnnotationCanvas::Box>& boxes)
{
    boxes.clear();
    QFile file(labelPathForImage(imagePath));
    if (!file.open(QIODevice::ReadOnly))
    {
        return;
    }
    const QStringList lines = QString::fromUtf8(file.readAll())
                                  .split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
    for (const QString& line : lines)
    {
        const QStringList parts = line.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() < 5)
        {
            continue;
        }
        bool ok = false;
        const int classId = parts.at(0).toInt(&ok);
        if (!ok)
        {
            continue;
        }
        const double cx = parts.at(1).toDouble();
        const double cy = parts.at(2).toDouble();
        const double w = parts.at(3).toDouble();
        const double h = parts.at(4).toDouble();
        if (w <= 0.0 || h <= 0.0)
        {
            continue;
        }
        Ywa_AnnotationCanvas::Box box;
        box.classId = qMax(0, classId);
        box.norm = QRectF(qBound(0.0, cx - w / 2.0, 1.0), qBound(0.0, cy - h / 2.0, 1.0),
                          qBound(0.0, w, 1.0), qBound(0.0, h, 1.0));
        boxes.append(box);
    }
}

void Ywa_DatasetMaker::saveCurrentAnnotation()
{
    if (_currentImagePath.isEmpty() || !_canvas)
    {
        return;
    }
    const QVector<Ywa_AnnotationCanvas::Box> boxes = _canvas->annotations();
    const QString labelPath = labelPathForImage(_currentImagePath);
    if (boxes.isEmpty())
    {
        if (QFileInfo::exists(labelPath))
        {
            QFile::remove(labelPath);
        }
        return;
    }
    QDir().mkpath(QFileInfo(labelPath).absolutePath());
    QFile file(labelPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return;
    }
    QByteArray out;
    for (const Ywa_AnnotationCanvas::Box& box : boxes)
    {
        const double cx = box.norm.x() + box.norm.width() / 2.0;
        const double cy = box.norm.y() + box.norm.height() / 2.0;
        const QString line = QStringLiteral("%1 %2 %3 %4 %5\n")
                                 .arg(box.classId)
                                 .arg(cx, 0, 'f', 6)
                                 .arg(cy, 0, 'f', 6)
                                 .arg(box.norm.width(), 0, 'f', 6)
                                 .arg(box.norm.height(), 0, 'f', 6);
        out.append(line.toUtf8());
    }
    file.write(out);
    file.close();
}

void Ywa_DatasetMaker::addClass()
{
    if (_rootDir.isEmpty())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("未打开文件夹"),
                               QStringLiteral("请先点击“打开文件夹”选择图片文件夹"), kMessageDisplayMsec, this);
        return;
    }
    const QString name = _classEdit ? _classEdit->text().trimmed() : QString();
    if (name.isEmpty())
    {
        if (_classEdit)
        {
            _classEdit->setFocus();
        }
        return;
    }
    if (!_classNames.contains(name))
    {
        _classNames.append(name);
        saveClasses();
    }
    refreshClassUi();
    if (_classBox)
    {
        const int index = _classNames.indexOf(name);
        if (index >= 0)
        {
            _classBox->setCurrentIndex(index);
        }
    }
    if (_classEdit)
    {
        _classEdit->clear();
    }
}

void Ywa_DatasetMaker::refreshClassUi()
{
    if (!_classBox || !_canvas)
    {
        return;
    }
    const QSignalBlocker blocker(_classBox);
    const int previous = _classBox->currentIndex();
    _classBox->clear();
    for (const QString& name : _classNames)
    {
        _classBox->addItem(name);
    }
    _canvas->setClasses(_classNames);
    if (_classNames.isEmpty())
    {
        _canvas->setCurrentClassId(-1);
        return;
    }
    const int index = (previous >= 0 && previous < _classNames.size()) ? previous : 0;
    _classBox->setCurrentIndex(index);
    _canvas->setCurrentClassId(index);
}

void Ywa_DatasetMaker::saveClasses()
{
    if (_rootDir.isEmpty())
    {
        return;
    }
    QFile file(QDir(_rootDir).filePath(QStringLiteral("classes.txt")));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        QByteArray out = _classNames.join(QLatin1Char('\n')).toUtf8();
        if (!_classNames.isEmpty())
        {
            out.append('\n');
        }
        file.write(out);
        file.close();
    }
}

/**
 * @brief 刷新“辅助标注”按钮可用状态
 */
void Ywa_DatasetMaker::refreshAssistButton()
{
    if (!_assistButton || _assistRunning)
    {
        return;
    }
    _assistButton->setText(QStringLiteral("辅助标注"));
    _assistButton->setEnabled(!_imageFiles.isEmpty());
}

/**
 * @brief 辅助标注：学习用户已有的标注数据，自动补全未标注 / 人工未改动的图片标注
 * @details 1) 用 visionDir/assist_labels.json 区分人工标注与辅助标注：
 *             - 人工标注（含人工修改/清空过的旧辅助标注）绝不改动，只加入训练集；
 *             - 未标注图片 + 人工未改动过的旧辅助标注图片作为待补全列表（旧辅助标注带 hash 校验，可刷新纠错）。
 *          2) 优先使用视觉模型库中类别完全匹配的已登记模型（你之前标注训练出的模型）直接补全，无需训练；
 *             其次复用与当前人工标注一致的辅助模型缓存；都没有时才用轻量参数快速训练一个辅助模型。
 *          3) 过程显示 Ela 进度弹窗（阶段文字 + 进度条 + 百分比，请用户耐心等待），完成后自动清理临时目录、
 *             记录自动标注 hash 并打开第一张补全的图片供检查。
 */
void Ywa_DatasetMaker::assistLabel()
{
    if (_assistRunning)
    {
        return;
    }
    if (_rootDir.isEmpty())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("未打开文件夹"),
                               QStringLiteral("请先打开包含图片的文件夹并完成部分人工标注"), kMessageDisplayMsec, this);
        return;
    }
    if (_classNames.isEmpty())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("还没有类别"),
                               QStringLiteral("请先添加至少一个类别并人工标注几张图片"), kMessageDisplayMsec, this);
        return;
    }
    saveCurrentAnnotation();

    const QString visionDir = Ywa_ConfigManager::instance()->visionDir();
    const QString manifestPath = QDir(visionDir).filePath(QStringLiteral("assist_labels.json"));
    QHash<QString, QString> autoLabelManifest = loadAssistManifest(manifestPath);

    struct Entry
    {
        QString imagePath;
        QString labelPath;
        QString labelHash;
        bool autoLabel{false};
    };
    // 人工标注（含人工修改过的旧辅助标注）：绝不改动，只用于训练
    QVector<Entry> labeledEntries;
    // 待标注：空白未标注图片 + 人工未改动过的旧辅助标注图片（可重新标注纠错）
    QVector<Entry> pendingEntries;
    for (const QString& imagePath : _imageFiles)
    {
        const QString labelPath = labelPathForImage(imagePath);
        const QString pathKey = normalizedPathKey(imagePath);
        const QString hash = labelContentHash(labelPath);
        const bool inManifest = autoLabelManifest.contains(pathKey);
        const QString autoHash = autoLabelManifest.value(pathKey);
        if (hash.isEmpty())
        {
            if (inManifest)
            {
                // 上次辅助标注写过、现在被人工清空：尊重人工操作，标记后不再自动标注
                autoLabelManifest.insert(pathKey, QString());
            }
            else
            {
                Entry entry;
                entry.imagePath = imagePath;
                entry.labelPath = labelPath;
                pendingEntries.append(entry);
            }
            continue;
        }
        if (inManifest && !autoHash.isEmpty() && autoHash == hash)
        {
            // 辅助标注写入后人工未改动：允许重新辅助标注（用新模型刷新纠错）
            Entry entry;
            entry.imagePath = imagePath;
            entry.labelPath = labelPath;
            entry.labelHash = hash;
            entry.autoLabel = true;
            pendingEntries.append(entry);
        }
        else
        {
            // 人工标注（或人工修改过辅助标注）：加入训练集，绝不改动
            if (inManifest)
            {
                autoLabelManifest.remove(pathKey);
            }
            Entry entry;
            entry.imagePath = imagePath;
            entry.labelPath = labelPath;
            entry.labelHash = hash;
            labeledEntries.append(entry);
        }
    }
    if (labeledEntries.size() < 3)
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("人工标注太少"),
                               QStringLiteral("请先人工标注至少 3 张图片（每张画出目标框），标注越多辅助标注越准确"),
                               3200, this);
        return;
    }
    if (pendingEntries.isEmpty())
    {
        ElaMessageBar::information(ElaMessageBarType::TopRight, QStringLiteral("无需辅助标注"),
                                   QStringLiteral("当前文件夹的图片都已有人工标注"), 2400, this);
        return;
    }
    const QString script = workerScriptPath();
    if (!QFileInfo::exists(script))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("缺少驱动脚本"),
                               QStringLiteral("未找到 %1，请重新 CMake 配置后编译").arg(QDir::toNativeSeparators(script)),
                               2800, this);
        return;
    }

    // 基础模型：优先选择类别匹配的已训练模型，其次任意可用模型，最后使用 yolo26n.pt
    auto resolveModelPath = [&visionDir](const QString& fileName) -> QString {
        if (fileName.isEmpty())
        {
            return {};
        }
        if (QFileInfo(fileName).isAbsolute())
        {
            return QFileInfo::exists(fileName) ? fileName : QString();
        }
        const QString path = QDir(visionDir).filePath(fileName);
        return QFileInfo::exists(path) ? path : QString();
    };
    QStringList currentClasses = _classNames;
    currentClasses.sort();
    QString baseModel;
    // 视觉模型库中类别完全匹配的已登记模型：直接用你之前训练好的模型补全标注，无需再训练
    QString matchedModelPath;
    QVector<Ywa_VisionModelInfo> models;
    Ywa_ExternalVision::loadModels(models);
    for (const Ywa_VisionModelInfo& info : models)
    {
        const QString path = resolveModelPath(info.fileName);
        if (path.isEmpty())
        {
            continue;
        }
        QStringList classes = info.classes;
        classes.sort();
        if (classes == currentClasses)
        {
            matchedModelPath = path;
            break;
        }
        if (baseModel.isEmpty())
        {
            baseModel = path;
        }
    }
    if (baseModel.isEmpty())
    {
        baseModel = matchedModelPath;
    }
    if (baseModel.isEmpty())
    {
        const QString defaultBase = QStringLiteral("D:/FuckingApp/yolo26/weights/yolo26n.pt");
        if (QFileInfo::exists(defaultBase))
        {
            baseModel = defaultBase;
        }
    }
    if (baseModel.isEmpty())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("缺少基础模型"),
                               QStringLiteral("未找到可用模型：请先在“模型训练”里训练一个模型，或确认 yolo26n.pt 存在"),
                               3200, this);
        return;
    }

    // 辅助模型缓存：人工标注（图片 / 标注内容 / 类别 / 基础模型 / 训练参数）未变化时直接复用上次辅助模型，跳过训练
    const QString cacheDir = QDir(visionDir).filePath(QStringLiteral("assist_cache"));
    const QString cachedModelPath = QDir(cacheDir).filePath(QStringLiteral("assist.pt"));
    const QString cachedSigPath = QDir(cacheDir).filePath(QStringLiteral("assist.sig"));
    const QString cachedClassesPath = QDir(cacheDir).filePath(QStringLiteral("assist_classes.txt"));
    const int trainImgsz = 224;
    const int predictImgsz = 320;
    const int nbs = 4;
    const int batch = qMin(4, qMax(1, static_cast<int>(labeledEntries.size())));
    // 缓存签名只取决于人工标注数据（图片 + 标注内容 + 类别 + 基础模型），不包含训练超参，
    // 保证同一批人工标注重复点击辅助标注时一定能命中缓存跳过训练
    QCryptographicHash signatureHasher(QCryptographicHash::Md5);
    signatureHasher.addData(QStringLiteral("ywa-assist-v3|").toUtf8());
    signatureHasher.addData(QDir::cleanPath(baseModel).toUtf8());
    for (const QString& name : _classNames)
    {
        signatureHasher.addData("|");
        signatureHasher.addData(name.toUtf8());
    }
    for (const Entry& entry : labeledEntries)
    {
        const QFileInfo imageInfo(entry.imagePath);
        signatureHasher.addData("|");
        signatureHasher.addData(imageInfo.fileName().toUtf8());
        signatureHasher.addData(":");
        signatureHasher.addData(entry.labelHash.toUtf8());
        signatureHasher.addData(":");
        signatureHasher.addData(QString::number(imageInfo.size()).toUtf8());
        signatureHasher.addData(":");
        signatureHasher.addData(QString::number(imageInfo.lastModified().toMSecsSinceEpoch()).toUtf8());
    }
    const QString signature = QString::fromLatin1(signatureHasher.result().toHex());
    const QString classesKey = _classNames.join(QLatin1Char('\n'));
    // 跳过训练的情况：
    //   1) 已有类别完全匹配的已登记模型（你之前标注训练出来的模型）→ 直接用它补全标注；
    //   2) 上次辅助模型缓存与当前人工标注完全一致 → 直接复用缓存模型。
    bool skipTrain = false;
    QString detectModelPath;
    if (!matchedModelPath.isEmpty())
    {
        skipTrain = true;
        detectModelPath = matchedModelPath;
    }
    else if (QFileInfo::exists(cachedModelPath))
    {
        QFile sigFile(cachedSigPath);
        if (sigFile.open(QIODevice::ReadOnly))
        {
            skipTrain = QString::fromUtf8(sigFile.readAll()).trimmed() == signature;
            sigFile.close();
        }
        if (skipTrain)
        {
            detectModelPath = cachedModelPath;
        }
    }
    // 人工标注有新增 / 修改需要重新训练时：若缓存模型类别一致，以缓存模型为起点热启动，轮数更少更快
    bool warmStart = false;
    if (!skipTrain && QFileInfo::exists(cachedModelPath))
    {
        QFile classesFile(cachedClassesPath);
        if (classesFile.open(QIODevice::ReadOnly))
        {
            warmStart = QString::fromUtf8(classesFile.readAll()).trimmed() == classesKey.trimmed();
            classesFile.close();
        }
    }
    const int humanCount = static_cast<int>(labeledEntries.size());
    // 小数据集训练很慢，按“总更新步数大致固定”反推轮数：标注越多每轮更新越多，轮数越少，避免标注量大后等待过久
    const int epochs = warmStart
        ? qBound(2, (60 + humanCount - 1) / qMax(1, humanCount), 4)
        : qBound(3, (100 + humanCount - 1) / qMax(1, humanCount), 6);
    const QString trainBaseModel = warmStart ? cachedModelPath : baseModel;

    // 准备临时目录（视觉模型目录下，结束后清理）
    const QString tempDir = QDir(visionDir).filePath(QStringLiteral("assist_tmp"));
    QDir(tempDir).removeRecursively();
    if (!QDir().mkpath(tempDir))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("辅助标注失败"),
                               QStringLiteral("无法创建临时目录：%1").arg(QDir::toNativeSeparators(tempDir)), 2800, this);
        return;
    }
    _assistTempDir = tempDir;

    if (!skipTrain)
    {
        const QString imageTrainDir = QDir(tempDir).filePath(QStringLiteral("images/train"));
        const QString labelTrainDir = QDir(tempDir).filePath(QStringLiteral("labels/train"));
        if (!QDir().mkpath(imageTrainDir) || !QDir().mkpath(labelTrainDir))
        {
            QDir(tempDir).removeRecursively();
            _assistTempDir.clear();
            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("辅助标注失败"),
                                   QStringLiteral("无法创建临时训练集目录：%1").arg(QDir::toNativeSeparators(tempDir)),
                                   2800, this);
            return;
        }

        int sequence = 0;
        int copied = 0;
        for (const Entry& entry : labeledEntries)
        {
            const QFileInfo info(entry.imagePath);
            const QString targetBase = QStringLiteral("%1").arg(++sequence, 4, 10, QLatin1Char('0'));
            const QString targetImage = QDir(imageTrainDir).filePath(targetBase + QLatin1Char('.') + info.suffix());
            if (!QFile::copy(entry.imagePath, targetImage))
            {
                continue;
            }
            QFile::copy(entry.labelPath, QDir(labelTrainDir).filePath(targetBase + QStringLiteral(".txt")));
            ++copied;
        }
        if (copied == 0)
        {
            QDir(tempDir).removeRecursively();
            _assistTempDir.clear();
            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("辅助标注失败"),
                                   QStringLiteral("图片复制失败，请检查文件夹权限"), 2800, this);
            return;
        }

        // data.yaml：类别顺序与当前 classes.txt 一致
        QStringList quotedNames;
        for (const QString& name : _classNames)
        {
            QString escaped = name;
            escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
            quotedNames.append(QStringLiteral("'%1'").arg(escaped));
        }
        QString yamlText;
        yamlText += QStringLiteral("path: %1\n").arg(QDir::fromNativeSeparators(tempDir));
        yamlText += QStringLiteral("train: images/train\n");
        yamlText += QStringLiteral("val: images/train\n");
        yamlText += QStringLiteral("nc: %1\n").arg(_classNames.size());
        yamlText += QStringLiteral("names: [%1]\n").arg(quotedNames.join(QStringLiteral(", ")));
        QFile yamlFile(QDir(tempDir).filePath(QStringLiteral("data.yaml")));
        if (!yamlFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            QDir(tempDir).removeRecursively();
            _assistTempDir.clear();
            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("辅助标注失败"),
                                   QStringLiteral("无法写入临时 data.yaml"), 2800, this);
            return;
        }
        yamlFile.write(yamlText.toUtf8());
        yamlFile.close();
    }

    // 待标注列表：每行 “图片路径\t标注路径\t允许刷新(0/1)\t旧辅助标注hash”
    // 允许刷新=1 仅用于人工未改动过的旧辅助标注图片（可重新标注纠错）；人工标注图片永远不会出现在此列表
    QFile pendingFile(QDir(tempDir).filePath(QStringLiteral("pending.txt")));
    if (!pendingFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        QDir(tempDir).removeRecursively();
        _assistTempDir.clear();
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("辅助标注失败"),
                               QStringLiteral("无法写入待标注列表"), 2800, this);
        return;
    }
    for (const Entry& entry : pendingEntries)
    {
        const QString line = QDir::fromNativeSeparators(entry.imagePath) + QLatin1Char('\t')
            + QDir::fromNativeSeparators(entry.labelPath) + QLatin1Char('\t')
            + (entry.autoLabel ? QStringLiteral("1") : QStringLiteral("0")) + QLatin1Char('\t')
            + (entry.autoLabel ? entry.labelHash : QString()) + QLatin1Char('\n');
        pendingFile.write(line.toUtf8());
    }
    pendingFile.close();

    // ---------------- 辅助标注进度弹窗（Ela 组件、简洁居中排版、模态不可关闭） ----------------
    auto* progressDialog = new ElaContentDialog(window());
    progressDialog->setAttribute(Qt::WA_DeleteOnClose);
    progressDialog->setLeftButtonVisible(false);
    progressDialog->setMiddleButtonVisible(false);
    progressDialog->setRightButtonVisible(false);
    progressDialog->installEventFilter(this);
    progressDialog->resize(580, 300);

    auto* dialogContent = new QWidget(progressDialog);
    auto* contentLayout = new QVBoxLayout(dialogContent);
    contentLayout->setContentsMargins(0, 8, 0, 12);
    contentLayout->setSpacing(0);

    auto* form = new QWidget(dialogContent);
    form->setFixedWidth(460);
    auto* formLayout = new QVBoxLayout(form);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(16);

    auto* titleLabel = new ElaText(QStringLiteral("辅助标注"), form);
    titleLabel->setTextPixelSize(20);
    QFont titleFont = titleLabel->font();
    titleFont.setBold(true);
    titleLabel->setFont(titleFont);
    titleLabel->setAlignment(Qt::AlignCenter);
    formLayout->addWidget(titleLabel);

    auto* descLabel = new ElaText(
        QStringLiteral("正在根据你已标注的数据，自动补全未标注图片的标注，请耐心等待…"), form);
    descLabel->setTextPixelSize(13);
    descLabel->setAlignment(Qt::AlignCenter);
    descLabel->setWordWrap(true);
    formLayout->addWidget(descLabel);

    auto* assistProgressBar = new ElaProgressBar(form);
    assistProgressBar->setFixedHeight(14);
    assistProgressBar->setRange(0, 100);
    assistProgressBar->setValue(0);
    assistProgressBar->setTextVisible(false);
    formLayout->addWidget(assistProgressBar);

    auto* statusRow = new QHBoxLayout();
    statusRow->setContentsMargins(0, 0, 0, 0);
    statusRow->setSpacing(8);
    auto* stageLabel = new ElaText(skipTrain ? QStringLiteral("正在加载模型…")
                                             : QStringLiteral("正在学习已标注数据…"), form);
    stageLabel->setTextPixelSize(12);
    stageLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    auto* percentLabel = new ElaText(QStringLiteral("0%"), form);
    percentLabel->setTextPixelSize(12);
    percentLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    statusRow->addWidget(stageLabel, 1);
    statusRow->addWidget(percentLabel);
    formLayout->addLayout(statusRow);

    auto* hintLabel = new ElaText(
        QStringLiteral("期间无需任何操作，完成后会自动打开第一张辅助标注的图片供你检查"), form);
    hintLabel->setTextPixelSize(12);
    hintLabel->setAlignment(Qt::AlignCenter);
    hintLabel->setWordWrap(true);
    formLayout->addWidget(hintLabel);

    auto* centerRow = new QHBoxLayout();
    centerRow->setContentsMargins(0, 0, 0, 0);
    centerRow->addStretch(1);
    centerRow->addWidget(form);
    centerRow->addStretch(1);
    contentLayout->addStretch(1);
    contentLayout->addLayout(centerRow);
    contentLayout->addStretch(1);

    progressDialog->setCentralWidget(dialogContent);
    _assistDialog = progressDialog;
    connect(progressDialog, &QObject::destroyed, this, [this]() { _assistDialog = nullptr; });
    progressDialog->show();

    auto closeAssistDialog = [this]() {
        if (_assistDialog)
        {
            ElaContentDialog* dialog = _assistDialog;
            _assistDialog = nullptr;
            dialog->close();
            dialog->deleteLater();
        }
    };

    auto* process = new QProcess(this);
    _assistProcess = process;
    _assistRunning = true;
    _assistBuffer.clear();
    if (_assistButton)
    {
        _assistButton->setText(QStringLiteral("辅助标注中…"));
        _assistButton->setEnabled(false);
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    env.insert(QStringLiteral("YOLO_CONFIG_DIR"), QDir(visionDir).filePath(QStringLiteral(".ultralytics")));
    process->setProcessEnvironment(env);
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setWorkingDirectory(tempDir);

    QStringList args = {
        script,
        QStringLiteral("--mode"), QStringLiteral("autolabel"),
        // 缓存命中（人工标注未变化）时直接用上次的辅助模型推理，跳过训练；
        // 否则从缓存模型热启动（类别一致时）或原始基础模型重新训练
        QStringLiteral("--model"), skipTrain ? detectModelPath : trainBaseModel,
        QStringLiteral("--pending"), QDir(tempDir).filePath(QStringLiteral("pending.txt")),
        QStringLiteral("--project"), tempDir,
        QStringLiteral("--name"), QStringLiteral("assist"),
        QStringLiteral("--epochs"), QString::number(epochs),
        QStringLiteral("--imgsz"), QString::number(trainImgsz),
        QStringLiteral("--predict-imgsz"), QString::number(predictImgsz),
        QStringLiteral("--batch"), QString::number(batch),
        QStringLiteral("--predict-batch"), QStringLiteral("8"),
        QStringLiteral("--nbs"), QString::number(nbs),
        QStringLiteral("--device"), QStringLiteral("auto"),
        QStringLiteral("--conf"), QStringLiteral("0.35"),
        QStringLiteral("--config-dir"), QDir(visionDir).filePath(QStringLiteral(".ultralytics")),
    };
    if (!skipTrain)
    {
        args << QStringLiteral("--data") << QDir(tempDir).filePath(QStringLiteral("data.yaml"));
    }
    else
    {
        args << QStringLiteral("--skip-train");
    }
    const QString repo = QStringLiteral("D:/FuckingApp/yolo26/ultralytics-main");
    if (QFileInfo::exists(repo + QStringLiteral("/ultralytics/__init__.py")))
    {
        args << QStringLiteral("--repo") << repo;
    }

    // 实时解析 YWA_PROGRESS：更新弹窗进度条 / 阶段文字 / 百分比与按钮文字
    connect(process, &QProcess::readyReadStandardOutput, this,
            [this, process, assistProgressBar, stageLabel, percentLabel, skipTrain, epochs]() {
        _assistBuffer.append(process->readAllStandardOutput());
        while (true)
        {
            const int newlineIndex = _assistBuffer.indexOf('\n');
            if (newlineIndex < 0)
            {
                break;
            }
            const QString line = QString::fromUtf8(_assistBuffer.left(newlineIndex)).trimmed();
            _assistBuffer.remove(0, newlineIndex + 1);
            if (!line.startsWith(QStringLiteral("YWA_PROGRESS ")))
            {
                continue;
            }
            const QJsonDocument doc = QJsonDocument::fromJson(line.mid(13).toUtf8());
            if (!doc.isObject())
            {
                continue;
            }
            const QJsonObject object = doc.object();
            const QString stage = object.value(QStringLiteral("stage")).toString();
            int percent = 0;
            if (stage == QLatin1String("label"))
            {
                const int done = object.value(QStringLiteral("done")).toInt();
                const int total = qMax(1, object.value(QStringLiteral("total")).toInt());
                percent = skipTrain ? (done * 99 / total) : (40 + done * 59 / total);
                percent = qBound(0, percent, 99);
                if (stageLabel)
                {
                    stageLabel->setText(QStringLiteral("正在补全未标注图片  %1 / %2")
                                            .arg(qMin(done, total))
                                            .arg(total));
                }
                if (_assistButton)
                {
                    _assistButton->setText(QStringLiteral("辅助标注 %1/%2").arg(qMin(done, total)).arg(total));
                }
            }
            else
            {
                const int done = object.value(QStringLiteral("epoch")).toInt();
                const int total = qMax(1, object.value(QStringLiteral("total")).toInt());
                percent = skipTrain ? 0 : qBound(0, done * 40 / total, 39);
                if (stageLabel)
                {
                    stageLabel->setText(done > 0
                                            ? QStringLiteral("正在学习已标注数据… 第 %1 / %2 轮").arg(done).arg(total)
                                            : QStringLiteral("正在学习已标注数据…"));
                }
                if (_assistButton)
                {
                    _assistButton->setText(QStringLiteral("辅助标注中…"));
                }
            }
            if (assistProgressBar)
            {
                assistProgressBar->setValue(percent);
            }
            if (percentLabel)
            {
                percentLabel->setText(QStringLiteral("%1%").arg(percent));
            }
        }
    });

    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process, skipTrain, tempDir, cachedModelPath, cachedSigPath, cachedClassesPath, signature,
             classesKey, manifestPath, autoLabelManifest, closeAssistDialog](int exitCode, QProcess::ExitStatus exitStatus) {
                _assistBuffer.append(process->readAllStandardOutput());
                const QString output = QString::fromUtf8(_assistBuffer);
                process->deleteLater();
                if (_assistProcess == process)
                {
                    _assistProcess = nullptr;
                }
                _assistRunning = false;
                _assistBuffer.clear();
                closeAssistDialog();
                if (_assistButton)
                {
                    _assistButton->setText(QStringLiteral("辅助标注"));
                }
                refreshAssistButton();

                int images = 0;
                int boxes = 0;
                QString first;
                QString errorText;
                QStringList autoLabeledImages;
                const QStringList lines = output.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
                for (const QString& line : lines)
                {
                    const QString trimmed = line.trimmed();
                    if (trimmed.startsWith(QStringLiteral("YWA_ERROR ")))
                    {
                        errorText = trimmed.mid(10).trimmed();
                    }
                    else if (trimmed.startsWith(QStringLiteral("YWA_RESULT ")))
                    {
                        const QJsonDocument doc = QJsonDocument::fromJson(trimmed.mid(11).toUtf8());
                        if (doc.isObject())
                        {
                            const QJsonObject object = doc.object();
                            images = object.value(QStringLiteral("images")).toInt();
                            boxes = object.value(QStringLiteral("boxes")).toInt();
                            first = object.value(QStringLiteral("first")).toString();
                            const QJsonArray labeledArray = object.value(QStringLiteral("labeled")).toArray();
                            for (const QJsonValue& value : labeledArray)
                            {
                                const QString path = value.toString();
                                if (!path.isEmpty())
                                {
                                    autoLabeledImages.append(path);
                                }
                            }
                        }
                    }
                }
                const bool ok = (exitStatus == QProcess::NormalExit && exitCode == 0 && errorText.isEmpty());
                if (ok)
                {
                    // 本次训练出的辅助模型存入缓存：人工标注未变化时下次直接复用，跳过训练
                    if (!skipTrain)
                    {
                        QString bestPath = QDir(tempDir).filePath(QStringLiteral("assist/weights/best.pt"));
                        if (!QFileInfo::exists(bestPath))
                        {
                            bestPath = QDir(tempDir).filePath(QStringLiteral("assist/weights/last.pt"));
                        }
                        if (QFileInfo::exists(bestPath))
                        {
                            QDir().mkpath(QFileInfo(cachedModelPath).absolutePath());
                            if (QFileInfo::exists(cachedModelPath))
                            {
                                QFile::remove(cachedModelPath);
                            }
                            if (QFile::copy(bestPath, cachedModelPath))
                            {
                                QFile sigFile(cachedSigPath);
                                if (sigFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
                                {
                                    sigFile.write(signature.toUtf8());
                                    sigFile.close();
                                }
                                QFile classesFile(cachedClassesPath);
                                if (classesFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
                                {
                                    classesFile.write(classesKey.toUtf8());
                                    classesFile.close();
                                }
                            }
                        }
                    }
                    // 记录本次自动标注写入的图片与内容 hash：
                    // 人工未改动前可被下次辅助标注刷新纠错，人工一旦修改即转为人工标注受保护
                    QHash<QString, QString> manifest = autoLabelManifest;
                    for (const QString& labeledImage : autoLabeledImages)
                    {
                        const QString hash = labelContentHash(labelPathForImage(labeledImage));
                        if (!hash.isEmpty())
                        {
                            manifest.insert(normalizedPathKey(labeledImage), hash);
                        }
                    }
                    saveAssistManifest(manifestPath, manifest);
                }
                if (!_assistTempDir.isEmpty())
                {
                    QDir(_assistTempDir).removeRecursively();
                    _assistTempDir.clear();
                }
                if (!ok)
                {
                    ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("辅助标注失败"),
                                           errorText.isEmpty()
                                               ? QStringLiteral("训练或推理失败，请增加人工标注后重试")
                                               : errorText.left(260),
                                           3600, this);
                    return;
                }
                if (images <= 0)
                {
                    ElaMessageBar::information(ElaMessageBarType::TopRight, QStringLiteral("辅助标注完成"),
                                               QStringLiteral("未在剩余图片中检测到目标，可多人工标注几张后再试"),
                                               3200, this);
                    return;
                }
                ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("辅助标注完成"),
                                       QStringLiteral("已自动标注 %1 张图片（共 %2 个目标），人工标注未改动，请检查辅助结果")
                                           .arg(images)
                                           .arg(boxes),
                                       3600, this);
                if (!first.isEmpty() && QFileInfo::exists(first))
                {
                    // 打开第一张自动标注的图片供检查；清空当前路径避免把未标注画布的空标注覆盖写回
                    _currentImagePath.clear();
                    loadImage(first);
                }
            });
    connect(process, &QProcess::errorOccurred, this, [this, process, closeAssistDialog](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
        {
            return;
        }
        process->deleteLater();
        if (_assistProcess == process)
        {
            _assistProcess = nullptr;
        }
        _assistRunning = false;
        _assistBuffer.clear();
        closeAssistDialog();
        if (!_assistTempDir.isEmpty())
        {
            QDir(_assistTempDir).removeRecursively();
            _assistTempDir.clear();
        }
        if (_assistButton)
        {
            _assistButton->setText(QStringLiteral("辅助标注"));
        }
        refreshAssistButton();
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法启动辅助标注"),
                               QStringLiteral("请确认 Python 可执行文件存在：%1").arg(pythonExecutable()), 3200, this);
    });

    process->start(pythonExecutable(), args);
}

void Ywa_DatasetMaker::generateDataset()
{
    if (_rootDir.isEmpty())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("未打开文件夹"),
                               QStringLiteral("请先打开包含图片的文件夹并完成标注"), kMessageDisplayMsec, this);
        return;
    }
    if (_classNames.isEmpty())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("还没有类别"),
                               QStringLiteral("请先添加至少一个类别并完成标注"), kMessageDisplayMsec, this);
        return;
    }
    saveCurrentAnnotation();

    struct Entry
    {
        QString imagePath;
        QString labelPath;
    };
    QVector<Entry> entries;
    for (const QString& imagePath : _imageFiles)
    {
        const QString labelPath = labelPathForImage(imagePath);
        QFile labelFile(labelPath);
        if (!labelFile.exists() || !labelFile.open(QIODevice::ReadOnly))
        {
            continue;
        }
        const QByteArray content = labelFile.readAll().trimmed();
        labelFile.close();
        if (content.isEmpty())
        {
            continue;
        }
        entries.append({imagePath, labelPath});
    }
    if (entries.isEmpty())
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("还没有已标注的图片"),
                               QStringLiteral("请在画布上拖动画出目标框后再生成数据集"), 2800, this);
        return;
    }

    // 让用户选择加密数据集（.ywa）的保存位置
    QString baseName = QFileInfo(_rootDir).fileName();
    if (baseName.isEmpty())
    {
        baseName = QStringLiteral("dataset");
    }
    const QString outFile = QFileDialog::getSaveFileName(
        this, QStringLiteral("保存加密数据集"),
        QDir(_rootDir).filePath(baseName + QStringLiteral(".ywa")),
        QStringLiteral("YWA 加密数据集 (*.ywa)"));
    if (outFile.isEmpty())
    {
        return;
    }
    QString targetFile = outFile;
    if (!Ywa_DatasetCrypto::isYwaFile(targetFile))
    {
        targetFile += QStringLiteral(".ywa");
    }

    // 先在视觉模型目录下临时打包（不写 C 盘），生成 .ywa 后立即清理临时目录
    const QString stagingDir = QDir(Ywa_ConfigManager::instance()->visionDir()).filePath(QStringLiteral("pack_tmp"));
    QDir(stagingDir).removeRecursively();
    const QString imageTrainDir = QDir(stagingDir).filePath(QStringLiteral("images/train"));
    const QString labelTrainDir = QDir(stagingDir).filePath(QStringLiteral("labels/train"));
    QDir().mkpath(imageTrainDir);
    QDir().mkpath(labelTrainDir);

    int exported = 0;
    int sequence = 0;
    for (const Entry& entry : entries)
    {
        const QFileInfo imageInfo(entry.imagePath);
        const QString targetBase = QStringLiteral("%1_%2").arg(++sequence).arg(imageInfo.completeBaseName());
        const QString targetImage = QDir(imageTrainDir).filePath(targetBase + QLatin1Char('.') + imageInfo.suffix());
        if (!QFile::copy(entry.imagePath, targetImage))
        {
            continue;
        }
        QFile::copy(entry.labelPath, QDir(labelTrainDir).filePath(targetBase + QStringLiteral(".txt")));
        ++exported;
    }
    if (exported == 0)
    {
        QDir(stagingDir).removeRecursively();
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("生成失败"),
                               QStringLiteral("图片复制失败，请检查文件夹权限"), 2800, this);
        return;
    }

    QStringList quotedNames;
    for (const QString& name : _classNames)
    {
        QString escaped = name;
        escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
        quotedNames.append(QStringLiteral("'%1'").arg(escaped));
    }
    QString yamlText;
    yamlText += QStringLiteral("path: %1\n").arg(QDir::fromNativeSeparators(stagingDir));
    yamlText += QStringLiteral("train: images/train\n");
    yamlText += QStringLiteral("val: images/train\n");
    yamlText += QStringLiteral("nc: %1\n").arg(_classNames.size());
    yamlText += QStringLiteral("names: [%1]\n").arg(quotedNames.join(QStringLiteral(", ")));
    QFile yamlFile(QDir(stagingDir).filePath(QStringLiteral("data.yaml")));
    if (!yamlFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        QDir(stagingDir).removeRecursively();
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("生成失败"),
                               QStringLiteral("无法写入 data.yaml"), 2800, this);
        return;
    }
    yamlFile.write(yamlText.toUtf8());
    yamlFile.close();

    QString packError;
    const bool packed = Ywa_DatasetCrypto::packEncrypted(stagingDir, targetFile, &packError);
    QDir(stagingDir).removeRecursively();
    if (!packed)
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("生成失败"),
                               packError.isEmpty() ? QStringLiteral("无法生成加密数据集") : packError, 3200, this);
        return;
    }

    Q_EMIT datasetReady(targetFile);
}

/**
 * @brief 刷新“视频转图片集”按钮可用状态：按钮始终固定显示在工具栏，仅转换过程中禁用
 */
void Ywa_DatasetMaker::refreshVideoButton()
{
    if (!_videoButton)
    {
        return;
    }
    _videoButton->setVisible(true);
    _videoButton->setEnabled(!_videoConverting);
}

/**
 * @brief 视频转图片集：选择视频、提取张数与输出文件夹后调用 Python/OpenCV 抽帧
 * @details 默认列出当前文件夹中检测到的视频；当前没有打开文件夹或文件夹里没有视频时，让用户直接选择本地视频文件
 */
void Ywa_DatasetMaker::convertVideoToFrames()
{
    if (_videoConverting)
    {
        return;
    }
    QStringList videos = _videoFiles;
    if (videos.isEmpty())
    {
        const QString videoPath = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择视频文件"), _rootDir,
            QStringLiteral("视频文件 (*.mp4 *.avi *.mov *.mkv *.wmv *.flv *.webm *.m4v *.mpg *.mpeg *.ts *.mts *.m2ts *.3gp);;所有文件 (*.*)"));
        if (videoPath.isEmpty())
        {
            return;
        }
        videos.append(QDir::cleanPath(videoPath));
    }

    auto* dialog = new ElaContentDialog(window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("开始转换"));

    auto* content = new QWidget(dialog);
    auto* outerLayout = new QVBoxLayout(content);
    outerLayout->setContentsMargins(0, 12, 0, 12);
    outerLayout->setSpacing(0);

    // 居中的固定宽度表单：标签右对齐，输入控件左对齐且尺寸统一放大
    auto* form = new QWidget(content);
    form->setFixedWidth(520);
    auto* formLayout = new QVBoxLayout(form);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(20);

    auto addRow = [form, formLayout](const QString& labelText, QWidget* editor, bool expand) {
        auto* row = new QHBoxLayout();
        row->setSpacing(14);
        auto* label = new ElaText(labelText, form);
        label->setTextPixelSize(14);
        label->setFixedWidth(100);
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(label);
        if (expand)
        {
            row->addWidget(editor, 1);
        }
        else
        {
            row->addWidget(editor, 0, Qt::AlignLeft | Qt::AlignVCenter);
            row->addStretch(1);
        }
        formLayout->addLayout(row);
    };

    auto* videoBox = new ElaComboBox(form);
    videoBox->setFixedHeight(40);
    videoBox->setToolTip(QStringLiteral("当前文件夹中检测到的视频文件（没有打开文件夹时可选择本地视频）"));
    for (const QString& video : videos)
    {
        videoBox->addItem(QFileInfo(video).fileName(), video);
        videoBox->setItemData(videoBox->count() - 1, QDir::toNativeSeparators(video), Qt::ToolTipRole);
    }
    addRow(QStringLiteral("视频"), videoBox, true);

    auto* countSpin = new ElaSpinBox(form);
    countSpin->setFixedSize(150, 40);
    countSpin->setRange(1, 2000);
    countSpin->setValue(30);
    countSpin->setToolTip(QStringLiteral("从视频中均匀抽取的图片张数（采样率自定义）"));
    addRow(QStringLiteral("提取张数"), countSpin, false);

    auto* outEdit = new ElaLineEdit(form);
    outEdit->setFixedHeight(40);
    outEdit->setReadOnly(true);
    const QString defaultOutBase = _rootDir.isEmpty() ? QFileInfo(videos.first()).absolutePath() : _rootDir;
    outEdit->setText(QDir::toNativeSeparators(QDir(defaultOutBase).filePath(QStringLiteral("video_frames"))));
    outEdit->setToolTip(QStringLiteral("抽帧图片的输出文件夹（支持中文路径）"));
    auto* outButton = new ElaPushButton(QStringLiteral("选择"), form);
    outButton->setFixedSize(88, 40);
    outButton->setBorderRadius(6);
    connect(outButton, &ElaPushButton::clicked, dialog, [dialog, outEdit]() {
        const QString dir = QFileDialog::getExistingDirectory(
            dialog, QStringLiteral("选择输出文件夹"), outEdit->text(),
            QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
        if (!dir.isEmpty())
        {
            outEdit->setText(QDir::toNativeSeparators(dir));
        }
    });
    auto* outContainer = new QWidget(form);
    auto* outLayout = new QHBoxLayout(outContainer);
    outLayout->setContentsMargins(0, 0, 0, 0);
    outLayout->setSpacing(10);
    outLayout->addWidget(outEdit, 1);
    outLayout->addWidget(outButton);
    addRow(QStringLiteral("输出文件夹"), outContainer, true);

    auto* centerRow = new QHBoxLayout();
    centerRow->setContentsMargins(0, 0, 0, 0);
    centerRow->addStretch(1);
    centerRow->addWidget(form);
    centerRow->addStretch(1);
    outerLayout->addStretch(1);
    outerLayout->addLayout(centerRow);
    outerLayout->addStretch(1);

    dialog->setCentralWidget(content);
    dialog->resize(640, 340);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, [this, dialog, videoBox, countSpin, outEdit]() {
        const QString video = videoBox->currentData().toString();
        const QString outDir = QDir::cleanPath(outEdit->text().trimmed());
        const int count = countSpin->value();
        dialog->close();
        if (!video.isEmpty() && !outDir.isEmpty())
        {
            startVideoProcess(video, outDir, count);
        }
    });
    dialog->show();
}

QString Ywa_DatasetMaker::pythonExecutable() const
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

QString Ywa_DatasetMaker::workerScriptPath() const
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("yolo/ywa_yolo.py"));
}

/**
 * @brief 启动 Python/OpenCV 抽帧进程；完成后自动打开输出文件夹继续标注
 */
void Ywa_DatasetMaker::startVideoProcess(const QString& videoPath, const QString& outDir, int count)
{
    if (_videoConverting)
    {
        return;
    }
    const QString script = workerScriptPath();
    if (!QFileInfo::exists(script))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("缺少驱动脚本"),
                               QStringLiteral("未找到 %1，请重新 CMake 配置后编译").arg(QDir::toNativeSeparators(script)),
                               2800, this);
        return;
    }
    if (!QDir().mkpath(outDir))
    {
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法创建输出文件夹"),
                               QDir::toNativeSeparators(outDir), 2800, this);
        return;
    }
    // 输出文件夹里没有类别表时沿用当前文件夹的 classes.txt，抽帧后可直接标注
    const QString srcClasses = QDir(_rootDir).filePath(QStringLiteral("classes.txt"));
    const QString dstClasses = QDir(outDir).filePath(QStringLiteral("classes.txt"));
    if (!_rootDir.isEmpty() && _rootDir != outDir && QFileInfo::exists(srcClasses) && !QFileInfo::exists(dstClasses))
    {
        QFile::copy(srcClasses, dstClasses);
    }

    auto* process = new QProcess(this);
    _videoProcess = process;
    _videoConverting = true;
    if (_videoButton)
    {
        _videoButton->setEnabled(false);
        _videoButton->setText(QStringLiteral("转换中…"));
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    env.insert(QStringLiteral("PYTHONUNBUFFERED"), QStringLiteral("1"));
    process->setProcessEnvironment(env);
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setWorkingDirectory(outDir);

    const QStringList args = {
        script,
        QStringLiteral("--mode"), QStringLiteral("extract_frames"),
        QStringLiteral("--video"), videoPath,
        QStringLiteral("--out"), outDir,
        QStringLiteral("--count"), QString::number(qMax(1, count)),
    };

    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this, process, outDir](int exitCode, QProcess::ExitStatus exitStatus) {
                const QByteArray output = process->readAllStandardOutput();
                process->deleteLater();
                if (_videoProcess == process)
                {
                    _videoProcess = nullptr;
                }
                _videoConverting = false;
                if (_videoButton)
                {
                    _videoButton->setText(QStringLiteral("视频转图片集"));
                }
                refreshVideoButton();

                int saved = 0;
                QString resultDir;
                QString errorText;
                const QStringList lines = QString::fromUtf8(output)
                                              .split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
                for (const QString& line : lines)
                {
                    const QString trimmed = line.trimmed();
                    if (trimmed.startsWith(QStringLiteral("YWA_ERROR ")))
                    {
                        errorText = trimmed.mid(10).trimmed();
                    }
                    else if (trimmed.startsWith(QStringLiteral("YWA_RESULT ")))
                    {
                        const QJsonDocument doc = QJsonDocument::fromJson(trimmed.mid(11).toUtf8());
                        if (doc.isObject())
                        {
                            const QJsonObject obj = doc.object();
                            saved = obj.value(QStringLiteral("count")).toInt();
                            resultDir = obj.value(QStringLiteral("dir")).toString();
                        }
                    }
                }
                const bool ok = (exitStatus == QProcess::NormalExit && exitCode == 0 && saved > 0);
                if (!ok)
                {
                    if (errorText.isEmpty())
                    {
                        errorText = QStringLiteral("提取失败，请确认视频文件可用");
                    }
                    ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("视频转换失败"), errorText,
                                           3200, this);
                    return;
                }
                const QString targetDir = resultDir.isEmpty() ? outDir : resultDir;
                ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("视频转换完成"),
                                       QStringLiteral("已提取 %1 张图片到 %2")
                                           .arg(saved)
                                           .arg(QDir::toNativeSeparators(targetDir)),
                                       3000, this);
                // 自动打开输出文件夹，直接开始标注抽出的图片
                setRootFolder(targetDir);
            });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
        {
            return;
        }
        process->deleteLater();
        if (_videoProcess == process)
        {
            _videoProcess = nullptr;
        }
        _videoConverting = false;
        if (_videoButton)
        {
            _videoButton->setText(QStringLiteral("视频转图片集"));
        }
        refreshVideoButton();
        ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("无法启动视频转换"),
                               QStringLiteral("请确认 Python 可执行文件存在：%1").arg(pythonExecutable()), 3200, this);
    });
    process->start(pythonExecutable(), args);
}
