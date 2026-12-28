import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 安卓端主窗口：无顶部标题栏，页面区（SwipeView）+ 底部悬浮胶囊导航（通信 / 调试 / 设置）。
 * 支持左右滑动切换页面，与底部 Tab 状态双向同步；配色与圆角沿用 Ela 浅色 / 深色主题。
 */
ApplicationWindow {
    id: window
    visible: true
    width: 412
    height: 860
    minimumWidth: 360
    minimumHeight: 640
    title: "WA+"
    color: theme.windowBase

    Theme { id: theme }

    // 中间页面区：支持左右滑动切换
    SwipeView {
        id: swipeView
        anchors.fill: parent
        interactive: true
        currentIndex: tabBar.currentIndex
        // 滑动切换后同步底部 Tab 高亮
        onCurrentIndexChanged: tabBar.currentIndex = currentIndex

        CommPage { theme: theme }
        DebugPage { theme: theme }
        SettingsPage { theme: theme }
    }

    // 底部悬浮胶囊导航
    footer: Rectangle {
        height: 84
        color: theme.windowBase

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: theme.divider
            opacity: 0.55
        }

        TabBar {
            id: tabBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: 10
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            height: 56
            currentIndex: 0
            background: Rectangle {
                color: theme.cardBase
                radius: 28
                border.width: 1
                border.color: theme.cardBorder
            }

            TabButton {
                id: tabComm
                text: "通信"
                background: Rectangle {
                    anchors.fill: parent
                    anchors.margins: 4
                    radius: 24
                    color: tabComm.checked
                        ? Qt.rgba(theme.primary.r, theme.primary.g, theme.primary.b, theme.dark ? 0.22 : 0.12)
                        : (tabComm.down ? theme.press : "transparent")
                    Behavior on color { ColorAnimation { duration: 140 } }
                }
                contentItem: Item {
                    Text {
                        anchors.centerIn: parent
                        text: tabComm.text
                        font.pixelSize: 14
                        font.weight: tabComm.checked ? Font.Medium : Font.Normal
                        color: tabComm.checked ? theme.primary : theme.textSecondary
                        Behavior on color { ColorAnimation { duration: 140 } }
                    }
                }
            }

            TabButton {
                id: tabDebug
                text: "调试"
                background: Rectangle {
                    anchors.fill: parent
                    anchors.margins: 4
                    radius: 24
                    color: tabDebug.checked
                        ? Qt.rgba(theme.primary.r, theme.primary.g, theme.primary.b, theme.dark ? 0.22 : 0.12)
                        : (tabDebug.down ? theme.press : "transparent")
                    Behavior on color { ColorAnimation { duration: 140 } }
                }
                contentItem: Item {
                    Text {
                        anchors.centerIn: parent
                        text: tabDebug.text
                        font.pixelSize: 14
                        font.weight: tabDebug.checked ? Font.Medium : Font.Normal
                        color: tabDebug.checked ? theme.primary : theme.textSecondary
                        Behavior on color { ColorAnimation { duration: 140 } }
                    }
                }
            }

            TabButton {
                id: tabSettings
                text: "设置"
                background: Rectangle {
                    anchors.fill: parent
                    anchors.margins: 4
                    radius: 24
                    color: tabSettings.checked
                        ? Qt.rgba(theme.primary.r, theme.primary.g, theme.primary.b, theme.dark ? 0.22 : 0.12)
                        : (tabSettings.down ? theme.press : "transparent")
                    Behavior on color { ColorAnimation { duration: 140 } }
                }
                contentItem: Item {
                    Text {
                        anchors.centerIn: parent
                        text: tabSettings.text
                        font.pixelSize: 14
                        font.weight: tabSettings.checked ? Font.Medium : Font.Normal
                        color: tabSettings.checked ? theme.primary : theme.textSecondary
                        Behavior on color { ColorAnimation { duration: 140 } }
                    }
                }
            }
        }
    }
}
