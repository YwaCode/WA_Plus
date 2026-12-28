#include "Ywa_VerticalSplitter.h"

#include <QColor>
#include <QEnterEvent>
#include <QPainter>

namespace
{
// 手柄常态/悬停配色
const QColor kHandleColor(160, 160, 160, 120);
const QColor kHandleHoverColor(0, 120, 212, 220);
constexpr int kBarThickness = 3;
constexpr int kBarSideMargin = 12;
} // namespace

Ywa_SplitterHandle::Ywa_SplitterHandle(Qt::Orientation orientation, QSplitter* parent)
    : QSplitterHandle(orientation, parent)
{
    // 上下拖动光标
    setCursor(Qt::SplitVCursor);
}

void Ywa_SplitterHandle::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(_isHovered ? kHandleHoverColor : kHandleColor);

    // 在中间画一条圆角横条作为可拖动提示
    const QRectF barRect(rect().left() + kBarSideMargin,
                         rect().center().y() - kBarThickness / 2.0,
                         rect().width() - kBarSideMargin * 2,
                         kBarThickness);
    painter.drawRoundedRect(barRect, kBarThickness / 2.0, kBarThickness / 2.0);
}

void Ywa_SplitterHandle::enterEvent(QEnterEvent* event)
{
    _isHovered = true;
    update();
    QSplitterHandle::enterEvent(event);
}

void Ywa_SplitterHandle::leaveEvent(QEvent* event)
{
    _isHovered = false;
    update();
    QSplitterHandle::leaveEvent(event);
}

Ywa_VerticalSplitter::Ywa_VerticalSplitter(QWidget* parent)
    : QSplitter(Qt::Vertical, parent)
{
    setChildrenCollapsible(false);
    setHandleWidth(10);
}

QSplitterHandle* Ywa_VerticalSplitter::createHandle()
{
    return new Ywa_SplitterHandle(orientation(), this);
}
