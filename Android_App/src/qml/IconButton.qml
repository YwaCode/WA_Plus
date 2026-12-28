import QtQuick

/**
 * 图标按钮：轻底圆形 / 圆角方形 + 矢量图标。
 */
Rectangle {
    id: btn
    property QtObject theme
    property string icon: "edit"
    property color iconColor: theme.textSecondary
    property bool danger: false
    property real size: 36
    signal clicked()

    implicitWidth: size
    implicitHeight: size
    radius: size / 2
    color: mouse.pressed ? theme.press : (mouse.containsMouse ? theme.hover : "transparent")
    opacity: enabled ? 1.0 : 0.35

    AppIcon {
        anchors.centerIn: parent
        name: btn.icon
        color: btn.danger ? btn.theme.danger : btn.iconColor
        size: Math.round(btn.size * 0.48)
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: btn.enabled
        onClicked: btn.clicked()
    }
}
