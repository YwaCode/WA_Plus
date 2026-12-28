import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 调试页：通信协议（TCP 客户端 / TCP 服务端 / UDP / 蓝牙，与通信页共享同一连接）
 * + 数据解析（FireWater / KeyValue）+ 多通道波形（默认不绑定通道，可多选绑定接收数据通道）
 * + 按键 / 滑动条控件（按下指令、松开指令、按住持续发送间隔、本地回显均可自定义）。
 */
Item {
    id: page
    property QtObject theme

    // ---------------- 辅助函数 ----------------
    function channelListText() {
        if (debugBridge.channelNames.length === 0)
            return "等待数据帧…"
        var parts = []
        for (var i = 0; i < debugBridge.channelNames.length && i < 8; ++i)
            parts.push(debugBridge.channelNames[i])
        return parts.join(" · ")
    }

    function boundChannelText() {
        if (debugBridge.boundChannels.length === 0)
            return "未绑定通道：波形图默认不显示曲线，点击“选择通道”绑定接收到的数据通道"
        var parts = []
        for (var i = 0; i < debugBridge.boundChannels.length; ++i)
            parts.push(debugBridge.boundChannels[i])
        return "已绑定通道：" + parts.join(" · ")
    }

    function controlHint(data) {
        var text = ""
        if (data.type === "button")
        {
            text = "按下：" + (data.command.length > 0 ? data.command : "（空）")
                + "  ·  松开：" + (data.releaseCommand.length > 0 ? data.releaseCommand : "不发送")
            text += data.holdRepeat ? "  ·  按住持续 " + data.intervalMs + "ms" : "  ·  单次发送"
        }
        else
        {
            text = "命令：" + data.command
        }
        if (data.echoEnabled)
            text += "  ·  回显：" + data.echoChannel
        return text
    }

    function openEdit(data) {
        editOverlay.controlId = data.id
        editOverlay.controlType = data.type
        editOverlay.editTitle = data.title
        editOverlay.editCommand = data.command
        editOverlay.editReleaseCommand = data.releaseCommand ? data.releaseCommand : ""
        editOverlay.editHoldRepeat = data.holdRepeat !== undefined ? data.holdRepeat : true
        editOverlay.editAppendNewLine = data.appendNewLine
        editOverlay.editEchoEnabled = data.echoEnabled
        editOverlay.editEchoChannel = data.echoChannel
        editOverlay.editIntervalMs = data.intervalMs
        editOverlay.editMin = data.minValue
        editOverlay.editMax = data.maxValue
        editOverlay.editStep = data.step
        editOverlay.editDecimal = data.decimal
        editOverlay.errorText = ""
        editOverlay.visible = true
    }

    function applyEdit() {
        if (editOverlay.editTitle.trim().length === 0)
        {
            editOverlay.errorText = "名称不能为空"
            return
        }
        var fields = {
            title: editOverlay.editTitle.trim(),
            command: editOverlay.editCommand,
            appendNewLine: editOverlay.editAppendNewLine,
            echoEnabled: editOverlay.editEchoEnabled,
            echoChannel: editOverlay.editEchoChannel.trim(),
            intervalMs: editOverlay.editIntervalMs
        }
        if (editOverlay.controlType === "button")
        {
            fields.releaseCommand = editOverlay.editReleaseCommand
            fields.holdRepeat = editOverlay.editHoldRepeat
        }
        else
        {
            fields.min = editOverlay.editMin
            fields.max = editOverlay.editMax
            fields.step = editOverlay.editStep
            fields.decimal = editOverlay.editDecimal
        }
        debugBridge.updateControl(editOverlay.controlId, fields)
        editOverlay.visible = false
    }

    function openBindOverlay() {
        bindOverlay.visible = true
    }

    Component.onCompleted: {
        waveform.setChannelNames(debugBridge.channelNames)
        waveform.setBoundChannels(debugBridge.boundChannels)
    }

    Connections {
        target: debugBridge
        function onFrameValues(values) {
            waveform.appendFrame(values)
        }
        function onChannelNamesChanged() {
            waveform.setChannelNames(debugBridge.channelNames)
        }
        function onBoundChannelsChanged() {
            waveform.setBoundChannels(debugBridge.boundChannels)
        }
    }

    Connections {
        target: settingsBridge
        function onClearRequested() {
            waveform.clear()
        }
    }

    // ---------------- 主滚动内容 ----------------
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

            // 通信协议（与通信页共享同一条连接，支持 TCP / UDP / 蓝牙）
            CommConfigPanel { theme: page.theme }

            // ---------------- 数据解析卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: parseColumn.implicitHeight + 32

                ColumnLayout {
                    id: parseColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: "数据解析"
                            color: page.theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.Medium
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: debugBridge.format === "keyvalue" ? "键值对文本" : "FireWater 多通道"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                    }

                    // 数据格式切换（分段按钮）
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
                                    { key: "firewater", label: "FireWater" },
                                    { key: "keyvalue", label: "KeyValue" }
                                ]

                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    radius: page.theme.radius - 2
                                    color: debugBridge.format === modelData.key
                                        ? page.theme.primary
                                        : (formatMouse.containsMouse ? page.theme.hover : "transparent")

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: debugBridge.format === modelData.key
                                            ? page.theme.primaryText : page.theme.textPrimary
                                        font.pixelSize: 13
                                        font.weight: debugBridge.format === modelData.key ? Font.Medium : Font.Normal
                                    }

                                    MouseArea {
                                        id: formatMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: debugBridge.format = modelData.key
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: "通道"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                        Text {
                            Layout.fillWidth: true
                            text: page.channelListText()
                            color: page.theme.textPrimary
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }
            }

            // ---------------- 实时波形卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: waveColumn.implicitHeight + 32

                ColumnLayout {
                    id: waveColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: "实时波形"
                            color: page.theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.Medium
                        }
                        Item { Layout.fillWidth: true }
                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: "选择通道"
                            onClicked: page.openBindOverlay()
                        }
                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: "清空波形"
                            onClicked: {
                                debugBridge.resetEngine()
                                waveform.clear()
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 240
                        radius: page.theme.radius
                        color: page.theme.fieldBase
                        border.width: 1
                        border.color: page.theme.fieldBorder
                        clip: true

                        WaveformItem {
                            id: waveform
                            anchors.fill: parent
                            anchors.margins: 8
                            textColor: page.theme.textSecondary
                            gridColor: page.theme.divider
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: page.boundChannelText()
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
            }

            // ---------------- 调试控件卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: controlsColumn.implicitHeight + 32

                ColumnLayout {
                    id: controlsColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: "调试控件"
                            color: page.theme.textPrimary
                            font.pixelSize: 15
                            font.weight: Font.Medium
                        }
                        Item { Layout.fillWidth: true }
                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: "添加按键"
                            onClicked: debugBridge.addControl("button")
                        }
                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: "添加滑动条"
                            onClicked: debugBridge.addControl("slider")
                        }
                    }

                    Repeater {
                        model: debugBridge.controls

                        delegate: Rectangle {
                            id: controlCard
                            Layout.fillWidth: true
                            radius: 10
                            color: page.theme.fieldBase
                            border.width: 1
                            border.color: page.theme.fieldBorder
                            implicitHeight: cardColumn.implicitHeight + 24

                            property real sliderValue: 0

                            ColumnLayout {
                                id: cardColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 12
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.type === "slider"
                                            ? modelData.title + " · " + Math.round(controlCard.sliderValue)
                                            : modelData.title
                                        color: page.theme.textPrimary
                                        font.pixelSize: 14
                                        font.weight: Font.Medium
                                        elide: Text.ElideRight
                                    }
                                    ElaButton {
                                        theme: page.theme
                                        primary: false
                                        small: true
                                        text: "编辑"
                                        onClicked: page.openEdit(modelData)
                                    }
                                    ElaButton {
                                        theme: page.theme
                                        primary: false
                                        danger: true
                                        small: true
                                        text: "删除"
                                        onClicked: debugBridge.removeControl(modelData.id)
                                    }
                                }

                                // 按键：按下发送按下指令（可按住持续发送），松开停止并发送松开指令
                                ElaButton {
                                    visible: modelData.type === "button"
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 50
                                    theme: page.theme
                                    primary: true
                                    text: modelData.title
                                    onPressedChanged: {
                                        if (visible)
                                            debugBridge.buttonPressed(modelData.id, pressed)
                                    }
                                }

                                // 滑动条：拖动实时发送并回显数值
                                Slider {
                                    id: sliderControl
                                    visible: modelData.type === "slider"
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 100
                                    value: 0
                                    stepSize: 1
                                    snapMode: Slider.SnapAlways
                                    onValueChanged: controlCard.sliderValue = value
                                    onMoved: debugBridge.sliderChanged(modelData.id, value)
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: page.controlHint(modelData)
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: debugBridge.controls.length === 0
                        text: "还没有调试控件，点击上方按钮添加"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                        Layout.topMargin: 6
                        Layout.bottomMargin: 6
                    }
                }
            }

            // 底部留白
            Item { Layout.preferredHeight: 24 }
        }
    }

    // ---------------- 控件编辑浮层 ----------------
    Item {
        id: editOverlay
        anchors.fill: parent
        visible: false
        z: 20

        property string controlId: ""
        property string controlType: "button"
        property string editTitle: ""
        property string editCommand: ""
        property string editReleaseCommand: ""
        property bool editHoldRepeat: true
        property bool editAppendNewLine: true
        property bool editEchoEnabled: false
        property string editEchoChannel: ""
        property int editIntervalMs: 100
        property int editMin: 0
        property int editMax: 100
        property real editStep: 1
        property bool editDecimal: false
        property string errorText: ""

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.45

            MouseArea {
                anchors.fill: parent
                onClicked: editOverlay.visible = false
            }
        }

        Rectangle {
            width: Math.min(page.width - 40, 420)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            radius: 14
            color: page.theme.cardBase
            border.width: 1
            border.color: page.theme.cardBorder
            implicitHeight: editColumn.implicitHeight + 32
            clip: true

            ColumnLayout {
                id: editColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: editOverlay.controlType === "slider" ? "编辑滑动条" : "编辑按键"
                        color: page.theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        small: true
                        text: "关闭"
                        onClicked: editOverlay.visible = false
                    }
                }

                Text {
                    text: "控件名称"
                    color: page.theme.textSecondary
                    font.pixelSize: 12
                }
                ElaTextField {
                    Layout.fillWidth: true
                    theme: page.theme
                    text: editOverlay.editTitle
                    placeholderText: "控件上显示的名称"
                    onTextEdited: editOverlay.editTitle = text
                }

                Text {
                    Layout.fillWidth: true
                    text: editOverlay.controlType === "slider"
                        ? "取值命令（%1 或 % 代表实时数值，支持 \\n \\r \\t 转义）"
                        : "按下指令（支持 \\n \\r \\t 转义）"
                    color: page.theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                ElaTextField {
                    Layout.fillWidth: true
                    theme: page.theme
                    text: editOverlay.editCommand
                    placeholderText: editOverlay.controlType === "slider" ? "例如 S:%1" : "例如 1"
                    onTextEdited: editOverlay.editCommand = text
                }

                // 按键专属：松开指令 / 按住持续发送
                Text {
                    visible: editOverlay.controlType === "button"
                    Layout.fillWidth: true
                    text: "松开指令（松开按键时发送，留空则不发送）"
                    color: page.theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                ElaTextField {
                    visible: editOverlay.controlType === "button"
                    Layout.fillWidth: true
                    theme: page.theme
                    text: editOverlay.editReleaseCommand
                    placeholderText: "例如 0（留空则不发送）"
                    onTextEdited: editOverlay.editReleaseCommand = text
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: editOverlay.controlType === "button"

                    Text {
                        Layout.fillWidth: true
                        text: "按住时持续发送按下指令"
                        color: page.theme.textPrimary
                        font.pixelSize: 13
                    }
                    ElaSwitch {
                        theme: page.theme
                        checked: editOverlay.editHoldRepeat
                        onToggled: function(value) { editOverlay.editHoldRepeat = value }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: editOverlay.controlType === "button" && editOverlay.editHoldRepeat
                    spacing: 8

                    Text {
                        text: "持续发送间隔"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: page.theme
                        text: editOverlay.editIntervalMs
                        horizontalAlignment: TextInput.AlignHCenter
                        inputMethodHints: Qt.ImhDigitsOnly
                        validator: IntValidator { bottom: 10; top: 10000 }
                        onEditingFinished: editOverlay.editIntervalMs = parseInt(text) || 100
                    }
                    Text {
                        text: "ms"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: "发送时追加换行"
                        color: page.theme.textPrimary
                        font.pixelSize: 13
                    }
                    ElaSwitch {
                        theme: page.theme
                        checked: editOverlay.editAppendNewLine
                        onToggled: function(value) { editOverlay.editAppendNewLine = value }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: "本地回显（作为波形通道）"
                        color: page.theme.textPrimary
                        font.pixelSize: 13
                    }
                    ElaSwitch {
                        theme: page.theme
                        checked: editOverlay.editEchoEnabled
                        onToggled: function(value) { editOverlay.editEchoEnabled = value }
                    }
                }

                ElaTextField {
                    visible: editOverlay.editEchoEnabled
                    Layout.fillWidth: true
                    theme: page.theme
                    text: editOverlay.editEchoChannel
                    placeholderText: "回显通道名（留空自动命名）"
                    onTextEdited: editOverlay.editEchoChannel = text
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: editOverlay.controlType === "slider"
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text {
                            text: "最小值"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                        ElaTextField {
                            Layout.fillWidth: true
                            theme: page.theme
                            text: editOverlay.editMin
                            inputMethodHints: Qt.ImhDigitsOnly
                            onEditingFinished: editOverlay.editMin = parseInt(text) || 0
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text {
                            text: "最大值"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                        ElaTextField {
                            Layout.fillWidth: true
                            theme: page.theme
                            text: editOverlay.editMax
                            inputMethodHints: Qt.ImhDigitsOnly
                            onEditingFinished: editOverlay.editMax = parseInt(text) || 100
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Text {
                            text: "步长"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                        ElaTextField {
                            Layout.fillWidth: true
                            theme: page.theme
                            text: editOverlay.editStep
                            inputMethodHints: Qt.ImhFormattedNumbersOnly
                            onEditingFinished: {
                                var value = parseFloat(text)
                                editOverlay.editStep = value > 0 ? value : 1
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: editOverlay.controlType === "slider"

                    Text {
                        Layout.fillWidth: true
                        text: "浮点发送（保留两位小数）"
                        color: page.theme.textPrimary
                        font.pixelSize: 13
                    }
                    ElaSwitch {
                        theme: page.theme
                        checked: editOverlay.editDecimal
                        onToggled: function(value) { editOverlay.editDecimal = value }
                    }
                }

                Text {
                    visible: editOverlay.errorText.length > 0
                    Layout.fillWidth: true
                    text: editOverlay.errorText
                    color: page.theme.danger
                    font.pixelSize: 12
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Item { Layout.fillWidth: true }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        text: "取消"
                        onClicked: editOverlay.visible = false
                    }
                    ElaButton {
                        theme: page.theme
                        primary: true
                        text: "确定"
                        onClicked: page.applyEdit()
                    }
                }
            }
        }
    }

    // ---------------- 波形通道绑定浮层 ----------------
    Item {
        id: bindOverlay
        anchors.fill: parent
        visible: false
        z: 21

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.45

            MouseArea {
                anchors.fill: parent
                onClicked: bindOverlay.visible = false
            }
        }

        Rectangle {
            width: Math.min(page.width - 40, 420)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            radius: 14
            color: page.theme.cardBase
            border.width: 1
            border.color: page.theme.cardBorder
            implicitHeight: bindColumn.implicitHeight + 32
            clip: true

            ColumnLayout {
                id: bindColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: "选择波形通道"
                        color: page.theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        small: true
                        text: "全部取消"
                        enabled: debugBridge.boundChannels.length > 0
                        onClicked: debugBridge.clearBoundChannels()
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: "勾选要显示的通道（支持多选）；TCP / UDP / 蓝牙收到的数据通道会出现在这里，默认不绑定任何通道"
                    color: page.theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                // 通道列表（接收数据通道 + 本地回显通道）
                ScrollView {
                    id: channelScroll
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(channelColumn.implicitHeight, 260)
                    visible: debugBridge.channelNames.length > 0
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        id: channelColumn
                        width: channelScroll.availableWidth
                        spacing: 8

                        Repeater {
                            model: debugBridge.channelNames

                            delegate: RowLayout {
                                Layout.fillWidth: true
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: 8
                                    Layout.preferredHeight: 8
                                    radius: 4
                                    color: page.theme.primary
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData
                                    color: page.theme.textPrimary
                                    font.pixelSize: 14
                                    elide: Text.ElideRight
                                }
                                ElaSwitch {
                                    theme: page.theme
                                    checked: debugBridge.boundChannels.indexOf(modelData) >= 0
                                    onToggled: function(value) { debugBridge.toggleBoundChannel(modelData) }
                                }
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: debugBridge.channelNames.length === 0
                    text: "暂无可用通道：连接 TCP / UDP / 蓝牙并接收数据后会出现数据通道；调试控件开启本地回显后也会出现在这里"
                    color: page.theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true

                    Item { Layout.fillWidth: true }
                    ElaButton {
                        theme: page.theme
                        primary: true
                        text: "完成"
                        onClicked: bindOverlay.visible = false
                    }
                }
            }
        }
    }
}
