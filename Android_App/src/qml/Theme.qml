import QtQuick

/**
 * 现代移动端配色与尺寸令牌（浅色 / 深色），跟随设置页深浅模式实时切换。
 */
QtObject {
    property bool dark: settingsBridge.darkMode

    readonly property color windowBase: dark ? "#0E1116" : "#F4F6FA"
    readonly property color cardBase: dark ? "#171C24" : "#FFFFFF"
    readonly property color cardBorder: dark ? "#242B36" : "#E8ECF3"
    readonly property color fieldBase: dark ? "#1F2530" : "#F5F7FB"
    readonly property color fieldBorder: dark ? "#2A323F" : "#E3E8F0"

    readonly property color primary: dark ? "#4C8DFF" : "#2563EB"
    readonly property color primaryHover: dark ? "#6AA1FF" : "#1D4ED8"
    readonly property color primaryPress: dark ? "#3B7AE8" : "#1E40AF"
    readonly property color primaryText: "#FFFFFF"
    readonly property color primarySoft: dark ? "#1B2A47" : "#E8F0FF"

    readonly property color textPrimary: dark ? "#F3F6FB" : "#111827"
    readonly property color textSecondary: dark ? "#9AA4B2" : "#6B7280"
    readonly property color textCategory: dark ? "#6B7684" : "#9CA3AF"

    readonly property color divider: dark ? "#242B36" : "#EEF1F6"
    readonly property color hover: dark ? "#222A36" : "#F1F4F9"
    readonly property color press: dark ? "#1A212C" : "#E9EDF4"
    readonly property color selected: dark ? "#1B2A47" : "#E8F0FF"

    readonly property color success: dark ? "#34D399" : "#16A34A"
    readonly property color warning: dark ? "#FBBF24" : "#D97706"
    readonly property color danger: dark ? "#F87171" : "#DC2626"
    readonly property color dangerSoft: dark ? "#3A1F24" : "#FEECEC"
    readonly property color scrim: "#99000000"
    readonly property color navBar: dark ? "#141920" : "#FFFFFF"

    readonly property int radiusSm: 10
    readonly property int radius: 12
    readonly property int radiusLarge: 18
    readonly property int radiusSheet: 24
    readonly property int pageMargin: 12
    readonly property int gap: 10
    readonly property int controlHeight: 46
}
