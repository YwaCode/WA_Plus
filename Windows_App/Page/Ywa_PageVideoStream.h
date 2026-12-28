#ifndef YWA_PAGEVIDEOSTREAM_H
#define YWA_PAGEVIDEOSTREAM_H

#include <QByteArray>
#include <QElapsedTimer>
#include <QImage>
#include <QWidget>

class ElaComboBox;
class ElaLineEdit;
class ElaPushButton;
class ElaSpinBox;
class ElaText;
class ElaToggleButton;
class QTimer;
class Ywa_AudioStreamManager;
class Ywa_CameraStreamManager;
class Ywa_TcpClientManager;
class Ywa_TcpServerManager;
class Ywa_UdpManager;
class Ywa_VerticalSplitter;
class Ywa_VideoView;

/**
 * @brief 实时视频流页面（TCP 客户端 / TCP 服务端 / UDP 共用）
 * @details 上半部分显示远程或本地摄像头画面，中间为与通信页面一致的可拖动上下分隔条，
 *          底部为居中排列的 Ela 控件行：
 *          - 连接配置：客户端为“远程地址 / 端口 / 连接”，服务端为“监听地址 / 端口 / 启动监听 / 客户端数”，
 *            UDP 为“远程地址 / 远程端口 / 本地端口 / 打开”；
 *          - 摄像头与画面参数：摄像头选择、刷新、分辨率、帧率、画质；
 *          - 音频设备与语音：麦克风选择、扬声器选择、刷新、发送语音、接收语音；
 *          - 功能开关与状态：本地预览、发送画面、实时收发帧数状态。
 */
class Ywa_PageVideoStream : public QWidget
{
    Q_OBJECT

public:
    enum class Role
    {
        Client,
        Server,
        Udp
    };

    // sharedClient / sharedServer / sharedUdp：与通信面板、配置页共用的全局连接对象（不转移所有权），
    // 不传时由页面自己创建（兼容单独使用）
    explicit Ywa_PageVideoStream(Role role, QWidget* parent = nullptr,
                                 Ywa_TcpClientManager* sharedClient = nullptr,
                                 Ywa_TcpServerManager* sharedServer = nullptr,
                                 Ywa_UdpManager* sharedUdp = nullptr);
    ~Ywa_PageVideoStream() override;

private:
    void initUi();
    void initBackend();
    void initEndpointSync();
    void applyEndpoint(const QString& host, int port);
    void applyUdpEndpoint(const QString& host, int remotePort, int localPort);
    void applyUdpRemote();
    void refreshCameraList();
    void refreshResolutionOptions();
    void refreshAudioDeviceList();
    void applyStreamOptions();
    void updateCameraState();
    void resetPreviewAndSend();
    void onPreviewToggled(bool isToggled);
    void onSendToggled(bool isToggled);
    void onVoiceSendToggled(bool isToggled);
    void onVoiceReceiveToggled(bool isToggled);
    void resetVoiceSend();
    void applyConnectedTransfers();
    void onAudioFrameReady(const QByteArray& audioPacket);
    void onConnectToggled(bool isToggled);
    void resetConnectionButton();
    void updateStatusText();
    void onStreamNetworkData(const QByteArray& data);
    void onLocalFrame(const QImage& frame);
    void onRemoteFrame(const QImage& frame);
    void onEncodedFrame(const QByteArray& packet);
    void onCameraError(const QString& message);
    QString placeholderText() const;
    QWidget* createLabeledGroup(const QString& label, QWidget* control);

    Role _role;

    // 视频显示与上下分隔
    Ywa_VerticalSplitter* _splitter{nullptr};
    Ywa_VideoView* _videoView{nullptr};

    // 连接配置
    ElaLineEdit* _hostEdit{nullptr};
    ElaSpinBox* _portSpin{nullptr};
    // 仅 UDP 使用：本地绑定端口
    ElaSpinBox* _localPortSpin{nullptr};
    ElaToggleButton* _connectButton{nullptr};
    ElaText* _clientCountText{nullptr};

    // 摄像头与流参数
    ElaComboBox* _cameraBox{nullptr};
    ElaPushButton* _refreshCameraButton{nullptr};
    ElaComboBox* _resolutionBox{nullptr};
    ElaSpinBox* _fpsSpin{nullptr};
    ElaComboBox* _qualityBox{nullptr};

    // 音频设备与语音
    ElaComboBox* _micBox{nullptr};
    ElaComboBox* _speakerBox{nullptr};
    ElaPushButton* _refreshAudioButton{nullptr};
    ElaToggleButton* _voiceSendButton{nullptr};
    ElaToggleButton* _voiceReceiveButton{nullptr};

    // 功能开关与状态
    ElaToggleButton* _previewButton{nullptr};
    ElaToggleButton* _sendButton{nullptr};
    ElaText* _statusText{nullptr};
    QTimer* _statusTimer{nullptr};

    // 后端：摄像头采集编解码 + 音频采集播放 + TCP / UDP 传输
    Ywa_CameraStreamManager* _stream{nullptr};
    Ywa_AudioStreamManager* _audio{nullptr};
    Ywa_TcpClientManager* _client{nullptr};
    Ywa_TcpServerManager* _server{nullptr};
    Ywa_UdpManager* _udp{nullptr};

    bool _previewOn{false};
    bool _sendOn{false};
    bool _voiceSendOn{false};
    bool _voiceReceiveOn{false};
    bool _isConnected{false};
    qint64 _sentFrames{0};
    qint64 _receivedFrames{0};
    // 最近一次收到远程画面的时间，用于决定是否显示本地预览画面
    QElapsedTimer _lastRemoteFrameClock;
};

#endif // YWA_PAGEVIDEOSTREAM_H
