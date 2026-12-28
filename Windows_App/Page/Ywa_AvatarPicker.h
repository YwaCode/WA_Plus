#ifndef YWA_AVATARPICKER_H
#define YWA_AVATARPICKER_H

#include <QImage>
#include <QWidget>

class QEnterEvent;
class QMouseEvent;
class QPaintEvent;

/**
 * @brief 圆形头像选择控件
 * @details 圆形绘制当前头像（未设置头像时显示默认用户图标）；
 *          鼠标悬停时叠加半透明阴影遮罩与 Ela 相机图标（ElaIconType::Camera），
 *          点击发出 browseRequested() 信号，由使用方打开本地图片选择与裁剪流程。
 */
class Ywa_AvatarPicker : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_AvatarPicker(int diameter = 120, QWidget* parent = nullptr);

    // 设置当前头像（空图片表示未设置头像，绘制默认占位图）
    void setAvatarImage(const QImage& image);
    QImage avatarImage() const { return _image; }

Q_SIGNALS:
    void browseRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QImage _image;
    int _diameter{120};
    bool _isHovered{false};
    bool _isPressed{false};
};

#endif // YWA_AVATARPICKER_H
