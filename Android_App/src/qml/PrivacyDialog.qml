import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

/**
 * 首次启动隐私政策明示与同意弹窗（全屏覆盖层，未同意前不进入应用功能）。
 * - 突出展示敏感个人信息/系统能力的处理目的、方式与范围；
 * - 提供《WA+ 隐私政策》突出链接，点击在浏览器打开线上中文静态 HTML 政策页
 *   （settingsBridge.privacyPolicyUrl，标准 URL，无需登录或跳转即可阅读）；
 * - 点击「同意并继续」后才记录同意状态并允许使用剪贴板复制等交互。
 */
Item {
    id: root
    property QtObject theme

    visible: !settingsBridge.privacyAccepted
    z: 200
    enabled: visible

    Rectangle {
        anchors.fill: parent
        color: root.theme.dark ? "#0B0F17" : "#EEF2F7"

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            anchors.topMargin: systemBridge.statusBarHeight + 16
            anchors.bottomMargin: 20 + systemBridge.navigationBarHeight
            spacing: 14

            Text {
                Layout.fillWidth: true
                text: "隐私政策与个人信息处理说明"
                color: root.theme.textPrimary
                font.pixelSize: 20
                font.weight: Font.Bold
                wrapMode: Text.Wrap
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: root.theme.radiusLarge
                color: root.theme.cardBase
                border.width: 1
                border.color: root.theme.cardBorder
                clip: true

                ScrollView {
                    id: summaryScroll
                    anchors.fill: parent
                    anchors.margins: 16
                    clip: true
                    contentWidth: availableWidth
                    contentHeight: Math.max(availableHeight, summaryColumn.implicitHeight + 8)

                    ColumnLayout {
                        id: summaryColumn
                        width: summaryScroll.availableWidth
                        // 内容不足一屏时在卡片内垂直居中，避免顶部堆叠、下方大片空白
                        y: Math.max(0, (summaryScroll.availableHeight - summaryColumn.implicitHeight) / 2)
                        spacing: 12

                        Text {
                            Layout.fillWidth: true
                            text: "欢迎使用 WA+（com.ywacode.waplus）。本应用是面向嵌入式开发的本地调试工具，采用本地优先设计，不设云端业务服务器、不集成广告或统计 SDK。请在使用前阅读以下个人信息处理说明，并点击链接查阅《WA+ 隐私政策》全文："
                            color: root.theme.textSecondary
                            font.pixelSize: 13
                            lineHeight: 1.55
                            wrapMode: Text.Wrap
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: sensitiveColumn.implicitHeight + 24
                            radius: 10
                            color: root.theme.dark ? "#2A1B1B" : "#FFF4F4"
                            border.width: 1
                            border.color: root.theme.dark ? "#7F3B3B" : "#F2B8B8"

                            ColumnLayout {
                                id: sensitiveColumn
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    text: "敏感个人信息与系统能力（重点明示）"
                                    color: root.theme.dark ? "#FFA8A8" : "#B91C1C"
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "• 剪贴板（敏感信息，重点明示）：目的——仅在您登录后主动点击用户手册中的「一键复制」时，把公开的 C 协议示例代码复制给您粘贴到其他应用；方式——只写入、不读取，本应用不会调用任何系统剪贴板读取接口，不获取、不收集、不保存、不上传您剪贴板中的任何内容；范围——仅写入所选中的公开示例代码文本，不涉及您的个人数据，未登录或未主动点击时不会访问剪贴板。\n"
                                        + "• 特定类型传感器 / 传感器列表：本应用不申请、不读取任何传感器或传感器列表；全屏手柄仅请求窗口横屏显示方向，不采集传感器数据。\n"
                                        + "• 蓝牙设备信息（含名称与 MAC 地址）：仅在您主动使用蓝牙调试时用于本机扫描与连接，不上传。\n"
                                        + "• 账号、头像与相册图片：本地账号、昵称、签名与头像仅存于设备私有目录；登录 / 注册前需您主动勾选同意本政策；更换头像前会再次弹窗告知访问本地图片的目的、方式与范围，仅在您同意并主动选择图片后读取所选图片，不上传。\n"
                                        + "• 实时视频与声音：仅在您主动点击「视频 / 声音」开启且设备连接成功后，接收对端设备推送的画面与声音并在本机显示 / 播放；不录制、不保存、不上传，也不采集本机摄像头与麦克风。\n"
                                        + "• 通信内容：TCP / UDP / 蓝牙调试数据仅在本机与目标设备间直连传输，不回传我方服务器。"
                                    color: root.theme.textPrimary
                                    font.pixelSize: 13
                                    lineHeight: 1.55
                                    wrapMode: Text.Wrap
                                }
                            }
                        }

                        // ---------------- 突出链接（打开线上中文静态 HTML 政策页） ----------------
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 58
                            radius: 10
                            color: root.theme.primarySoft
                            border.width: 1
                            border.color: root.theme.primary

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14

                                Text {
                                    Layout.fillWidth: true
                                    text: "阅读《WA+ 隐私政策》全文（处理目的、方式、范围）"
                                    color: root.theme.primary
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                }
                                Text {
                                    text: "查看 ›"
                                    color: root.theme.primary
                                    font.pixelSize: 13
                                    font.weight: Font.Bold
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Qt.openUrlExternally(settingsBridge.privacyPolicyUrl)
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "线上静态政策页：<a href=\"" + settingsBridge.privacyPolicyUrl + "\">" + settingsBridge.privacyPolicyUrl + "</a>"
                            color: root.theme.textSecondary
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                            textFormat: Text.RichText
                            onLinkActivated: function(link) { Qt.openUrlExternally(link) }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "点击「同意并继续」即表示已阅读并同意《WA+ 隐私政策》；若不同意，请点击「不同意并退出」。"
                            color: root.theme.textSecondary
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ElaButton {
                    Layout.fillWidth: true
                    theme: root.theme
                    primary: false
                    danger: true
                    text: "不同意并退出"
                    onClicked: Qt.quit()
                }
                ElaButton {
                    Layout.fillWidth: true
                    theme: root.theme
                    primary: true
                    text: "同意并继续"
                    onClicked: settingsBridge.acceptPrivacy()
                }
            }
        }
    }
}
