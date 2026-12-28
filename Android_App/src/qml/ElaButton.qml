import QtQuick
import QtQuick.Controls

/**
 * 通用按钮：实心主题色（primary）或浅底描边（次按钮 / 危险按钮），带按压缩放与状态反馈。
 */
Button {
    id: control
    property QtObject theme
    property bool primary: true
    property bool danger: false
    property bool small: false

    implicitHeight: small ? 34 : 46
    implicitWidth: Math.max(small ? 60 : 96, contentItem.implicitWidth + (small ? 24 : 36))
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    font.pixelSize: small ? 13 : 14
    font.weight: Font.Medium

    scale: down ? 0.97 : 1.0
    Behavior on scale { NumberAnimation { duration: 90 } }

    contentItem: Text {
        text: control.text
        font: control.font
        color: control.primary
               ? control.theme.primaryText
               : (control.danger ? control.theme.danger : control.theme.textPrimary)
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    background: Rectangle {
        radius: control.small ? control.theme.radiusSm : control.theme.radius
        color: {
            if (control.primary)
            {
                return control.down ? control.theme.primaryPress
                     : (control.hovered ? control.theme.primaryHover : control.theme.primary)
            }
            if (control.danger)
            {
                return (control.down || control.hovered) ? control.theme.dangerSoft : "transparent"
            }
            return control.down ? control.theme.press
                 : (control.hovered ? control.theme.hover : control.theme.fieldBase)
        }
        border.width: control.primary ? 0 : 1
        border.color: control.danger ? control.theme.danger : control.theme.fieldBorder
        opacity: control.enabled ? 1.0 : 0.45
        Behavior on color { ColorAnimation { duration: 100 } }
    }
}
