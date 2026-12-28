#ifndef YWA_MOBILEDEBUG_H
#define YWA_MOBILEDEBUG_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "Ywa_DebugDataEngine.h"

class QTimer;

/**
 * @brief 安卓端调试桥接类（QML 与共享业务层之间的适配层）
 * @details 复用 Windows_App/Function/Ywa_DebugDataEngine 解析下位机文本帧，
 *          管理手机端的调试控件（按键 / 滑动条）模型：命令格式、本地回显通道、
 *          数据范围与步长、控件配置以 JSON 持久化到应用私有目录。
 *          命令转义（\n \r \t）、滑动条 %1 / % 占位符、按键按住持续发送、本地回显等
 *          行为与 Windows 端调试控件保持一致；不依赖任何界面控件。
 */
class Ywa_MobileDebug : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString format READ format WRITE setFormat NOTIFY formatChanged)
    Q_PROPERTY(QStringList channelNames READ channelNames NOTIFY channelNamesChanged)
    Q_PROPERTY(QVariantList controls READ controls NOTIFY controlsChanged)
    Q_PROPERTY(QStringList boundChannels READ boundChannels NOTIFY boundChannelsChanged)
    // 手柄式调试面板：虚拟轮盘设置 + 可拖动技能按钮列表
    Q_PROPERTY(QVariantMap joystick READ joystick NOTIFY joystickChanged)
    Q_PROPERTY(QVariantList padButtons READ padButtons NOTIFY padButtonsChanged)

public:
    explicit Ywa_MobileDebug(QObject* parent = nullptr);
    ~Ywa_MobileDebug() override;

    QString format() const { return _format; }
    void setFormat(const QString& format);
    QStringList channelNames() const;
    QVariantList controls() const;
    QVariantMap joystick() const;
    QVariantList padButtons() const;
    // 已绑定的波形显示通道（默认空：波形不显示任何通道，用户按需多选绑定）
    QStringList boundChannels() const { return _boundChannels; }
    // 勾选 / 取消勾选某个通道的波形显示，并持久化绑定列表
    Q_INVOKABLE void toggleBoundChannel(const QString& name);
    Q_INVOKABLE void clearBoundChannels();

    // 原始字节喂入解析引擎（main.cpp 中由通信桥接的 dataReceivedRaw 转发过来）
    Q_INVOKABLE void feedData(const QByteArray& data);
    // 清空行缓冲（不删除已解析通道）
    Q_INVOKABLE void resetEngine();

    // 控件管理：type 为 "button" / "slider"，返回新建控件 id
    Q_INVOKABLE QString addControl(const QString& type);
    Q_INVOKABLE void updateControl(const QString& id, const QVariantMap& fields);
    Q_INVOKABLE void removeControl(const QString& id);
    Q_INVOKABLE void clearControls();

    // 按键：按下 / 松开（按下立即发送按下指令并按需持续发送；松开停止持续发送并发送松开指令）
    Q_INVOKABLE void buttonPressed(const QString& id, bool pressed);
    // 释放所有按住的固定按键 / 技能按钮 / 轮盘并停止重发定时器（断连、退出全屏手柄时调用）
    Q_INVOKABLE void releaseAllInputs();
    // 滑动条：normalized 为 0~100 比例，按范围 / 步长量化后发送并回显
    Q_INVOKABLE void sliderChanged(const QString& id, double normalized);
    // 直接发送一段命令文本（支持与桌面一致的 \n \r \t 转义）
    Q_INVOKABLE void sendText(const QString& text, bool appendNewLine);

    // ---------------- 手柄式调试面板 ----------------
    // 修改轮盘设置（command / releaseCommand / appendNewLine / intervalMs）
    Q_INVOKABLE void updateJoystick(const QVariantMap& fields);
    // 新增技能按钮（返回新按钮 id，按预设槽位自动找位置）
    Q_INVOKABLE QString addPadButton();
    // 修改技能按钮（title / command / releaseCommand / holdRepeat / appendNewLine / intervalMs / posX / posY）
    Q_INVOKABLE void updatePadButton(const QString& id, const QVariantMap& fields);
    Q_INVOKABLE void removePadButton(const QString& id);
    // 技能按钮：支持多点触控同时按住多个技能；各自独立按间隔重发，松开各自发送松开指令
    Q_INVOKABLE void padButtonPressed(const QString& id, bool pressed);
    // 轮盘：x / y 为 -1~1 的归一化坐标（x 向右为正，y 向上为正），拖动时立即节流补发并按间隔持续发送当前方向与力度
    Q_INVOKABLE void joystickInput(double x, double y);
    // 轮盘松开：停止持续发送并发送轮盘松开指令
    Q_INVOKABLE void joystickRelease();
    // 清空本地数据时复位手柄面板（清空技能按钮、轮盘恢复默认指令）
    Q_INVOKABLE void resetGamepad();

Q_SIGNALS:
    void formatChanged();
    void channelNamesChanged();
    void controlsChanged();
    void boundChannelsChanged();
    void joystickChanged();
    void padButtonsChanged();
    // 合并帧（解析数据通道 + 本地回显通道），供波形控件绘制
    void frameValues(const QVariantList& values);
    // 需要经当前连接发送的字节（main.cpp 中转发给通信桥接 sendBytes）
    void sendRequested(const QByteArray& data);

private:
    struct Control
    {
        QString id;
        QString type;    // "button" / "slider"
        QString title;
        QString command; // 按下指令格式：支持 \n \r \t；滑动条支持 %1 / % 实时数值占位符
        QString releaseCommand; // 松开时发送的指令（可为空表示不发送）
        bool holdRepeat{true};  // 按住时是否按间隔持续发送按下指令
        bool appendNewLine{true};
        bool echoEnabled{false};
        QString echoChannel;
        int minValue{0};
        int maxValue{100};
        double step{1.0};
        bool decimal{false}; // 滑动条按浮点（两位小数）发送
        int intervalMs{100};
        // 手柄技能按钮在面板中的归一化位置（0~1，相对面板区域中心点）
        double posX{0.82};
        double posY{0.75};
    };

    struct JoystickConfig
    {
        QString command{QStringLiteral("%1,%2")}; // %1 角度 / %2 力度 / %3 横向 X / %4 纵向 Y
        QString releaseCommand{QStringLiteral("0")};
        bool appendNewLine{true};
        int intervalMs{60};
    };

    int indexOfControl(const QString& id) const;
    int countControlsByType(const QString& type) const;
    static QString echoPrefixFor(const Control& control);
    QByteArray encodeFormatText(const QString& text, bool appendNewLine) const;

    // 控件配置持久化（应用私有目录 debug_controls_v2.json）
    void saveControls() const;
    bool loadControls();
    void seedDefaultControls();
    static QString storageFilePath();
    // 释放当前按住按键（停止定时器、发送松开指令、回显归零）
    void releaseActiveButton();
    void saveBoundChannels() const;

    // ---------------- 手柄式调试面板内部辅助 ----------------
    int indexOfPadButton(const QString& id) const;
    void ensurePadTimer(const QString& id);
    void stopPadTimer(const QString& id);
    void releaseActivePadButton(const QString& id);
    void releaseAllPadButtons();
    QString activePadSequenceText() const; // 当前按住技能序号文本（如 "1+2"，无按住为 "0"，供轮盘 %5 占位符）
    QByteArray encodeJoystickCommand() const;
    void saveGamepad() const;
    bool loadGamepad();
    void seedDefaultGamepad();
    static QString gamepadFilePath();

    Ywa_DebugDataEngine* _engine{nullptr};
    QString _format{QStringLiteral("firewater")};
    QList<Control> _controls;
    QStringList _boundChannels;

    // 按键持续发送定时器（同一时刻只处理一个被按住的按键，符合手机触屏操作）
    QTimer* _buttonTimer{nullptr};
    QString _activeButtonId;

    // 手柄式调试面板状态：轮盘定时器 + 多技能并发按住集合与各自独立的持续发送定时器
    JoystickConfig _joystick;
    QList<Control> _padButtons;
    QHash<QString, QTimer*> _padTimers;
    QSet<QString> _activePadButtonIds;
    QTimer* _joystickTimer{nullptr};
    bool _joystickActive{false};
    double _joystickX{0.0};
    double _joystickY{0.0};
    QElapsedTimer _joystickSendClock;
};

#endif // YWA_MOBILEDEBUG_H
