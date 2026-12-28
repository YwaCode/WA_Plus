#include "Ywa_WaveformWidget.h"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <QtMath>

#include "ElaDef.h"
#include "ElaTheme.h"

namespace
{
// 每个通道最多保留的样本点数
constexpr int kMaxSamples = 4000;
// 时间轴缩放范围
constexpr double kMinViewSpan = 5.0;
constexpr double kMaxViewSpan = 20000.0;
constexpr double kDefaultViewSpan = 400.0;
// 图例行高
constexpr int kLegendRowHeight = 18;
// 默认通道颜色（适配深浅色主题）
const QColor kDefaultColors[] = {
    QColor(0x4E, 0x9B, 0xFF), QColor(0xFF, 0x6B, 0x6B), QColor(0x4C, 0xD9, 0x64),
    QColor(0xFF, 0xB8, 0x4D), QColor(0xB3, 0x6B, 0xFF), QColor(0x36, 0xD1, 0xDC),
    QColor(0xFF, 0x5E, 0xB8), QColor(0x8B, 0xC3, 0x4A), QColor(0xFF, 0xD9, 0x3D),
    QColor(0x6C, 0x7B, 0xFF)
};
constexpr int kDefaultColorCount = static_cast<int>(sizeof(kDefaultColors) / sizeof(kDefaultColors[0]));
} // namespace

Ywa_WaveformWidget::Ywa_WaveformWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumSize(minimumSizeHint());
    setMouseTracking(false);
    // 主题切换后重绘
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { update(); });
}

void Ywa_WaveformWidget::ensureChannel(int index)
{
    while (_channels.size() <= index)
    {
        Channel channel;
        channel.name = QStringLiteral("ch%1").arg(_channels.size());
        channel.color = defaultColor(_channels.size());
        channel.visible = _pendingVisibility.value(_channels.size(), true);
        _channels.append(channel);
    }
}

QColor Ywa_WaveformWidget::defaultColor(int index)
{
    return kDefaultColors[qBound(0, index, kDefaultColorCount - 1) % kDefaultColorCount];
}

/**
 * @brief 追加一帧数据：逐通道保存样本并跟随最新数据滚动
 */
void Ywa_WaveformWidget::appendFrame(const QVector<double>& values)
{
    if (values.isEmpty())
    {
        return;
    }
    for (int i = 0; i < values.size(); ++i)
    {
        ensureChannel(i);
        Channel& channel = _channels[i];
        channel.samples.append(values.at(i));
        if (channel.samples.size() > kMaxSamples)
        {
            channel.samples.remove(0, channel.samples.size() - kMaxSamples);
        }
    }
    ++_totalSamples;
    if (_followLatest)
    {
        _viewEnd = static_cast<double>(qMax<qint64>(0, _totalSamples - 1));
    }
    update();
}

void Ywa_WaveformWidget::clear()
{
    _channels.clear();
    _pendingVisibility.clear();
    _totalSamples = 0;
    _viewSpan = kDefaultViewSpan;
    _viewEnd = 0.0;
    _followLatest = true;
    _dragging = false;
    _legendRects.clear();
    update();
}

void Ywa_WaveformWidget::setChannelNames(const QStringList& names)
{
    for (int i = 0; i < names.size(); ++i)
    {
        ensureChannel(i);
        if (!names.at(i).isEmpty())
        {
            _channels[i].name = names.at(i);
        }
    }
    // 通道数量减少（例如关闭了某个控件的本地回显 / 删除控件）时移除多余通道
    if (names.size() < _channels.size())
    {
        _channels.resize(names.size());
    }
    update();
}

QColor Ywa_WaveformWidget::channelColor(int index) const
{
    if (index < 0 || index >= _channels.size())
    {
        return defaultColor(qMax(0, index));
    }
    return _channels.at(index).color;
}

void Ywa_WaveformWidget::setChannelColor(int index, const QColor& color)
{
    if (!color.isValid())
    {
        return;
    }
    ensureChannel(index);
    _channels[index].color = color;
    update();
}

bool Ywa_WaveformWidget::isChannelVisible(int index) const
{
    if (index < 0)
    {
        return false;
    }
    if (index >= _channels.size())
    {
        return _pendingVisibility.value(index, true);
    }
    return _channels.at(index).visible;
}

void Ywa_WaveformWidget::setChannelVisible(int index, bool visible)
{
    if (index < 0)
    {
        return;
    }
    // 通道尚未创建时先记录预设，数据到达创建通道后自动生效
    if (index >= _channels.size())
    {
        _pendingVisibility.insert(index, visible);
        return;
    }
    _channels[index].visible = visible;
    update();
}

void Ywa_WaveformWidget::setFillColor(const QColor& color)
{
    _fillColor = color.isValid() ? color : QColor();
    update();
}

QStringList Ywa_WaveformWidget::channelNameList() const
{
    QStringList names;
    names.reserve(_channels.size());
    for (const Channel& channel : _channels)
    {
        names.append(channel.name);
    }
    return names;
}

/**
 * @brief 绘图区（去掉左侧 Y 轴刻度、底部 X 轴刻度与四周留白）
 */
QRectF Ywa_WaveformWidget::plotRect() const
{
    const QRectF area = QRectF(rect());
    QRectF plot(area.left() + 54.0, area.top() + 12.0, area.width() - 66.0, area.height() - 36.0);
    if (plot.width() < 10.0 || plot.height() < 10.0)
    {
        return QRectF();
    }
    return plot;
}

int Ywa_WaveformWidget::channelSampleIndex(const Channel& channel, qint64 globalIndex) const
{
    const qint64 offset = _totalSamples - channel.samples.size();
    const qint64 index = globalIndex - offset;
    if (index < 0 || index >= channel.samples.size())
    {
        return -1;
    }
    return static_cast<int>(index);
}

int Ywa_WaveformWidget::legendHitIndex(const QPoint& pos) const
{
    for (int i = 0; i < _legendRects.size(); ++i)
    {
        if (_legendRects.at(i).contains(pos))
        {
            return i;
        }
    }
    return -1;
}

/**
 * @brief 绘制背景、网格、坐标刻度、图例与多通道曲线
 */
void Ywa_WaveformWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();
    const QColor baseColor = _fillColor.isValid() ? _fillColor : ElaThemeColor(themeMode, BasicBase);
    const QColor borderColor = ElaThemeColor(themeMode, BasicBorder);
    const QColor textColor = ElaThemeColor(themeMode, BasicText);
    const QColor detailColor = ElaThemeColor(themeMode, BasicDetailsText);

    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    // 背景卡片
    const QRectF background = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(QPen(borderColor, 1.0));
    painter.setBrush(baseColor);
    painter.drawRoundedRect(background, 6.0, 6.0);

    _legendRects.clear();

    const QRectF plot = plotRect();
    if (plot.isEmpty())
    {
        return;
    }

    QFont labelFont = font();
    labelFont.setPixelSize(11);
    painter.setFont(labelFont);

    // 无数据提示
    if (_totalSamples <= 0 || _channels.isEmpty())
    {
        painter.setPen(detailColor);
        painter.drawText(plot, Qt::AlignCenter,
                         QStringLiteral("等待数据…\nFireWater 格式：<any>:ch0,ch1,ch2,...\\n 或 ch0,ch1,ch2,...\\n"));
        return;
    }

    const double viewStart = _viewEnd - _viewSpan;
    const qint64 viewStartIndex = static_cast<qint64>(qFloor(viewStart));
    const qint64 viewEndIndex = static_cast<qint64>(qCeil(_viewEnd));

    // 计算可见范围内 Y 轴量程
    double minValue = 0.0;
    double maxValue = 0.0;
    bool hasValue = false;
    for (const Channel& channel : _channels)
    {
        if (!channel.visible)
        {
            continue;
        }
        const int first = channelSampleIndex(channel, viewStartIndex);
        const int last = channelSampleIndex(channel, viewEndIndex);
        if (first < 0 && last < 0)
        {
            continue;
        }
        const int from = qMax(0, first < 0 ? 0 : first);
        const int to = qMin(channel.samples.size() - 1, last < 0 ? channel.samples.size() - 1 : last);
        for (int i = from; i <= to; ++i)
        {
            const double value = channel.samples.at(i);
            if (!hasValue)
            {
                minValue = value;
                maxValue = value;
                hasValue = true;
            }
            else
            {
                minValue = qMin(minValue, value);
                maxValue = qMax(maxValue, value);
            }
        }
    }
    if (!hasValue)
    {
        minValue = -1.0;
        maxValue = 1.0;
    }
    if (qFuzzyCompare(minValue + 1.0, maxValue + 1.0))
    {
        minValue -= 1.0;
        maxValue += 1.0;
    }
    else
    {
        const double padding = (maxValue - minValue) * 0.1;
        minValue -= padding;
        maxValue += padding;
    }

    // 网格与刻度
    const QColor gridColor(borderColor.red(), borderColor.green(), borderColor.blue(), 90);
    painter.setPen(QPen(gridColor, 1.0, Qt::DashLine));
    constexpr int kHorizontalLines = 4;
    for (int i = 0; i <= kHorizontalLines; ++i)
    {
        const double y = plot.top() + plot.height() * i / kHorizontalLines;
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }
    constexpr int kVerticalLines = 5;
    for (int i = 0; i <= kVerticalLines; ++i)
    {
        const double x = plot.left() + plot.width() * i / kVerticalLines;
        painter.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }

    // Y 轴刻度文字
    painter.setPen(detailColor);
    for (int i = 0; i <= kHorizontalLines; ++i)
    {
        const double y = plot.top() + plot.height() * i / kHorizontalLines;
        const double value = maxValue - (maxValue - minValue) * i / kHorizontalLines;
        const QRectF textRect(0.0, y - 8.0, plot.left() - 6.0, 16.0);
        painter.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, QString::number(value, 'g', 5));
    }
    // X 轴刻度文字（样本序号）
    const QRectF leftTextRect(plot.left(), plot.bottom() + 4.0, 80.0, 16.0);
    painter.drawText(leftTextRect, Qt::AlignLeft | Qt::AlignVCenter, QString::number(qMax<qint64>(0, viewStartIndex)));
    const QRectF rightTextRect(plot.right() - 80.0, plot.bottom() + 4.0, 80.0, 16.0);
    painter.drawText(rightTextRect, Qt::AlignRight | Qt::AlignVCenter, QString::number(qMax<qint64>(0, viewEndIndex)));

    // 曲线（裁剪到绘图区）
    painter.save();
    painter.setClipRect(plot.adjusted(0.0, 0.0, 0.0, 0.0));
    const double valueRange = maxValue - minValue;
    for (const Channel& channel : _channels)
    {
        if (!channel.visible || channel.samples.isEmpty())
        {
            continue;
        }
        const qint64 offset = _totalSamples - channel.samples.size();
        const qint64 firstGlobal = qMax(offset, viewStartIndex - 1);
        const qint64 lastGlobal = qMin(_totalSamples - 1, viewEndIndex + 1);
        if (firstGlobal > lastGlobal)
        {
            continue;
        }

        QPainterPath path;
        bool started = false;
        for (qint64 g = firstGlobal; g <= lastGlobal; ++g)
        {
            const int index = channelSampleIndex(channel, g);
            if (index < 0)
            {
                continue;
            }
            const double x = plot.left() + (static_cast<double>(g) - viewStart) / _viewSpan * plot.width();
            const double y = plot.bottom() - (channel.samples.at(index) - minValue) / valueRange * plot.height();
            if (!started)
            {
                path.moveTo(x, y);
                started = true;
            }
            else
            {
                path.lineTo(x, y);
            }
        }
        if (started)
        {
            painter.setPen(QPen(channel.color, 1.6));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(path);
        }
    }
    painter.restore();

    // 绘图区边框
    painter.setPen(QPen(borderColor, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(plot);

    // 图例（左上角，可点击切换显示 / 右键切换颜色）
    QFont legendFont = font();
    legendFont.setPixelSize(11);
    painter.setFont(legendFont);
    const QFontMetrics metrics(legendFont);
    double legendY = plot.top() + 6.0;
    for (int i = 0; i < _channels.size(); ++i)
    {
        const Channel& channel = _channels.at(i);
        const QString text = channel.name;
        const double textWidth = metrics.horizontalAdvance(text);
        const QRectF rowRect(plot.left() + 6.0, legendY, textWidth + 26.0, kLegendRowHeight);
        _legendRects.append(rowRect);

        // 半透明底板，避免图例文字与曲线混在一起
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(baseColor.red(), baseColor.green(), baseColor.blue(), 190));
        painter.drawRoundedRect(rowRect, 3.0, 3.0);

        // 色块
        const QRectF swatch(rowRect.left() + 5.0, rowRect.top() + 4.0, 10.0, 10.0);
        painter.setBrush(channel.visible ? channel.color : QColor(channel.color.red(), channel.color.green(), channel.color.blue(), 70));
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(swatch, 2.0, 2.0);

        // 名称（隐藏时文字变淡）
        painter.setPen(channel.visible ? textColor : detailColor);
        const QRectF nameRect(rowRect.left() + 20.0, rowRect.top(), textWidth + 4.0, kLegendRowHeight);
        painter.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, text);

        legendY += kLegendRowHeight + 2.0;
    }
}

/**
 * @brief 滚轮缩放时间轴：以光标位置对应的样本点为锚点
 */
void Ywa_WaveformWidget::wheelEvent(QWheelEvent* event)
{
    const QRectF plot = plotRect();
    if (plot.isEmpty() || _totalSamples <= 0)
    {
        QWidget::wheelEvent(event);
        return;
    }
    const double factor = event->angleDelta().y() > 0 ? 0.85 : (1.0 / 0.85);
    const double newSpan = qBound(kMinViewSpan, _viewSpan * factor, kMaxViewSpan);
    const double latest = static_cast<double>(qMax<qint64>(0, _totalSamples - 1));
    _viewSpan = newSpan;
    // 缩放后始终保持自动追踪最新数据：放大 / 缩小后新数据到来时窗口跟着滚动到最新样本
    _followLatest = true;
    _viewEnd = latest;
    update();
    event->accept();
}

void Ywa_WaveformWidget::mousePressEvent(QMouseEvent* event)
{
    const int legendIndex = legendHitIndex(event->position().toPoint());
    if (legendIndex >= 0 && legendIndex < _channels.size())
    {
        if (event->button() == Qt::LeftButton)
        {
            // 左键点击图例：切换通道显示 / 隐藏
            _channels[legendIndex].visible = !_channels[legendIndex].visible;
            update();
        }
        else if (event->button() == Qt::RightButton)
        {
            // 右键点击图例：循环切换预设颜色（自定义通道颜色）
            const QColor current = _channels[legendIndex].color;
            int next = 0;
            for (int i = 0; i < kDefaultColorCount; ++i)
            {
                if (kDefaultColors[i] == current)
                {
                    next = (i + 1) % kDefaultColorCount;
                    break;
                }
            }
            _channels[legendIndex].color = kDefaultColors[next];
            update();
        }
        event->accept();
        return;
    }

    if (event->button() == Qt::LeftButton && !plotRect().isEmpty())
    {
        // 左键拖动平移时间轴（查看数据）；移动整个控件改用 Alt+左键拖动或鼠标中键拖动
        _dragging = true;
        _lastMousePos = event->position().toPoint();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void Ywa_WaveformWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!_dragging)
    {
        QWidget::mouseMoveEvent(event);
        return;
    }
    const QRectF plot = plotRect();
    if (plot.isEmpty() || _totalSamples <= 0)
    {
        return;
    }
    const QPoint pos = event->position().toPoint();
    const int dx = pos.x() - _lastMousePos.x();
    _lastMousePos = pos;

    const double deltaSamples = -static_cast<double>(dx) / plot.width() * _viewSpan;
    const double latest = static_cast<double>(qMax<qint64>(0, _totalSamples - 1));
    _followLatest = false;
    _viewEnd = qBound(_viewSpan, _viewEnd + deltaSamples, qMax(_viewSpan, latest));
    update();
    event->accept();
}

void Ywa_WaveformWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && _dragging)
    {
        _dragging = false;
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

/**
 * @brief 双击恢复实时跟随与默认时间轴跨度
 */
void Ywa_WaveformWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        _followLatest = true;
        _viewSpan = kDefaultViewSpan;
        _viewEnd = static_cast<double>(qMax<qint64>(0, _totalSamples - 1));
        _dragging = false;
        update();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
