import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 主窗口：全屏页面（SwipeView 支持左右滑动切换，顶部无标题栏）
 * + 底部悬浮胶囊导航（矢量图标 + 文字，选中项图标带主题色胶囊底）。
 * 调试页的手柄入口会打开全屏横屏 HUD 覆盖层：进入时请求横屏显示方向与沉浸式全屏，
 * 退出（左上角「返回」或系统返回键）恢复跟随系统方向与系统栏。
 */
ApplicationWindow {
    id: window
    visible: true
    width: 412
    height: 880
    // 手柄全屏横屏时窗口高度只有约 400dp，最小尺寸不能按竖屏写死
    minimumWidth: 320
    minimumHeight: 320
    title: "WA+"
    color: window.gamepadVisible ? "#050A12" : window.appTheme.windowBase

    // 当前页索引：SwipeView 滑动与底部导航点击双向同步
    property int currentPage: 0
    // 手柄全屏横屏界面是否显示
    property bool gamepadVisible: false
    // Android 15+ 强制 edge-to-edge：按系统安全区给页面顶部 / 底部留白，避免内容压到状态栏和手势条
    readonly property int topInset: systemBridge.statusBarHeight
    readonly property int bottomInset: systemBridge.navigationBarHeight

    Theme { id: theme }
    // 供 Loader 内延迟实例化的页面显式引用主题（Theme 是子对象 id，不是 window 的属性）
    readonly property QtObject appTheme: theme

    function openGamepad() {
        window.gamepadVisible = true
        systemBridge.enterGamepadMode()
    }

    function closeGamepad() {
        // 退出手柄前先释放仍按住的轮盘 / 技能，避免全屏关闭后后台继续定时发送
        debugBridge.releaseAllInputs()
        // 退出全屏手柄后关闭实时视频 / 音频接收，避免后台继续解码与播放
        mediaBridge.stopAll()
        window.gamepadVisible = false
        systemBridge.exitGamepadMode()
    }

    // 隐私政策同意前不实例化任何业务页面与文本输入控件：
    // Android 上 TextField / TextInput（selectByMouse）初始化会经 QtEditText / QtClipboardManager
    // 查询系统剪贴板（getPrimaryClipDescription / getPrimaryClip），
    // 为避免「未经用户同意收集剪贴板信息」，所有业务 UI 延迟到用户点击「同意并继续」后加载。
    Loader {
        anchors.fill: parent
        active: settingsBridge.privacyAccepted && !window.gamepadVisible
        sourceComponent: Component {
            SwipeView {
                id: swipeView
                anchors.fill: parent
                anchors.topMargin: window.topInset + 8
                interactive: true
                currentIndex: window.currentPage
                onCurrentIndexChanged: window.currentPage = currentIndex

                CommPage { theme: window.appTheme }
                DebugPage {
                    theme: window.appTheme
                    onRequestGamepad: window.openGamepad()
                }
                SettingsPage { theme: window.appTheme }
            }
        }
    }

    // 全屏横屏手柄 HUD：仅在同意隐私政策且进入手柄模式后实例化（内含文本输入控件）
    Loader {
        anchors.fill: parent
        z: 50
        active: settingsBridge.privacyAccepted && window.gamepadVisible
        sourceComponent: Component {
            GamepadPad {
                anchors.fill: parent
                theme: window.appTheme
                fullscreenMode: true
                focus: true
                onRequestExit: window.closeGamepad()

                Keys.onReleased: function(event) {
                    if (event.key === Qt.Key_Back)
                    {
                        event.accepted = true
                        window.closeGamepad()
                    }
                }
            }
        }
    }

    // 首次启动隐私政策明示弹窗：未同意前覆盖整个界面，不进入任何功能
    PrivacyDialog {
        id: privacyDialog
        anchors.fill: parent
        theme: theme
    }

    // 用户同意隐私政策后再静默检查更新，避免启动前未经同意发起网络请求
    Timer {
        id: autoUpdateTimer
        interval: 3500
        repeat: false
        running: settingsBridge.privacyAccepted
        onTriggered: updateBridge.checkAutomatically()
    }

    property string updateToastText: ""
    function showUpdateToast(msg) {
        window.updateToastText = msg
        updateToastTimer.restart()
    }

    Connections {
        target: updateBridge
        function onUpdateAvailable() {
            updateSheet.title = "发现新版本 v" + updateBridge.latestVersion
            updateSheet.open()
        }
        function onCheckFinished(ok, message) {
            window.showUpdateToast(message)
        }
        function onDownloadFinished(success, message) {
            if (success) {
                updateSheet.close()
            }
            window.showUpdateToast(message)
        }
    }

    BottomSheet {
        id: updateSheet
        theme: window.appTheme
        title: "版本更新"

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                Layout.fillWidth: true
                text: "最新版本 v" + updateBridge.latestVersion + "（当前 v" + settingsBridge.appVersion + "）"
                    + "  ·  安装包 " + updateBridge.assetSizeText
                color: window.appTheme.textSecondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 170
                radius: window.appTheme.radius
                color: window.appTheme.fieldBase
                border.width: 1
                border.color: window.appTheme.fieldBorder

                TextArea {
                    anchors.fill: parent
                    anchors.margins: 8
                    readOnly: true
                    textFormat: TextEdit.MarkdownText
                    text: updateBridge.releaseNotes
                    color: window.appTheme.textPrimary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    background: null
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: updateBridge.downloading
            spacing: 6

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 8
                radius: 4
                color: window.appTheme.fieldBase

                Rectangle {
                    width: parent.width * updateBridge.progress / 100
                    height: parent.height
                    radius: 4
                    color: window.appTheme.primary
                }
            }

            Text {
                Layout.fillWidth: true
                text: updateBridge.statusText
                color: window.appTheme.textSecondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !updateBridge.downloading
            spacing: 8

            ElaButton {
                theme: window.appTheme
                small: true
                primary: false
                text: "忽略此版本"
                onClicked: {
                    updateBridge.ignoreCurrentVersion()
                    updateSheet.close()
                }
            }
            ElaButton {
                theme: window.appTheme
                small: true
                primary: false
                text: "稍后提醒"
                onClicked: updateSheet.close()
            }
            ElaButton {
                theme: window.appTheme
                small: true
                primary: true
                Layout.fillWidth: true
                text: updateBridge.canAutoInstall ? "立即更新" : "前往下载页"
                onClicked: updateBridge.downloadAndInstall()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: updateBridge.downloading
            spacing: 10

            ElaButton {
                theme: window.appTheme
                primary: false
                Layout.fillWidth: true
                text: "取消下载"
                onClicked: updateBridge.cancelDownload()
            }
            ElaButton {
                theme: window.appTheme
                primary: false
                Layout.fillWidth: true
                text: "浏览器下载"
                onClicked: Qt.openUrlExternally(updateBridge.releasePageUrl)
            }
        }
    }

    // 全局轻提示：显示手动检查结果或安装启动结果
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 100 + window.bottomInset
        visible: window.updateToastText.length > 0
        z: 80
        radius: 20
        color: window.appTheme.dark ? "#2A3444" : "#1F2937"
        implicitWidth: Math.min(parent.width - 40, updateToastLabel.implicitWidth + 36)
        implicitHeight: updateToastLabel.implicitHeight + 18

        Text {
            id: updateToastLabel
            anchors.centerIn: parent
            width: parent.width - 24
            horizontalAlignment: Text.AlignHCenter
            text: window.updateToastText
            color: "#FFFFFF"
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }
    }
    Timer {
        id: updateToastTimer
        interval: 3800
        repeat: false
        onTriggered: window.updateToastText = ""
    }

    // 同意隐私政策前不实例化底部导航（含图标与文字渲染），与主界面一并延迟加载
    // 未激活时高度为 0：否则会占据 contentItem 底部空间，导致隐私弹窗与手柄全屏界面底部被截掉一条
    footer: Loader {
        active: settingsBridge.privacyAccepted && !window.gamepadVisible
        height: active ? 80 + window.bottomInset : 0
        width: parent ? parent.width : 0

        sourceComponent: Component {
            Item {
                anchors.fill: parent

                Rectangle {
                    id: navCard
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    anchors.bottomMargin: 12 + window.bottomInset
                    height: 62
                    radius: 31
                    color: window.appTheme.navBar
                    border.width: 1
                    border.color: window.appTheme.cardBorder

                    RowLayout {
                        id: navRow
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        anchors.topMargin: 5
                        anchors.bottomMargin: 5
                        spacing: 0

                        Repeater {
                            model: [
                                { icon: "chat", label: "通信" },
                                { icon: "pulse", label: "调试" },
                                { icon: "user", label: "设置" }
                            ]

                            delegate: Item {
                                id: navItem
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                readonly property bool active: window.currentPage === index

                                ColumnLayout {
                                    anchors.centerIn: parent
                                    spacing: 1

                                    Rectangle {
                                        Layout.alignment: Qt.AlignHCenter
                                        Layout.preferredWidth: 46
                                        Layout.preferredHeight: 28
                                        radius: 14
                                        color: navItem.active ? window.appTheme.primarySoft : "transparent"
                                        Behavior on color { ColorAnimation { duration: 120 } }

                                        AppIcon {
                                            anchors.centerIn: parent
                                            name: modelData.icon
                                            size: 18
                                            color: navItem.active ? window.appTheme.primary : window.appTheme.textCategory
                                            Behavior on color { ColorAnimation { duration: 120 } }
                                        }
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: modelData.label
                                        color: navItem.active ? window.appTheme.primary : window.appTheme.textSecondary
                                        font.pixelSize: 11
                                        font.weight: navItem.active ? Font.DemiBold : Font.Normal
                                        Behavior on color { ColorAnimation { duration: 120 } }
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: window.currentPage = index
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
