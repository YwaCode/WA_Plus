import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 安卓端主窗口：顶部标题栏（Logo + 连接状态）+ 中部页面栈 + 底部 Tab 导航。
 * 布局针对手机竖屏优化，配色与圆角沿用 Ela 浅色 / 深色主题。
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

    header: Rectangle {
        height: 56
        color: theme.windowBase

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: theme.divider
            opacity: 0.6
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 10

            Rectangle {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                radius: 9
                clip: true
                color: "#FFFFFF"
                Image {
                    anchors.fill: parent
                    source: "qrc:/icons/WAjpg.jpg"
                    fillMode: Image.PreserveAspectCrop
                    sourceSize.width: 68
                    sourceSize.height: 68
                }
            }

            Text {
                text: "WA+"
                color: theme.textPrimary
                font.pixelSize: 20
                font.weight: Font.Bold
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                Layout.preferredHeight: 28
                radius: 14
                Layout.preferredWidth: badgeRow.implicitWidth + 20
                color: theme.fieldBase
                border.width: 1
                border.color: theme.cardBorder

                RowLayout {
                    id: badgeRow
                    anchors.centerIn: parent
                    spacing: 6
                    Rectangle {
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: commBridge.connected ? theme.success : theme.textSecondary
                    }
                    Text {
                        text: commBridge.connected ? "已连接" : "未连接"
                        color: commBridge.connected ? theme.textPrimary : theme.textSecondary
                        font.pixelSize: 12
                    }
                }
            }
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabBar.currentIndex

        CommPage { theme: theme }
        DebugPage { theme: theme }
        SettingsPage { theme: theme }
    }

    footer: Rectangle {
        height: 64
        color: theme.windowBase

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: theme.divider
        }

        TabBar {
            id: tabBar
            anchors.fill: parent
            currentIndex: 0
            background: Rectangle { color: "transparent" }

            TabButton {
                id: tabComm
                text: "通信"
                background: Rectangle { color: "transparent" }
                contentItem: Item {
                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 2
                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 3
                            radius: 1.5
                            color: tabComm.checked ? theme.primary : "transparent"
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: tabComm.text
                            color: tabComm.checked ? theme.primary : theme.textSecondary
                            font.pixelSize: 13
                            font.weight: tabComm.checked ? Font.Medium : Font.Normal
                        }
                    }
                }
            }

            TabButton {
                id: tabDebug
                text: "调试"
                background: Rectangle { color: "transparent" }
                contentItem: Item {
                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 2
                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 3
                            radius: 1.5
                            color: tabDebug.checked ? theme.primary : "transparent"
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: tabDebug.text
                            color: tabDebug.checked ? theme.primary : theme.textSecondary
                            font.pixelSize: 13
                            font.weight: tabDebug.checked ? Font.Medium : Font.Normal
                        }
                    }
                }
            }

            TabButton {
                id: tabSettings
                text: "设置"
                background: Rectangle { color: "transparent" }
                contentItem: Item {
                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 2
                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 3
                            radius: 1.5
                            color: tabSettings.checked ? theme.primary : "transparent"
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: tabSettings.text
                            color: tabSettings.checked ? theme.primary : theme.textSecondary
                            font.pixelSize: 13
                            font.weight: tabSettings.checked ? Font.Medium : Font.Normal
                        }
                    }
                }
            }
        }
    }
}
