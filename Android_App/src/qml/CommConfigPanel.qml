import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 通信配置卡片（通信页与调试页共用）：
 * - 顶部协议胶囊：TCP 客户端 / TCP 服务端 / UDP / 蓝牙；
 * - 状态行 + “参数”展开按钮 + 连接 / 断开主按钮；
 * - 展开后显示连接参数（本机 IP / 地址端口 / 蓝牙设备列表）。
 * 读写的都是共享的 commBridge —— 两个页面看到的是同一条连接。
 */
Rectangle {
    id: panel
    property QtObject theme
    property bool expanded: false

    // 输入框内容立即写回桥接层：避免移动端按钮不抢占焦点导致 editingFinished 未触发
    function commitFields() {
        if (commBridge.protocol !== "bluetooth")
            commBridge.host = hostField.text
        var p = parseInt(portField.text)
        if (!isNaN(p))
            commBridge.port = p
        if (commBridge.protocol === "udp") {
            var lp = parseInt(localPortField.text)
            if (!isNaN(lp) && lp > 0)
                commBridge.localPort = lp
        }
    }

    Layout.fillWidth: true
    Layout.leftMargin: 12
    Layout.rightMargin: 12
    Layout.topMargin: 10
    radius: theme.radiusLarge
    color: theme.cardBase
    border.width: 1
    border.color: theme.cardBorder
    implicitHeight: bodyColumn.implicitHeight + 24

    ColumnLayout {
        id: bodyColumn
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 10

        // 协议切换（胶囊）
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Repeater {
                model: [
                    { key: "tcpClient", label: "TCP 客户端" },
                    { key: "tcpServer", label: "TCP 服务端" },
                    { key: "udp", label: "UDP" },
                    { key: "bluetooth", label: "蓝牙" }
                ]

                delegate: PillChip {
                    Layout.fillWidth: true
                    theme: panel.theme
                    compact: true
                    text: modelData.label
                    selected: commBridge.protocol === modelData.key
                    accent: true
                    onClicked: {
                        if (commBridge.protocol !== modelData.key) {
                            panel.commitFields()
                            commBridge.protocol = modelData.key
                        }
                    }
                }
            }
        }

        // 状态行 + 参数开关 + 连接按钮
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                Layout.preferredWidth: 8
                Layout.preferredHeight: 8
                radius: 4
                color: commBridge.canSend ? panel.theme.success
                    : (commBridge.connected ? "#F59E0B" : panel.theme.textCategory)
            }
            Text {
                Layout.fillWidth: true
                text: commBridge.stateText
                color: panel.theme.textSecondary
                font.pixelSize: 12
                elide: Text.ElideRight
            }
            PillChip {
                theme: panel.theme
                compact: true
                text: panel.expanded ? "收起" : "参数"
                selected: panel.expanded
                onClicked: {
                    panel.commitFields()
                    panel.expanded = !panel.expanded
                }
            }
            ElaButton {
                theme: panel.theme
                primary: true
                small: true
                text: commBridge.connected
                    ? (commBridge.protocol === "tcpServer" ? "停止监听"
                        : commBridge.protocol === "udp" ? "关闭 UDP"
                        : commBridge.protocol === "bluetooth" ? "断开蓝牙" : "断开")
                    : (commBridge.protocol === "tcpServer" ? "启动监听"
                        : commBridge.protocol === "udp" ? "打开 UDP"
                        : commBridge.protocol === "bluetooth" ? "连接蓝牙" : "连接")
                onClicked: {
                    panel.commitFields()
                    if (commBridge.connected)
                        commBridge.disconnectDevice()
                    else
                        commBridge.connectDevice()
                }
            }
        }

        // ---------------- 连接参数（展开区域） ----------------
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 10
            visible: panel.expanded

            // 网络协议参数（TCP / UDP）
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 10
                visible: commBridge.protocol !== "bluetooth"

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: "本机 IP  " + commBridge.deviceIp
                        color: panel.theme.textSecondary
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    PillChip {
                        theme: panel.theme
                        compact: true
                        text: "刷新"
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
                            id: hostField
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
                        Layout.preferredWidth: 100
                        spacing: 4

                        Text {
                            text: commBridge.protocol === "tcpServer" ? "监听端口"
                                : commBridge.protocol === "udp" ? "远程端口" : "服务端端口"
                            color: panel.theme.textSecondary
                            font.pixelSize: 12
                        }
                        ElaTextField {
                            id: portField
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
                            id: localPortField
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

            // 蓝牙设备搜索与选择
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
                            text: "当前设备"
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

                // 手动输入蓝牙地址连接（用于搜索不到的 SPP 模块或指定地址重连）
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ElaTextField {
                        id: manualBtField
                        Layout.fillWidth: true
                        theme: panel.theme
                        placeholderText: "手动输入 MAC，如 00:11:22:33:44:55"
                        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhUppercaseOnly
                    }
                    ElaButton {
                        theme: panel.theme
                        primary: false
                        small: true
                        text: "地址连接"
                        onClicked: {
                            var addr = manualBtField.text.trim()
                            if (addr.length > 0)
                                commBridge.connectBluetoothDevice(addr, "")
                        }
                    }
                }

                // 设备列表（限高可滚动）
                Rectangle {
                    Layout.fillWidth: true
                    visible: commBridge.bluetoothDevices.length > 0
                    radius: panel.theme.radius
                    color: panel.theme.fieldBase
                    border.width: 1
                    border.color: panel.theme.fieldBorder
                    implicitHeight: Math.min(commBridge.bluetoothDevices.length * 50 + 8, 156)

                    ListView {
                        id: deviceList
                        anchors.fill: parent
                        anchors.margins: 4
                        clip: true
                        spacing: 4
                        model: commBridge.bluetoothDevices
                        boundsBehavior: Flickable.StopAtBounds

                        delegate: Rectangle {
                            width: deviceList.width
                            height: 46
                            radius: 8
                            color: commBridge.host === modelData.address
                                ? panel.theme.primarySoft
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
                                    font.weight: Font.Medium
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

                Text {
                    Layout.fillWidth: true
                    visible: commBridge.bluetoothDevices.length === 0
                    text: "点击“搜索设备”查找附近的经典蓝牙（SPP）设备；首次使用需允许“附近设备”权限"
                    color: panel.theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
