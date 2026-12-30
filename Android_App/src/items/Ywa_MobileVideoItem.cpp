#include "Ywa_MobileVideoItem.h"

#include <QPainter>

Ywa_MobileVideoItem::Ywa_MobileVideoItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
    // 视频始终铺满整个区域（cover 裁剪无透明边），按不透明绘制提升性能
    setOpaquePainting(true);
}

void Ywa_MobileVideoItem::setFrame(const QImage& frame)
{
    _frame = frame;
    Q_EMIT frameChanged();
    update();
}

/**
 * @brief 等比例铺满绘制：按 cover 方式放大到覆盖整个控件，居中裁剪超出部分
 */
void Ywa_MobileVideoItem::paint(QPainter* painter)
{
    painter->fillRect(0, 0, static_cast<int>(width()), static_cast<int>(height()), QColor(0x05, 0x0A, 0x12));
    if (_frame.isNull() || width() <= 0 || height() <= 0)
    {
        return;
    }

    const qreal srcWidth = static_cast<qreal>(_frame.width());
    const qreal srcHeight = static_cast<qreal>(_frame.height());
    if (srcWidth <= 0 || srcHeight <= 0)
    {
        return;
    }

    // cover：取宽高缩放比例中的较大值，保证画面铺满且不变形
    const qreal scale = qMax(width() / srcWidth, height() / srcHeight);
    const qreal drawWidth = srcWidth * scale;
    const qreal drawHeight = srcHeight * scale;
    const QRectF target((width() - drawWidth) / 2.0, (height() - drawHeight) / 2.0, drawWidth, drawHeight);

    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawImage(target, _frame);
}
