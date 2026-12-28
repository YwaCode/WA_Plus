import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 调试页（现代移动端布局）：
 * 顶部可折叠连接卡片 → 三段子页签（波形 / 控件 / 解析）→ 各子页占满剩余高度。
 * - 波形：通道胶囊横向滚动、点选即绑定 / 取消（默认不绑定），波形占满主要区域；
 * - 控件：卡片式按键 / 滑动条 + 右下角悬浮 + 按钮打开底部抽屉添加；编辑也在底部抽屉完成；
 * - 解析：FireWater / KeyValue 切换 + 实时通道数值列表。
 */
Item {
    id: page
    property QtObject theme
    property int debugTab: 0
    property var lastFrame: []

    // ---------------- 辅助函数 ----------------
    function boundChannelText() {
        if (debugBridge.boundChannels.length === 0)
            return "未绑定通道：点击上方通道胶囊即可绑定，波形默认不显示任何曲线"
        var parts = []
        for (var i = 0; i < debugBridge.boundChannels.length; ++i)
            parts.push(debugBridge.boundChannels[i])
        return "已绑定 " + debugBridge.boundChannels.length + " 个通道：" + parts.join(" · ")
    }

    function controlHint(data) {
        var text = ""
        if (data.type === "button")
        {
            text = "按下 " + (data.command.length > 0 ? data.command : "（空）")
                + " · 松开 " + (data.releaseCommand.length > 0 ? data.releaseCommand : "不发送")
            text += data.holdRepeat ? " · 按住每 " + data.intervalMs + "ms 重发" : " · 单次发送"
        }
        else
        {
            text = "取值命令 " + data.command
        }
        if (data.echoEnabled)
            text += " · 回显 " + data.echoChannel
        return text
    }

    function formatValue(v) {
        if (v === undefined || v === null)
            return "--"
        var n = Number(v)
        if (!isFinite(n))
            return String(v)
        return Math.abs(n - Math.round(n)) < 1e-9 ? String(Math.round(n)) : n.toFixed(2)
    }

    function openEdit(data) {
        editSheet.controlId = data.id
        editSheet.controlType = data.type
        editSheet.title = data.type === "slider" ? "编辑滑动条" : "编辑按键"
        editSheet.editTitle = data.title
        editSheet.editCommand = data.command
        editSheet.editReleaseCommand = data.releaseCommand ? data.releaseCommand : ""
        editSheet.editHoldRepeat = data.holdRepeat !== undefined ? data.holdRepeat : true
        editSheet.editAppendNewLine = data.appendNewLine
        editSheet.editEchoEnabled = data.echoEnabled
        editSheet.editEchoChannel = data.echoChannel
        editSheet.editIntervalMs = data.intervalMs
        editSheet.editMin = data.minValue
        editSheet.editMax = data.maxValue
        editSheet.editStep = data.step
        editSheet.editDecimal = data.decimal
        editSheet.errorText = ""
        editSheet.open()
    }

    function applyEdit() {
        if (editSheet.editTitle.trim().length === 0)
        {
            editSheet.errorText = "控件名称不能为空"
            return
        }
        var fields = {
            title: editSheet.editTitle.trim(),
            command: editSheet.editCommand,
            appendNewLine: editSheet.editAppendNewLine,
            echoEnabled: editSheet.editEchoEnabled,
            echoChannel: editSheet.editEchoChannel.trim(),
            intervalMs: editSheet.editIntervalMs
        }
        if (editSheet.controlType === "button")
        {
            fields.releaseCommand = editSheet.editReleaseCommand
            fields.holdRepeat = editSheet.editHoldRepeat
        }
        else
        {
            fields.min = editSheet.editMin
            fields.max = editSheet.editMax
            fields.step = editSheet.editStep
            fields.decimal = editSheet.editDecimal
        }
        debugBridge.updateControl(editSheet.controlId, fields)
        editSheet.close()
    }

    // ---------------- 手柄面板：轮盘 / 技能按钮编辑 ----------------
    function openJoystickEdit() {
        var cfg = debugBridge.joystick
        joystickSheet.editCommand = cfg.command !== undefined ? cfg.command : "%1,%2"
        joystickSheet.editReleaseCommand = cfg.releaseCommand !== undefined ? cfg.releaseCommand : "0"
        joystickSheet.editAppendNewLine = cfg.appendNewLine !== false
        joystickSheet.editIntervalMs = cfg.intervalMs !== undefined ? cfg.intervalMs : 60
        joystickSheet.open()
    }

    function applyJoystickEdit() {
        debugBridge.updateJoystick({
            command: joystickSheet.editCommand,
            releaseCommand: joystickSheet.editReleaseCommand,
            appendNewLine: joystickSheet.editAppendNewLine,
            intervalMs: joystickSheet.editIntervalMs
        })
        joystickSheet.close()
    }

    function openPadEdit(data) {
        padEditSheet.buttonId = data.id
        padEditSheet.editTitle = data.title
        padEditSheet.editCommand = data.command
        padEditSheet.editReleaseCommand = data.releaseCommand ? data.releaseCommand : ""
        padEditSheet.editHoldRepeat = data.holdRepeat !== undefined ? data.holdRepeat : true
        padEditSheet.editAppendNewLine = data.appendNewLine
        padEditSheet.editIntervalMs = data.intervalMs
        padEditSheet.errorText = ""
        padEditSheet.open()
    }

    function applyPadEdit() {
        if (padEditSheet.editTitle.trim().length === 0)
        {
            padEditSheet.errorText = "技能名称不能为空"
            return
        }
        debugBridge.updatePadButton(padEditSheet.buttonId, {
            title: padEditSheet.editTitle.trim(),
            command: padEditSheet.editCommand,
            releaseCommand: padEditSheet.editReleaseCommand,
            holdRepeat: padEditSheet.editHoldRepeat,
            appendNewLine: padEditSheet.editAppendNewLine,
            intervalMs: padEditSheet.editIntervalMs
        })
        padEditSheet.close()
    }

    Component.onCompleted: {
        waveform.setChannelNames(debugBridge.channelNames)
        waveform.setBoundChannels(debugBridge.boundChannels)
    }

    Connections {
        target: debugBridge
        function onFrameValues(values) {
            page.lastFrame = values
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
            page.lastFrame = []
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        CommConfigPanel {
            theme: page.theme
            expanded: false
        }

        // ---------------- 子页签（波形 / 控件 / 解析） ----------------
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            Layout.topMargin: 10
            implicitHeight: 42
            radius: 21
            color: page.theme.fieldBase
            border.width: 1
            border.color: page.theme.fieldBorder

            RowLayout {
                anchors.fill: parent
                anchors.margins: 3
                spacing: 3

                Repeater {
                    model: [
                        { key: 0, label: "波形" },
                        { key: 1, label: "控件" },
                        { key: 2, label: "手柄" },
                        { key: 3, label: "解析" }
                    ]

                    delegate: Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 18
                        color: page.debugTab === modelData.key ? page.theme.cardBase : "transparent"

                        Text {
                            anchors.centerIn: parent
                            text: modelData.label
                            color: page.debugTab === modelData.key ? page.theme.primary : page.theme.textSecondary
                            font.pixelSize: 13
                            font.weight: page.debugTab === modelData.key ? Font.DemiBold : Font.Normal
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: page.debugTab = modelData.key
                        }
                    }
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: page.debugTab

            // ---------------- 0. 波形 ----------------
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: 10
                    anchors.bottomMargin: 10
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: "通道绑定"
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                        Item { Layout.fillWidth: true }
                        PillChip {
                            theme: page.theme
                            compact: true
                            text: "清空波形"
                            onClicked: {
                                debugBridge.resetEngine()
                                waveform.clear()
                            }
                        }
                    }

                    // 通道胶囊：横向滑动，点选即绑定 / 取消
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Flickable {
                            id: channelFlick
                            Layout.fillWidth: true
                            Layout.preferredHeight: 32
                            clip: true
                            contentWidth: channelChips.width
                            contentHeight: height
                            boundsBehavior: Flickable.StopAtBounds
                            interactive: contentWidth > width
                            flickableDirection: Flickable.HorizontalFlick

                            Row {
                                id: channelChips
                                height: 32
                                spacing: 6

                                Repeater {
                                    model: debugBridge.channelNames

                                    delegate: PillChip {
                                        theme: page.theme
                                        compact: true
                                        text: modelData
                                        selected: debugBridge.boundChannels.indexOf(modelData) >= 0
                                        accent: true
                                        onClicked: debugBridge.toggleBoundChannel(modelData)
                                    }
                                }
                            }
                        }

                        IconButton {
                            theme: page.theme
                            icon: "trash"
                            size: 34
                            enabled: debugBridge.boundChannels.length > 0
                            onClicked: debugBridge.clearBoundChannels()
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: debugBridge.channelNames.length === 0
                        text: "暂无通道：连接 TCP / UDP / 蓝牙并接收数据后，可在这里选择要显示的通道"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 180
                        radius: page.theme.radiusLarge
                        color: page.theme.cardBase
                        border.width: 1
                        border.color: page.theme.cardBorder
                        clip: true

                        WaveformItem {
                            id: waveform
                            anchors.fill: parent
                            anchors.margins: 12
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

            // ---------------- 1. 控件 ----------------
            Item {
                id: controlsTab

                ScrollView {
                    anchors.fill: parent
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    ColumnLayout {
                        width: Math.min(parent.width, 560)
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 10

                        Repeater {
                            model: debugBridge.controls

                            delegate: Rectangle {
                                id: controlCard
                                Layout.fillWidth: true
                                Layout.leftMargin: 12
                                Layout.rightMargin: 12
                                Layout.topMargin: index === 0 ? 10 : 0
                                radius: page.theme.radiusLarge
                                color: page.theme.cardBase
                                border.width: 1
                                border.color: page.theme.cardBorder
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
                                        spacing: 2

                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.type === "slider"
                                                ? modelData.title + " · " + Math.round(controlCard.sliderValue)
                                                : modelData.title
                                            color: page.theme.textPrimary
                                            font.pixelSize: 15
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideRight
                                        }
                                        IconButton {
                                            theme: page.theme
                                            icon: "edit"
                                            size: 34
                                            onClicked: page.openEdit(modelData)
                                        }
                                        IconButton {
                                            theme: page.theme
                                            icon: "trash"
                                            size: 34
                                            danger: true
                                            onClicked: debugBridge.removeControl(modelData.id)
                                        }
                                    }

                                    // 按键：按住期间立即发送并持续重发按下指令，松开发送松开指令
                                    HoldButton {
                                        visible: modelData.type === "button"
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 56
                                        theme: page.theme
                                        primary: true
                                        text: modelData.title
                                        onPressStarted: debugBridge.buttonPressed(modelData.id, true)
                                        onPressEnded: debugBridge.buttonPressed(modelData.id, false)
                                    }

                                    // 滑动条：自定义主题色轨道与滑块
                                    Slider {
                                        id: sliderControl
                                        visible: modelData.type === "slider"
                                        Layout.fillWidth: true
                                        implicitHeight: 40
                                        topPadding: 8
                                        bottomPadding: 8
                                        from: 0
                                        to: 100
                                        value: 0
                                        stepSize: 1
                                        snapMode: Slider.SnapAlways

                                        background: Rectangle {
                                            x: sliderControl.leftPadding
                                            y: sliderControl.topPadding + (sliderControl.availableHeight - height) / 2
                                            width: sliderControl.availableWidth
                                            height: 6
                                            radius: 3
                                            color: page.theme.fieldBorder

                                            Rectangle {
                                                width: sliderControl.visualPosition * parent.width
                                                height: parent.height
                                                radius: 3
                                                color: page.theme.primary
                                            }
                                        }
                                        handle: Rectangle {
                                            x: sliderControl.leftPadding + sliderControl.visualPosition * (sliderControl.availableWidth - width)
                                            y: sliderControl.topPadding + (sliderControl.availableHeight - height) / 2
                                            width: 24
                                            height: 24
                                            radius: 12
                                            color: "#FFFFFF"
                                            border.width: 2
                                            border.color: page.theme.primary
                                        }

                                        onValueChanged: controlCard.sliderValue = value
                                        onMoved: debugBridge.sliderChanged(modelData.id, value)
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: page.controlHint(modelData)
                                        color: page.theme.textSecondary
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }

                        // 空状态
                        Rectangle {
                            visible: debugBridge.controls.length === 0
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.topMargin: 10
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: emptyColumn.implicitHeight + 36

                            ColumnLayout {
                                id: emptyColumn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 16
                                anchors.topMargin: 18
                                spacing: 8

                                AppIcon {
                                    Layout.alignment: Qt.AlignHCenter
                                    name: "pulse"
                                    size: 30
                                    color: page.theme.textCategory
                                }
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "还没有调试控件"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 14
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                    text: "点击右下角 + 添加按键或滑动条"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                }
                            }
                        }

                        // 给右下角悬浮按钮留出空间
                        Item { Layout.preferredHeight: 84 }
                    }
                }

                // 悬浮添加按钮（FAB）
                Rectangle {
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.rightMargin: 18
                    anchors.bottomMargin: 18
                    width: 56
                    height: 56
                    radius: 28
                    color: fabMouse.pressed ? page.theme.primaryPress : page.theme.primary
                    scale: fabMouse.pressed ? 0.94 : 1.0
                    Behavior on scale { NumberAnimation { duration: 90 } }

                    AppIcon {
                        anchors.centerIn: parent
                        name: "plus"
                        size: 24
                        color: page.theme.primaryText
                    }

                    MouseArea {
                        id: fabMouse
                        anchors.fill: parent
                        onClicked: addSheet.open()
                    }
                }
            }

            // ---------------- 2. 手柄（轮盘 + 技能按钮） ----------------
            GamepadPad {
                theme: page.theme
                onRequestEditJoystick: page.openJoystickEdit()
                onRequestEditPad: function(data) { page.openPadEdit(data) }
            }

            // ---------------- 3. 解析 ----------------
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: 10
                    anchors.bottomMargin: 10
                    spacing: 10

                    // 数据格式切换
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 40
                        radius: 20
                        color: page.theme.fieldBase
                        border.width: 1
                        border.color: page.theme.fieldBorder

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 3
                            spacing: 3

                            Repeater {
                                model: [
                                    { key: "firewater", label: "FireWater 多通道" },
                                    { key: "keyvalue", label: "KeyValue 键值对" }
                                ]

                                delegate: Rectangle {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    radius: 17
                                    color: debugBridge.format === modelData.key ? page.theme.primary : "transparent"

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: debugBridge.format === modelData.key
                                            ? page.theme.primaryText : page.theme.textPrimary
                                        font.pixelSize: 12
                                        font.weight: debugBridge.format === modelData.key ? Font.Medium : Font.Normal
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: debugBridge.format = modelData.key
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: "实时通道值"
                            color: page.theme.textPrimary
                            font.pixelSize: 14
                            font.weight: Font.Medium
                        }
                        Text {
                            Layout.fillWidth: true
                            text: debugBridge.channelNames.length > 0
                                ? "共 " + debugBridge.channelNames.length + " 个通道" : ""
                            color: page.theme.textSecondary
                            font.pixelSize: 12
                        }
                        PillChip {
                            theme: page.theme
                            compact: true
                            text: "清空缓冲"
                            onClicked: debugBridge.resetEngine()
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: page.theme.radiusLarge
                        color: page.theme.cardBase
                        border.width: 1
                        border.color: page.theme.cardBorder
                        clip: true

                        ScrollView {
                            id: parseScroll
                            anchors.fill: parent
                            anchors.margins: 8
                            clip: true
                            contentWidth: availableWidth
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                            ColumnLayout {
                                width: parseScroll.availableWidth
                                spacing: 6

                                Repeater {
                                    model: debugBridge.channelNames

                                    delegate: Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 46
                                        radius: page.theme.radius
                                        color: page.theme.fieldBase
                                        border.width: 1
                                        border.color: page.theme.fieldBorder

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 12
                                            anchors.rightMargin: 12
                                            spacing: 8

                                            Rectangle {
                                                Layout.preferredWidth: 6
                                                Layout.preferredHeight: 6
                                                radius: 3
                                                color: page.theme.primary
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData
                                                color: page.theme.textPrimary
                                                font.pixelSize: 13
                                                font.weight: Font.Medium
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                text: page.lastFrame.length > index
                                                    ? page.formatValue(page.lastFrame[index]) : "--"
                                                color: page.theme.primary
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                                font.family: "monospace"
                                            }
                                        }
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    visible: debugBridge.channelNames.length === 0
                                    text: "尚无通道数据\n连接设备并接收数据后，这里会实时显示各通道数值"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    Layout.topMargin: 48
                                    Layout.bottomMargin: 48
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ---------------- 添加控件抽屉 ----------------
    BottomSheet {
        id: addSheet
        theme: page.theme
        title: "添加调试控件"

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 68
            radius: page.theme.radiusLarge
            color: addButtonMouse.pressed ? page.theme.press : page.theme.fieldBase
            border.width: 1
            border.color: page.theme.fieldBorder

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 12

                Rectangle {
                    Layout.preferredWidth: 38
                    Layout.preferredHeight: 38
                    radius: 12
                    color: page.theme.primarySoft
                    AppIcon {
                        anchors.centerIn: parent
                        name: "plus"
                        size: 18
                        color: page.theme.primary
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "按键控件"
                        color: page.theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "按下发送按下指令，可按住持续发送；松开时发送松开指令"
                        color: page.theme.textSecondary
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }
                AppIcon {
                    name: "chevron"
                    size: 16
                    color: page.theme.textCategory
                }
            }

            MouseArea {
                id: addButtonMouse
                anchors.fill: parent
                onClicked: {
                    addSheet.close()
                    debugBridge.addControl("button")
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 68
            radius: page.theme.radiusLarge
            color: addSliderMouse.pressed ? page.theme.press : page.theme.fieldBase
            border.width: 1
            border.color: page.theme.fieldBorder

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 12

                Rectangle {
                    Layout.preferredWidth: 38
                    Layout.preferredHeight: 38
                    radius: 12
                    color: page.theme.primarySoft
                    AppIcon {
                        anchors.centerIn: parent
                        name: "pulse"
                        size: 18
                        color: page.theme.primary
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "滑动条控件"
                        color: page.theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "拖动时按 %1 占位符实时发送数值，支持范围 / 步长 / 浮点"
                        color: page.theme.textSecondary
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }
                AppIcon {
                    name: "chevron"
                    size: 16
                    color: page.theme.textCategory
                }
            }

            MouseArea {
                id: addSliderMouse
                anchors.fill: parent
                onClicked: {
                    addSheet.close()
                    debugBridge.addControl("slider")
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: "添加后可在卡片上点击编辑按钮修改名称、指令、回显与范围等参数"
            color: page.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
            Layout.topMargin: 2
            Layout.bottomMargin: 8
        }
    }

    // ---------------- 控件编辑抽屉 ----------------
    BottomSheet {
        id: editSheet
        theme: page.theme
        title: editSheet.controlType === "slider" ? "编辑滑动条" : "编辑按键"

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

        Text {
            text: "控件名称"
            color: page.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: editSheet.editTitle
            placeholderText: "控件上显示的名称"
            onTextEdited: editSheet.editTitle = text
        }

        Text {
            Layout.fillWidth: true
            text: editSheet.controlType === "slider"
                ? "取值命令（%1 或 % 代表实时数值，支持 \\n \\r \\t 转义）"
                : "按下指令（支持 \\n \\r \\t 转义）"
            color: page.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: editSheet.editCommand
            placeholderText: editSheet.controlType === "slider" ? "例如 S:%1" : "例如 1"
            onTextEdited: editSheet.editCommand = text
        }

        // ----- 按键专属 -----
        Text {
            visible: editSheet.controlType === "button"
            Layout.fillWidth: true
            text: "松开指令（松开时发送，留空则不发送）"
            color: page.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        ElaTextField {
            visible: editSheet.controlType === "button"
            Layout.fillWidth: true
            theme: page.theme
            text: editSheet.editReleaseCommand
            placeholderText: "例如 0（留空则不发送）"
            onTextEdited: editSheet.editReleaseCommand = text
        }

        RowLayout {
            Layout.fillWidth: true
            visible: editSheet.controlType === "button"

            Text {
                Layout.fillWidth: true
                text: "按住时持续发送按下指令"
                color: page.theme.textPrimary
                font.pixelSize: 13
            }
            ElaSwitch {
                theme: page.theme
                checked: editSheet.editHoldRepeat
                onToggled: function(value) { editSheet.editHoldRepeat = value }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: editSheet.controlType === "button" && editSheet.editHoldRepeat
            spacing: 8

            Text {
                text: "持续发送间隔"
                color: page.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                Layout.fillWidth: true
                theme: page.theme
                text: editSheet.editIntervalMs
                horizontalAlignment: TextInput.AlignHCenter
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator { bottom: 10; top: 10000 }
                onEditingFinished: editSheet.editIntervalMs = parseInt(text) || 100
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
                checked: editSheet.editAppendNewLine
                onToggled: function(value) { editSheet.editAppendNewLine = value }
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
                checked: editSheet.editEchoEnabled
                onToggled: function(value) { editSheet.editEchoEnabled = value }
            }
        }

        ElaTextField {
            visible: editSheet.editEchoEnabled
            Layout.fillWidth: true
            theme: page.theme
            text: editSheet.editEchoChannel
            placeholderText: "回显通道名（留空自动命名）"
            onTextEdited: editSheet.editEchoChannel = text
        }

        // ----- 滑动条专属 -----
        RowLayout {
            Layout.fillWidth: true
            visible: editSheet.controlType === "slider"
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
                    text: editSheet.editMin
                    inputMethodHints: Qt.ImhDigitsOnly
                    onEditingFinished: editSheet.editMin = parseInt(text) || 0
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
                    text: editSheet.editMax
                    inputMethodHints: Qt.ImhDigitsOnly
                    onEditingFinished: editSheet.editMax = parseInt(text) || 100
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
                    text: editSheet.editStep
                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                    onEditingFinished: {
                        var value = parseFloat(text)
                        editSheet.editStep = value > 0 ? value : 1
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: editSheet.controlType === "slider"

            Text {
                Layout.fillWidth: true
                text: "浮点发送（保留两位小数）"
                color: page.theme.textPrimary
                font.pixelSize: 13
            }
            ElaSwitch {
                theme: page.theme
                checked: editSheet.editDecimal
                onToggled: function(value) { editSheet.editDecimal = value }
            }
        }

        Text {
            visible: editSheet.errorText.length > 0
            Layout.fillWidth: true
            text: editSheet.errorText
            color: page.theme.danger
            font.pixelSize: 12
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Layout.topMargin: 2
            Layout.bottomMargin: 6

            Item { Layout.fillWidth: true }
            ElaButton {
                theme: page.theme
                primary: false
                text: "取消"
                onClicked: editSheet.close()
            }
            ElaButton {
                theme: page.theme
                primary: true
                text: "保存"
                onClicked: page.applyEdit()
            }
        }
    }

    // ---------------- 轮盘设置抽屉 ----------------
    BottomSheet {
        id: joystickSheet
        theme: page.theme
        title: "轮盘指令设置"

        property string editCommand: "%1,%2"
        property string editReleaseCommand: "0"
        property bool editAppendNewLine: true
        property int editIntervalMs: 60

        Text {
            Layout.fillWidth: true
            text: "按住拖动轮盘时按间隔持续发送轮盘指令，松开发送松开指令。\n占位符：%1 角度（0°=向右，逆时针增大）· %2 力度（0~100）· %3 横向 X（-100~100）· %4 纵向 Y（-100~100，向上为正）"
            color: page.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        Text {
            text: "轮盘指令（支持 \\n \\r \\t 转义）"
            color: page.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: joystickSheet.editCommand
            placeholderText: "例如 %1,%2 或 J:%1,%2"
            onTextEdited: joystickSheet.editCommand = text
        }

        Text {
            text: "松开指令（松开时发送，留空则不发送）"
            color: page.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: joystickSheet.editReleaseCommand
            placeholderText: "例如 0（留空则不发送）"
            onTextEdited: joystickSheet.editReleaseCommand = text
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "持续发送间隔"
                color: page.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                Layout.fillWidth: true
                theme: page.theme
                text: joystickSheet.editIntervalMs
                horizontalAlignment: TextInput.AlignHCenter
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator { bottom: 10; top: 10000 }
                onEditingFinished: joystickSheet.editIntervalMs = parseInt(text) || 60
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
                checked: joystickSheet.editAppendNewLine
                onToggled: function(value) { joystickSheet.editAppendNewLine = value }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Layout.topMargin: 2
            Layout.bottomMargin: 6

            Item { Layout.fillWidth: true }
            ElaButton {
                theme: page.theme
                primary: false
                text: "取消"
                onClicked: joystickSheet.close()
            }
            ElaButton {
                theme: page.theme
                primary: true
                text: "保存"
                onClicked: page.applyJoystickEdit()
            }
        }
    }

    // ---------------- 技能按钮编辑抽屉 ----------------
    BottomSheet {
        id: padEditSheet
        theme: page.theme
        title: "编辑技能按钮"

        property string buttonId: ""
        property string editTitle: ""
        property string editCommand: ""
        property string editReleaseCommand: ""
        property bool editHoldRepeat: true
        property bool editAppendNewLine: true
        property int editIntervalMs: 100
        property string errorText: ""

        Text {
            text: "技能名称"
            color: page.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: padEditSheet.editTitle
            placeholderText: "技能按钮上显示的名称"
            onTextEdited: padEditSheet.editTitle = text
        }

        Text {
            Layout.fillWidth: true
            text: "按住指令（按住时持续发送，支持 \\n \\r \\t 转义）"
            color: page.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: padEditSheet.editCommand
            placeholderText: "例如 1"
            onTextEdited: padEditSheet.editCommand = text
        }

        Text {
            Layout.fillWidth: true
            text: "松开指令（松开时发送，留空则不发送）"
            color: page.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: padEditSheet.editReleaseCommand
            placeholderText: "例如 0（留空则不发送）"
            onTextEdited: padEditSheet.editReleaseCommand = text
        }

        RowLayout {
            Layout.fillWidth: true

            Text {
                Layout.fillWidth: true
                text: "按住时持续发送按住指令"
                color: page.theme.textPrimary
                font.pixelSize: 13
            }
            ElaSwitch {
                theme: page.theme
                checked: padEditSheet.editHoldRepeat
                onToggled: function(value) { padEditSheet.editHoldRepeat = value }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: padEditSheet.editHoldRepeat
            spacing: 8

            Text {
                text: "持续发送间隔"
                color: page.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                Layout.fillWidth: true
                theme: page.theme
                text: padEditSheet.editIntervalMs
                horizontalAlignment: TextInput.AlignHCenter
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator { bottom: 10; top: 10000 }
                onEditingFinished: padEditSheet.editIntervalMs = parseInt(text) || 100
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
                checked: padEditSheet.editAppendNewLine
                onToggled: function(value) { padEditSheet.editAppendNewLine = value }
            }
        }

        Text {
            visible: padEditSheet.errorText.length > 0
            Layout.fillWidth: true
            text: padEditSheet.errorText
            color: page.theme.danger
            font.pixelSize: 12
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Layout.topMargin: 2
            Layout.bottomMargin: 6

            ElaButton {
                theme: page.theme
                primary: false
                danger: true
                small: true
                text: "删除技能"
                onClicked: {
                    debugBridge.removePadButton(padEditSheet.buttonId)
                    padEditSheet.close()
                }
            }
            Item { Layout.fillWidth: true }
            ElaButton {
                theme: page.theme
                primary: false
                text: "取消"
                onClicked: padEditSheet.close()
            }
            ElaButton {
                theme: page.theme
                primary: true
                text: "保存"
                onClicked: page.applyPadEdit()
            }
        }
    }
}
