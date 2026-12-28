import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 设置页：品牌展示、深浅模式切换、关于信息与清空本地数据（Ela 卡片式布局，居中简洁）。
 */
Item {
    id: page
    property QtObject theme

    ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            width: Math.min(scroll.availableWidth, 560)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 14

            // 页面标题
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: 18
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                spacing: 4

                Text {
                    text: "设置"
                    color: page.theme.textPrimary
                    font.pixelSize: 22
                    font.weight: Font.Bold
                }
                Text {
                    text: "外观与本地数据"
                    color: page.theme.textSecondary
                    font.pixelSize: 13
                }
            }

            // ---------------- 品牌卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: brandColumn.implicitHeight + 36

                ColumnLayout {
                    id: brandColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    anchors.topMargin: 18
                    spacing: 10

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 76
                        Layout.preferredHeight: 76
                        radius: 18
                        clip: true
                        color: "#FFFFFF"

                        Image {
                            anchors.fill: parent
                            source: "qrc:/icons/WAjpg.jpg"
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 152
                            sourceSize.height: 152
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "WA+"
                        color: page.theme.textPrimary
                        font.pixelSize: 20
                        font.weight: Font.Bold
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "安卓端 · 版本 " + settingsBridge.appVersion
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }
                }
            }

            // ---------------- 外观卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: appearanceColumn.implicitHeight + 32

                ColumnLayout {
                    id: appearanceColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    Text {
                        text: "外观"
                        color: page.theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            Text {
                                text: "深色模式"
                                color: page.theme.textPrimary
                                font.pixelSize: 14
                            }
                            Text {
                                text: "配色跟随 Ela 浅色 / 深色主题"
                                color: page.theme.textSecondary
                                font.pixelSize: 12
                            }
                        }

                        ElaSwitch {
                            theme: page.theme
                            checked: settingsBridge.darkMode
                            onToggled: function(value) { settingsBridge.darkMode = value }
                        }
                    }
                }
            }

            // ---------------- 关于卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: aboutColumn.implicitHeight + 32

                ColumnLayout {
                    id: aboutColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 10

                    Text {
                        text: "关于"
                        color: page.theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: "运行平台"
                            color: page.theme.textSecondary
                            font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "Android · Qt 6.8.3"
                            color: page.theme.textPrimary
                            font.pixelSize: 13
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: page.theme.divider
                        opacity: 0.7
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: "版本"
                            color: page.theme.textSecondary
                            font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: settingsBridge.appVersion
                            color: page.theme.textPrimary
                            font.pixelSize: 13
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "与 Windows 端 WA+ 共用 TCP / UDP 通信协议、调试数据解析与命令格式，手机可直接连接桌面端服务端或下位机。"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
            }

            // ---------------- 本地数据卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: dataColumn.implicitHeight + 32

                ColumnLayout {
                    id: dataColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    Text {
                        text: "本地数据"
                        color: page.theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "清空主题偏好、调试控件配置与接收缓存；不会影响系统或其他应用的数据。"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    ElaButton {
                        Layout.fillWidth: true
                        theme: page.theme
                        primary: false
                        danger: true
                        text: "清空本地数据"
                        onClicked: clearOverlay.visible = true
                    }
                }
            }

            // 底部说明
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.bottomMargin: 28
                text: "WA+ Android · 图标与配色沿用 Windows 端资源（WA.ico / WAjpg.jpg）"
                color: page.theme.textSecondary
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
        }
    }

    // ---------------- 清空确认浮层 ----------------
    Item {
        id: clearOverlay
        anchors.fill: parent
        visible: false
        z: 20

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.45

            MouseArea {
                anchors.fill: parent
                onClicked: clearOverlay.visible = false
            }
        }

        Rectangle {
            width: Math.min(page.width - 48, 380)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            radius: 14
            color: page.theme.cardBase
            border.width: 1
            border.color: page.theme.cardBorder
            implicitHeight: confirmColumn.implicitHeight + 32

            ColumnLayout {
                id: confirmColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 12

                Text {
                    text: "清空本地数据"
                    color: page.theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.Bold
                }
                Text {
                    Layout.fillWidth: true
                    text: "将清空主题偏好、调试控件与接收缓存，操作不可撤销，确定继续？"
                    color: page.theme.textSecondary
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Item { Layout.fillWidth: true }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        text: "取消"
                        onClicked: clearOverlay.visible = false
                    }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        danger: true
                        text: "确定清空"
                        onClicked: {
                            settingsBridge.clearLocalData()
                            clearOverlay.visible = false
                        }
                    }
                }
            }
        }
    }
}
