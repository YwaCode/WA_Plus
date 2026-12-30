import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 用户手册中的 C 代码模板卡片：深色代码区 + 横向/纵向滚动 + 一键复制到系统剪贴板（需已登录）。
 * 代码正文由 settingsBridge.manualCode(key) 从资源文件读取，与 QML 展示解耦。
 */
Rectangle {
    id: root
    property QtObject theme
    property string title: ""
    property string code: ""

    radius: root.theme.radius
    color: root.theme.dark ? "#0F141D" : "#141922"
    border.width: 1
    border.color: root.theme.dark ? "#2A3444" : "#232B38"

    implicitWidth: 100
    implicitHeight: headerRow.implicitHeight + codeView.height + 20

    RowLayout {
        id: headerRow
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        spacing: 8

        Text {
            Layout.fillWidth: true
            text: root.title
            color: "#E6EDF7"
            font.pixelSize: 12
            font.weight: Font.Medium
            elide: Text.ElideRight
        }
        ElaButton {
            theme: root.theme
            primary: true
            small: true
            text: "一键复制"
            onClicked: {
                // 一键复制与登录状态绑定：未登录不写入剪贴板，仅提示先登录
                if (!accountBridge.loggedIn)
                {
                    root.copyDenied()
                    return
                }
                if (settingsBridge.copyText(root.code))
                    root.copied()
                else
                    root.copyDenied()
            }
        }
    }

    ScrollView {
        id: codeView
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: headerRow.bottom
        anchors.margins: 8
        height: Math.min(340, Math.max(120, codeText.implicitHeight + 20))
        clip: true
        contentWidth: codeText.implicitWidth + 16
        contentHeight: codeText.implicitHeight + 16
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOn
        ScrollBar.vertical.policy: ScrollBar.AlwaysOn

        Text {
            id: codeText
            text: root.code
            color: "#D6E2F2"
            font.family: "Courier New"
            font.pixelSize: 11
            lineHeight: 1.35
            wrapMode: Text.NoWrap
            textFormat: Text.PlainText
        }
    }

    signal copied()
    signal copyDenied()
}
