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
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

Ywa_MobileDebug::Ywa_MobileDebug(QObject* parent)
    : QObject(parent)
    , _engine(new Ywa_DebugDataEngine(this))
    , _buttonTimer(new QTimer(this))
    , _joystickTimer(new QTimer(this))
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
    _buttonTimer->setTimerType(Qt::PreciseTimer);
    connect(_buttonTimer, &QTimer::timeout, this, [this]() {
        const int index = indexOfControl(_activeButtonId);
        if (index < 0 || _controls.at(index).type != QLatin1String("button"))
        {
            _buttonTimer->stop();
            _activeButtonId.clear();
            return;
        }
        const Control control = _controls.at(index);
        Q_EMIT sendRequested(encodeFormatText(control.command, control.appendNewLine));
    });

    // 技能按钮持续发送：改为每个按住技能独立 QTimer（见 ensurePadTimer），支持多技能不同间隔并发

    // 轮盘拖动期间按间隔持续发送当前方向 / 力度
    _joystickTimer->setTimerType(Qt::PreciseTimer);
    connect(_joystickTimer, &QTimer::timeout, this, [this]() {
        if (!_joystickActive)
        {
            _joystickTimer->stop();
            return;
        }
        Q_EMIT sendRequested(encodeJoystickCommand());
    });

    // 首次启动没有配置文件时给一组演示控件，之后以本地配置为准
    if (!loadControls())
    {
        seedDefaultControls();
        saveControls();
    }

    // 手柄面板配置（独立文件 debug_gamepad.json），首次启动带默认轮盘与 2 个技能按钮
    if (!loadGamepad())
    {
        seedDefaultGamepad();
        saveGamepad();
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
    for (QTimer* timer : std::as_const(_padTimers))
    {
        if (timer)
        {
            timer->stop();
        }
    }
    if (_joystickTimer)
    {
        _joystickTimer->stop();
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

    // 正在按住该按键时配置变化：按新的间隔 / 开关同步持续发送定时器
    if (_activeButtonId == id)
    {
        if (control.holdRepeat)
        {
            _buttonTimer->start(qBound(10, control.intervalMs, 10000));
        }
        else
        {
            _buttonTimer->stop();
        }
    }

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
    const Control control = _controls.at(index);
    if (!control.releaseCommand.isEmpty())
    {
        Q_EMIT sendRequested(encodeFormatText(control.releaseCommand, control.appendNewLine));
    }
    if (control.echoEnabled && !control.echoChannel.isEmpty())
    {
        _engine->setEchoChannelValue(control.echoChannel, 0.0);
    }
}

void Ywa_MobileDebug::releaseAllInputs()
{
    releaseActiveButton();
    releaseAllPadButtons();
    joystickRelease();

    _buttonTimer->stop();
    _joystickTimer->stop();
    _activeButtonId.clear();
    _joystickActive = false;
}

/**
 * @brief 按键按下 / 松开
 * @details 按下：回显 1 -> 立即发送按下指令 -> holdRepeat 为真时按间隔持续发送；
 *          松开：停止持续发送 -> 发送松开指令（releaseCommand，可留空）-> 回显 0。
 *          只有当前记录为按住的按键收到松开事件才处理，避免界面重建等场景误发松开指令。
 */
void Ywa_MobileDebug::buttonPressed(const QString& id, bool pressed)
{
    const int index = indexOfControl(id);
    if (index < 0)
    {
        return;
    }
    const Control control = _controls.at(index);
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

// ================================================================ 手柄式调试面板

QVariantMap Ywa_MobileDebug::joystick() const
{
    QVariantMap map;
    map.insert(QStringLiteral("command"), _joystick.command);
    map.insert(QStringLiteral("releaseCommand"), _joystick.releaseCommand);
    map.insert(QStringLiteral("appendNewLine"), _joystick.appendNewLine);
    map.insert(QStringLiteral("intervalMs"), _joystick.intervalMs);
    return map;
}

QVariantList Ywa_MobileDebug::padButtons() const
{
    QVariantList list;
    list.reserve(_padButtons.size());
    for (const Control& button : _padButtons)
    {
        QVariantMap item;
        item.insert(QStringLiteral("id"), button.id);
        item.insert(QStringLiteral("title"), button.title);
        item.insert(QStringLiteral("command"), button.command);
        item.insert(QStringLiteral("releaseCommand"), button.releaseCommand);
        item.insert(QStringLiteral("holdRepeat"), button.holdRepeat);
        item.insert(QStringLiteral("appendNewLine"), button.appendNewLine);
        item.insert(QStringLiteral("intervalMs"), button.intervalMs);
        item.insert(QStringLiteral("posX"), button.posX);
        item.insert(QStringLiteral("posY"), button.posY);
        list.append(item);
    }
    return list;
}

int Ywa_MobileDebug::indexOfPadButton(const QString& id) const
{
    for (int i = 0; i < _padButtons.size(); ++i)
    {
        if (_padButtons.at(i).id == id)
        {
            return i;
        }
    }
    return -1;
}

QString Ywa_MobileDebug::gamepadFilePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(dir).filePath(QStringLiteral("debug_gamepad.json"));
}

/**
 * @brief 修改轮盘设置（指令模板、松开指令、追加换行、持续发送间隔）
 */
void Ywa_MobileDebug::updateJoystick(const QVariantMap& fields)
{
    if (fields.contains(QStringLiteral("command")))
    {
        _joystick.command = fields.value(QStringLiteral("command")).toString();
    }
    if (fields.contains(QStringLiteral("releaseCommand")))
    {
        _joystick.releaseCommand = fields.value(QStringLiteral("releaseCommand")).toString();
    }
    if (fields.contains(QStringLiteral("appendNewLine")))
    {
        _joystick.appendNewLine = fields.value(QStringLiteral("appendNewLine")).toBool();
    }
    if (fields.contains(QStringLiteral("intervalMs")))
    {
        const int ms = fields.value(QStringLiteral("intervalMs")).toInt();
        if (ms > 0)
        {
            _joystick.intervalMs = qBound(10, ms, 10000);
        }
    }
    if (_joystickActive && _joystickTimer->interval() != _joystick.intervalMs)
    {
        _joystickTimer->start(_joystick.intervalMs);
    }
    Q_EMIT joystickChanged();
    saveGamepad();
}

/**
 * @brief 新增技能按钮：按预设槽位避开轮盘区域自动摆放，默认按住指令为序号、松开指令为 0
 */
QString Ywa_MobileDebug::addPadButton()
{
    static const double slotPositions[][2] = {
        {0.82, 0.75},
        {0.63, 0.57},
        {0.82, 0.48},
        {0.53, 0.82},
        {0.41, 0.55},
    };
    const int slotCount = static_cast<int>(sizeof(slotPositions) / sizeof(slotPositions[0]));

    Control button;
    button.id = QStringLiteral("p_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
    button.type = QStringLiteral("pad");
    button.title = QStringLiteral("技能%1").arg(_padButtons.size() + 1);
    button.command = QString::number(_padButtons.size() + 1);
    button.releaseCommand = QStringLiteral("0");
    button.holdRepeat = true;
    button.appendNewLine = true;
    button.intervalMs = 100;
    const int slotIndex = _padButtons.size() % slotCount;
    button.posX = slotPositions[slotIndex][0];
    button.posY = slotPositions[slotIndex][1];
    _padButtons.append(button);

    Q_EMIT padButtonsChanged();
    saveGamepad();
    return button.id;
}

void Ywa_MobileDebug::updatePadButton(const QString& id, const QVariantMap& fields)
{
    const int index = indexOfPadButton(id);
    if (index < 0)
    {
        return;
    }
    Control& button = _padButtons[index];
    if (fields.contains(QStringLiteral("title")))
    {
        const QString title = fields.value(QStringLiteral("title")).toString().trimmed();
        if (!title.isEmpty())
        {
            button.title = title;
        }
    }
    if (fields.contains(QStringLiteral("command")))
    {
        button.command = fields.value(QStringLiteral("command")).toString();
    }
    if (fields.contains(QStringLiteral("releaseCommand")))
    {
        button.releaseCommand = fields.value(QStringLiteral("releaseCommand")).toString();
    }
    if (fields.contains(QStringLiteral("holdRepeat")))
    {
        button.holdRepeat = fields.value(QStringLiteral("holdRepeat")).toBool();
    }
    if (fields.contains(QStringLiteral("appendNewLine")))
    {
        button.appendNewLine = fields.value(QStringLiteral("appendNewLine")).toBool();
    }
    if (fields.contains(QStringLiteral("intervalMs")))
    {
        const int ms = fields.value(QStringLiteral("intervalMs")).toInt();
        if (ms > 0)
        {
            button.intervalMs = qBound(10, ms, 10000);
        }
    }
    if (fields.contains(QStringLiteral("posX")))
    {
        button.posX = qBound(0.06, fields.value(QStringLiteral("posX")).toDouble(), 0.94);
    }
    if (fields.contains(QStringLiteral("posY")))
    {
        button.posY = qBound(0.08, fields.value(QStringLiteral("posY")).toDouble(), 0.92);
    }

    if (_activePadButtonIds.contains(id))
    {
        if (button.holdRepeat)
        {
            ensurePadTimer(id);
            _padTimers.value(id)->start(qBound(10, button.intervalMs, 10000));
        }
        else
        {
            stopPadTimer(id);
        }
    }
    Q_EMIT padButtonsChanged();
    saveGamepad();
}

void Ywa_MobileDebug::removePadButton(const QString& id)
{
    const int index = indexOfPadButton(id);
    if (index < 0)
    {
        return;
    }
    _activePadButtonIds.remove(id);
    stopPadTimer(id);
    _padButtons.removeAt(index);
    Q_EMIT padButtonsChanged();
    saveGamepad();
}

void Ywa_MobileDebug::ensurePadTimer(const QString& id)
{
    if (_padTimers.contains(id) && _padTimers.value(id) != nullptr)
    {
        return;
    }
    QTimer* timer = new QTimer(this);
    timer->setTimerType(Qt::PreciseTimer);
    connect(timer, &QTimer::timeout, this, [this, id]() {
        if (!_activePadButtonIds.contains(id))
        {
            stopPadTimer(id);
            return;
        }
        const int index = indexOfPadButton(id);
        if (index < 0)
        {
            stopPadTimer(id);
            return;
        }
        const Control button = _padButtons.at(index);
        if (!button.holdRepeat)
        {
            stopPadTimer(id);
            return;
        }
        Q_EMIT sendRequested(encodeFormatText(button.command, button.appendNewLine));
    });
    _padTimers.insert(id, timer);
}

void Ywa_MobileDebug::stopPadTimer(const QString& id)
{
    QTimer* timer = _padTimers.value(id, nullptr);
    if (timer != nullptr)
    {
        timer->stop();
    }
}

void Ywa_MobileDebug::releaseActivePadButton(const QString& id)
{
    stopPadTimer(id);
    if (!_activePadButtonIds.remove(id))
    {
        return;
    }
    const int index = indexOfPadButton(id);
    if (index >= 0)
    {
        const Control button = _padButtons.at(index);
        if (!button.releaseCommand.isEmpty())
        {
            Q_EMIT sendRequested(encodeFormatText(button.releaseCommand, button.appendNewLine));
        }
    }
    // 若轮盘正在实时发送且模板含 %5，技能状态变化立即同步一帧最新组合数据
    if (_joystickActive)
    {
        Q_EMIT sendRequested(encodeJoystickCommand());
        _joystickSendClock.restart();
    }
}

void Ywa_MobileDebug::releaseAllPadButtons()
{
    // 拷贝一份列表再遍历，避免遍历过程中修改集合
    const QList<QString> activeIds = _activePadButtonIds.values();
    for (const QString& id : activeIds)
    {
        releaseActivePadButton(id);
    }
    _activePadButtonIds.clear();
}

/**
 * @brief 技能按钮按下 / 松开（支持多点触控多技能同时按住，互不抢占）
 * @details 按下立即发送按住指令，holdRepeat 为真时各自按间隔持续重发；松开发送松开指令（可留空）。
 *          未处于按住状态的松开事件直接忽略，避免界面重建时误发指令。
 */
void Ywa_MobileDebug::padButtonPressed(const QString& id, bool pressed)
{
    const int index = indexOfPadButton(id);
    if (index < 0)
    {
        return;
    }
    const Control button = _padButtons.at(index);
    if (pressed)
    {
        if (_activePadButtonIds.contains(id))
        {
            return;
        }
        Q_EMIT sendRequested(encodeFormatText(button.command, button.appendNewLine));
        _activePadButtonIds.insert(id);
        if (button.holdRepeat)
        {
            ensurePadTimer(id);
            _padTimers.value(id)->start(qBound(10, button.intervalMs, 10000));
        }
        if (_joystickActive)
        {
            Q_EMIT sendRequested(encodeJoystickCommand());
            _joystickSendClock.restart();
        }
        return;
    }
    releaseActivePadButton(id);
}

/**
 * @brief 轮盘拖动输入：记录归一化坐标；按下与拖动变化时即时发送（25ms 节流），并由定时器按间隔持续发送
 */
void Ywa_MobileDebug::joystickInput(double x, double y)
{
    double nx = qBound(-1.0, x, 1.0);
    double ny = qBound(-1.0, y, 1.0);
    const double magnitude = std::hypot(nx, ny);
    if (magnitude > 1.0)
    {
        nx /= magnitude;
        ny /= magnitude;
    }
    _joystickX = nx;
    _joystickY = ny;

    if (!_joystickActive)
    {
        _joystickActive = true;
        Q_EMIT sendRequested(encodeJoystickCommand());
        _joystickSendClock.restart();
        _joystickTimer->start(qBound(10, _joystick.intervalMs, 10000));
        return;
    }

    // 手指持续拖动时实时补发最新坐标（最多每 25ms 一帧），保证接收端拿到平滑实时遥杆数据
    if (!_joystickSendClock.isValid() || _joystickSendClock.elapsed() >= 25)
    {
        Q_EMIT sendRequested(encodeJoystickCommand());
        _joystickSendClock.restart();
    }
}

void Ywa_MobileDebug::joystickRelease()
{
    _joystickTimer->stop();
    _joystickX = 0.0;
    _joystickY = 0.0;
    if (!_joystickActive)
    {
        return;
    }
    _joystickActive = false;
    if (!_joystick.releaseCommand.isEmpty())
    {
        Q_EMIT sendRequested(encodeFormatText(_joystick.releaseCommand, _joystick.appendNewLine));
    }
    // 松开后若仍有技能按住且模板含 %5，立即同步一帧回零遥杆 + 当前技能状态
    if (!_activePadButtonIds.isEmpty())
    {
        Q_EMIT sendRequested(encodeJoystickCommand());
        _joystickSendClock.restart();
    }
}

QString Ywa_MobileDebug::activePadSequenceText() const
{
    QStringList numbers;
    for (int i = 0; i < _padButtons.size(); ++i)
    {
        if (_activePadButtonIds.contains(_padButtons.at(i).id))
        {
            numbers.append(QString::number(i + 1));
        }
    }
    return numbers.isEmpty() ? QStringLiteral("0") : numbers.join(QStringLiteral("+"));
}

/**
 * @brief 生成轮盘指令文本：替换 %1 角度 / %2 力度 / %3 横向 X / %4 纵向 Y / %5 按住技能序号
 * @details 角度 0° 指向右侧、逆时针增大；力度 0~100；X / Y 为 -100~100（向上为正）；
 *          %5 为当前按住技能的槽位序号（多个如 "1+2"，无按住为 "0"）；
 *          摇杆中心 8% 死区内视为 0。
 */
QByteArray Ywa_MobileDebug::encodeJoystickCommand() const
{
    double x = _joystickX;
    double y = _joystickY;
    double magnitude = std::hypot(x, y);
    if (magnitude < 0.08)
    {
        x = 0.0;
        y = 0.0;
        magnitude = 0.0;
    }
    const int strength = qRound(qMin(1.0, magnitude) * 100.0);
    double angle = 0.0;
    if (magnitude > 0.0)
    {
        angle = std::atan2(y, x) * 180.0 / kPi;
        if (angle < 0.0)
        {
            angle += 360.0;
        }
    }
    const int angleInt = qRound(angle) % 360;
    const int xInt = qRound(x * 100.0);
    const int yInt = qRound(y * 100.0);

    QString text = _joystick.command;
    text.replace(QStringLiteral("%1"), QString::number(angleInt));
    text.replace(QStringLiteral("%2"), QString::number(strength));
    text.replace(QStringLiteral("%3"), QString::number(xInt));
    text.replace(QStringLiteral("%4"), QString::number(yInt));
    text.replace(QStringLiteral("%5"), activePadSequenceText());
    return encodeFormatText(text, _joystick.appendNewLine);
}

void Ywa_MobileDebug::resetGamepad()
{
    releaseAllPadButtons();
    _joystickTimer->stop();
    _joystickActive = false;
    _joystickX = 0.0;
    _joystickY = 0.0;
    _joystick = JoystickConfig();
    _padButtons.clear();
    Q_EMIT joystickChanged();
    Q_EMIT padButtonsChanged();
    saveGamepad();
}

void Ywa_MobileDebug::seedDefaultGamepad()
{
    _joystick = JoystickConfig();
    _padButtons.clear();
    addPadButton();
    addPadButton();
}

void Ywa_MobileDebug::saveGamepad() const
{
    const QString path = gamepadFilePath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    QJsonObject joystickObject;
    joystickObject.insert(QStringLiteral("command"), _joystick.command);
    joystickObject.insert(QStringLiteral("releaseCommand"), _joystick.releaseCommand);
    joystickObject.insert(QStringLiteral("appendNewLine"), _joystick.appendNewLine);
    joystickObject.insert(QStringLiteral("intervalMs"), _joystick.intervalMs);

    QJsonArray buttonsArray;
    for (const Control& button : _padButtons)
    {
        QJsonObject object;
        object.insert(QStringLiteral("id"), button.id);
        object.insert(QStringLiteral("title"), button.title);
        object.insert(QStringLiteral("command"), button.command);
        object.insert(QStringLiteral("releaseCommand"), button.releaseCommand);
        object.insert(QStringLiteral("holdRepeat"), button.holdRepeat);
        object.insert(QStringLiteral("appendNewLine"), button.appendNewLine);
        object.insert(QStringLiteral("intervalMs"), button.intervalMs);
        object.insert(QStringLiteral("posX"), button.posX);
        object.insert(QStringLiteral("posY"), button.posY);
        buttonsArray.append(object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("joystick"), joystickObject);
    root.insert(QStringLiteral("buttons"), buttonsArray);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

bool Ywa_MobileDebug::loadGamepad()
{
    QFile file(gamepadFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
    {
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isObject())
    {
        return false;
    }
    const QJsonObject root = document.object();
    _joystick = JoystickConfig();
    if (root.contains(QStringLiteral("joystick")))
    {
        const QJsonObject joystickObject = root.value(QStringLiteral("joystick")).toObject();
        _joystick.command = joystickObject.value(QStringLiteral("command")).toString(_joystick.command);
        _joystick.releaseCommand = joystickObject.value(QStringLiteral("releaseCommand")).toString(_joystick.releaseCommand);
        _joystick.appendNewLine = joystickObject.value(QStringLiteral("appendNewLine")).toBool(true);
        _joystick.intervalMs = qBound(10, joystickObject.value(QStringLiteral("intervalMs")).toInt(_joystick.intervalMs), 10000);
    }

    _padButtons.clear();
    const QJsonArray array = root.value(QStringLiteral("buttons")).toArray();
    for (const QJsonValue& value : array)
    {
        if (!value.isObject())
        {
            continue;
        }
        const QJsonObject object = value.toObject();
        Control button;
        button.type = QStringLiteral("pad");
        button.id = object.value(QStringLiteral("id")).toString();
        if (button.id.isEmpty())
        {
            button.id = QStringLiteral("p_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        }
        button.title = object.value(QStringLiteral("title")).toString().trimmed();
        if (button.title.isEmpty())
        {
            button.title = QStringLiteral("技能%1").arg(_padButtons.size() + 1);
        }
        button.command = object.value(QStringLiteral("command")).toString();
        button.releaseCommand = object.value(QStringLiteral("releaseCommand")).toString();
        button.holdRepeat = object.value(QStringLiteral("holdRepeat")).toBool(true);
        button.appendNewLine = object.value(QStringLiteral("appendNewLine")).toBool(true);
        button.intervalMs = qBound(10, object.value(QStringLiteral("intervalMs")).toInt(100), 10000);
        button.posX = qBound(0.06, object.value(QStringLiteral("posX")).toDouble(0.82), 0.94);
        button.posY = qBound(0.08, object.value(QStringLiteral("posY")).toDouble(0.75), 0.92);
        _padButtons.append(button);
    }
    return true;
}
