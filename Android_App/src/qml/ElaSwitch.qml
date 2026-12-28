import QtQuick

/**
 * 开关：自身不改写 checked，只发出 toggled 请求，由外部状态决定并回绑。
 */
Item {
    id: root
    property QtObject theme
    property bool checked: false
    property bool enabled: true

    signal toggled(bool checked)

    implicitWidth: 46
    implicitHeight: 26
    opacity: enabled ? 1.0 : 0.45

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? root.theme.primary : (root.theme.dark ? "#394150" : "#CBD5E1")
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    Rectangle {
        width: 20
        height: 20
        radius: 10
        y: 3
        x: root.checked ? root.width - width - 3 : 3
        color: "#FFFFFF"
        Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
    }

    MouseArea {
        anchors.fill: parent
        enabled: root.enabled
        onClicked: root.toggled(!root.checked)
    }
}
