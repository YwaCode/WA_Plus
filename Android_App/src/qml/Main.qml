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
    color: theme.windowBase

    // 当前页索引：SwipeView 滑动与底部导航点击双向同步
    property int currentPage: 0
    // 手柄全屏横屏界面是否显示
    property bool gamepadVisible: false
    // Android 15+ 强制 edge-to-edge：按系统安全区给页面顶部 / 底部留白，避免内容压到状态栏和手势条
    readonly property int topInset: systemBridge.statusBarHeight
    readonly property int bottomInset: systemBridge.navigationBarHeight

    Theme { id: theme }

    function openGamepad() {
        window.gamepadVisible = true
        systemBridge.enterGamepadMode()
    }

    function closeGamepad() {
        // 退出手柄前先释放仍按住的轮盘 / 技能，避免全屏关闭后后台继续定时发送
        debugBridge.releaseAllInputs()
        window.gamepadVisible = false
        systemBridge.exitGamepadMode()
    }

    SwipeView {
        id: swipeView
        anchors.fill: parent
        anchors.topMargin: window.topInset + 8
        interactive: !window.gamepadVisible
        currentIndex: window.currentPage
        onCurrentIndexChanged: window.currentPage = currentIndex

        CommPage { theme: theme }
        DebugPage {
            theme: theme
            onRequestGamepad: window.openGamepad()
        }
        SettingsPage { theme: theme }
    }

    // 全屏横屏手柄 HUD：盖住 SwipeView，配合 footer 隐藏占满整个窗口
    GamepadPad {
        id: gamepadScreen
        anchors.fill: parent
        z: 50
        theme: theme
        fullscreenMode: true
        visible: window.gamepadVisible
        enabled: window.gamepadVisible
        focus: window.gamepadVisible
        onRequestExit: window.closeGamepad()

        Keys.onReleased: function(event) {
            if (event.key === Qt.Key_Back)
            {
                event.accepted = true
                window.closeGamepad()
            }
        }
    }

    // 首次启动隐私政策明示弹窗：未同意前覆盖整个界面，不进入任何功能
    PrivacyDialog {
        id: privacyDialog
        anchors.fill: parent
        theme: theme
    }

    footer: Item {
        visible: !window.gamepadVisible && settingsBridge.privacyAccepted
        height: 80 + window.bottomInset
        width: parent ? parent.width : 0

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
            color: theme.navBar
            border.width: 1
            border.color: theme.cardBorder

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
                                color: navItem.active ? theme.primarySoft : "transparent"
                                Behavior on color { ColorAnimation { duration: 120 } }

                                AppIcon {
                                    anchors.centerIn: parent
                                    name: modelData.icon
                                    size: 18
                                    color: navItem.active ? theme.primary : theme.textCategory
                                    Behavior on color { ColorAnimation { duration: 120 } }
                                }
                            }

                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: modelData.label
                                color: navItem.active ? theme.primary : theme.textSecondary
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
