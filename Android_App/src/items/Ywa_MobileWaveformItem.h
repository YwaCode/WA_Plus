#ifndef YWA_MOBILEWAVEFORMITEM_H
#define YWA_MOBILEWAVEFORMITEM_H

#include <QColor>
#include <QQuickPaintedItem>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <QtQml/qqmlregistration.h>

/**
 * @brief 安卓端实时波形控件（QQuickPaintedItem 自绘，沿用桌面 Ywa_WaveformWidget 的配色与数据流）
 * @details 通过 appendFrame() 追加多通道数值帧；自动按通道数量扩展，保留最近 kMaxSamples 个样本；
 *          绘制网格、左上角图例与各通道折线；颜色由 QML 按 Ela 浅色 / 深色主题传入。
 */
class Ywa_MobileWaveformItem : public QQuickPaintedItem
{
    Q_OBJECT
    QML_NAMED_ELEMENT(WaveformItem)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY textColorChanged)
    Q_PROPERTY(QColor gridColor READ gridColor WRITE setGridColor NOTIFY gridColorChanged)

public:
    explicit Ywa_MobileWaveformItem(QQuickItem* parent = nullptr);

    QColor textColor() const { return _textColor; }
    void setTextColor(const QColor& color);
    QColor gridColor() const { return _gridColor; }
    void setGridColor(const QColor& color);

    // 追加一帧多通道数值
    Q_INVOKABLE void appendFrame(const QVariantList& values);
    // 设置通道名称（与解析引擎的通道名称列表对应）
    Q_INVOKABLE void setChannelNames(const QStringList& names);
    // 绑定要显示的通道（默认未绑定任何通道：不绘制曲线）
    Q_INVOKABLE void setBoundChannels(const QStringList& names);
    // 清空所有通道的采样数据（保留通道名称与颜色）
    Q_INVOKABLE void clear();

    void paint(QPainter* painter) override;

Q_SIGNALS:
    void textColorChanged();
    void gridColorChanged();

private:
    struct Channel
    {
        QString name;
        QColor color;
        QVector<double> samples;
    };

    void ensureChannel(int index);
    static QColor defaultColor(int index);
    bool isBound(const QString& name) const { return _boundChannels.contains(name); }

    QColor _textColor{QColor(0x87, 0x87, 0x87)};
    QColor _gridColor{QColor(0xD1, 0xD1, 0xD1, 0xB0)};
    QVector<Channel> _channels;
    QStringList _boundChannels;
    static constexpr int kMaxSamples = 2000;
};

#endif // YWA_MOBILEWAVEFORMITEM_H
