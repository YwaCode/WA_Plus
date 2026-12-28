#ifndef YWA_VIDEOVIEW_H
#define YWA_VIDEOVIEW_H

#include <QImage>
#include <QString>
#include <QWidget>

/**
 * @brief 视频显示控件（自绘，Ela 库没有现成的视频显示组件）
 * @details 在深色圆角区域内按等比例完整显示视频帧（不拉伸、不裁剪，比例不同时两侧留深色边）；
 *          没有画面时居中显示占位提示文字；右上角可显示一段叠加文字（如实时帧率）；
 *          颜色取自 ElaThemeColor 并跟随主题切换刷新。
 */
class Ywa_VideoView : public QWidget
{
public:
    explicit Ywa_VideoView(QWidget* parent = nullptr);

    // 显示一帧画面（等比例完整显示，不拉伸不裁剪）
    void setFrame(const QImage& frame);
    // 清除画面并显示占位提示文字
    void clearFrame(const QString& placeholder);
    // 右上角叠加文字（如 FPS；传空字符串隐藏）
    void setTopRightText(const QString& text);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QImage _frame;
    QString _placeholder;
    QString _topRightText;
};

#endif // YWA_VIDEOVIEW_H
