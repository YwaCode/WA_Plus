import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 通信配置面板（通信页与调试页共用）：协议选择（TCP 客户端 / TCP 服务端 / UDP / 蓝牙）、
 * 连接参数、蓝牙设备搜索与连接、连接 / 断开按钮与状态显示。
 * 读写的都是共享的 commBridge —— 两个页面看到的是同一条连接，与桌面端行为一致。
 */
Rectangle {
    id: panel
    property QtObject theme

    Layout.fillWidth: true
    Layout.leftMargin: 16
    Layout.rightMargin: 16
    Layout.topMargin: 14
    radius: theme.radiusLarge
    color: theme.cardBase
    border.width: 1
    border.color: theme.cardBorder
    implicitHeight: bodyColumn.implicitHeight + 32

    ColumnLayout {
        id: bodyColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 16
        spacing: 12

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: "通信协议"
                color: panel.theme.textPrimary
                font.pixelSize: 15
                font.weight: Font.Medium
            }
            Item { Layout.fillWidth: true }
            Text {
                text: commBridge.protocol === "tcpServer" ? "服务端模式"
                    : commBridge.protocol === "udp" ? "UDP 模式"
                    : commBridge.protocol === "bluetooth" ? "蓝牙 SPP 模式" : "客户端模式"
                color: panel.theme.textSecondary
                font.pixelSize: 12
            }
        }

        // 协议切换（分段按钮）
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 42
            radius: panel.theme.radius
            color: panel.theme.fieldBase
            border.width: 1
            border.color: panel.theme.fieldBorder

            RowLayout {
                anchors.fill: parent
                anchors.margins: 3
                spacing: 3

                Repeater {
                    model: [
                        { key: "tcpClient", label: "TCP 客户端" },
                        { key: "tcpServer", label: "TCP 服务端" },
                        { key: "udp", label: "UDP" },
                        { key: "bluetooth", label: "蓝牙" }
                    ]

                    delegate: Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: panel.theme.radius - 2
                        color: commBridge.protocol === modelData.key
                            ? panel.theme.primary
                            : (protocolMouse.containsMouse ? panel.theme.hover : "transparent")

                        Text {
                            anchors.centerIn: parent
                            text: modelData.label
                            color: commBridge.protocol === modelData.key
                                ? panel.theme.primaryText : panel.theme.textPrimary
                            font.pixelSize: 12
                            font.weight: commBridge.protocol === modelData.key ? Font.Medium : Font.Normal
                        }

                        MouseArea {
                            id: protocolMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: {
                                if (commBridge.protocol !== modelData.key)
                                    commBridge.protocol = modelData.key
                            }
                        }
                    }
                }
            }
        }

        // ---------------- 网络协议参数（TCP / UDP） ----------------
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: commBridge.protocol !== "bluetooth"

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: panel.theme.primary
                }
                Text {
                    Layout.fillWidth: true
                    text: "本机 IP：" + commBridge.deviceIp
                    color: panel.theme.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
                ElaButton {
                    theme: panel.theme
                    primary: false
                    small: true
                    text: "刷新 IP"
                    onClicked: commBridge.refreshLocalIp()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        text: commBridge.protocol === "tcpServer" ? "监听地址"
                            : commBridge.protocol === "udp" ? "远程地址" : "服务端地址"
                        color: panel.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: panel.theme
                        text: commBridge.host
                        placeholderText: commBridge.protocol === "tcpServer"
                            ? "监听地址，默认本机 IP" : "例如 192.168.1.100"
                        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhUrlCharactersOnly
                        onEditingFinished: commBridge.host = text
                    }
                }

                ColumnLayout {
                    Layout.preferredWidth: 96
                    spacing: 4

                    Text {
                        text: commBridge.protocol === "tcpServer" ? "监听端口"
                            : commBridge.protocol === "udp" ? "远程端口" : "服务端端口"
                        color: panel.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: panel.theme
                        text: commBridge.port
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 0; top: 65535 }
                        onEditingFinished: commBridge.port = parseInt(text) || 0
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                visible: commBridge.protocol === "udp"

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        text: "本地端口"
                        color: panel.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: panel.theme
                        text: commBridge.localPort
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 1; top: 65535 }
                        onEditingFinished: commBridge.localPort = parseInt(text) || 1
                    }
                }
                Item { Layout.fillWidth: true }
            }
        }

        // ---------------- 蓝牙设备搜索与选择 ----------------
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: commBridge.protocol === "bluetooth"

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "当前蓝牙设备"
                        color: panel.theme.textSecondary
                        font.pixelSize: 12
                    }
                    Text {
                        Layout.fillWidth: true
                        text: commBridge.host.length > 0 ? commBridge.host : "尚未选择设备"
                        color: commBridge.host.length > 0 ? panel.theme.textPrimary : panel.theme.textSecondary
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                }
                ElaButton {
                    theme: panel.theme
                    primary: false
                    small: true
                    text: commBridge.bluetoothScanning ? "搜索中…" : "搜索设备"
                    enabled: !commBridge.bluetoothScanning
                    onClicked: commBridge.scanBluetoothDevices()
                }
            }

            // 设备列表：点击某一行即发起连接
            Rectangle {
                Layout.fillWidth: true
                visible: commBridge.bluetoothDevices.length > 0
                radius: panel.theme.radius
                color: panel.theme.fieldBase
                border.width: 1
                border.color: panel.theme.fieldBorder
                implicitHeight: deviceColumn.implicitHeight + 8

                ColumnLayout {
                    id: deviceColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 4
                    spacing: 4

                    Repeater {
                        model: commBridge.bluetoothDevices

                        delegate: Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 46
                            radius: 6
                            color: commBridge.host === modelData.address
                                ? Qt.rgba(panel.theme.primary.r, panel.theme.primary.g, panel.theme.primary.b, panel.theme.dark ? 0.22 : 0.10)
                                : (deviceMouse.containsMouse ? panel.theme.hover : "transparent")

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.name.length > 0 ? modelData.name : modelData.address
                                        color: panel.theme.textPrimary
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.address + (modelData.paired ? " · 已配对" : "")
                                        color: panel.theme.textSecondary
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }
                                Text {
                                    text: commBridge.host === modelData.address ? "重新连接" : "连接"
                                    color: panel.theme.primary
                                    font.pixelSize: 12
                                }
                            }

                            MouseArea {
                                id: deviceMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: commBridge.connectBluetoothDevice(modelData.address, modelData.name)
                            }
                        }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                visible: commBridge.bluetoothDevices.length === 0
                text: "点击“搜索设备”查找附近的经典蓝牙（SPP）设备；首次使用需允许“附近设备”权限"
                color: panel.theme.textSecondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }

        // 连接 / 断开主按钮
        ElaButton {
            Layout.fillWidth: true
            theme: panel.theme
            primary: true
            text: commBridge.connected
                ? (commBridge.protocol === "tcpServer" ? "停止监听"
                    : commBridge.protocol === "udp" ? "关闭 UDP"
                    : commBridge.protocol === "bluetooth" ? "断开蓝牙" : "断开连接")
                : (commBridge.protocol === "tcpServer" ? "启动监听"
                    : commBridge.protocol === "udp" ? "打开 UDP"
                    : commBridge.protocol === "bluetooth" ? "连接蓝牙" : "连接")
            onClicked: {
                if (commBridge.connected)
                    commBridge.disconnectDevice()
                else
                    commBridge.connectDevice()
            }
        }

        // 状态行
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                Layout.preferredWidth: 9
                Layout.preferredHeight: 9
                radius: 4.5
                color: commBridge.connected ? panel.theme.success : panel.theme.textSecondary
            }
            Text {
                Layout.fillWidth: true
                text: commBridge.stateText
                color: panel.theme.textSecondary
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            Text {
                visible: commBridge.protocol === "tcpServer"
                text: "客户端 " + commBridge.clientCount
                color: panel.theme.textSecondary
                font.pixelSize: 12
            }
        }
    }
}
