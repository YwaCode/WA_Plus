import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

/**
 * 设置页（现代移动端风格）：
 * 账号资料卡（头像 / 昵称 / 签名 / 登录注册 / 编辑 / 换头像 / 退出）
 * + 外观（深色模式）+ 关于 + 本地数据（清空确认），底部抽屉完成登录注册与资料编辑。
 */
Item {
    id: page
    property QtObject theme

    // ---------------- 账号操作 ----------------
    function openAuth(mode) {
        authSheet.mode = mode
        authSheet.authAccount = mode === "login" ? accountBridge.rememberedAccount : ""
        authSheet.authUsername = ""
        authSheet.authEmail = ""
        authSheet.authPassword = ""
        authSheet.authRemember = true
        authSheet.errorText = ""
        authSheet.open()
    }

    function submitAuth() {
        authSheet.errorText = ""
        var ok = false
        if (authSheet.mode === "login")
            ok = accountBridge.login(authSheet.authAccount, authSheet.authPassword, authSheet.authRemember)
        else
            ok = accountBridge.registerAccount(authSheet.authUsername, authSheet.authEmail, authSheet.authPassword)
        if (!ok)
        {
            authSheet.errorText = accountBridge.lastError
            return
        }
        authSheet.authPassword = ""
        authSheet.close()
    }

    function openProfile() {
        profileSheet.editNickname = accountBridge.nickname
        profileSheet.editSignature = accountBridge.signature
        profileSheet.errorText = ""
        profileSheet.open()
    }

    function saveProfile() {
        if (!accountBridge.updateProfile(profileSheet.editNickname, profileSheet.editSignature))
        {
            profileSheet.errorText = accountBridge.lastError
            return
        }
        profileSheet.close()
    }

    function chooseAvatar() {
        avatarDialog.open()
    }

    FileDialog {
        id: avatarDialog
        title: "选择头像"
        nameFilters: ["图片 (*.jpg *.jpeg *.png *.webp *.bmp)"]
        onAccepted: {
            if (!accountBridge.setAvatarFromUrl(selectedFile))
                profileSheet.errorText = accountBridge.lastError
        }
    }

    ScrollView {
        id: settingsScroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            width: Math.min(settingsScroll.availableWidth, 560)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 12

            // ---------------- 账号卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                Layout.topMargin: 10
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: accountColumn.implicitHeight + 28

                ColumnLayout {
                    id: accountColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 64
                            radius: 32
                            clip: true
                            color: "#FFFFFF"
                            border.width: 1
                            border.color: page.theme.cardBorder

                            Image {
                                anchors.fill: parent
                                source: accountBridge.avatarPath.length > 0
                                    ? accountBridge.avatarPath : "qrc:/icons/WAjpg.jpg"
                                fillMode: Image.PreserveAspectCrop
                                sourceSize.width: 128
                                sourceSize.height: 128
                                cache: false
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            Text {
                                Layout.fillWidth: true
                                text: accountBridge.loggedIn
                                    ? (accountBridge.nickname.length > 0 ? accountBridge.nickname : accountBridge.username)
                                    : "未登录"
                                color: page.theme.textPrimary
                                font.pixelSize: 17
                                font.weight: Font.Bold
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: accountBridge.loggedIn
                                    ? (accountBridge.signature.length > 0 ? accountBridge.signature : "账号：" + accountBridge.username)
                                    : "登录后可设置头像、昵称与个性签名"
                                color: page.theme.textSecondary
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }

                        IconButton {
                            visible: accountBridge.loggedIn
                            theme: page.theme
                            icon: "edit"
                            size: 34
                            onClicked: page.openProfile()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: !accountBridge.loggedIn

                        ElaButton {
                            Layout.fillWidth: true
                            theme: page.theme
                            primary: true
                            text: "登录 / 注册"
                            onClicked: page.openAuth("login")
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        visible: accountBridge.loggedIn

                        ElaButton {
                            Layout.fillWidth: true
                            theme: page.theme
                            primary: false
                            small: true
                            text: "更换头像"
                            onClicked: page.chooseAvatar()
                        }
                        ElaButton {
                            Layout.fillWidth: true
                            theme: page.theme
                            primary: false
                            small: true
                            text: "编辑资料"
                            onClicked: page.openProfile()
                        }
                        ElaButton {
                            Layout.fillWidth: true
                            theme: page.theme
                            primary: false
                            danger: true
                            small: true
                            text: "退出登录"
                            onClicked: accountBridge.logout()
                        }
                    }
                }
            }

            // ---------------- 外观 / 关于 列表卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: infoColumn.implicitHeight

                ColumnLayout {
                    id: infoColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    spacing: 0

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 64
                        color: "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 12

                            Rectangle {
                                Layout.preferredWidth: 36
                                Layout.preferredHeight: 36
                                radius: 11
                                color: page.theme.primarySoft
                                AppIcon {
                                    anchors.centerIn: parent
                                    name: "moon"
                                    size: 18
                                    color: page.theme.primary
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    text: "深色模式"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 14
                                    font.weight: Font.Medium
                                }
                                Text {
                                    text: "界面配色跟随系统偏好"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 11
                                }
                            }
                            ElaSwitch {
                                theme: page.theme
                                checked: settingsBridge.darkMode
                                onToggled: function(value) { settingsBridge.darkMode = value }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: 14
                        Layout.rightMargin: 14
                        Layout.preferredHeight: 1
                        color: page.theme.divider
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 50
                        color: "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14

                            Text {
                                Layout.fillWidth: true
                                text: "版本"
                                color: page.theme.textPrimary
                                font.pixelSize: 14
                            }
                            Text {
                                text: "WA+ " + settingsBridge.appVersion
                                color: page.theme.textSecondary
                                font.pixelSize: 13
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: 14
                        Layout.rightMargin: 14
                        Layout.preferredHeight: 1
                        color: page.theme.divider
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 50
                        color: "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14

                            Text {
                                Layout.fillWidth: true
                                text: "运行平台"
                                color: page.theme.textPrimary
                                font.pixelSize: 14
                            }
                            Text {
                                text: "Android · Qt 6.8.3"
                                color: page.theme.textSecondary
                                font.pixelSize: 13
                            }
                        }
                    }
                }
            }

            // ---------------- 本地数据卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: dataColumn.implicitHeight + 28

                ColumnLayout {
                    id: dataColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 14
                    spacing: 10

                    Text {
                        text: "本地数据"
                        color: page.theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "清空主题偏好、调试控件、波形通道绑定、接收缓存与本地账号 / 头像；不会影响系统或其他应用的数据。"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 48
                        radius: page.theme.radius
                        color: dataClearMouse.pressed ? page.theme.dangerSoft : page.theme.fieldBase
                        border.width: 1
                        border.color: page.theme.fieldBorder

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 10

                            Rectangle {
                                Layout.preferredWidth: 30
                                Layout.preferredHeight: 30
                                radius: 9
                                color: page.theme.dangerSoft
                                AppIcon {
                                    anchors.centerIn: parent
                                    name: "trash"
                                    size: 15
                                    color: page.theme.danger
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "清空本地数据"
                                color: page.theme.danger
                                font.pixelSize: 14
                                font.weight: Font.Medium
                            }
                            AppIcon {
                                name: "chevron"
                                size: 16
                                color: page.theme.textCategory
                            }
                        }

                        MouseArea {
                            id: dataClearMouse
                            anchors.fill: parent
                            onClicked: clearSheet.open()
                        }
                    }
                }
            }

            // 底部说明
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                Layout.bottomMargin: 24
                text: "WA+ Android · 图标与配色沿用 Windows 端资源（WA.ico / WAjpg.jpg）"
                color: page.theme.textCategory
                font.pixelSize: 11
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
        }
    }

    // ---------------- 登录 / 注册抽屉 ----------------
    BottomSheet {
        id: authSheet
        theme: page.theme
        property string mode: "login"
        property string authAccount: ""
        property string authUsername: ""
        property string authEmail: ""
        property string authPassword: ""
        property bool authRemember: true
        property string errorText: ""
        title: authSheet.mode === "login" ? "登录账号" : "注册新账号"

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 40
            radius: 20
            color: page.theme.fieldBase
            border.width: 1
            border.color: page.theme.fieldBorder

            RowLayout {
                anchors.fill: parent
                anchors.margins: 3
                spacing: 3

                Repeater {
                    model: [
                        { key: "login", label: "登录" },
                        { key: "register", label: "注册" }
                    ]

                    delegate: Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 17
                        color: authSheet.mode === modelData.key ? page.theme.primary : "transparent"

                        Text {
                            anchors.centerIn: parent
                            text: modelData.label
                            color: authSheet.mode === modelData.key
                                ? page.theme.primaryText : page.theme.textPrimary
                            font.pixelSize: 13
                            font.weight: authSheet.mode === modelData.key ? Font.Medium : Font.Normal
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                authSheet.mode = modelData.key
                                authSheet.errorText = ""
                            }
                        }
                    }
                }
            }
        }

        // 登录字段
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: authSheet.mode === "login"

            Text {
                text: "账号（用户名或邮箱）"
                color: page.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                Layout.fillWidth: true
                theme: page.theme
                text: authSheet.authAccount
                placeholderText: "输入用户名或邮箱"
                onTextEdited: authSheet.authAccount = text
            }
            Text {
                text: "密码"
                color: page.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                Layout.fillWidth: true
                theme: page.theme
                text: authSheet.authPassword
                echoMode: TextInput.Password
                placeholderText: "输入密码"
                onTextEdited: authSheet.authPassword = text
                onAccepted: page.submitAuth()
            }
            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: "记住登录状态"
                    color: page.theme.textPrimary
                    font.pixelSize: 13
                }
                ElaSwitch {
                    theme: page.theme
                    checked: authSheet.authRemember
                    onToggled: function(value) { authSheet.authRemember = value }
                }
            }
        }

        // 注册字段
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: authSheet.mode === "register"

            Text {
                text: "用户名"
                color: page.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                Layout.fillWidth: true
                theme: page.theme
                text: authSheet.authUsername
                placeholderText: "2-20 个字符"
                onTextEdited: authSheet.authUsername = text
            }
            Text {
                text: "邮箱"
                color: page.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                Layout.fillWidth: true
                theme: page.theme
                text: authSheet.authEmail
                placeholderText: "例如 name@example.com"
                inputMethodHints: Qt.ImhEmailCharactersOnly
                onTextEdited: authSheet.authEmail = text
            }
            Text {
                text: "密码"
                color: page.theme.textSecondary
                font.pixelSize: 12
            }
            ElaTextField {
                Layout.fillWidth: true
                theme: page.theme
                text: authSheet.authPassword
                echoMode: TextInput.Password
                placeholderText: "6-64 个字符"
                onTextEdited: authSheet.authPassword = text
                onAccepted: page.submitAuth()
            }
        }

        Text {
            visible: authSheet.errorText.length > 0
            Layout.fillWidth: true
            text: authSheet.errorText
            color: page.theme.danger
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Layout.topMargin: 2
            Layout.bottomMargin: 6

            Item { Layout.fillWidth: true }
            ElaButton {
                theme: page.theme
                primary: false
                text: "取消"
                onClicked: authSheet.close()
            }
            ElaButton {
                theme: page.theme
                primary: true
                text: authSheet.mode === "login" ? "登录" : "注册并登录"
                onClicked: page.submitAuth()
            }
        }
    }

    // ---------------- 编辑资料抽屉 ----------------
    BottomSheet {
        id: profileSheet
        theme: page.theme
        title: "编辑资料"
        property string editNickname: ""
        property string editSignature: ""
        property string errorText: ""

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 64
                Layout.preferredHeight: 64
                radius: 32
                clip: true
                color: "#FFFFFF"
                border.width: 1
                border.color: page.theme.cardBorder

                Image {
                    anchors.fill: parent
                    source: accountBridge.avatarPath.length > 0
                        ? accountBridge.avatarPath : "qrc:/icons/WAjpg.jpg"
                    fillMode: Image.PreserveAspectCrop
                    sourceSize.width: 128
                    sourceSize.height: 128
                    cache: false
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                ElaButton {
                    theme: page.theme
                    primary: false
                    small: true
                    text: "从相册选择头像"
                    onClicked: page.chooseAvatar()
                }
                Text {
                    Layout.fillWidth: true
                    text: "支持 jpg / png / webp / bmp，自动居中裁剪为方形"
                    color: page.theme.textSecondary
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }

        Text {
            text: "昵称"
            color: page.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: profileSheet.editNickname
            placeholderText: "最多 36 个字符（留空显示用户名）"
            onTextEdited: profileSheet.editNickname = text
        }

        Text {
            text: "个性签名"
            color: page.theme.textSecondary
            font.pixelSize: 12
        }
        ElaTextField {
            Layout.fillWidth: true
            theme: page.theme
            text: profileSheet.editSignature
            placeholderText: "最多 80 个字符"
            onTextEdited: profileSheet.editSignature = text
        }

        Text {
            visible: profileSheet.errorText.length > 0
            Layout.fillWidth: true
            text: profileSheet.errorText
            color: page.theme.danger
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Layout.topMargin: 2
            Layout.bottomMargin: 6

            Item { Layout.fillWidth: true }
            ElaButton {
                theme: page.theme
                primary: false
                text: "取消"
                onClicked: profileSheet.close()
            }
            ElaButton {
                theme: page.theme
                primary: true
                text: "保存"
                onClicked: page.saveProfile()
            }
        }
    }

    // ---------------- 清空确认抽屉 ----------------
    BottomSheet {
        id: clearSheet
        theme: page.theme
        title: "清空本地数据"

        Text {
            Layout.fillWidth: true
            text: "将清空主题偏好、调试控件、波形通道绑定、接收缓存与本地账号 / 头像，操作不可撤销，确定继续？"
            color: page.theme.textSecondary
            font.pixelSize: 13
            wrapMode: Text.Wrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Layout.topMargin: 4
            Layout.bottomMargin: 6

            Item { Layout.fillWidth: true }
            ElaButton {
                theme: page.theme
                primary: false
                text: "取消"
                onClicked: clearSheet.close()
            }
            ElaButton {
                theme: page.theme
                primary: false
                danger: true
                text: "确定清空"
                onClicked: {
                    settingsBridge.clearLocalData()
                    clearSheet.close()
                }
            }
        }
    }
}
