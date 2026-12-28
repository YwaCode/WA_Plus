#ifndef YWA_AVATARCROPDIALOG_H
#define YWA_AVATARCROPDIALOG_H

#include <QImage>

#include "ElaDialog.h"

class ElaSlider;
class Ywa_CropCanvas;

/**
 * @brief 头像裁剪弹窗
 * @details 载入本地图片后在圆形裁剪框内拖动图片、滚轮或滑块缩放，
 *          确定后输出 256x256 的正方形头像图片（圆形显示时由头像控件裁圆）。
 */
class Ywa_AvatarCropDialog : public ElaDialog
{
    Q_OBJECT

public:
    explicit Ywa_AvatarCropDialog(const QImage& sourceImage, QWidget* parent = nullptr);
    ~Ywa_AvatarCropDialog() override;

    // 裁剪并缩放后的头像（256x256）；无效时返回空图片
    QImage croppedImage() const;

private:
    Ywa_CropCanvas* _canvas{nullptr};
    ElaSlider* _zoomSlider{nullptr};
};

#endif // YWA_AVATARCROPDIALOG_H
