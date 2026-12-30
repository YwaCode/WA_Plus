#ifndef YWA_MOBILEVIDEOITEM_H
#define YWA_MOBILEVIDEOITEM_H

#include <QImage>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

/**
 * @brief 安卓端实时视频显示控件（QQuickPaintedItem 自绘，不依赖 Qt Multimedia）
 * @details 解码后的视频帧以 QImage 形式传入，绘制时保持原始宽高比铺满整个控件区域
 *          （cover：等比放大到覆盖满屏，超出部分居中裁剪，不变形），供手柄全屏 HUD 作为背景。
 */
class Ywa_MobileVideoItem : public QQuickPaintedItem
{
    Q_OBJECT
    QML_NAMED_ELEMENT(VideoItem)
    Q_PROPERTY(QImage frame READ frame WRITE setFrame NOTIFY frameChanged)

public:
    explicit Ywa_MobileVideoItem(QQuickItem* parent = nullptr);

    QImage frame() const { return _frame; }
    void setFrame(const QImage& frame);

    void paint(QPainter* painter) override;

Q_SIGNALS:
    void frameChanged();

private:
    QImage _frame;
};

#endif // YWA_MOBILEVIDEOITEM_H
