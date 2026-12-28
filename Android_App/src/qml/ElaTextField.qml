import QtQuick
import QtQuick.Controls

/**
 * 输入框：圆角浅底，聚焦时主题色描边。
 */
TextField {
    id: control
    property QtObject theme

    implicitHeight: 46
    leftPadding: 14
    rightPadding: 14
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    font.pixelSize: 14
    selectByMouse: true
    color: control.theme.textPrimary
    placeholderTextColor: control.theme.textCategory
    selectionColor: control.theme.primary
    selectedTextColor: control.theme.primaryText

    background: Rectangle {
        radius: control.theme.radius
        color: control.theme.fieldBase
        border.width: 1
        border.color: control.activeFocus ? control.theme.primary : control.theme.fieldBorder
        Behavior on border.color { ColorAnimation { duration: 100 } }
    }
}
