import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 底部抽屉（Bottom Sheet）：半透明遮罩 + 圆角面板 + 标题栏 + 可滚动内容区，打开时自底滑入。
 * 用法：BottomSheet { theme: ...; title: "..."; 子项... }
 */
Item {
    id: root
    property QtObject theme
    property string title: ""
    default property alias content: contentColumn.data

    visible: false
    anchors.fill: parent
    z: 60

    // 顶部安全区：键盘弹起导致窗口压缩时，抽屉顶栏不伸进状态栏
    readonly property real topSafe: (typeof systemBridge !== "undefined" && systemBridge)
        ? Math.max(0, systemBridge.statusBarHeight) : 0
    property real sheetHeight: Math.max(180,
        Math.min(root.height * 0.86, root.height - topSafe - 16, contentColumn.implicitHeight + 112))

    Rectangle {
        anchors.fill: parent
        color: root.theme.scrim
        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        id: sheet
        width: parent.width
        height: root.sheetHeight
        y: root.visible ? Math.max(root.topSafe + 6, root.height - height) : root.height
        radius: root.theme.radiusSheet
        color: root.theme.cardBase
        border.width: 1
        border.color: root.theme.cardBorder
        Behavior on y { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            anchors.topMargin: 10
            anchors.bottomMargin: 14
            spacing: 8

            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: 40
                Layout.preferredHeight: 4
                radius: 2
                color: root.theme.divider
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: root.title
                    color: root.theme.textPrimary
                    font.pixelSize: 17
                    font.weight: Font.Bold
                    elide: Text.ElideRight
                }
                IconButton {
                    theme: root.theme
                    icon: "close"
                    size: 34
                    onClicked: root.close()
                }
            }

            ScrollView {
                id: sheetScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical.policy: contentHeight > height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff

                ColumnLayout {
                    id: contentColumn
                    width: sheetScroll.availableWidth
                    spacing: 10
                }
            }
        }
    }

    function open() { visible = true }
    function close() { visible = false }
}
