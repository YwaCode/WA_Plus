#include "Ywa_MobileWaveformItem.h"

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

#include <algorithm>

Ywa_MobileWaveformItem::Ywa_MobileWaveformItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    setOpaquePainting(false);
}

void Ywa_MobileWaveformItem::setTextColor(const QColor& color)
{
    if (_textColor == color)
    {
        return;
    }
    _textColor = color;
    Q_EMIT textColorChanged();
    update();
}

void Ywa_MobileWaveformItem::setGridColor(const QColor& color)
{
    if (_gridColor == color)
    {
        return;
    }
    _gridColor = color;
    Q_EMIT gridColorChanged();
    update();
}

/**
 * @brief 与桌面波形控件一致的默认通道配色
 */
QColor Ywa_MobileWaveformItem::defaultColor(int index)
{
    static const QColor colors[] = {
        QColor(0xFF, 0x5A, 0x5A), QColor(0x36, 0xC8, 0x6A), QColor(0x4E, 0x9B, 0xFF),
        QColor(0xFF, 0xB8, 0x4D), QColor(0xB4, 0x7E, 0xFF), QColor(0x36, 0xD1, 0xDC),
        QColor(0xFF, 0x7A, 0xC8), QColor(0xA0, 0xD9, 0x11)
    };
    const int count = static_cast<int>(sizeof(colors) / sizeof(colors[0]));
    return colors[(index >= 0 ? index : 0) % count];
}

void Ywa_MobileWaveformItem::ensureChannel(int index)
{
    while (_channels.size() <= index)
    {
        Channel channel;
        channel.name = QStringLiteral("ch%1").arg(_channels.size());
        channel.color = defaultColor(_channels.size());
        _channels.append(channel);
    }
}

void Ywa_MobileWaveformItem::setChannelNames(const QStringList& names)
{
    if (names.isEmpty())
    {
        return;
    }
    ensureChannel(names.size() - 1);
    for (int i = 0; i < names.size(); ++i)
    {
        if (_channels.at(i).name != names.at(i))
        {
            _channels[i].name = names.at(i);
        }
    }
    update();
}

/**
 * @brief 设置要显示的通道（不在列表中的通道只保留采样但不绘制）
 */
void Ywa_MobileWaveformItem::setBoundChannels(const QStringList& names)
{
    if (_boundChannels == names)
    {
        return;
    }
    _boundChannels = names;
    update();
}

void Ywa_MobileWaveformItem::appendFrame(const QVariantList& values)
{
    if (values.isEmpty())
    {
        return;
    }
    for (int i = 0; i < values.size(); ++i)
    {
        ensureChannel(i);
        Channel& channel = _channels[i];
        channel.samples.append(values.at(i).toDouble());
        if (channel.samples.size() > kMaxSamples)
        {
            channel.samples.remove(0, channel.samples.size() - kMaxSamples);
        }
    }
    update();
}

void Ywa_MobileWaveformItem::clear()
{
    for (Channel& channel : _channels)
    {
        channel.samples.clear();
    }
    update();
}

/**
 * @brief 绘制网格、图例与多通道折线（无数据时显示占位提示）
 */
void Ywa_MobileWaveformItem::paint(QPainter* painter)
{
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF bounds = boundingRect();
    if (bounds.width() < 24.0 || bounds.height() < 24.0)
    {
        return;
    }

    // 计算所有已绑定通道中最长的样本数（窗口宽度）；未绑定任何通道时提示用户去绑定
    int windowSize = 0;
    for (const Channel& channel : _channels)
    {
        if (!isBound(channel.name))
        {
            continue;
        }
        windowSize = qMax(windowSize, static_cast<int>(channel.samples.size()));
    }

    if (windowSize < 2)
    {
        QFont font = painter->font();
        font.setPixelSize(13);
        painter->setFont(font);
        painter->setPen(_textColor);
        painter->drawText(bounds, Qt::AlignCenter,
                          _boundChannels.isEmpty() ? QStringLiteral("未绑定通道") : QStringLiteral("等待绑定通道的数据…"));
        return;
    }

    // 图例占顶部约 24px，其余为绘图区
    const QRectF plot(bounds.left() + 12.0, bounds.top() + 28.0, bounds.width() - 24.0, bounds.height() - 40.0);
    if (plot.width() < 20.0 || plot.height() < 20.0)
    {
        return;
    }

    // ---------------- 数值范围 ----------------
    double minValue = 0.0;
    double maxValue = 0.0;
    bool hasValue = false;
    for (const Channel& channel : _channels)
    {
        if (!isBound(channel.name))
        {
            continue;
        }
        for (const double sample : channel.samples)
        {
            if (!hasValue)
            {
                minValue = sample;
                maxValue = sample;
                hasValue = true;
            }
            else
            {
                minValue = qMin(minValue, sample);
                maxValue = qMax(maxValue, sample);
            }
        }
    }
    if (!hasValue)
    {
        return;
    }
    if (maxValue - minValue < 1e-9)
    {
        minValue -= 1.0;
        maxValue += 1.0;
    }
    const double padding = (maxValue - minValue) * 0.1;
    minValue -= padding;
    maxValue += padding;
    const double valueRange = maxValue - minValue;

    // ---------------- 网格 ----------------
    QPen gridPen(_gridColor);
    gridPen.setWidthF(1.0);
    painter->setPen(gridPen);
    const int horizontalLines = 4;
    const int verticalLines = 6;
    for (int i = 0; i <= horizontalLines; ++i)
    {
        const double y = plot.top() + plot.height() * i / horizontalLines;
        painter->drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }
    for (int i = 0; i <= verticalLines; ++i)
    {
        const double x = plot.left() + plot.width() * i / verticalLines;
        painter->drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }

    // ---------------- 图例 ----------------
    QFont legendFont = painter->font();
    legendFont.setPixelSize(11);
    painter->setFont(legendFont);
    qreal legendX = bounds.left() + 10.0;
    const qreal legendTop = bounds.top() + 6.0;
    for (const Channel& channel : _channels)
    {
        if (!isBound(channel.name))
        {
            continue;
        }
        const QString label = channel.name;
        const qreal textWidth = painter->fontMetrics().horizontalAdvance(label);
        if (legendX + 10.0 + textWidth > bounds.right() - 6.0)
        {
            break;
        }
        painter->fillRect(QRectF(legendX, legendTop + 3.0, 9.0, 9.0), channel.color);
        painter->setPen(_textColor);
        painter->drawText(QRectF(legendX + 13.0, legendTop, textWidth + 4.0, 16.0), Qt::AlignVCenter | Qt::AlignLeft, label);
        legendX += 13.0 + textWidth + 12.0;
    }

    // ---------------- 折线 ----------------
    for (const Channel& channel : _channels)
    {
        if (!isBound(channel.name))
        {
            continue;
        }
        const int count = static_cast<int>(channel.samples.size());
        if (count < 2)
        {
            continue;
        }
        // 通道样本不足窗口长度时按右对齐（最新数据靠右）
        const int offset = windowSize - count;
        QPolygonF points;
        points.reserve(count);
        for (int i = 0; i < count; ++i)
        {
            const double x = plot.left() + plot.width() * (offset + i) / (windowSize - 1);
            const double normalized = (channel.samples.at(i) - minValue) / valueRange;
            const double y = plot.bottom() - normalized * plot.height();
            points.append(QPointF(x, y));
        }
        QPen linePen(channel.color);
        linePen.setWidthF(1.6);
        linePen.setJoinStyle(Qt::RoundJoin);
        linePen.setCapStyle(Qt::RoundCap);
        painter->setPen(linePen);
        painter->drawPolyline(points);
    }
}
