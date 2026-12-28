import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 通信页：连接配置（TCP 客户端 / TCP 服务端 / UDP / 蓝牙，与调试页共用同一连接）
 * + 收发面板（文本 / HEX 显示、发送、循环发送）。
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

            // 连接配置卡片（通信页与调试页共用）
            CommConfigPanel { theme: page.theme }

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
