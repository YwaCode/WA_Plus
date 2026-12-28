import QtQuick

/**
 * Ela 主题色板（移动端 QML 版）：色值取自 ElaWidgetTools 2.0.2 的 ElaTheme 浅色 / 深色配色，
 * 随设置页深浅模式切换实时生效。
 */
QtObject {
    property bool dark: settingsBridge.darkMode

    readonly property color windowBase: dark ? "#202020" : "#F3F3F3"
    readonly property color cardBase: dark ? "#2C2C2C" : "#FFFFFF"
    readonly property color cardBorder: dark ? "#474747" : "#E5E5E5"
    readonly property color fieldBase: dark ? "#343434" : "#FDFDFD"
    readonly property color fieldBorder: dark ? "#4B4B4B" : "#E5E5E5"

    readonly property color primary: dark ? "#4CC2FF" : "#0067C0"
    readonly property color primaryHover: dark ? "#47B1E8" : "#1975C5"
    readonly property color primaryPress: dark ? "#42A1D2" : "#3183CA"
    readonly property color primaryText: dark ? "#101010" : "#FFFFFF"

    readonly property color textPrimary: dark ? "#FFFFFF" : "#000000"
    readonly property color textSecondary: dark ? "#ADADB0" : "#878787"
    readonly property color textCategory: dark ? "#CCCCCE" : "#5C5C5F"

    readonly property color divider: dark ? "#454545" : "#D1D1D1"
    readonly property color hover: dark ? "#404040" : "#F3F3F3"
    readonly property color press: dark ? "#3A3A3A" : "#F7F7F7"
    readonly property color selected: dark ? "#3A3A3A" : "#EBEBEB"

    readonly property color success: dark ? "#6CCB5F" : "#0F7B0F"
    readonly property color warning: dark ? "#FFD370" : "#9D5D00"
    readonly property color danger: dark ? "#FF99A4" : "#C42B1C"

    readonly property int radius: 8
    readonly property int radiusLarge: 12
    readonly property int pageMargin: 16
}
