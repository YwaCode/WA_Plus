#ifndef YWA_PAGEDEBUG_H
#define YWA_PAGEDEBUG_H

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QPointer>
#include <QWidget>

class ElaDockWidget;
class ElaCustomTabWidget;
class ElaPushButton;
class ElaTabWidget;
class ElaText;
class QEvent;
class QHideEvent;
class QResizeEvent;
class QShowEvent;
class QTimer;
class QVBoxLayout;
class Ywa_BluetoothManager;
class Ywa_DebugCanvas;
class Ywa_DebugDataEngine;
class Ywa_DebugWidget;
class Ywa_SerialManager;
class Ywa_TcpClientManager;
class Ywa_TcpServerManager;
class Ywa_UdpManager;

/**
 * @brief 串口 / TCP / UDP / 蓝牙调试页面（各协议共用，按 Protocol 区分连接细节）
 * @details 布局沿用通信 / 视频页面的“上下两部分 + 中间可拖动分隔条”：
 *          - 顶部协议栏：协议连接参数 + 打开 / 连接开关 + 数据格式下拉（悬停选项显示格式要求）；
 *          - 左侧固定控件箱（可拖出 波形图 / 按键 / 滑动条 / 3D 视图）；
 *          - 右侧 Ela 标签页（可新建 / 关闭，标签页内为控件画布）；
 *          - 控件拖放区放在主窗口底部 / 右侧的 ElaDockWidget “控件区”面板里：
 *            默认显示，可拖动停靠或拖出为独立窗口，且只在调试页面显示时生效。
 */
class Ywa_PageDebug : public QWidget
{
    Q_OBJECT

public:
    enum class Protocol
    {
        Serial,
        TcpClient,
        TcpServer,
        Udp,
        Bluetooth
    };

    explicit Ywa_PageDebug(Protocol protocol, QWidget* parent = nullptr);
    ~Ywa_PageDebug() override;

    // 复用对应通信面板已建立的连接：调试页只负责解析数据 / 向该连接发送命令，不再重复显示连接与端口配置控件
    void attachSerialBackend(Ywa_SerialManager* serial);
    void attachTcpClientBackend(Ywa_TcpClientManager* client);
    void attachTcpServerBackend(Ywa_TcpServerManager* server);
    void attachUdpBackend(Ywa_UdpManager* udp);
    void attachBluetoothBackend(Ywa_BluetoothManager* bluetooth);

Q_SIGNALS:
    // 供流媒体控件解码的原始视频字节流（来自共享的 TCP 客户端 / 服务端连接）
    void streamDataReceived(const QByteArray& data);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void initDataEngine();
    void initProtocolBar();
    void initUpperArea();
    void initLowerArea();
    QWidget* createToolbox();

    // 底部 / 右侧可停靠控件区（ElaDockWidget）：默认显示，可拖动停靠或脱出为独立窗口
    void createControlDock();
    // 给新建的流媒体控件接入调试页接收到的视频字节流
    void bindStreamWidget(Ywa_DebugWidget* widget);
    // 属于本调试页、被拖出为独立窗口的标签页窗口（用于配置保存 / 清空）
    QList<ElaCustomTabWidget*> detachedTabWindows() const;

    void onDataReceived(const QByteArray& data);
    void sendBytes(const QByteArray& data);

    int addCanvasTab(const QString& title, bool withDefaultWaveform);
    void addNewTab();
    // 控件右键“填充”：region 0 = 填满中间（当前标签页画布），1 = 填满下边（底部控件区），2 = 填满右边（右侧控件区）
    void onFillRequested(Ywa_DebugWidget* widget, int region);
    bool isTextInputFocused() const;
    void stopAllTransfers();

    // ---------------- 调试配置导出 / 导入 / 账号自动保存 ----------------
    QString protocolKey() const;
    // 构建当前页面完整调试配置（协议参数、数据格式、标签页 / 控件区里的控件及配置、位置尺寸、停靠栏尺寸）
    QJsonObject buildDebugConfig() const;
    // 用配置替换当前调试区内容（导入文件 / 登录账号恢复共用）
    void applyDebugConfig(const QJsonObject& config);
    void clearAllDebugContent();
    // 登录账号后自动恢复该账号保存过的本页配置；未登录不恢复（下次启动为空）
    void restoreAccountConfigIfNeeded();
    void onLoginStateChanged();
    // 控件 / 布局变化后防抖自动保存到当前登录账号（未登录不保存）
    void scheduleAutoSave();
    void saveToAccount(bool notify);
    void saveControlsButtonClicked();
    void exportDebugConfig();
    void importDebugConfig();
    // 页面隐藏 / 恢复时尺寸变化后按归一化位置重新摆放延迟布局的控件
    void applyDeferredGeometry();

    Protocol _protocol;

    // 对应的连接对象（复用通信面板已建立的连接，不拥有所有权）
    Ywa_SerialManager* _serial{nullptr};
    Ywa_TcpClientManager* _tcpClient{nullptr};
    Ywa_TcpServerManager* _tcpServer{nullptr};
    Ywa_UdpManager* _udp{nullptr};
    Ywa_BluetoothManager* _bluetooth{nullptr};

    // 数据解析引擎
    Ywa_DebugDataEngine* _engine{nullptr};

    // 调试区：左侧控件箱 + 右侧标签页区域；控件拖放画布放在底部 / 右侧 ElaDockWidget 里
    QWidget* _rightPanel{nullptr};
    QVBoxLayout* _rightLayout{nullptr};
    ElaTabWidget* _tabWidget{nullptr};
    Ywa_DebugCanvas* _lowerCanvas{nullptr};
    Ywa_DebugCanvas* _rightCanvas{nullptr};
    ElaDockWidget* _controlDock{nullptr};
    ElaDockWidget* _rightDock{nullptr};

    // 调试配置工具栏按钮
    ElaPushButton* _saveButton{nullptr};
    ElaPushButton* _exportButton{nullptr};
    ElaPushButton* _importButton{nullptr};
    // 账号自动保存防抖定时器
    QTimer* _autoSaveTimer{nullptr};
    bool _suppressAutoSave{false};
    QString _loadedAccount;
};

#endif // YWA_PAGEDEBUG_H
