import QtQuick
import QtQuick.Controls

/**
 * ElaPushButton 风格按钮：圆角填充、主按钮主题蓝、次按钮浅底描边，带按下 / 悬停 / 禁用状态。
 */
Button {
    id: control
    property QtObject theme
    property bool primary: true
    property bool danger: false
    property bool small: false

    implicitHeight: small ? 34 : 44
    implicitWidth: Math.max(small ? 56 : 88, contentItem.implicitWidth + (small ? 20 : 28))
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    font.pixelSize: small ? 13 : 14
    font.weight: Font.Medium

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
        radius: control.theme.radius
        color: {
            if (control.primary)
            {
                return control.down ? control.theme.primaryPress
                     : (control.hovered ? control.theme.primaryHover : control.theme.primary)
            }
            return control.down ? control.theme.press
                 : (control.hovered ? control.theme.hover : control.theme.fieldBase)
        }
        border.width: control.primary ? 0 : 1
        border.color: control.danger ? control.theme.danger : control.theme.fieldBorder
        opacity: control.enabled ? 1.0 : 0.5
    }
}
