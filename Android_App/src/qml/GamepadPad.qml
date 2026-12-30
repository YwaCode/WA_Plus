import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 手柄式无线调试面板（全屏横屏 HUD，仿手机游戏界面）：
 * - 由 Main.qml 作为全屏覆盖层展示，进入时由 systemBridge 请求横屏显示方向与沉浸式全屏；
 * - 左下角虚拟轮盘：按住拖动输出方向，按间隔持续发送轮盘指令（%1 角度 / %2 力度 / %3 X / %4 Y）；
 * - 右侧技能按钮：按住持续发送按住指令，松开发送松开指令，每个按钮指令均可自定义；
 * - 顶部「编辑」进入布局模式：拖动技能按钮调整位置、点按技能编辑指令、点按轮盘编辑轮盘指令、可添加技能；
 *   编辑表单在横屏底部抽屉内完成，左上角「返回」退出全屏横屏界面。
 * - 挖孔屏 / 刘海在横屏时位于左右两侧，按 systemBridge.cutoutLeft / cutoutRight 避让。
 * 所有指令最终复用 debugBridge 的发送通道（当前连接的 TCP / UDP / 蓝牙）。
 */
Item {
    id: pad
    property QtObject theme
    property bool editMode: false
    property bool fullscreenMode: false
    property string stickHint: "拖动轮盘控制方向 · 角度 0° = 向右"

    // 横屏全屏下的左右安全边距（挖孔避让 + 基础留白）
    readonly property real safeLeft: Math.max(14, systemBridge.cutoutLeft)
    readonly property real safeRight: Math.max(14, systemBridge.cutoutRight)

    signal requestExit()

    // ---------------- 轮盘 / 技能按钮编辑 ----------------
    function openJoystickEdit() {
        var cfg = debugBridge.joystick
        joystickSheet.editCommand = cfg.command !== undefined ? cfg.command : "%1,%2"
        joystickSheet.editReleaseCommand = cfg.releaseCommand !== undefined ? cfg.releaseCommand : "0"
        joystickSheet.editAppendNewLine = cfg.appendNewLine !== false
        joystickSheet.editIntervalMs = cfg.intervalMs !== undefined ? cfg.intervalMs : 60
        joystickSheet.open()
    }

    function applyJoystickEdit() {
        joystickIntervalField.text = joystickIntervalField.text.trim()
        var intervalMs = parseInt(joystickIntervalField.text)
        joystickSheet.editIntervalMs = (intervalMs >= 10 && intervalMs <= 10000) ? intervalMs : joystickSheet.editIntervalMs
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
        var padInterval = parseInt(padIntervalField.text)
        padEditSheet.editIntervalMs = (padInterval >= 10 && padInterval <= 10000) ? padInterval : padEditSheet.editIntervalMs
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

    // 深色面板上的小胶囊按钮
    component PadPill: Rectangle {
        id: pill
        property string label: ""
        property bool accent: false
        signal clicked()
        implicitWidth: pillText.implicitWidth + 24
        implicitHeight: 30
        radius: 15
        opacity: enabled ? 1.0 : 0.4
        color: pillMouse.pressed ? (accent ? "#1D4ED8" : "#33FFFFFF")
             : (accent ? "#2563EB" : "#1FFFFFFF")
        border.width: 1
        border.color: accent ? "#60A5FA" : "#38FFFFFF"

        Text {
            id: pillText
            anchors.centerIn: parent
            text: pill.label
            color: "#FFFFFF"
            font.pixelSize: 12
            font.weight: Font.Medium
        }
        MouseArea {
            id: pillMouse
            anchors.fill: parent
            enabled: pill.enabled
            onClicked: pill.clicked()
        }
    }

    // 是否正在显示实时视频画面（开启接收且已收到首帧）
    readonly property bool videoActive: mediaBridge.videoEnabled && mediaBridge.hasVideo

    // 沉浸式全屏底色（横屏时铺满整个窗口，不露出系统栏区域）
    Rectangle {
        anchors.fill: parent
        color: "#050A12"
    }

    // 实时视频画面：铺满整个横屏屏幕并等比例裁剪填充（cover），作为手柄控制台背景
    VideoItem {
        id: videoLayer
        anchors.fill: parent
        visible: pad.fullscreenMode && mediaBridge.videoEnabled && mediaBridge.hasVideo
        frame: mediaBridge.frame
    }

    Rectangle {
        id: canvas
        anchors.fill: parent
        anchors.leftMargin: pad.fullscreenMode ? pad.safeLeft : 12
        anchors.rightMargin: pad.fullscreenMode ? pad.safeRight : 12
        anchors.topMargin: 10
        anchors.bottomMargin: 10
        radius: pad.theme.radiusLarge
        // 实时视频显示时去掉不透明底色，让视频画面成为手柄背景
        color: pad.videoActive ? "transparent" : (pad.theme.dark ? "#0B111B" : "#0E1726")
        border.width: pad.videoActive ? 0 : 1
        border.color: pad.theme.dark ? "#223149" : "#1E2B42"
        clip: true

        // 视频背景上叠一层轻微暗化，保证手柄按钮 / 文字清晰可读
        Rectangle {
            anchors.fill: parent
            visible: pad.videoActive
            color: "#26000000"
        }

        // 背景装饰圆环（仅静态背景时显示）
        Rectangle {
            visible: !pad.videoActive
            anchors.centerIn: parent
            width: Math.min(canvas.width, canvas.height) * 0.92
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 1
            border.color: "#0DFFFFFF"
        }
        Rectangle {
            visible: !pad.videoActive
            anchors.centerIn: parent
            width: Math.min(canvas.width, canvas.height) * 0.56
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 1
            border.color: "#0AFFFFFF"
        }

        // ---------------- 顶栏：提示 + 编辑 / 轮盘 / 添加 ----------------
        RowLayout {
            id: topBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 12
            spacing: 6

            PadPill {
                visible: pad.fullscreenMode
                label: "返回"
                onClicked: pad.requestExit()
            }
            // 当前通信链路状态：绿色=可直接发送，琥珀色=已监听/等待客户端，灰色=未连接
            Rectangle {
                implicitWidth: padStatusRow.implicitWidth + 24
                implicitHeight: 30
                radius: 15
                color: "#1AFFFFFF"
                border.width: 1
                border.color: commBridge.canSend ? "#5522C55E" : (commBridge.connected ? "#55F59E0B" : "#38FFFFFF")

                Row {
                    id: padStatusRow
                    anchors.centerIn: parent
                    spacing: 6

                    Rectangle {
                        width: 8
                        height: 8
                        radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: commBridge.canSend ? "#22C55E" : (commBridge.connected ? "#F59E0B" : "#94A3B8")
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: !commBridge.connected ? "未连接"
                            : commBridge.protocol === "tcpServer"
                                ? (commBridge.clientCount > 0 ? "TCP服务端 · 已接入" : "TCP服务端 · 等客户端")
                            : commBridge.protocol === "tcpClient" ? "TCP客户端 · 已连接"
                            : commBridge.protocol === "udp" ? "UDP · 已打开" : "蓝牙 · 已连接"
                        color: "#E2E8F0"
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }
                }
            }
            // 实时视频接收开关：连接成功后可开启，画面等比例铺满作为手柄背景
            PadPill {
                visible: pad.fullscreenMode
                enabled: commBridge.canSend || mediaBridge.videoEnabled
                label: mediaBridge.videoEnabled ? "视频 开" : "视频 关"
                accent: mediaBridge.videoEnabled
                onClicked: mediaBridge.videoEnabled = !mediaBridge.videoEnabled
            }
            // 画质档位：原画 / 高清 / 标清 / 流畅（本地解码输出清晰度）
            PadPill {
                visible: pad.fullscreenMode && mediaBridge.videoEnabled
                label: "画质 " + mediaBridge.qualityText
                onClicked: mediaBridge.cycleQuality()
            }
            // 实时声音接收开关：仅播放对端推送的声音，不采集本机麦克风
            PadPill {
                visible: pad.fullscreenMode
                enabled: commBridge.canSend || mediaBridge.audioEnabled
                label: mediaBridge.audioEnabled ? "声音 开" : "声音 关"
                accent: mediaBridge.audioEnabled
                onClicked: mediaBridge.audioEnabled = !mediaBridge.audioEnabled
            }
            Text {
                Layout.fillWidth: true
                text: pad.editMode
                    ? "拖动技能调整位置 · 点按编辑指令"
                    : pad.stickHint
                color: "#B8C4D9"
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            PadPill {
                visible: pad.editMode
                label: "轮盘"
                onClicked: pad.openJoystickEdit()
            }
            PadPill {
                visible: pad.editMode
                label: "添加"
                accent: true
                onClicked: debugBridge.addPadButton()
            }
            PadPill {
                label: pad.editMode ? "完成" : "编辑"
                accent: true
                onClicked: {
                    if (!pad.editMode)
                        debugBridge.releaseAllInputs()
                    pad.editMode = !pad.editMode
                }
            }
        }

        // 已开启视频接收但尚未收到首帧时的提示
        Text {
            visible: pad.fullscreenMode && mediaBridge.videoEnabled && !mediaBridge.hasVideo
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: topBar.bottom
            anchors.topMargin: 10
            text: mediaBridge.statusText.length > 0 ? mediaBridge.statusText : "等待视频画面…"
            color: "#B8C4D9"
            font.pixelSize: 12
            z: 7
        }

        // ---------------- 技能按钮区域 ----------------
        Item {
            id: padArea
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: topBar.bottom
            anchors.topMargin: 8
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            clip: true

            Repeater {
                model: debugBridge.padButtons

                delegate: Item {
                    id: skill
                    readonly property real btnSize: pad.fullscreenMode
                        ? Math.min(canvas.height * 0.22, 86) : 68
                    readonly property bool dragging: skillMouse.pressed && pad.editMode
                    readonly property bool pressedNow: skillMouse.pressed || skillTouch.active
                    property bool dragMoved: false
                    property real dragStartX: 0
                    property real dragStartY: 0
                    property real dragOriginX: 0
                    property real dragOriginY: 0

                    width: btnSize
                    height: btnSize
                    x: Math.round(modelData.posX * padArea.width - btnSize / 2)
                    y: Math.round(modelData.posY * padArea.height - btnSize / 2)
                    z: skill.pressedNow && !pad.editMode ? 8 : 2

                    scale: skill.pressedNow ? (pad.editMode ? 1.04 : 0.92) : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }

                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: pad.editMode
                            ? "#12FFFFFF"
                            : (skill.pressedNow ? "#2563EB" : "#1E293B")
                        border.width: pad.editMode ? 2 : 1.5
                        border.color: pad.editMode
                            ? "#FBBF24"
                            : (skill.pressedNow ? "#93C5FD" : "#55FFFFFF")
                        Behavior on color { ColorAnimation { duration: 90 } }
                        Behavior on border.color { ColorAnimation { duration: 90 } }

                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 12
                            spacing: 1

                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                text: modelData.title
                                color: "#FFFFFF"
                                font.pixelSize: skill.dragging ? 12 : 13
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                visible: modelData.command.length > 0 && modelData.command.length <= 9
                                text: modelData.command
                                color: "#FFFFFF"
                                opacity: 0.55
                                font.pixelSize: 9
                                elide: Text.ElideRight
                            }
                        }

                        // 编辑模式下右上角提示点
                        Rectangle {
                            visible: pad.editMode
                            anchors.top: parent.top
                            anchors.right: parent.right
                            anchors.topMargin: 5
                            anchors.rightMargin: 5
                            width: 10
                            height: 10
                            radius: 5
                            color: "#FBBF24"
                        }
                    }

                    // 编辑模式专用：拖动位置 / 点击弹出编辑（与非编辑多指触控分离，避免抢鼠标抓取）
                    MouseArea {
                        id: skillMouse
                        anchors.fill: parent
                        enabled: pad.editMode
                        preventStealing: true

                        onPressed: function(mouse) {
                            skill.dragStartX = mouse.x
                            skill.dragStartY = mouse.y
                            skill.dragOriginX = skill.x
                            skill.dragOriginY = skill.y
                            skill.dragMoved = false
                        }
                        onPositionChanged: function(mouse) {
                            if (!pad.editMode || !skillMouse.pressed)
                                return
                            const dx = mouse.x - skill.dragStartX
                            const dy = mouse.y - skill.dragStartY
                            if (Math.abs(dx) + Math.abs(dy) > 6)
                                skill.dragMoved = true
                            skill.x = Math.max(6, Math.min(padArea.width - skill.width - 6, skill.dragOriginX + dx))
                            skill.y = Math.max(6, Math.min(padArea.height - skill.height - 6, skill.dragOriginY + dy))
                        }
                        onReleased: function(mouse) {
                            if (!pad.editMode)
                                return
                            if (skill.dragMoved)
                            {
                                const id = modelData.id
                                const px = (skill.x + skill.width / 2) / Math.max(1, padArea.width)
                                const py = (skill.y + skill.height / 2) / Math.max(1, padArea.height)
                                Qt.callLater(function() {
                                    debugBridge.updatePadButton(id, { "posX": px, "posY": py })
                                })
                            }
                            else
                            {
                                pad.openPadEdit(modelData)
                            }
                        }
                    }

                    // 非编辑模式：多点触控按钮，独占跟踪本按钮的一根手指，不干扰轮盘和其他技能按钮
                    MultiPointTouchArea {
                        id: skillTouch
                        anchors.fill: parent
                        enabled: !pad.editMode
                        minimumTouchPoints: 1
                        maximumTouchPoints: 1
                        mouseEnabled: false
                        property int pointId: -1
                        property bool active: pointId !== -1

                        function releaseIfMine(points) {
                            for (var i = 0; i < points.length; ++i) {
                                if (points[i].pointId === pointId) {
                                    pointId = -1
                                    debugBridge.padButtonPressed(modelData.id, false)
                                    return
                                }
                            }
                        }

                        onPressed: function(points) {
                            if (pointId !== -1 || points.length === 0)
                                return
                            pointId = points[0].pointId
                            debugBridge.padButtonPressed(modelData.id, true)
                        }
                        onReleased: function(points) { releaseIfMine(points) }
                        onCanceled: function(points) { releaseIfMine(points) }
                        onEnabledChanged: {
                            if (!enabled && pointId !== -1) {
                                pointId = -1
                                debugBridge.padButtonPressed(modelData.id, false)
                            }
                        }
                        onVisibleChanged: {
                            if (!visible && pointId !== -1) {
                                pointId = -1
                                debugBridge.padButtonPressed(modelData.id, false)
                            }
                        }
                    }
                }
            }

            // 空状态
            Column {
                visible: debugBridge.padButtons.length === 0
                anchors.centerIn: parent
                spacing: 6

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "还没有技能按钮"
                    color: "#E2E8F0"
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "点右上角「编辑」→「添加」创建技能按钮"
                    color: "#8DA0BC"
                    font.pixelSize: 12
                }
            }
        }

        // ---------------- 虚拟轮盘（左下角） ----------------
        Item {
            id: joystick
            readonly property real size: pad.fullscreenMode
                ? Math.min(canvas.height * 0.56, canvas.width * 0.28, 210)
                : Math.min(canvas.width * 0.44, 170)
            readonly property real knobSize: Math.round(size * 0.42)
            readonly property real maxOffset: (size - knobSize) / 2 - 4
            property real knobX: 0
            property real knobY: 0
            property bool dragging: false

            width: size
            height: size
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.leftMargin: pad.fullscreenMode ? 24 : 16
            anchors.bottomMargin: pad.fullscreenMode ? 24 : 16
            z: 6

            Behavior on knobX {
                enabled: !joystick.dragging
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }
            Behavior on knobY {
                enabled: !joystick.dragging
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }

            function updateFromPos(mx, my) {
                const cx = joystick.width / 2
                const cy = joystick.height / 2
                let nx = (mx - cx) / joystick.maxOffset
                let ny = (cy - my) / joystick.maxOffset
                const mag = Math.sqrt(nx * nx + ny * ny)
                if (mag > 1)
                {
                    nx /= mag
                    ny /= mag
                }
                joystick.knobX = nx
                joystick.knobY = ny
                let angle = Math.round(Math.atan2(ny, nx) * 180 / Math.PI)
                if (angle < 0)
                    angle += 360
                const strength = Math.round(Math.min(1, mag) * 100)
                pad.stickHint = "角度 " + angle + "° · 力度 " + strength + "%"
                debugBridge.joystickInput(nx, ny)
            }

            function releaseStick() {
                if (!joystick.dragging)
                    return
                joystick.dragging = false
                joystick.knobX = 0
                joystick.knobY = 0
                pad.stickHint = "拖动轮盘控制方向 · 角度 0° = 向右"
                debugBridge.joystickRelease()
            }

            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: "#0FFFFFFF"
                border.width: 2
                border.color: joystick.dragging ? "#60A5FA" : (pad.editMode ? "#FBBF24" : "#47FFFFFF")
                Behavior on border.color { ColorAnimation { duration: 120 } }
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 28
                height: 1
                color: "#1FFFFFFF"
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                width: 1
                height: parent.height - 28
                color: "#1FFFFFFF"
            }

            Rectangle {
                id: knob
                width: joystick.knobSize
                height: joystick.knobSize
                radius: width / 2
                color: joystick.dragging ? "#3B82F6" : "#2B3B5C"
                border.width: 2
                border.color: joystick.dragging ? "#BFDBFE" : "#5CFFFFFF"
                x: (joystick.width - width) / 2 + joystick.knobX * joystick.maxOffset
                y: (joystick.height - height) / 2 - joystick.knobY * joystick.maxOffset
                Behavior on color { ColorAnimation { duration: 100 } }

                Rectangle {
                    anchors.centerIn: parent
                    width: Math.round(parent.width * 0.18)
                    height: width
                    radius: width / 2
                    color: "#FFFFFF"
                    opacity: 0.55
                }
            }

            Text {
                visible: pad.editMode
                anchors.centerIn: parent
                text: "设置"
                color: "#FFFFFF"
                font.pixelSize: 12
                font.weight: Font.DemiBold
                z: 2
            }

            // 非编辑模式：多点触控轮盘，独占跟踪摇杆手指（最大 1 点），其他手指可同时点技能按钮
            MultiPointTouchArea {
                id: joyTouch
                anchors.fill: parent
                enabled: !pad.editMode
                minimumTouchPoints: 1
                maximumTouchPoints: 1
                mouseEnabled: false
                property int pointId: -1

                onPressed: function(points) {
                    if (pointId !== -1 || points.length === 0)
                        return
                    pointId = points[0].pointId
                    joystick.dragging = true
                    joystick.updateFromPos(points[0].x, points[0].y)
                }
                onUpdated: function(points) {
                    for (var i = 0; i < points.length; ++i) {
                        if (points[i].pointId === pointId) {
                            joystick.updateFromPos(points[i].x, points[i].y)
                            return
                        }
                    }
                }
                function releaseIfMine(points) {
                    for (var i = 0; i < points.length; ++i) {
                        if (points[i].pointId === pointId) {
                            pointId = -1
                            joystick.releaseStick()
                            return
                        }
                    }
                }
                onReleased: function(points) { releaseIfMine(points) }
                onCanceled: function(points) { releaseIfMine(points) }
                onEnabledChanged: {
                    if (!enabled && pointId !== -1) {
                        pointId = -1
                        joystick.releaseStick()
                    }
                }
                onVisibleChanged: {
                    if (!visible && pointId !== -1) {
                        pointId = -1
                        joystick.releaseStick()
                    }
                }
            }

            // 编辑模式专用：点击轮盘弹出轮盘指令编辑
            MouseArea {
                id: joyMouse
                anchors.fill: parent
                enabled: pad.editMode
                preventStealing: true
                onPressed: pad.openJoystickEdit()
            }
        }
    }

    // ---------------- 轮盘指令设置抽屉（横屏底部弹出） ----------------
    BottomSheet {
        id: joystickSheet
        theme: pad.theme
        title: "轮盘指令设置"

        property string editCommand: "%1,%2"
        property string editReleaseCommand: "0"
        property bool editAppendNewLine: true
        property int editIntervalMs: 60

        Text {
            Layout.fillWidth: true
            text: "支持边推轮盘边按技能（多指互不干扰）：按住时按间隔持续发送轮盘实时数据，拖动时即时补发，松开发送松开指令。\n占位符：%1 角度（0°=右，逆时针）· %2 力度（0~100）· %3 横向X · %4 纵向Y（向上正）· %5 当前按住技能序号（如 1+2，无按住为 0）\n组合帧技巧：模板设为 %1,%2,%5 可让接收端在同一帧同时收到遥杆与按住技能状态。"
            color: pad.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        Text {
            text: "轮盘指令（支持 \\n \\r \\t 转义）"
            color: pad.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: pad.theme
            text: joystickSheet.editCommand
            placeholderText: "例如 %1,%2 或 J:%1,%2"
            onTextEdited: joystickSheet.editCommand = text
        }

        Text {
            text: "松开指令（松开时发送，留空则不发送）"
            color: pad.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: pad.theme
            text: joystickSheet.editReleaseCommand
            placeholderText: "例如 0（留空则不发送）"
            onTextEdited: joystickSheet.editReleaseCommand = text
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "持续发送间隔"
                color: pad.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                id: joystickIntervalField
                Layout.fillWidth: true
                theme: pad.theme
                text: joystickSheet.editIntervalMs
                horizontalAlignment: TextInput.AlignHCenter
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator { bottom: 10; top: 10000 }
                onEditingFinished: joystickSheet.editIntervalMs = parseInt(text) || 60
            }
            Text {
                text: "ms"
                color: pad.theme.textSecondary
                font.pixelSize: 12
            }
        }

        RowLayout {
            Layout.fillWidth: true

            Text {
                Layout.fillWidth: true
                text: "发送时追加换行"
                color: pad.theme.textPrimary
                font.pixelSize: 13
            }
            ElaSwitch {
                theme: pad.theme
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
                theme: pad.theme
                primary: false
                text: "取消"
                onClicked: joystickSheet.close()
            }
            ElaButton {
                theme: pad.theme
                primary: true
                text: "保存"
                onClicked: pad.applyJoystickEdit()
            }
        }
    }

    // ---------------- 技能按钮编辑抽屉（横屏底部弹出） ----------------
    BottomSheet {
        id: padEditSheet
        theme: pad.theme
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
            color: pad.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: pad.theme
            text: padEditSheet.editTitle
            placeholderText: "技能按钮上显示的名称"
            onTextEdited: padEditSheet.editTitle = text
        }

        Text {
            Layout.fillWidth: true
            text: "按住指令（可与轮盘及其他技能多指同时按住重发，支持 \\n \\r \\t 转义）"
            color: pad.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: pad.theme
            text: padEditSheet.editCommand
            placeholderText: "例如 1"
            onTextEdited: padEditSheet.editCommand = text
        }

        Text {
            Layout.fillWidth: true
            text: "松开指令（松开时发送，留空则不发送）"
            color: pad.theme.textSecondary
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: pad.theme
            text: padEditSheet.editReleaseCommand
            placeholderText: "例如 0（留空则不发送）"
            onTextEdited: padEditSheet.editReleaseCommand = text
        }

        RowLayout {
            Layout.fillWidth: true

            Text {
                Layout.fillWidth: true
                text: "按住时持续发送按住指令"
                color: pad.theme.textPrimary
                font.pixelSize: 13
            }
            ElaSwitch {
                theme: pad.theme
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
                color: pad.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                id: padIntervalField
                Layout.fillWidth: true
                theme: pad.theme
                text: padEditSheet.editIntervalMs
                horizontalAlignment: TextInput.AlignHCenter
                inputMethodHints: Qt.ImhDigitsOnly
                validator: IntValidator { bottom: 10; top: 10000 }
                onEditingFinished: padEditSheet.editIntervalMs = parseInt(text) || 100
            }
            Text {
                text: "ms"
                color: pad.theme.textSecondary
                font.pixelSize: 12
            }
        }

        RowLayout {
            Layout.fillWidth: true

            Text {
                Layout.fillWidth: true
                text: "发送时追加换行"
                color: pad.theme.textPrimary
                font.pixelSize: 13
            }
            ElaSwitch {
                theme: pad.theme
                checked: padEditSheet.editAppendNewLine
                onToggled: function(value) { padEditSheet.editAppendNewLine = value }
            }
        }

        Text {
            visible: padEditSheet.errorText.length > 0
            Layout.fillWidth: true
            text: padEditSheet.errorText
            color: pad.theme.danger
            font.pixelSize: 12
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Layout.topMargin: 2
            Layout.bottomMargin: 6

            ElaButton {
                theme: pad.theme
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
                theme: pad.theme
                primary: false
                text: "取消"
                onClicked: padEditSheet.close()
            }
            ElaButton {
                theme: pad.theme
                primary: true
                text: "保存"
                onClicked: pad.applyPadEdit()
            }
        }
    }
}
