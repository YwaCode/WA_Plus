#ifndef YWA_WAVEFORMWIDGET_H
#define YWA_WAVEFORMWIDGET_H

#include <QColor>
#include <QHash>
#include <QPoint>
#include <QRectF>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QMouseEvent;
class QPaintEvent;
class QWheelEvent;

/**
 * @brief 实时波形显示控件（Ywa 自绘控件，沿用 Ela 主题配色）
 * @details 多通道实时曲线：
 *          - appendFrame() 追加一帧多通道数值，通道数量自动增加；
 *          - 鼠标滚轮缩放时间轴并始终自动追踪最新数据（放大后新数据到来时窗口跟随滚动），
 *            左键拖动可回看历史数据，双击恢复默认跨度并重新实时跟随；
 *          - 左上角图例：左键点击切换通道显示 / 隐藏，右键切换通道颜色；
 *          - 控件大小随外部容器自由调整，自动重绘网格、刻度与曲线。
 */
class Ywa_WaveformWidget : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_WaveformWidget(QWidget* parent = nullptr);

    // 追加一帧多通道数据
    void appendFrame(const QVector<double>& values);
    // 清空全部波形数据与通道
    void clear();

    // 设置通道名称（KeyValue 格式时使用自定义名称）
    void setChannelNames(const QStringList& names);
    QColor channelColor(int index) const;
    void setChannelColor(int index, const QColor& color);
    // 通道显示 / 隐藏：支持在数据到达前预设（通道尚未创建时先记录，创建后自动套用）
    bool isChannelVisible(int index) const;
    void setChannelVisible(int index, bool visible);
    // 自定义背景填充颜色（无效颜色表示跟随 Ela 主题）
    void setFillColor(const QColor& color);
    QColor fillColor() const { return _fillColor; }
    // 当前通道数量与名称列表（供右键菜单绑定通道使用）
    int channelCount() const { return _channels.size(); }
    QStringList channelNameList() const;

    QSize sizeHint() const override { return QSize(420, 260); }
    QSize minimumSizeHint() const override { return QSize(160, 100); }

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    struct Channel
    {
        QString name;
        QColor color;
        bool visible{true};
        QVector<double> samples;
    };

    void ensureChannel(int index);
    static QColor defaultColor(int index);
    QRectF plotRect() const;
    int legendHitIndex(const QPoint& pos) const;
    // 全局样本序号 -> 通道内索引（越界返回 -1）
    int channelSampleIndex(const Channel& channel, qint64 globalIndex) const;

    QVector<Channel> _channels;
    // 数据到达前预设的通道显示 / 隐藏状态（索引 -> 是否显示）
    QHash<int, bool> _pendingVisibility;
    // 已接收的样本总数（每帧一个样本点，用作 X 轴全局序号）
    qint64 _totalSamples{0};
    // 当前可见的样本跨度
    double _viewSpan{400.0};
    // 当前可见窗口右端对应的全局样本序号
    double _viewEnd{0.0};
    // 是否跟随最新数据
    bool _followLatest{true};
    // 自定义背景填充色（无效表示跟随主题）
    QColor _fillColor;

    bool _dragging{false};
    QPoint _lastMousePos;
    // 图例每一行的命中区域（paintEvent 时更新）
    QVector<QRectF> _legendRects;
};

#endif // YWA_WAVEFORMWIDGET_H
