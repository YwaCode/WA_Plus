import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 主窗口：全屏页面（SwipeView 支持左右滑动切换，顶部无标题栏）
 * + 底部悬浮胶囊导航（矢量图标 + 文字，选中项图标带主题色胶囊底）。
 */
ApplicationWindow {
    id: window
    visible: true
    width: 412
    height: 880
    minimumWidth: 360
    minimumHeight: 640
    title: "WA+"
    color: theme.windowBase

    // 当前页索引：SwipeView 滑动与底部导航点击双向同步
    property int currentPage: 0
    // Android 15+ 强制 edge-to-edge：按系统安全区给页面顶部 / 底部留白，避免内容压到状态栏和手势条
    readonly property int topInset: systemBridge.statusBarHeight
    readonly property int bottomInset: systemBridge.navigationBarHeight

    Theme { id: theme }

    SwipeView {
        id: swipeView
        anchors.fill: parent
        anchors.topMargin: window.topInset + 8
        interactive: true
        currentIndex: window.currentPage
        onCurrentIndexChanged: window.currentPage = currentIndex

        CommPage { theme: theme }
        DebugPage { theme: theme }
        SettingsPage { theme: theme }
    }

    footer: Item {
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
