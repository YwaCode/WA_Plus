#include "Ywa_VideoView.h"

#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include "ElaTheme.h"

Ywa_VideoView::Ywa_VideoView(QWidget* parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumHeight(180);
    setAttribute(Qt::WA_OpaquePaintEvent, false);

    // 主题切换时重绘
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode themeMode) {
        Q_UNUSED(themeMode);
        update();
    });
}

void Ywa_VideoView::setFrame(const QImage& frame)
{
    _frame = frame;
    update();
}

void Ywa_VideoView::clearFrame(const QString& placeholder)
{
    _frame = QImage();
    _placeholder = placeholder;
    _topRightText.clear();
    update();
}

void Ywa_VideoView::setTopRightText(const QString& text)
{
    if (_topRightText == text)
    {
        return;
    }
    _topRightText = text;
    update();
}

void Ywa_VideoView::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);

    const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();

    // 圆角背景（深色，完整画面等比例显示时两侧留边更自然）
    QPainterPath backgroundPath;
    const QRectF backgroundRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    backgroundPath.addRoundedRect(backgroundRect, 8, 8);
    painter.fillPath(backgroundPath, QColor(0x0f, 0x14, 0x20));

    if (!_frame.isNull())
    {
        // 完整画面等比例填充：保持宽高比缩放到完整显示在区域内（不拉伸、不裁剪）
        painter.save();
        painter.setClipPath(backgroundPath);
        const QSize scaledSize = _frame.size().scaled(size(), Qt::KeepAspectRatio);
        const QRect targetRect(QPoint((width() - scaledSize.width()) / 2, (height() - scaledSize.height()) / 2), scaledSize);
        painter.drawImage(targetRect, _frame);
        painter.restore();
    }
    else if (!_placeholder.isEmpty())
    {
        QFont font = painter.font();
        font.setPixelSize(14);
        painter.setFont(font);
        painter.setPen(ElaThemeColor(themeMode, BasicDetailsText));
        painter.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap, _placeholder);
    }

    // 右上角叠加文字（例如实时帧率）：画在控件坐标上，不受画面裁剪影响
    if (!_topRightText.isEmpty())
    {
        QFont overlayFont = painter.font();
        overlayFont.setPixelSize(14);
        painter.setFont(overlayFont);
        const QFontMetrics fm(overlayFont);
        const int textWidth = fm.horizontalAdvance(_topRightText) + 20;
        const int textHeight = fm.height() + 12;
        const QRect overlayRect(width() - textWidth - 12, 12, textWidth, textHeight);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(18, 24, 36, 190));
        painter.drawRoundedRect(overlayRect, 8, 8);
        painter.setPen(QColor(0xE3, 0xEC, 0xF8));
        painter.drawText(overlayRect, Qt::AlignCenter, _topRightText);
    }

    // 边框
    painter.setPen(QPen(ElaThemeColor(themeMode, BasicBorder), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(backgroundPath);
}
