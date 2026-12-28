import QtQuick

/**
 * 胶囊标签按钮：选中 / 未选中由外部状态决定，点击只发出 clicked() 信号。
 */
Rectangle {
    id: chip
    property QtObject theme
    property string text: ""
    property bool selected: false
    property bool accent: false
    property bool compact: false
    signal clicked()

    implicitHeight: compact ? 30 : 34
    implicitWidth: label.implicitWidth + (compact ? 20 : 28)
    radius: height / 2
    color: selected
        ? (accent ? theme.primary : theme.primarySoft)
        : (mouse.pressed ? theme.press : theme.fieldBase)
    border.width: 1
    border.color: selected ? theme.primary : theme.fieldBorder
    opacity: enabled ? 1.0 : 0.45

    Behavior on color { ColorAnimation { duration: 120 } }

    Text {
        id: label
        anchors.centerIn: parent
        text: chip.text
        color: chip.selected
            ? (chip.accent ? chip.theme.primaryText : chip.theme.primary)
            : chip.theme.textPrimary
        font.pixelSize: chip.compact ? 12 : 13
        font.weight: chip.selected ? Font.Medium : Font.Normal
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: chip.enabled
        onClicked: chip.clicked()
    }
}
