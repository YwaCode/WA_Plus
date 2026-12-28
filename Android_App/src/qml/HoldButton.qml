import QtQuick

/**
 * 长按型按钮（调试控件 / 手柄技能共用）：
 * 用 MouseArea + preventStealing 接管触摸，按住期间不被外层 Flickable/ScrollView/SwipeView
 * 抢走手势，保证「按下 -> 持续发送 -> 松开」状态完整；带按压缩放与配色反馈。
 */
Item {
    id: root
    property QtObject theme
    property string text: ""
    property bool primary: true
    property bool danger: false
    readonly property bool active: mouse.pressed

    signal pressStarted()
    signal pressEnded()

    implicitHeight: 46
    implicitWidth: Math.max(96, label.implicitWidth + 36)
    scale: mouse.pressed ? 0.97 : 1.0
    opacity: enabled ? 1.0 : 0.45
    Behavior on scale { NumberAnimation { duration: 80 } }

    Rectangle {
        anchors.fill: parent
        radius: root.theme.radius
        color: {
            if (root.primary)
                return mouse.pressed ? root.theme.primaryPress : root.theme.primary
            if (root.danger)
                return mouse.pressed ? root.theme.dangerSoft : "transparent"
            return mouse.pressed ? root.theme.press : root.theme.fieldBase
        }
        border.width: root.primary ? 0 : 1
        border.color: root.danger ? root.theme.danger : root.theme.fieldBorder
        Behavior on color { ColorAnimation { duration: 80 } }
    }

    Text {
        id: label
        anchors.centerIn: parent
        width: Math.min(implicitWidth, root.width - 24)
        text: root.text
        color: root.primary ? root.theme.primaryText
             : (root.danger ? root.theme.danger : root.theme.textPrimary)
        font.pixelSize: 14
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.enabled
        preventStealing: true
        onPressed: root.pressStarted()
        onReleased: root.pressEnded()
        onCanceled: root.pressEnded()
    }
}
