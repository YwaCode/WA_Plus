import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 通信页：顶部可折叠连接卡片 + 中间聊天式接收区（占满剩余高度）+ 底部输入栏
 * （发送 / 循环发送 / 间隔 / 追加换行）。
 */
Item {
    id: page
    property QtObject theme
    property bool appendNewLine: true

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        CommConfigPanel {
            theme: page.theme
            expanded: true
        }

        // ---------------- 接收区 ----------------
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 10
            Layout.bottomMargin: 10
            radius: page.theme.radiusLarge
            color: page.theme.cardBase
            border.width: 1
            border.color: page.theme.cardBorder

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        text: "接收数据"
                        color: page.theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }
                    Text {
                        Layout.fillWidth: true
                        text: commBridge.receivedBytes + " 字节"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    PillChip {
                        theme: page.theme
                        compact: true
                        text: commBridge.hexDisplay ? "HEX" : "字符"
                        selected: commBridge.hexDisplay
                        onClicked: commBridge.hexDisplay = !commBridge.hexDisplay
                    }
                    IconButton {
                        theme: page.theme
                        icon: "trash"
                        size: 32
                        onClicked: commBridge.clearReceive()
                    }
                }

                // 终端显示区：贴底自动滚动
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: page.theme.radius
                    color: page.theme.dark ? "#0B0F15" : "#F8FAFC"
                    border.width: 1
                    border.color: page.theme.fieldBorder
                    clip: true

                    Flickable {
                        id: receiveFlick
                        anchors.fill: parent
                        anchors.margins: 10
                        contentWidth: width
                        contentHeight: Math.max(receiveText.implicitHeight, height)
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true

                        Text {
                            id: receiveText
                            width: receiveFlick.width
                            text: commBridge.receiveText.length > 0
                                ? commBridge.receiveText
                                : "暂无接收数据\n连接设备后收到的内容会显示在这里"
                            color: commBridge.receiveText.length > 0
                                ? page.theme.textPrimary : page.theme.textCategory
                            font.pixelSize: 12
                            font.family: "monospace"
                            lineHeight: 1.25
                            wrapMode: Text.WrapAnywhere
                            textFormat: Text.PlainText
                        }

                        onContentHeightChanged: {
                            if (contentHeight > height)
                                contentY = contentHeight - height
                        }
                    }
                }
            }
        }

        // ---------------- 底部输入栏 ----------------
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.bottomMargin: 10
            radius: page.theme.radiusLarge
            color: page.theme.cardBase
            border.width: 1
            border.color: page.theme.cardBorder
            implicitHeight: composerColumn.implicitHeight + 20

            ColumnLayout {
                id: composerColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 10
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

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

                    // 圆形发送按钮
                    Rectangle {
                        Layout.preferredWidth: 46
                        Layout.preferredHeight: 46
                        radius: 23
                        readonly property bool ready: commBridge.connected && sendField.text.length > 0
                        color: ready
                            ? (sendMouse.pressed ? page.theme.primaryPress : page.theme.primary)
                            : page.theme.fieldBase
                        border.width: ready ? 0 : 1
                        border.color: page.theme.fieldBorder

                        Behavior on color { ColorAnimation { duration: 120 } }

                        AppIcon {
                            anchors.centerIn: parent
                            name: "send"
                            size: 20
                            color: parent.ready ? page.theme.primaryText : page.theme.textCategory
                        }

                        MouseArea {
                            id: sendMouse
                            anchors.fill: parent
                            enabled: parent.ready
                            onClicked: commBridge.sendText(sendField.text, page.appendNewLine)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    PillChip {
                        theme: page.theme
                        compact: true
                        text: commBridge.loopSending ? "停止循环" : "循环发送"
                        selected: commBridge.loopSending
                        accent: commBridge.loopSending
                        enabled: commBridge.connected && sendField.text.length > 0
                        onClicked: {
                            if (commBridge.loopSending)
                            {
                                commBridge.stopLoopSend()
                            }
                            else
                            {
                                var interval = parseInt(intervalInput.text) || 100
                                commBridge.startLoopSend(sendField.text, page.appendNewLine, interval)
                            }
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 64
                        Layout.preferredHeight: 30
                        radius: 15
                        color: page.theme.fieldBase
                        border.width: 1
                        border.color: intervalInput.activeFocus ? page.theme.primary : page.theme.fieldBorder

                        TextInput {
                            id: intervalInput
                            anchors.fill: parent
                            horizontalAlignment: TextInput.AlignHCenter
                            verticalAlignment: TextInput.AlignVCenter
                            font.pixelSize: 12
                            color: page.theme.textPrimary
                            selectionColor: page.theme.primary
                            selectedTextColor: page.theme.primaryText
                            text: commBridge.loopIntervalMs
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 10; top: 60000 }
                            onEditingFinished: commBridge.loopIntervalMs = parseInt(text) || 100
                        }
                    }

                    Text {
                        text: "ms"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }

                    Item { Layout.fillWidth: true }

                    PillChip {
                        theme: page.theme
                        compact: true
                        text: "追加换行"
                        selected: page.appendNewLine
                        onClicked: page.appendNewLine = !page.appendNewLine
                    }
                }
            }
        }
    }
}
