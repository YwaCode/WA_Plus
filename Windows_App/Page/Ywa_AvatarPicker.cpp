#include "Ywa_AvatarPicker.h"

#include <QEnterEvent>
#include <QFont>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include "ElaTheme.h"

Ywa_AvatarPicker::Ywa_AvatarPicker(int diameter, QWidget* parent)
    : QWidget(parent)
    , _diameter(qMax(40, diameter))
{
    setFixedSize(_diameter, _diameter);
    setCursor(Qt::PointingHandCursor);
    setToolTip(QStringLiteral("点击选择本地图片作为头像"));
    setMouseTracking(true);

    // 主题切换时重绘（颜色跟随 Ela 主题）
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode themeMode) {
        Q_UNUSED(themeMode);
        update();
    });
}

void Ywa_AvatarPicker::setAvatarImage(const QImage& image)
{
    _image = image;
    update();
}

/**
 * @brief 绘制圆形头像、边框以及悬停时的半透明阴影 + 相机图标
 */
void Ywa_AvatarPicker::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);

    const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();
    const QRectF circleRect(1.0, 1.0, width() - 2.0, height() - 2.0);

    QPainterPath circlePath;
    circlePath.addEllipse(circleRect);

    // 圆形裁剪区域内绘制头像或默认占位图
    painter.save();
    painter.setClipPath(circlePath);
    if (!_image.isNull())
    {
        // 居中取正方形再拉伸铺满圆形区域
        const QSize sourceSize = _image.size();
        const int side = qMin(sourceSize.width(), sourceSize.height());
        const QRect sourceRect((sourceSize.width() - side) / 2, (sourceSize.height() - side) / 2, side, side);
        painter.drawImage(circleRect, _image, QRectF(sourceRect));
    }
    else
    {
        // 未设置头像：主题底色 + 用户图标
        painter.fillRect(rect(), ElaThemeColor(themeMode, BasicBaseDeep));
        QFont iconFont(QStringLiteral("ElaAwesome"));
        iconFont.setPixelSize(static_cast<int>(_diameter * 0.5));
        painter.setFont(iconFont);
        painter.setPen(ElaThemeColor(themeMode, BasicDetailsText));
        painter.drawText(rect(), Qt::AlignCenter, QChar(static_cast<ushort>(ElaIconType::User)));
    }

    // 鼠标悬停 / 按下：半透明阴影遮罩 + 相机图标
    if (_isHovered || _isPressed)
    {
        painter.fillRect(rect(), QColor(0, 0, 0, _isPressed ? 150 : 110));
        QFont cameraFont(QStringLiteral("ElaAwesome"));
        cameraFont.setPixelSize(static_cast<int>(_diameter * 0.34));
        painter.setFont(cameraFont);
        painter.setPen(QColor(255, 255, 255, 235));
        painter.drawText(rect(), Qt::AlignCenter, QChar(static_cast<ushort>(ElaIconType::Camera)));
    }
    painter.restore();

    // 圆形边框：悬停时用主题主色提亮
    painter.setPen(QPen(_isHovered ? ElaThemeColor(themeMode, PrimaryNormal) : ElaThemeColor(themeMode, BasicBorder), 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(circleRect);
}

void Ywa_AvatarPicker::enterEvent(QEnterEvent* event)
{
    _isHovered = true;
    update();
    QWidget::enterEvent(event);
}

void Ywa_AvatarPicker::leaveEvent(QEvent* event)
{
    _isHovered = false;
    _isPressed = false;
    update();
    QWidget::leaveEvent(event);
}

void Ywa_AvatarPicker::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        _isPressed = true;
        update();
    }
    QWidget::mousePressEvent(event);
}

void Ywa_AvatarPicker::mouseReleaseEvent(QMouseEvent* event)
{
    const bool wasPressed = _isPressed;
    _isPressed = false;
    update();
    if (wasPressed && event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
    {
        Q_EMIT browseRequested();
    }
    QWidget::mouseReleaseEvent(event);
}
