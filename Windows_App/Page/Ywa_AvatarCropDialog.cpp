#include "Ywa_AvatarCropDialog.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <functional>

#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaSlider.h"
#include "ElaText.h"
#include "ElaTheme.h"

namespace
{
// 裁剪画布边长、圆形裁剪区直径、头像输出尺寸
constexpr int kCanvasSize = 360;
constexpr double kCropDiameter = 300.0;
constexpr double kMinZoomFactor = 1.0;
constexpr double kMaxZoomFactor = 5.0;
constexpr int kAvatarOutputSize = 256;
} // namespace

/**
 * @brief 裁剪画布（内部辅助控件）：显示图片、圆形裁剪遮罩，支持拖动与缩放
 */
class Ywa_CropCanvas : public QWidget
{
public:
    explicit Ywa_CropCanvas(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(kCanvasSize, kCanvasSize);
        setCursor(Qt::OpenHandCursor);
        setMouseTracking(true);
    }

    void setSourceImage(const QImage& image)
    {
        _source = image;
        resetView();
        update();
    }

    // 缩放倍数（1.0 = 图片最短边刚好铺满裁剪圆的外接正方形）
    double zoomFactor() const
    {
        return _minScale > 0.0 ? _scale / _minScale : kMinZoomFactor;
    }

    void setZoomFactor(double factor)
    {
        if (_source.isNull())
        {
            return;
        }
        const double clamped = qBound(kMinZoomFactor, factor, kMaxZoomFactor);
        const double newScale = _minScale * clamped;
        if (qFuzzyCompare(newScale, _scale))
        {
            return;
        }

        // 缩放时保持裁剪圆心处的图像点不动
        const QPointF cropCenter(kCanvasSize / 2.0, kCanvasSize / 2.0);
        const double oldLeft = _center.x() - _source.width() * _scale / 2.0;
        const double oldTop = _center.y() - _source.height() * _scale / 2.0;
        const double sourceX = (cropCenter.x() - oldLeft) / _scale;
        const double sourceY = (cropCenter.y() - oldTop) / _scale;

        _scale = newScale;
        _center.setX(cropCenter.x() - (sourceX - _source.width() / 2.0) * _scale);
        _center.setY(cropCenter.y() - (sourceY - _source.height() / 2.0) * _scale);
        clampCenter();
        update();
    }

    // 按当前视图裁剪圆形区域（外接正方形）并缩放到 256x256
    QImage croppedImage() const
    {
        if (_source.isNull() || _scale <= 0.0)
        {
            return {};
        }

        const double cropLeft = (kCanvasSize - kCropDiameter) / 2.0;
        const double cropTop = cropLeft;
        const double imageLeft = _center.x() - _source.width() * _scale / 2.0;
        const double imageTop = _center.y() - _source.height() * _scale / 2.0;

        // 画布上的裁剪方形区域换算回源图坐标
        const QRect sourceRect(qRound((cropLeft - imageLeft) / _scale),
                               qRound((cropTop - imageTop) / _scale),
                               qRound(kCropDiameter / _scale),
                               qRound(kCropDiameter / _scale));
        const QRect bounded = sourceRect.intersected(_source.rect());
        if (bounded.isEmpty())
        {
            return {};
        }

        QImage cropped = _source.copy(bounded);
        // 极端情况下求交后不是正方形，居中裁成正方形
        const int side = qMin(cropped.width(), cropped.height());
        if (side <= 0)
        {
            return {};
        }
        cropped = cropped.copy((cropped.width() - side) / 2, (cropped.height() - side) / 2, side, side);
        return cropped.scaled(kAvatarOutputSize, kAvatarOutputSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    // 滚轮缩放后通知外部同步滑块
    std::function<void(int)> zoomPercentChanged;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);

        const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();
        painter.fillRect(rect(), ElaThemeColor(themeMode, BasicBase));

        if (_source.isNull())
        {
            return;
        }

        // 绘制图片（按当前缩放与平移）
        const double scaledWidth = _source.width() * _scale;
        const double scaledHeight = _source.height() * _scale;
        const QRectF targetRect(_center.x() - scaledWidth / 2.0, _center.y() - scaledHeight / 2.0, scaledWidth, scaledHeight);
        painter.drawImage(targetRect, _source);

        // 圆形裁剪区域外的半透明遮罩
        const QRectF cropRect((kCanvasSize - kCropDiameter) / 2.0,
                              (kCanvasSize - kCropDiameter) / 2.0,
                              kCropDiameter,
                              kCropDiameter);
        QPainterPath fullPath;
        fullPath.addRect(rect());
        QPainterPath circlePath;
        circlePath.addEllipse(cropRect);
        painter.fillPath(fullPath.subtracted(circlePath), QColor(0, 0, 0, 135));

        // 圆形裁剪框
        painter.setPen(QPen(ElaThemeColor(themeMode, PrimaryNormal), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(cropRect);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            _isDragging = true;
            _lastMousePos = event->position();
            setCursor(Qt::ClosedHandCursor);
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (_isDragging)
        {
            const QPointF delta = event->position() - _lastMousePos;
            _lastMousePos = event->position();
            _center += delta;
            clampCenter();
            update();
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            _isDragging = false;
            setCursor(Qt::OpenHandCursor);
        }
        QWidget::mouseReleaseEvent(event);
    }

    void wheelEvent(QWheelEvent* event) override
    {
        if (_source.isNull())
        {
            return;
        }
        const double step = event->angleDelta().y() > 0 ? 1.1 : 1.0 / 1.1;
        setZoomFactor(zoomFactor() * step);
        if (zoomPercentChanged)
        {
            zoomPercentChanged(qRound(zoomFactor() * 100.0));
        }
        event->accept();
    }

private:
    // 复位视图：图片最短边铺满裁剪区域，居中显示
    void resetView()
    {
        if (_source.isNull())
        {
            return;
        }
        _minScale = kCropDiameter / qMin(_source.width(), _source.height());
        _scale = _minScale;
        _center = QPointF(kCanvasSize / 2.0, kCanvasSize / 2.0);
        _isDragging = false;
    }

    // 限制图片移动范围，保证裁剪圆形区域始终被图片覆盖
    void clampCenter()
    {
        if (_source.isNull())
        {
            return;
        }
        const double scaledWidth = _source.width() * _scale;
        const double scaledHeight = _source.height() * _scale;
        const double cropLeft = (kCanvasSize - kCropDiameter) / 2.0;
        const double cropRight = cropLeft + kCropDiameter;

        const double minX = cropRight - scaledWidth / 2.0;
        const double maxX = cropLeft + scaledWidth / 2.0;
        const double minY = cropRight - scaledHeight / 2.0;
        const double maxY = cropLeft + scaledHeight / 2.0;

        _center.setX(qBound(minX, _center.x(), maxX));
        _center.setY(qBound(minY, _center.y(), maxY));
    }

    QImage _source;
    double _minScale{0.0};
    double _scale{0.0};
    QPointF _center;
    QPointF _lastMousePos;
    bool _isDragging{false};
};

Ywa_AvatarCropDialog::Ywa_AvatarCropDialog(const QImage& sourceImage, QWidget* parent)
    : ElaDialog(parent)
{
    setWindowTitle(QStringLiteral("裁剪头像"));
    setWindowIcon(QIcon(QStringLiteral(":/logos/WA.ico")));
    setIsFixedSize(true);
    setWindowModality(Qt::ApplicationModal);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(38, 56, 38, 24);
    mainLayout->setSpacing(12);

    _canvas = new Ywa_CropCanvas(this);
    _canvas->setSourceImage(sourceImage);
    mainLayout->addWidget(_canvas, 0, Qt::AlignHCenter);

    auto* hintText = new ElaText(QStringLiteral("拖动图片调整位置，滚轮或滑块缩放，圆形区域即为头像显示范围"), this);
    hintText->setTextStyle(ElaTextType::Caption);
    hintText->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(hintText);

    auto* zoomRow = new QHBoxLayout();
    zoomRow->setContentsMargins(0, 0, 0, 0);
    zoomRow->setSpacing(10);

    auto* zoomLabel = new ElaText(QStringLiteral("缩放"), this);
    zoomLabel->setTextPixelSize(13);

    _zoomSlider = new ElaSlider(Qt::Horizontal, this);
    _zoomSlider->setRange(100, 500); // 100% - 500%
    _zoomSlider->setValue(100);
    _zoomSlider->setFixedHeight(28);

    zoomRow->addWidget(zoomLabel);
    zoomRow->addWidget(_zoomSlider, 1);
    mainLayout->addLayout(zoomRow);

    mainLayout->addStretch(1);

    auto* buttonRow = new QHBoxLayout();
    buttonRow->setContentsMargins(0, 0, 0, 0);
    buttonRow->setSpacing(10);
    buttonRow->addStretch(1);

    auto* cancelButton = new ElaPushButton(QStringLiteral("取消"), this);
    cancelButton->setFixedHeight(36);
    cancelButton->setFixedWidth(92);

    auto* confirmButton = new ElaPushButton(QStringLiteral("确定"), this);
    confirmButton->setFixedHeight(36);
    confirmButton->setFixedWidth(92);
    confirmButton->setBorderRadius(6);
    // 主按钮使用主题主色
    confirmButton->setLightDefaultColor(ElaThemeColor(ElaThemeType::Light, PrimaryNormal));
    confirmButton->setLightHoverColor(ElaThemeColor(ElaThemeType::Light, PrimaryHover));
    confirmButton->setLightPressColor(ElaThemeColor(ElaThemeType::Light, PrimaryPress));
    confirmButton->setLightTextColor(Qt::white);
    confirmButton->setDarkDefaultColor(ElaThemeColor(ElaThemeType::Dark, PrimaryNormal));
    confirmButton->setDarkHoverColor(ElaThemeColor(ElaThemeType::Dark, PrimaryHover));
    confirmButton->setDarkPressColor(ElaThemeColor(ElaThemeType::Dark, PrimaryPress));
    confirmButton->setDarkTextColor(Qt::black);

    buttonRow->addWidget(cancelButton);
    buttonRow->addWidget(confirmButton);
    mainLayout->addLayout(buttonRow);

    // 滑块缩放 ↔ 画布缩放联动
    connect(_zoomSlider, &QSlider::valueChanged, this, [this](int value) {
        _canvas->setZoomFactor(value / 100.0);
    });
    _canvas->zoomPercentChanged = [this](int percent) {
        const QSignalBlocker blocker(_zoomSlider);
        _zoomSlider->setValue(qBound(_zoomSlider->minimum(), percent, _zoomSlider->maximum()));
    };

    connect(cancelButton, &ElaPushButton::clicked, this, [this]() {
        reject();
    });
    connect(confirmButton, &ElaPushButton::clicked, this, [this]() {
        if (_canvas->croppedImage().isNull())
        {
            ElaMessageBar::warning(ElaMessageBarType::Top,
                                   QStringLiteral("无法裁剪"),
                                   QStringLiteral("图片无效或裁剪区域为空，请重新选择图片"),
                                   2400,
                                   this);
            return;
        }
        accept();
    });

    setFixedSize(436, 582);
}

Ywa_AvatarCropDialog::~Ywa_AvatarCropDialog() = default;

/**
 * @brief 取当前裁剪结果（256x256 头像）
 */
QImage Ywa_AvatarCropDialog::croppedImage() const
{
    return _canvas ? _canvas->croppedImage() : QImage();
}
