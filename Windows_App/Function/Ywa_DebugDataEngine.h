#ifndef YWA_DEBUGDATAENGINE_H
#define YWA_DEBUGDATAENGINE_H

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <QVector>

/**
 * @brief 调试数据解析引擎（业务 / 数据层）
 * @details 把串口 / TCP / UDP 收到的下位机文本数据按行拆包并解析成多通道数值帧：
 *          - FireWater 文本格式："<any>:ch0,ch1,ch2,...,chN\n" 或 "ch0,ch1,ch2,...,chN\n"
 *            （冒号前的前缀可忽略，数值可用逗号或空格分隔，换行结束一帧）；
 *          - 键值对文本格式："ch0=1.1,ch1=3.2\n" 或 "ch0=1.1 ch1=3.2\n"（通道名可自定义）。
 *          解析结果通过 frameParsed 发出；通道数量或名称变化时发出对应信号。
 *
 *          本地回显：每个按键 / 滑动条控件都可以作为一个独立通道接入引擎（默认全部关闭、无任何回显通道），
 *          通道名由用户为控件单独命名；引擎把所有回显通道的值与解析数据通道合并成完整帧发给波形 / 3D，
 *          因此波形图 / 3D 右键“数据绑定通道”里能直接看到并选择这些控件通道。
 *          不依赖任何界面控件。
 */
class Ywa_DebugDataEngine : public QObject
{
    Q_OBJECT

public:
    enum class Format
    {
        FireWater, // <any>:ch0,ch1,...\n 或 ch0,ch1,...\n
        KeyValue   // ch0=1.1,ch1=2.2\n
    };

    explicit Ywa_DebugDataEngine(QObject* parent = nullptr);

    void setFormat(Format format);
    Format format() const { return _format; }

    // 喂入原始字节流（串口 / TCP / UDP 收到的数据），内部按换行拆包解析
    void feedData(const QByteArray& data);
    // 清空行缓冲
    void reset();

    // 全部通道 = 解析数据通道 + 本地回显通道（顺序与 frameParsed 的数值顺序一致）
    int channelCount() const { return _dataNames.size() + _echoChannels.size(); }
    QStringList channelNames() const { return _dataNames + _echoChannels; }

    // ---------------- 本地回显通道（每个按键 / 滑动条一个独立通道） ----------------
    QStringList echoChannels() const { return _echoChannels; }
    // 生成不重复的默认通道名（如“按键1”“滑动条2”）
    QString uniqueEchoChannelName(const QString& prefix) const;
    // 注册 / 注销 / 重命名回显通道（控件开启、关闭本地回显或改名时调用）
    void registerEchoChannel(const QString& name);
    void unregisterEchoChannel(const QString& name);
    void renameEchoChannel(const QString& oldName, const QString& newName);
    // 更新某回显通道的当前值，并立即发出合并帧驱动波形图 / 3D
    void setEchoChannelValue(const QString& name, double value);

Q_SIGNALS:
    // 解析出一帧多通道数值（按通道顺序：解析数据通道在前，本地回显通道在后）
    void frameParsed(const QVector<double>& values);
    // 通道数量 / 名称变化
    void channelCountChanged(int count);
    void channelNamesChanged(const QStringList& names);

private:
    void processLine(const QString& line);
    void parseFireWater(const QString& line);
    void parseKeyValue(const QString& line);
    void ensureDataChannels(int count);
    // 合并数据通道与回显通道为一帧（dataValues 长度不足部分补 0）
    QVector<double> buildCombinedFrame(const QVector<double>& dataValues) const;
    void emitChannelMetaChanged();

    Format _format{Format::FireWater};
    QByteArray _buffer;
    // 解析数据通道
    QStringList _dataNames;
    QVector<double> _lastDataValues;
    // 本地回显通道（由控件注册，默认 0 个）
    QStringList _echoChannels;
    QVector<double> _echoValues;
};

#endif // YWA_DEBUGDATAENGINE_H
