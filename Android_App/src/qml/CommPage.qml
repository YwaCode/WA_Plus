import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 通信页（首期 MVP）：TCP 客户端 / TCP 服务端 / UDP 的连接配置与收发面板。
 * 数据收发、HEX 显示、循环发送均通过 commBridge 走共享业务层，协议与 Windows 端完全一致。
 */
Item {
    id: page
    property QtObject theme

    // 本地发送选项：是否自动追加 \r\n
    property bool appendNewLine: true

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

            // ---------------- 页面标题 ----------------
            ColumnLayout {
                Layout.fillWidth: true
                Layout.topMargin: 18
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                spacing: 4

                Text {
                    text: "通信助手"
                    color: page.theme.textPrimary
                    font.pixelSize: 22
                    font.weight: Font.Bold
                }
                Text {
                    text: "TCP 客户端 / TCP 服务端 / UDP 收发调试"
                    color: page.theme.textSecondary
                    font.pixelSize: 13
                }
            }

            // ---------------- 连接配置卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: configColumn.implicitHeight + 32

                ColumnLayout {
                    id: configColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: "连接配置"
                            color: page.theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.Medium
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: commBridge.protocol === "tcpServer" ? "服务端模式"
                                : commBridge.protocol === "udp" ? "UDP 模式" : "客户端模式"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                    }

                    // 协议切换（Ela 分段按钮风格）
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 42
                        radius: page.theme.radius
                        color: page.theme.fieldBase
                        border.width: 1
                        border.color: page.theme.fieldBorder

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 3
                            spacing: 3

                            Repeater {
                                model: [
                                    { key: "tcpClient", label: "TCP 客户端" },
                                    { key: "tcpServer", label: "TCP 服务端" },
                                    { key: "udp", label: "UDP" }
                                ]

                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    radius: page.theme.radius - 2
                                    color: commBridge.protocol === modelData.key
                                        ? page.theme.primary
                                        : (protocolMouse.containsMouse ? page.theme.hover : "transparent")

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: commBridge.protocol === modelData.key
                                            ? page.theme.primaryText : page.theme.textPrimary
                                        font.pixelSize: 13
                                        font.weight: commBridge.protocol === modelData.key ? Font.Medium : Font.Normal
                                    }

                                    MouseArea {
                                        id: protocolMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: commBridge.protocol = modelData.key
                                    }
                                }
                            }
                        }
                    }

                    // 本机 IP 信息（默认取当前设备 IP，换网后可手动刷新）
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Rectangle {
                            Layout.preferredWidth: 8
                            Layout.preferredHeight: 8
                            radius: 4
                            color: page.theme.primary
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "本机 IP：" + commBridge.deviceIp
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: "刷新 IP"
                            onClicked: commBridge.refreshLocalIp()
                        }
                    }

                    // 地址 / 端口
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                Text {
                                    text: commBridge.protocol === "tcpServer" ? "监听地址"
                                        : commBridge.protocol === "udp" ? "远程地址" : "服务端地址"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                }
                                ElaTextField {
                                    Layout.fillWidth: true
                                    theme: page.theme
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
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                }
                                ElaTextField {
                                    Layout.fillWidth: true
                                    theme: page.theme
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
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                }
                                ElaTextField {
                                    Layout.fillWidth: true
                                    theme: page.theme
                                    text: commBridge.localPort
                                    inputMethodHints: Qt.ImhDigitsOnly
                                    validator: IntValidator { bottom: 1; top: 65535 }
                                    onEditingFinished: commBridge.localPort = parseInt(text) || 1
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }

                    // 连接 / 断开主按钮
                    ElaButton {
                        Layout.fillWidth: true
                        theme: page.theme
                        primary: true
                        text: commBridge.connected
                            ? (commBridge.protocol === "tcpServer" ? "停止监听"
                                : commBridge.protocol === "udp" ? "关闭 UDP" : "断开连接")
                            : (commBridge.protocol === "tcpServer" ? "启动监听"
                                : commBridge.protocol === "udp" ? "打开 UDP" : "连接")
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
                            color: commBridge.connected ? page.theme.success : page.theme.textSecondary
                        }
                        Text {
                            Layout.fillWidth: true
                            text: commBridge.stateText
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        Text {
                            visible: commBridge.protocol === "tcpServer"
                            text: "客户端 " + commBridge.clientCount
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                    }
                }
            }

            // ---------------- 数据收发卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: ioColumn.implicitHeight + 32

                ColumnLayout {
                    id: ioColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: "接收区"
                            color: page.theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.Medium
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "已接收 " + commBridge.receivedBytes + " 字节"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: commBridge.hexDisplay ? "HEX 显示" : "字符显示"
                            onClicked: commBridge.hexDisplay = !commBridge.hexDisplay
                        }
                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: "清空"
                            onClicked: commBridge.clearReceive()
                        }
                    }

                    // 接收显示区（HEX 每行 16 字节 / 字符显示，自动滚动到底部）
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 240
                        Layout.minimumHeight: 160
                        radius: page.theme.radius
                        color: page.theme.fieldBase
                        border.width: 1
                        border.color: page.theme.fieldBorder
                        clip: true

                        Flickable {
                            id: receiveFlick
                            anchors.fill: parent
                            anchors.margins: 10
                            contentWidth: width
                            contentHeight: receiveText.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                            clip: true

                            Text {
                                id: receiveText
                                width: receiveFlick.width
                                text: commBridge.receiveText.length > 0 ? commBridge.receiveText : "暂无接收数据"
                                color: commBridge.receiveText.length > 0
                                    ? page.theme.textPrimary : page.theme.textSecondary
                                font.pixelSize: 12
                                font.family: "monospace"
                                wrapMode: Text.WrapAnywhere
                                textFormat: Text.PlainText
                            }

                            onContentHeightChanged: {
                                if (contentHeight > height)
                                    contentY = contentHeight - height
                            }
                        }
                    }

                    // 发送输入
                    ElaTextField {
                        id: sendField
                        Layout.fillWidth: true
                        theme: page.theme
                        placeholderText: commBridge.connected ? "输入要发送的文本…" : "连接后可发送"
                        onAccepted: {
                            if (commBridge.connected && text.length > 0)
                                commBridge.sendText(text, page.appendNewLine)
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        ElaButton {
                            theme: page.theme
                            primary: true
                            enabled: commBridge.connected && sendField.text.length > 0
                            text: "发送"
                            onClicked: commBridge.sendText(sendField.text, page.appendNewLine)
                        }

                        ElaButton {
                            theme: page.theme
                            primary: false
                            enabled: commBridge.connected && sendField.text.length > 0
                            text: commBridge.loopSending ? "停止循环" : "循环发送"
                            onClicked: {
                                if (commBridge.loopSending)
                                {
                                    commBridge.stopLoopSend()
                                }
                                else
                                {
                                    var interval = intervalField.text.length > 0 ? parseInt(intervalField.text) : 100
                                    commBridge.startLoopSend(sendField.text, page.appendNewLine, interval)
                                }
                            }
                        }

                        ElaTextField {
                            id: intervalField
                            Layout.preferredWidth: 76
                            theme: page.theme
                            text: commBridge.loopIntervalMs
                            horizontalAlignment: TextInput.AlignHCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 10; top: 60000 }
                            onEditingFinished: commBridge.loopIntervalMs = parseInt(text) || 100
                        }

                        Text {
                            text: "ms"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: "发送时追加 \\r\\n"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                        ElaSwitch {
                            theme: page.theme
                            checked: page.appendNewLine
                            onToggled: function(value) { page.appendNewLine = value }
                        }
                        Item { Layout.fillWidth: true }
                    }
                }
            }

            // 底部留白
            Item { Layout.preferredHeight: 24 }
        }
    }
}
