#include "Ywa_DebugDataEngine.h"

#include <QRegularExpression>
#include <QString>

namespace
{
// 单行未出现换行时的缓冲上限，防止异常数据把缓冲撑爆
constexpr int kMaxLineBufferBytes = 64 * 1024;
} // namespace

Ywa_DebugDataEngine::Ywa_DebugDataEngine(QObject* parent)
    : QObject(parent)
{
}

/**
 * @brief 切换数据格式：清空行缓冲，避免旧格式残留影响新格式解析
 */
void Ywa_DebugDataEngine::setFormat(Format format)
{
    if (_format == format)
    {
        return;
    }
    _format = format;
    _buffer.clear();
}

void Ywa_DebugDataEngine::reset()
{
    _buffer.clear();
}

/**
 * @brief 喂入原始字节流：按换行拆出完整行逐行解析，不完整的尾部留在缓冲中等待后续数据
 */
void Ywa_DebugDataEngine::feedData(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return;
    }
    _buffer.append(data);

    int start = 0;
    while (true)
    {
        const int newlinePos = _buffer.indexOf('\n', start);
        if (newlinePos < 0)
        {
            break;
        }
        QByteArray lineBytes = _buffer.mid(start, newlinePos - start);
        if (lineBytes.endsWith('\r'))
        {
            lineBytes.chop(1);
        }
        processLine(QString::fromUtf8(lineBytes));
        start = newlinePos + 1;
    }
    if (start > 0)
    {
        _buffer.remove(0, start);
    }
    if (_buffer.size() > kMaxLineBufferBytes)
    {
        _buffer.clear();
    }
}

/**
 * @brief 解析数据通道不足时按默认命名 ch0、ch1... 补齐，并通知界面
 */
void Ywa_DebugDataEngine::ensureDataChannels(int count)
{
    if (count <= _dataNames.size())
    {
        return;
    }
    for (int i = _dataNames.size(); i < count; ++i)
    {
        _dataNames.append(QStringLiteral("ch%1").arg(i));
    }
    emitChannelMetaChanged();
}

/**
 * @brief 合并数据通道与回显通道为一帧（数据通道不足补 0，回显通道取各自当前值）
 */
QVector<double> Ywa_DebugDataEngine::buildCombinedFrame(const QVector<double>& dataValues) const
{
    QVector<double> values;
    values.resize(_dataNames.size() + _echoChannels.size());
    for (int i = 0; i < _dataNames.size(); ++i)
    {
        values[i] = (i < dataValues.size()) ? dataValues.at(i) : 0.0;
    }
    for (int i = 0; i < _echoChannels.size(); ++i)
    {
        values[_dataNames.size() + i] = (i < _echoValues.size()) ? _echoValues.at(i) : 0.0;
    }
    return values;
}

void Ywa_DebugDataEngine::emitChannelMetaChanged()
{
    Q_EMIT channelCountChanged(channelCount());
    Q_EMIT channelNamesChanged(channelNames());
}

/**
 * @brief 生成不重复的默认回显通道名（如“按键1”“滑动条2”）
 */
QString Ywa_DebugDataEngine::uniqueEchoChannelName(const QString& prefix) const
{
    const QString base = prefix.trimmed().isEmpty() ? QStringLiteral("通道") : prefix.trimmed();
    int index = 1;
    while (true)
    {
        const QString candidate = QStringLiteral("%1%2").arg(base).arg(index);
        if (!_echoChannels.contains(candidate) && !_dataNames.contains(candidate))
        {
            return candidate;
        }
        ++index;
    }
}

/**
 * @brief 注册回显通道（控件开启本地回显时调用）：通道追加到通道列表末尾并通知界面
 */
void Ywa_DebugDataEngine::registerEchoChannel(const QString& name)
{
    if (name.isEmpty() || _echoChannels.contains(name))
    {
        return;
    }
    _echoChannels.append(name);
    _echoValues.append(0.0);
    emitChannelMetaChanged();
}

/**
 * @brief 注销回显通道（控件关闭本地回显 / 改名 / 删除时调用）
 */
void Ywa_DebugDataEngine::unregisterEchoChannel(const QString& name)
{
    const int index = _echoChannels.indexOf(name);
    if (index < 0)
    {
        return;
    }
    _echoChannels.removeAt(index);
    if (index < _echoValues.size())
    {
        _echoValues.removeAt(index);
    }
    emitChannelMetaChanged();
}

/**
 * @brief 重命名回显通道（保持通道顺序不变）
 */
void Ywa_DebugDataEngine::renameEchoChannel(const QString& oldName, const QString& newName)
{
    const QString trimmed = newName.trimmed();
    if (trimmed.isEmpty() || oldName == trimmed)
    {
        return;
    }
    const int index = _echoChannels.indexOf(oldName);
    if (index < 0 || _echoChannels.contains(trimmed))
    {
        return;
    }
    _echoChannels[index] = trimmed;
    emitChannelMetaChanged();
}

/**
 * @brief 更新回显通道当前值并发出合并帧（按键按下为 1、松开为 0；滑动条为实时数值）
 */
void Ywa_DebugDataEngine::setEchoChannelValue(const QString& name, double value)
{
    const int index = _echoChannels.indexOf(name);
    if (index < 0)
    {
        return;
    }
    if (_echoValues.size() < _echoChannels.size())
    {
        _echoValues.resize(_echoChannels.size());
    }
    _echoValues[index] = value;
    Q_EMIT frameParsed(buildCombinedFrame(_lastDataValues));
}

void Ywa_DebugDataEngine::processLine(const QString& line)
{
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
    {
        return;
    }
    if (_format == Format::FireWater)
    {
        parseFireWater(trimmed);
    }
    else
    {
        parseKeyValue(trimmed);
    }
}

/**
 * @brief FireWater 文本格式解析
 * @details 支持 "<any>:ch0,ch1,..." 与 "ch0,ch1,..." 两种写法：
 *          取最后一个冒号后的内容作为数据区，逗号 / 空格分隔，所有字段都必须是数值
 */
void Ywa_DebugDataEngine::parseFireWater(const QString& line)
{
    QString payload = line;
    const int colonPos = payload.lastIndexOf(QLatin1Char(':'));
    if (colonPos >= 0)
    {
        payload = payload.mid(colonPos + 1);
    }
    payload.replace(QLatin1Char(','), QLatin1Char(' '));
    const QStringList tokens = payload.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (tokens.isEmpty())
    {
        return;
    }

    QVector<double> values;
    values.reserve(tokens.size());
    for (const QString& token : tokens)
    {
        bool ok = false;
        const double value = token.toDouble(&ok);
        if (!ok)
        {
            // 整行不是数值帧（例如文本日志），忽略
            return;
        }
        values.append(value);
    }

    ensureDataChannels(values.size());
    _lastDataValues = values;
    Q_EMIT frameParsed(buildCombinedFrame(values));
}

/**
 * @brief 键值对文本格式解析：ch0=1.1,ch1=3.2 或 ch0=1.1 ch1=3.2
 * @details 通道名首次出现时追加为新通道；按通道名匹配已有通道索引
 */
void Ywa_DebugDataEngine::parseKeyValue(const QString& line)
{
    QString payload = line;
    payload.replace(QLatin1Char(','), QLatin1Char(' '));
    payload.replace(QLatin1Char(';'), QLatin1Char(' '));
    const QStringList tokens = payload.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if (tokens.isEmpty())
    {
        return;
    }

    QVector<double> values;
    for (const QString& token : tokens)
    {
        const int eqPos = token.indexOf(QLatin1Char('='));
        if (eqPos <= 0)
        {
            return;
        }
        const QString name = token.left(eqPos).trimmed();
        bool ok = false;
        const double value = token.mid(eqPos + 1).toDouble(&ok);
        if (!ok || name.isEmpty())
        {
            return;
        }

        int index = _dataNames.indexOf(name);
        if (index < 0)
        {
            _dataNames.append(name);
            index = _dataNames.size() - 1;
            emitChannelMetaChanged();
        }
        if (values.size() <= index)
        {
            values.resize(index + 1);
        }
        values[index] = value;
    }

    if (values.size() < _dataNames.size())
    {
        values.resize(_dataNames.size());
    }
    _lastDataValues = values;
    Q_EMIT frameParsed(buildCombinedFrame(values));
}
