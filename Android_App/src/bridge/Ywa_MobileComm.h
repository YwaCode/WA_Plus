#ifndef YWA_MOBILECOMM_H
#define YWA_MOBILECOMM_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

#include <functional>

class Ywa_BluetoothManager;
class Ywa_TcpClientManager;
class Ywa_TcpServerManager;
class Ywa_UdpManager;

/**
 * @brief 安卓端通信桥接类（QML 与共享业务层之间的适配层）
 * @details 封装 Windows_App/Function 中跨平台的 TCP 客户端 / TCP 服务端 / UDP 管理类，
 *          以属性 + 信号方式供 QML 使用；收发、HEX 显示、循环发送、累计字节等行为与桌面端
 *          通信面板保持一致。不依赖任何界面控件。
 */
class Ywa_MobileComm : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString protocol READ protocol WRITE setProtocol NOTIFY protocolChanged)
    Q_PROPERTY(QString host READ host WRITE setHost NOTIFY hostChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)
    Q_PROPERTY(int localPort READ localPort WRITE setLocalPort NOTIFY localPortChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    // 实际可向对端发出数据（TCP 服务端必须已有客户端接入，避免监听 0 客户端时误判已可收发）
    Q_PROPERTY(bool canSend READ canSend NOTIFY canSendChanged)
    Q_PROPERTY(QString stateText READ stateText NOTIFY stateTextChanged)
    Q_PROPERTY(QString receiveText READ receiveText NOTIFY receiveTextChanged)
    Q_PROPERTY(bool hexDisplay READ hexDisplay WRITE setHexDisplay NOTIFY hexDisplayChanged)
    Q_PROPERTY(int receivedBytes READ receivedBytes NOTIFY receivedBytesChanged)
    Q_PROPERTY(int clientCount READ clientCount NOTIFY clientCountChanged)
    Q_PROPERTY(bool loopSending READ loopSending NOTIFY loopSendingChanged)
    Q_PROPERTY(int loopIntervalMs READ loopIntervalMs WRITE setLoopIntervalMs NOTIFY loopIntervalMsChanged)
    Q_PROPERTY(QString deviceIp READ deviceIp NOTIFY deviceIpChanged)
    Q_PROPERTY(QVariantList bluetoothDevices READ bluetoothDevices NOTIFY bluetoothDevicesChanged)
    Q_PROPERTY(bool bluetoothScanning READ bluetoothScanning NOTIFY bluetoothScanningChanged)

public:
    explicit Ywa_MobileComm(QObject* parent = nullptr);
    ~Ywa_MobileComm() override;

    QString protocol() const { return _protocol; }
    void setProtocol(const QString& protocol);
    QString host() const { return _host; }
    void setHost(const QString& host);
    int port() const { return _port; }
    void setPort(int port);
    int localPort() const { return _localPort; }
    void setLocalPort(int port);
    bool connected() const { return _connected; }
    bool canSend() const { return _connected && (_protocol != QLatin1String("tcpServer") || _clientCount > 0); }
    QString stateText() const { return _stateText; }
    QString receiveText() const { return _receiveText; }
    bool hexDisplay() const { return _hexDisplay; }
    void setHexDisplay(bool hex);
    int receivedBytes() const { return _receivedBytes; }
    int clientCount() const { return _clientCount; }
    bool loopSending() const { return _loopSending; }
    int loopIntervalMs() const { return _loopIntervalMs; }
    void setLoopIntervalMs(int ms);
    // 当前设备本机 IPv4 地址（优先 Wi-Fi / 以太网，取不到时回退 127.0.0.1）
    QString deviceIp() const { return _deviceIp; }
    // 重新获取本机 IP：若某协议地址仍是旧的本机 IP，则同步为新 IP（手动改过的地址保持不变）
    Q_INVOKABLE void refreshLocalIp();
    static QString localIpAddress();

    // 蓝牙：设备列表 / 搜索状态
    QVariantList bluetoothDevices() const { return _bluetoothDevices; }
    bool bluetoothScanning() const { return _bluetoothScanning; }
    // 搜索附近经典蓝牙设备（SPP / RFCOMM）
    Q_INVOKABLE void scanBluetoothDevices();
    // 选择并连接蓝牙设备：内部把 host 设为设备地址并切换到蓝牙协议后发起连接
    Q_INVOKABLE void connectBluetoothDevice(const QString& address, const QString& name);

    // 按当前协议连接 / 监听 / 打开 UDP（连接参数来自 host / port / localPort）
    Q_INVOKABLE void connectDevice();
    Q_INVOKABLE void disconnectDevice();
    // 发送文本：appendNewLine 为 true 时追加 "\r\n"（与桌面通信面板一致）
    Q_INVOKABLE void sendText(const QString& text, bool appendNewLine);
    // 发送原始字节：调试页按键 / 滑动条命令经由这里发出
    void sendBytes(const QByteArray& data);
    Q_INVOKABLE void clearReceive();
    // 循环发送：按间隔重复发送同一份文本（连接断开时自动停止）
    Q_INVOKABLE void startLoopSend(const QString& text, bool appendNewLine, int intervalMs);
    Q_INVOKABLE void stopLoopSend();

Q_SIGNALS:
    // 收到的原始字节（main.cpp 里接给调试桥接的解析引擎；视频/音频二进制不进入解析）
    void dataReceivedRaw(const QByteArray& data);
    // 实时视频 / 音频接收：原始数据流、UDP 视频帧包、UDP 音频包、连接断开重置
    void mediaStreamData(const QByteArray& data);
    void mediaVideoPacket(const QByteArray& packet);
    void mediaAudioPacket(const QByteArray& packet);
    void mediaReset();
    void protocolChanged();
    void hostChanged();
    void portChanged();
    void localPortChanged();
    void connectedChanged();
    void canSendChanged();
    void stateTextChanged();
    void receiveTextChanged();
    void hexDisplayChanged();
    void receivedBytesChanged();
    void clientCountChanged();
    void loopSendingChanged();
    void loopIntervalMsChanged();
    void deviceIpChanged();
    void bluetoothDevicesChanged();
    void bluetoothScanningChanged();

private:
    // 三种协议各自的连接参数（切换协议时保留，默认值与桌面端一致）
    struct Endpoint
    {
        QString host;
        int port{8080};
        int localPort{0};
    };

    void bindManagerSignals();
    void bindBluetoothSignals();
    // 蓝牙运行时权限（Android 12+ 附近设备权限）通过后执行动作
    void runWithBluetoothPermission(const std::function<void()>& action);
    void setBluetoothScanning(bool scanning);
    void setConnected(bool connected);
    void setStateText(const QString& text);
    void appendReceived(const QByteArray& data, bool tcpStream = false);
    // 过滤 TCP 流中的实时视频 / 音频帧（长度前缀 JPEG / YAUD 协议），返回剩余的普通文本数据
    QByteArray filterMediaStream(const QByteArray& data);
    QString formatReceiveData(const QByteArray& data);
    void rebuildReceiveView();
    void resetReceiveCache();
    void onUdpBound();

    QString _protocol{QStringLiteral("tcpClient")};
    QString _host;
    int _port{8080};
    int _localPort{0};
    bool _connected{false};
    QString _stateText{QStringLiteral("未连接")};
    QString _receiveText;
    bool _hexDisplay{false};
    int _receivedBytes{0};
    int _clientCount{0};
    bool _loopSending{false};
    int _loopIntervalMs{100};
    QString _loopText;
    bool _loopAppendNewLine{true};
    QTimer* _loopTimer{nullptr};

    QHash<QString, Endpoint> _endpoints;
    QString _deviceIp;
    QVariantList _bluetoothDevices;
    bool _bluetoothScanning{false};
    QString _bluetoothDeviceName;

    // 接收缓存：与桌面 PageCommBase 一致，切换 HEX / 字符显示时按原顺序重绘
    QList<QByteArray> _receiveEntries;
    qsizetype _receiveBufferBytes{0};
    int _hexColumn{0};
    // TCP 媒体帧过滤状态：剩余待吞掉的媒体帧字节数 + 不足判定长度的头部探测字节
    qsizetype _mediaRemaining{0};
    QByteArray _mediaProbe;
    static constexpr int kHexBytesPerLine = 16;
    static constexpr qsizetype kMaxReceiveBufferBytes = 512 * 1024;
    static constexpr qsizetype kMaxReceiveTextChars = 200 * 1024;

    Ywa_TcpClientManager* _tcpClient{nullptr};
    Ywa_TcpServerManager* _tcpServer{nullptr};
    Ywa_UdpManager* _udp{nullptr};
    Ywa_BluetoothManager* _bluetooth{nullptr};
};

#endif // YWA_MOBILECOMM_H
