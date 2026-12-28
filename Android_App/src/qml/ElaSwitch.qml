import QtQuick

/**
 * ElaToggleButton / ElaSwitch 风格开关：自身不改写 checked，只发出 toggled 请求，
 * 由外部（桥接属性或页面状态）决定并回绑，保证与业务状态始终一致。
 */
Item {
    id: root
    property QtObject theme
    property bool checked: false
    property bool enabled: true

    signal toggled(bool checked)

    implicitWidth: 50
    implicitHeight: 28
    opacity: enabled ? 1.0 : 0.5

    Rectangle {
        anchors.fill: parent
        anchors.topMargin: 2
        anchors.bottomMargin: 2
        radius: height / 2
        color: root.checked ? root.theme.primary : (root.theme.dark ? "#4B4B4B" : "#B8B8B8")
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    Rectangle {
        width: 22
        height: 22
        radius: 11
        y: 3
        x: root.checked ? root.width - width - 3 : 3
        color: "#FFFFFF"
        Behavior on x { NumberAnimation { duration: 120 } }
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.enabled
        onClicked: root.toggled(!root.checked)
    }
}
