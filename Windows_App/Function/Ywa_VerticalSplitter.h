#ifndef YWA_VERTICALSPLITTER_H
#define YWA_VERTICALSPLITTER_H

#include <QSplitter>
#include <QSplitterHandle>

/**
 * @brief 分隔条手柄
 * @details 鼠标移入时高亮并切换为上下拖动光标，用于手动调节上下区域高度
 */
class Ywa_SplitterHandle : public QSplitterHandle
{
    Q_OBJECT

public:
    explicit Ywa_SplitterHandle(Qt::Orientation orientation, QSplitter* parent);

protected:
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    bool _isHovered{false};
};

/**
 * @brief 上下可拖动的分隔控件（Ela 库没有该控件，这里自行实现）
 * @details 竖直方向分割两个区域，拖动中间手柄即可调整上下比例
 */
class Ywa_VerticalSplitter : public QSplitter
{
    Q_OBJECT

public:
    explicit Ywa_VerticalSplitter(QWidget* parent = nullptr);

protected:
    QSplitterHandle* createHandle() override;
};

#endif // YWA_VERTICALSPLITTER_H
