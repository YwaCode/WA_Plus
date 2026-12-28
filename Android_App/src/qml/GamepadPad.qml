import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 手柄式无线调试面板（仿手机游戏 HUD）：
 * - 左下角虚拟轮盘：按住拖动输出方向，按间隔持续发送轮盘指令（%1 角度 / %2 力度 / %3 X / %4 Y）；
 * - 右侧技能按钮：按住持续发送按住指令，松开发送松开指令，每个按钮指令均可自定义；
 * - 顶部「编辑」进入布局模式：拖动技能按钮调整位置、点按技能编辑指令、点按轮盘编辑轮盘指令、可添加技能。
 * 所有指令最终复用 debugBridge 的发送通道（当前连接的 TCP / UDP / 蓝牙）。
 */
Item {
    id: pad
    property QtObject theme
    property bool editMode: false
    property string stickHint: "拖动轮盘控制方向 · 角度 0° = 向右"

    signal requestEditJoystick()
    signal requestEditPad(var data)

    // 深色面板上的小胶囊按钮
    component PadPill: Rectangle {
        id: pill
        property string label: ""
        property bool accent: false
        signal clicked()
        implicitWidth: pillText.implicitWidth + 24
        implicitHeight: 30
        radius: 15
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
            onClicked: pill.clicked()
        }
    }

    Rectangle {
        id: canvas
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.topMargin: 10
        anchors.bottomMargin: 10
        radius: pad.theme.radiusLarge
        color: pad.theme.dark ? "#0B111B" : "#0E1726"
        border.width: 1
        border.color: pad.theme.dark ? "#223149" : "#1E2B42"
        clip: true

        // 背景装饰圆环
        Rectangle {
            anchors.centerIn: parent
            width: Math.min(canvas.width, canvas.height) * 0.92
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 1
            border.color: "#0DFFFFFF"
        }
        Rectangle {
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
                onClicked: pad.requestEditJoystick()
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
                onClicked: pad.editMode = !pad.editMode
            }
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
                    readonly property real btnSize: 68
                    readonly property bool dragging: skillMouse.pressed && pad.editMode
                    property bool dragMoved: false
                    property real dragStartX: 0
                    property real dragStartY: 0
                    property real dragOriginX: 0
                    property real dragOriginY: 0

                    width: btnSize
                    height: btnSize
                    x: Math.round(modelData.posX * padArea.width - btnSize / 2)
                    y: Math.round(modelData.posY * padArea.height - btnSize / 2)
                    z: skillMouse.pressed && !pad.editMode ? 8 : 2

                    scale: skillMouse.pressed ? (pad.editMode ? 1.04 : 0.92) : 1.0
                    Behavior on scale { NumberAnimation { duration: 80 } }

                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: pad.editMode
                            ? "#12FFFFFF"
                            : (skillMouse.pressed ? "#2563EB" : "#1E293B")
                        border.width: pad.editMode ? 2 : 1.5
                        border.color: pad.editMode
                            ? "#FBBF24"
                            : (skillMouse.pressed ? "#93C5FD" : "#55FFFFFF")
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

                    MouseArea {
                        id: skillMouse
                        anchors.fill: parent
                        preventStealing: true

                        onPressed: function(mouse) {
                            if (pad.editMode)
                            {
                                skill.dragStartX = mouse.x
                                skill.dragStartY = mouse.y
                                skill.dragOriginX = skill.x
                                skill.dragOriginY = skill.y
                                skill.dragMoved = false
                            }
                            else
                            {
                                debugBridge.padButtonPressed(modelData.id, true)
                            }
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
                            if (pad.editMode)
                            {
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
                                    pad.requestEditPad(modelData)
                                }
                            }
                            else
                            {
                                debugBridge.padButtonPressed(modelData.id, false)
                            }
                        }
                        onCanceled: {
                            if (!pad.editMode)
                                debugBridge.padButtonPressed(modelData.id, false)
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
            readonly property real size: Math.min(canvas.width * 0.44, 170)
            readonly property real knobSize: Math.round(size * 0.42)
            readonly property real maxOffset: (size - knobSize) / 2 - 4
            property real knobX: 0
            property real knobY: 0
            property bool dragging: false

            width: size
            height: size
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.leftMargin: 16
            anchors.bottomMargin: 16
            z: 6

            Behavior on knobX {
                enabled: !joystick.dragging
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }
            Behavior on knobY {
                enabled: !joystick.dragging
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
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

            MouseArea {
                id: joyMouse
                anchors.fill: parent
                preventStealing: true

                function updateFromMouse(mx, my) {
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

                onPressed: function(mouse) {
                    if (pad.editMode)
                    {
                        pad.requestEditJoystick()
                        return
                    }
                    joystick.dragging = true
                    updateFromMouse(mouse.x, mouse.y)
                }
                onPositionChanged: function(mouse) {
                    if (joystick.dragging && !pad.editMode)
                        updateFromMouse(mouse.x, mouse.y)
                }
                onReleased: releaseStick()
                onCanceled: releaseStick()
            }
        }
    }
}
