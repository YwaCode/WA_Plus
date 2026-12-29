import QtQuick
import QtQuick.Shapes

/**
 * 自绘矢量图标（基于 QtQuick.Shapes + PathSvg，24x24 坐标系），颜色跟随当前主题，
 * 不依赖外部图标字体或 SVG 图片插件。
 */
Item {
    id: root
    property string name: "chat"
    property color color: "#111827"
    property real size: 22

    implicitWidth: size
    implicitHeight: size

    Item {
        width: 24
        height: 24
        anchors.centerIn: parent
        transform: Scale {
            origin.x: 12
            origin.y: 12
            xScale: root.size / 24.0
            yScale: root.size / 24.0
        }

        Shape {
            width: 24
            height: 24
            antialiasing: true

            ShapePath {
                strokeColor: root.color
                fillColor: "transparent"
                strokeWidth: 1.9
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: root.iconPath(root.name) }
            }
        }
    }

    function iconPath(n) {
        switch (n)
        {
        case "chat": return "M4.5 5.5 h15 a1.5 1.5 0 0 1 1.5 1.5 v8 a1.5 1.5 0 0 1 -1.5 1.5 h-8 l-4 3.5 v-3.5 h-3 a1.5 1.5 0 0 1 -1.5 -1.5 v-8 a1.5 1.5 0 0 1 1.5 -1.5 z"
        case "pulse": return "M3 12.5 h4 l2.2 -6.5 l4.2 12 l2.2 -5.5 h5.4"
        case "user": return "M12 11.5 a3.9 3.9 0 1 0 0 -7.8 a3.9 3.9 0 0 0 0 7.8 z M4.8 20 c0 -3.6 3.2 -6.2 7.2 -6.2 s7.2 2.6 7.2 6.2"
        case "send": return "M4 11.2 l16 -7.2 l-5.8 16 l-3.2 -6.2 z M10.9 13.8 L20 4"
        case "plus": return "M12 5 v14 M5 12 h14"
        case "edit": return "M4.5 19.5 l1 -3.8 L15.8 5.4 l2.8 2.8 L8.3 18.5 z M14.4 6.8 l2.8 2.8"
        case "trash": return "M5 7 h14 M9.5 7 v-2 h5 v2 M7.5 7 l1 12 h7 l1 -12 M10 11 v5 M14 11 v5"
        case "close": return "M6 6 L18 18 M18 6 L6 18"
        case "chevron": return "M9 6 L15 12 L9 18"
        case "bluetooth": return "M7 7 l10 10 l-5 4 V3 l5 4 L7 17"
        case "scan": return "M10.5 16.5 a6 6 0 1 0 0 -12 a6 6 0 0 0 0 12 z M15 15 L20 20"
        case "image": return "M4 5 h16 v14 h-16 z M4 16 l4.5 -4.5 l3.5 3.5 l2.5 -2.5 l5.5 5.5 M8.5 9.5 a1.2 1.2 0 1 0 0.01 0"
        case "moon": return "M20 14.5 A8.5 8.5 0 1 1 9.5 4 a7 7 0 0 0 10.5 10.5 z"
        case "settings": return "M12 15 a3 3 0 1 0 0 -6 a3 3 0 0 0 0 6 z M12 3 l1.2 2.2 l2.5 -0.4 l1 2.3 l2.3 1 l-0.4 2.5 l2.2 1.2 l-2.2 1.2 l0.4 2.5 l-2.3 1 l-1 2.3 l-2.5 -0.4 l-1.2 2.2 l-1.2 -2.2 l-2.5 0.4 l-1 -2.3 l-2.3 -1 l0.4 -2.5 l-2.2 -1.2 l2.2 -1.2 l-0.4 -2.5 l2.3 -1 l1 -2.3 l2.5 0.4 z"
        case "check": return "M5 12.5 l4.5 4.5 L19 7.5"
        case "logout": return "M10 4 h-4 a1.5 1.5 0 0 0 -1.5 1.5 v13 a1.5 1.5 0 0 0 1.5 1.5 h4 M15 8 l4 4 l-4 4 M19 12 h-11"
        case "book": return "M4 5.5 A1.5 1.5 0 0 1 5.5 4 H10 a2 2 0 0 1 2 2 v13 a2 2 0 0 0 -2 -2 H5.5 A1.5 1.5 0 0 1 4 15.5 z M20 5.5 A1.5 1.5 0 0 0 18.5 4 H14 a2 2 0 0 0 -2 2 v13 a2 2 0 0 1 2 -2 h4.5 a1.5 1.5 0 0 0 1.5 -1.5 z"
        default: return ""
        }
    }
}
