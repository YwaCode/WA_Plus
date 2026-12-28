#include "Ywa_MobileDebug.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

#include <utility>

Ywa_MobileDebug::Ywa_MobileDebug(QObject* parent)
    : QObject(parent)
    , _engine(new Ywa_DebugDataEngine(this))
    , _buttonTimer(new QTimer(this))
{
    // 解析引擎 -> 波形帧（把 QVector<double> 转成 QML 可直接使用的 QVariantList）
    connect(_engine, &Ywa_DebugDataEngine::frameParsed, this, [this](const QVector<double>& values) {
        QVariantList list;
        list.reserve(values.size());
        for (const double value : values)
        {
            list.append(value);
        }
        Q_EMIT frameValues(list);
    });
    connect(_engine, &Ywa_DebugDataEngine::channelNamesChanged, this, [this](const QStringList&) {
        Q_EMIT channelNamesChanged();
    });

    // 按键持续发送：每次触发重新取控件当前配置
    connect(_buttonTimer, &QTimer::timeout, this, [this]() {
        const int index = indexOfControl(_activeButtonId);
        if (index < 0 || _controls.at(index).type != QLatin1String("button"))
        {
            _buttonTimer->stop();
            _activeButtonId.clear();
            return;
        }
        const Control& control = _controls.at(index);
        Q_EMIT sendRequested(encodeFormatText(control.command, control.appendNewLine));
    });

    // 首次启动没有配置文件时给一组演示控件，之后以本地配置为准
    if (!loadControls())
    {
        seedDefaultControls();
        saveControls();
    }

    // 波形绑定通道：默认没有，持久化在 QSettings（首次启动为空列表）
    QSettings settings;
    _boundChannels = settings.value(QStringLiteral("debug/waveformChannels")).toStringList();
}

Ywa_MobileDebug::~Ywa_MobileDebug()
{
    if (_buttonTimer)
    {
        _buttonTimer->stop();
    }
}

QStringList Ywa_MobileDebug::channelNames() const
{
    return _engine->channelNames();
}

QVariantList Ywa_MobileDebug::controls() const
{
    QVariantList list;
    list.reserve(_controls.size());
    for (const Control& control : _controls)
    {
        QVariantMap item;
        item.insert(QStringLiteral("id"), control.id);
        item.insert(QStringLiteral("type"), control.type);
        item.insert(QStringLiteral("title"), control.title);
        item.insert(QStringLiteral("command"), control.command);
        item.insert(QStringLiteral("releaseCommand"), control.releaseCommand);
        item.insert(QStringLiteral("holdRepeat"), control.holdRepeat);
        item.insert(QStringLiteral("appendNewLine"), control.appendNewLine);
        item.insert(QStringLiteral("echoEnabled"), control.echoEnabled);
        item.insert(QStringLiteral("echoChannel"), control.echoChannel);
        item.insert(QStringLiteral("minValue"), control.minValue);
        item.insert(QStringLiteral("maxValue"), control.maxValue);
        item.insert(QStringLiteral("step"), control.step);
        item.insert(QStringLiteral("decimal"), control.decimal);
        item.insert(QStringLiteral("intervalMs"), control.intervalMs);
        list.append(item);
    }
    return list;
}

void Ywa_MobileDebug::setFormat(const QString& format)
{
    const QString normalized = (format == QLatin1String("keyvalue")) ? QStringLiteral("keyvalue") : QStringLiteral("firewater");
    if (normalized == _format)
    {
        return;
    }
    _format = normalized;
    _engine->setFormat(normalized == QLatin1String("keyvalue") ? Ywa_DebugDataEngine::Format::KeyValue
                                                               : Ywa_DebugDataEngine::Format::FireWater);
    _engine->reset();
    Q_EMIT formatChanged();
}

void Ywa_MobileDebug::feedData(const QByteArray& data)
{
    _engine->feedData(data);
}

void Ywa_MobileDebug::resetEngine()
{
    _engine->reset();
}

int Ywa_MobileDebug::indexOfControl(const QString& id) const
{
    for (int i = 0; i < _controls.size(); ++i)
    {
        if (_controls.at(i).id == id)
        {
            return i;
        }
    }
    return -1;
}

int Ywa_MobileDebug::countControlsByType(const QString& type) const
{
    int count = 0;
    for (const Control& control : _controls)
    {
        if (control.type == type)
        {
            ++count;
        }
    }
    return count;
}

QString Ywa_MobileDebug::echoPrefixFor(const Control& control)
{
    return control.type == QLatin1String("slider") ? QStringLiteral("滑动条") : QStringLiteral("按键");
}

/**
 * @brief 添加控件：默认值与桌面端语义一致（按键发送 "1"、滑动条按 "%1" 发送实时数值）
 */
QString Ywa_MobileDebug::addControl(const QString& type)
{
    Control control;
    control.type = (type == QLatin1String("slider")) ? QStringLiteral("slider") : QStringLiteral("button");
    control.id = QStringLiteral("c_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    if (control.type == QLatin1String("slider"))
    {
        control.title = QStringLiteral("滑动条%1").arg(countControlsByType(control.type) + 1);
        control.command = QStringLiteral("%1");
        control.appendNewLine = true;
        control.intervalMs = 50;
    }
    else
    {
        control.title = QStringLiteral("按键%1").arg(countControlsByType(control.type) + 1);
        control.command = QStringLiteral("1");
        control.releaseCommand = QStringLiteral("0");
        control.holdRepeat = true;
        control.appendNewLine = true;
        control.intervalMs = 100;
    }
    _controls.append(control);
    Q_EMIT controlsChanged();
    saveControls();
    return control.id;
}

/**
 * @brief 编辑控件属性（只更新传入的字段）
 * @details 支持字段：title / command / appendNewLine / echoEnabled / echoChannel /
 *          min / max / step / decimal / intervalMs；回显开关与通道名变化时同步注册 / 注销引擎通道
 */
void Ywa_MobileDebug::updateControl(const QString& id, const QVariantMap& fields)
{
    const int index = indexOfControl(id);
    if (index < 0)
    {
        return;
    }

    Control& control = _controls[index];
    const bool oldEchoEnabled = control.echoEnabled;
    const QString oldEchoChannel = control.echoChannel;

    if (fields.contains(QStringLiteral("title")))
    {
        const QString title = fields.value(QStringLiteral("title")).toString().trimmed();
        if (!title.isEmpty())
        {
            control.title = title;
        }
    }
    if (fields.contains(QStringLiteral("command")))
    {
        control.command = fields.value(QStringLiteral("command")).toString();
    }
    if (fields.contains(QStringLiteral("releaseCommand")))
    {
        control.releaseCommand = fields.value(QStringLiteral("releaseCommand")).toString();
    }
    if (fields.contains(QStringLiteral("holdRepeat")))
    {
        control.holdRepeat = fields.value(QStringLiteral("holdRepeat")).toBool();
    }
    if (fields.contains(QStringLiteral("appendNewLine")))
    {
        control.appendNewLine = fields.value(QStringLiteral("appendNewLine")).toBool();
    }
    if (fields.contains(QStringLiteral("intervalMs")))
    {
        control.intervalMs = qBound(10, fields.value(QStringLiteral("intervalMs")).toInt(), 10000);
    }
    if (fields.contains(QStringLiteral("min")))
    {
        control.minValue = fields.value(QStringLiteral("min")).toInt();
    }
    if (fields.contains(QStringLiteral("max")))
    {
        control.maxValue = fields.value(QStringLiteral("max")).toInt();
    }
    if (fields.contains(QStringLiteral("step")))
    {
        const double step = fields.value(QStringLiteral("step")).toDouble();
        if (step > 0.0)
        {
            control.step = step;
        }
    }
    if (fields.contains(QStringLiteral("decimal")))
    {
        control.decimal = fields.value(QStringLiteral("decimal")).toBool();
    }
    if (control.maxValue < control.minValue)
    {
        std::swap(control.minValue, control.maxValue);
    }
    if (control.maxValue == control.minValue)
    {
        control.maxValue = control.minValue + 1;
    }

    // ---------------- 本地回显通道 ----------------
    const bool wantEcho = fields.contains(QStringLiteral("echoEnabled"))
        ? fields.value(QStringLiteral("echoEnabled")).toBool()
        : oldEchoEnabled;
    QString channel = fields.contains(QStringLiteral("echoChannel"))
        ? fields.value(QStringLiteral("echoChannel")).toString().trimmed()
        : oldEchoChannel;

    const bool sameActive = oldEchoEnabled && wantEcho && !oldEchoChannel.isEmpty()
        && channel == oldEchoChannel && _engine->echoChannels().contains(oldEchoChannel);
    if (!sameActive)
    {
        if (oldEchoEnabled && !oldEchoChannel.isEmpty())
        {
            _engine->unregisterEchoChannel(oldEchoChannel);
        }
        if (wantEcho)
        {
            if (channel.isEmpty() || _engine->channelNames().contains(channel))
            {
                channel = _engine->uniqueEchoChannelName(echoPrefixFor(control));
            }
            _engine->registerEchoChannel(channel);
        }
    }
    control.echoChannel = channel;
    control.echoEnabled = wantEcho;

    Q_EMIT controlsChanged();
    saveControls();
}

void Ywa_MobileDebug::removeControl(const QString& id)
{
    const int index = indexOfControl(id);
    if (index < 0)
    {
        return;
    }
    const Control control = _controls.at(index);
    if (control.echoEnabled && !control.echoChannel.isEmpty())
    {
        _engine->unregisterEchoChannel(control.echoChannel);
    }
    if (_activeButtonId == id)
    {
        _buttonTimer->stop();
        _activeButtonId.clear();
    }
    _controls.removeAt(index);
    Q_EMIT controlsChanged();
    saveControls();
}

void Ywa_MobileDebug::clearControls()
{
    _buttonTimer->stop();
    _activeButtonId.clear();
    const QStringList echoChannels = _engine->echoChannels();
    for (const QString& name : echoChannels)
    {
        _engine->unregisterEchoChannel(name);
    }
    _controls.clear();
    Q_EMIT controlsChanged();
    saveControls();
}

/**
 * @brief 松开当前按住的按键：停止持续发送、发送松开指令（若配置）、回显归零
 */
void Ywa_MobileDebug::releaseActiveButton()
{
    _buttonTimer->stop();
    if (_activeButtonId.isEmpty())
    {
        return;
    }
    const QString id = _activeButtonId;
    _activeButtonId.clear();
    const int index = indexOfControl(id);
    if (index < 0)
    {
        return;
    }
    const Control& control = _controls.at(index);
    if (!control.releaseCommand.isEmpty())
    {
        Q_EMIT sendRequested(encodeFormatText(control.releaseCommand, control.appendNewLine));
    }
    if (control.echoEnabled && !control.echoChannel.isEmpty())
    {
        _engine->setEchoChannelValue(control.echoChannel, 0.0);
    }
}

/**
 * @brief 按键按下 / 松开
 * @details 按下：回显 1 -> 立即发送按下指令 -> holdRepeat 为真时按间隔持续发送；
 *          松开：停止持续发送 -> 发送松开指令（releaseCommand，可留空）-> 回显 0
 */
void Ywa_MobileDebug::buttonPressed(const QString& id, bool pressed)
{
    const int index = indexOfControl(id);
    if (index < 0)
    {
        return;
    }
    const Control& control = _controls.at(index);
    if (control.type != QLatin1String("button"))
    {
        return;
    }

    if (pressed)
    {
        // 同一时刻只保持一个按住的按键：先把上一个按键正常松开
        if (!_activeButtonId.isEmpty())
        {
            if (_activeButtonId == id)
            {
                return;
            }
            releaseActiveButton();
        }
        if (control.echoEnabled && !control.echoChannel.isEmpty())
        {
            _engine->setEchoChannelValue(control.echoChannel, 1.0);
        }
        Q_EMIT sendRequested(encodeFormatText(control.command, control.appendNewLine));
        _activeButtonId = id;
        if (control.holdRepeat)
        {
            _buttonTimer->start(qBound(10, control.intervalMs, 10000));
        }
        return;
    }

    if (_activeButtonId == id)
    {
        releaseActiveButton();
        return;
    }

    // 容错：未记录为按住的按键收到松开事件时，仍补发松开指令并复位回显
    if (!control.releaseCommand.isEmpty())
    {
        Q_EMIT sendRequested(encodeFormatText(control.releaseCommand, control.appendNewLine));
    }
    if (control.echoEnabled && !control.echoChannel.isEmpty())
    {
        _engine->setEchoChannelValue(control.echoChannel, 0.0);
    }
}

/**
 * @brief 滑动条变化：量化取值 -> 写入回显通道 -> 按命令格式替换占位符发送
 * @details 与 Windows 端 Ywa_DebugWidget::sendSliderValue 逻辑保持一致
 */
void Ywa_MobileDebug::sliderChanged(const QString& id, double normalized)
{
    const int index = indexOfControl(id);
    if (index < 0)
    {
        return;
    }
    const Control& control = _controls.at(index);
    if (control.type != QLatin1String("slider"))
    {
        return;
    }

    const double ratio = qBound(0.0, normalized, 100.0) / 100.0;
    double value = control.minValue + (control.maxValue - control.minValue) * ratio;
    if (control.step > 0.0)
    {
        value = control.minValue + static_cast<double>(qRound64((value - control.minValue) / control.step)) * control.step;
    }
    value = qBound(static_cast<double>(control.minValue), value, static_cast<double>(control.maxValue));

    if (control.echoEnabled && !control.echoChannel.isEmpty())
    {
        _engine->setEchoChannelValue(control.echoChannel, value);
    }

    const QString valueText = control.decimal ? QString::number(value, 'f', 2) : QString::number(qRound64(value));
    QString text = control.command;
    if (text.contains(QStringLiteral("%1")))
    {
        text = text.arg(valueText);
    }
    else if (text.contains(QLatin1Char('%')))
    {
        text.replace(QLatin1Char('%'), valueText);
    }
    else
    {
        text += valueText;
    }
    Q_EMIT sendRequested(encodeFormatText(text, control.appendNewLine));
}

void Ywa_MobileDebug::sendText(const QString& text, bool appendNewLine)
{
    Q_EMIT sendRequested(encodeFormatText(text, appendNewLine));
}

/**
 * @brief 勾选 / 取消勾选某个通道的波形显示
 */
void Ywa_MobileDebug::toggleBoundChannel(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
    {
        return;
    }
    if (_boundChannels.contains(trimmed))
    {
        _boundChannels.removeAll(trimmed);
    }
    else
    {
        _boundChannels.append(trimmed);
    }
    saveBoundChannels();
    Q_EMIT boundChannelsChanged();
}

void Ywa_MobileDebug::clearBoundChannels()
{
    if (_boundChannels.isEmpty())
    {
        return;
    }
    _boundChannels.clear();
    saveBoundChannels();
    Q_EMIT boundChannelsChanged();
}

void Ywa_MobileDebug::saveBoundChannels() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("debug/waveformChannels"), _boundChannels);
}

/**
 * @brief 把配置文本里的 \n \r \t 转义还原，并按需追加换行后转为 UTF-8 字节
 * @details 与 Windows 端 Ywa_DebugWidget::encodeFormatText 逻辑保持一致
 */
QByteArray Ywa_MobileDebug::encodeFormatText(const QString& text, bool appendNewLine) const
{
    QString result = text;
    result.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
    result.replace(QStringLiteral("\\r"), QStringLiteral("\r"));
    result.replace(QStringLiteral("\\t"), QStringLiteral("\t"));
    if (appendNewLine && !result.endsWith(QLatin1Char('\n')))
    {
        result.append(QLatin1Char('\n'));
    }
    return result.toUtf8();
}

QString Ywa_MobileDebug::storageFilePath()
{
    // v2：演示控件默认开启本地回显（通道名自动生成），旧版配置文件不再读取
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(dir).filePath(QStringLiteral("debug_controls_v2.json"));
}

/**
 * @brief 首次启动的演示控件：按键发送 "1"、滑动条发送实时数值，默认开启本地回显便于直接看到波形通道
 */
void Ywa_MobileDebug::seedDefaultControls()
{
    const QString buttonId = addControl(QStringLiteral("button"));
    updateControl(buttonId, QVariantMap{{QStringLiteral("echoEnabled"), true}});
    const QString sliderId = addControl(QStringLiteral("slider"));
    updateControl(sliderId, QVariantMap{{QStringLiteral("echoEnabled"), true}});
}

/**
 * @brief 保存控件配置（QSaveFile 原子写入应用私有目录）
 */
void Ywa_MobileDebug::saveControls() const
{
    const QString path = storageFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QJsonArray array;
    for (const Control& control : _controls)
    {
        QJsonObject object;
        object.insert(QStringLiteral("id"), control.id);
        object.insert(QStringLiteral("type"), control.type);
        object.insert(QStringLiteral("title"), control.title);
        object.insert(QStringLiteral("command"), control.command);
        object.insert(QStringLiteral("releaseCommand"), control.releaseCommand);
        object.insert(QStringLiteral("holdRepeat"), control.holdRepeat);
        object.insert(QStringLiteral("appendNewLine"), control.appendNewLine);
        object.insert(QStringLiteral("echoEnabled"), control.echoEnabled);
        object.insert(QStringLiteral("echoChannel"), control.echoChannel);
        object.insert(QStringLiteral("min"), control.minValue);
        object.insert(QStringLiteral("max"), control.maxValue);
        object.insert(QStringLiteral("step"), control.step);
        object.insert(QStringLiteral("decimal"), control.decimal);
        object.insert(QStringLiteral("intervalMs"), control.intervalMs);
        array.append(object);
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return;
    }
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    file.commit();
}

/**
 * @brief 读取控件配置：文件不存在时返回 false（由构造流程写入演示控件）
 */
bool Ywa_MobileDebug::loadControls()
{
    QFile file(storageFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
    {
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isArray())
    {
        return false;
    }

    _controls.clear();
    for (const QJsonValue& value : document.array())
    {
        if (!value.isObject())
        {
            continue;
        }
        const QJsonObject object = value.toObject();
        Control control;
        control.id = object.value(QStringLiteral("id")).toString();
        if (control.id.isEmpty())
        {
            control.id = QStringLiteral("c_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        }
        control.type = object.value(QStringLiteral("type")).toString() == QLatin1String("slider")
            ? QStringLiteral("slider")
            : QStringLiteral("button");
        control.title = object.value(QStringLiteral("title")).toString().trimmed();
        if (control.title.isEmpty())
        {
            control.title = control.type == QLatin1String("slider") ? QStringLiteral("滑动条") : QStringLiteral("按键");
        }
        control.command = object.value(QStringLiteral("command")).toString();
        control.releaseCommand = object.value(QStringLiteral("releaseCommand")).toString();
        control.holdRepeat = object.value(QStringLiteral("holdRepeat")).toBool(true);
        control.appendNewLine = object.value(QStringLiteral("appendNewLine")).toBool(true);
        control.echoEnabled = object.value(QStringLiteral("echoEnabled")).toBool(false);
        control.echoChannel = object.value(QStringLiteral("echoChannel")).toString().trimmed();
        control.minValue = object.value(QStringLiteral("min")).toInt(0);
        control.maxValue = object.value(QStringLiteral("max")).toInt(100);
        control.step = object.value(QStringLiteral("step")).toDouble(1.0);
        control.decimal = object.value(QStringLiteral("decimal")).toBool(false);
        control.intervalMs = qBound(10, object.value(QStringLiteral("intervalMs")).toInt(100), 10000);

        // 恢复已开启的本地回显通道
        if (control.echoEnabled)
        {
            QString channel = control.echoChannel;
            if (channel.isEmpty() || _engine->channelNames().contains(channel))
            {
                channel = _engine->uniqueEchoChannelName(echoPrefixFor(control));
            }
            _engine->registerEchoChannel(channel);
            control.echoChannel = channel;
        }
        _controls.append(control);
    }
    return true;
}
