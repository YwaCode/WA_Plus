import QtQuick
import QtQuick.Controls

/**
 * ElaLineEdit 风格输入框：圆角浅底、聚焦时主题蓝描边。
 */
TextField {
    id: control
    property QtObject theme

    implicitHeight: 44
    leftPadding: 12
    rightPadding: 12
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    font.pixelSize: 14
    selectByMouse: true
    color: control.theme.textPrimary
    placeholderTextColor: control.theme.textSecondary
    selectionColor: control.theme.primary
    selectedTextColor: control.theme.primaryText

    background: Rectangle {
        radius: control.theme.radius
        color: control.theme.fieldBase
        border.width: 1
        border.color: control.activeFocus ? control.theme.primary : control.theme.fieldBorder
    }
}
