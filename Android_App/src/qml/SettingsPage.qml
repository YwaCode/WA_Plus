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
        authSheet.authAgreed = false
        authSheet.errorText = ""
        authSheet.open()
    }

    function submitAuth() {
        authSheet.errorText = ""
        // 登录 / 注册前必须由用户主动勾选同意《隐私政策》，不默认同意
        if (!authSheet.authAgreed)
        {
            authSheet.errorText = "请先阅读并勾选同意《WA+ 隐私政策》后再" + (authSheet.mode === "login" ? "登录" : "注册")
            return
        }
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
        // 访问本地相册 / 文件前先弹出目的与范围提示，用户明确同意后才打开系统选择器
        avatarConsentSheet.open()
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

            // ---------------- 用户使用手册入口 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: 72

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
                            name: "book"
                            size: 19
                            color: page.theme.primary
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            text: "用户使用手册 · 上下位机 C 协议"
                            color: page.theme.textPrimary
                            font.pixelSize: 14
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }
                        Text {
                            text: "接收解析 / 上传发送两大类，Ywa 例程可一键复制"
                            color: page.theme.textSecondary
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }
                    AppIcon {
                        name: "chevron"
                        size: 16
                        color: page.theme.textCategory
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: manualView.open()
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
                        implicitHeight: 52
                        color: "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 10

                            Text {
                                text: "检查更新"
                                color: page.theme.primary
                                font.pixelSize: 14
                                font.weight: Font.Medium
                            }
                            Text {
                                Layout.fillWidth: true
                                text: updateBridge.checking ? "检查中…" : updateBridge.statusText
                                color: page.theme.textSecondary
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignRight
                                elide: Text.ElideMiddle
                            }
                            Text {
                                text: "›"
                                color: page.theme.primary
                                font.pixelSize: 16
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: !updateBridge.checking
                            onClicked: updateBridge.checkNow()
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

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.leftMargin: 14
                        Layout.rightMargin: 14
                        Layout.preferredHeight: 1
                        color: page.theme.divider
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 52
                        color: "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14

                            Text {
                                Layout.fillWidth: true
                                text: "隐私政策"
                                color: page.theme.primary
                                font.pixelSize: 14
                                font.weight: Font.Medium
                            }
                            Text {
                                text: "查看 ›"
                                color: page.theme.primary
                                font.pixelSize: 13
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: Qt.openUrlExternally(settingsBridge.privacyPolicyUrl)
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
        property bool authAgreed: false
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

        // 隐私政策勾选：默认不勾选，必须用户主动勾选后才能登录 / 注册
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: agreeRow.implicitHeight + 16
            radius: 10
            color: page.theme.fieldBase
            border.width: 1
            border.color: authSheet.authAgreed ? page.theme.primary : page.theme.fieldBorder

            RowLayout {
                id: agreeRow
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                Rectangle {
                    Layout.preferredWidth: 20
                    Layout.preferredHeight: 20
                    radius: 5
                    color: authSheet.authAgreed ? page.theme.primary : "transparent"
                    border.width: 1.5
                    border.color: authSheet.authAgreed ? page.theme.primary : page.theme.textCategory

                    AppIcon {
                        anchors.centerIn: parent
                        visible: authSheet.authAgreed
                        name: "check"
                        size: 13
                        color: page.theme.primaryText
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            authSheet.authAgreed = !authSheet.authAgreed
                            authSheet.errorText = ""
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: "我已阅读并同意《WA+ 隐私政策》"
                    color: page.theme.textPrimary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            authSheet.authAgreed = !authSheet.authAgreed
                            authSheet.errorText = ""
                        }
                    }
                }

                Text {
                    text: "查看 ›"
                    color: page.theme.primary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    MouseArea {
                        anchors.fill: parent
                        onClicked: Qt.openUrlExternally(settingsBridge.privacyPolicyUrl)
                    }
                }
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
                enabled: authSheet.authAgreed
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

    // ---------------- 更换头像：访问本地相册 / 文件前的明示提示 ----------------
    BottomSheet {
        id: avatarConsentSheet
        theme: page.theme
        title: "访问本地图片用于设置头像"

        Text {
            Layout.fillWidth: true
            text: "• 处理目的：仅用于将您选择的图片设置为当前账号的本地头像。\n"
                + "• 处理方式：通过系统图片选择器由您主动挑选一张图片，本应用仅读取您选中的这一张图片，并在设备本地裁剪为 256×256 方形头像保存。\n"
                + "• 处理范围：不浏览、不读取相册或本地文件中的其他图片，不申请读取整个相册 / 存储的权限，不上传、不共享。\n"
                + "• 您可以随时拒绝或取消；拒绝后仅无法更换头像，不影响其他功能。"
            color: page.theme.textPrimary
            font.pixelSize: 13
            lineHeight: 1.55
            wrapMode: Text.Wrap
        }
        Text {
            Layout.fillWidth: true
            text: "更多说明请查看《WA+ 隐私政策》"
            color: page.theme.primary
            font.pixelSize: 12
            font.weight: Font.Medium
            MouseArea {
                anchors.fill: parent
                onClicked: Qt.openUrlExternally(settingsBridge.privacyPolicyUrl)
            }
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
                onClicked: avatarConsentSheet.close()
            }
            ElaButton {
                theme: page.theme
                primary: true
                text: "同意并选择图片"
                onClicked: {
                    avatarConsentSheet.close()
                    avatarDialog.open()
                }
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

    // ---------------- 用户使用手册（下位机 C 语言协议） ----------------
    Rectangle {
        id: manualView
        anchors.fill: parent
        z: 20
        visible: false
        color: page.theme.windowBase

        // category: 0 = 下位机解析手机端指令；1 = 下位机上传数据到上位机
        property int category: 0
        property int section: 0
        property string toastText: ""
        readonly property string codeRxControls: settingsBridge.manualCode("rx_controls")
        readonly property string codeRxGamepad: settingsBridge.manualCode("rx_gamepad")
        readonly property string codeRxFull: settingsBridge.manualCode("rx_full")
        readonly property string codeTxFireWater: settingsBridge.manualCode("tx_firewater")
        readonly property string codeTxKeyValue: settingsBridge.manualCode("tx_keyvalue")
        readonly property string codeTxVideo: settingsBridge.manualCode("tx_video")
        readonly property string codeTxAudio: settingsBridge.manualCode("tx_audio")
        readonly property string codeTxFull: settingsBridge.manualCode("tx_full")
        readonly property var tabsRx: ["协议速查", "按键 / 滑条", "手柄组合帧", "完整接收框架"]
        readonly property var tabsTx: ["上传格式速查", "FireWater 多通道", "KeyValue 键值对", "实时视频 / 音频", "完整发送框架"]

        function open() {
            manualView.category = 0
            manualView.section = 0
            manualView.toastText = ""
            manualView.visible = true
        }
        function showCopied() {
            manualView.toastText = "已复制到剪贴板"
            copyToastTimer.restart()
        }
        function showCopyDenied() {
            manualView.toastText = accountBridge.loggedIn ? "复制失败，请稍后重试" : "请先在「设置」登录后再一键复制"
            copyToastTimer.restart()
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // 顶部返回栏
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 56
                color: page.theme.cardBase

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 14
                    spacing: 6

                    IconButton {
                        theme: page.theme
                        icon: "chevron"
                        size: 34
                        rotation: 180
                        onClicked: manualView.visible = false
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "用户使用手册 · 上下位机 C 协议"
                        color: page.theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                }
            }

            // 两大类切换：① 接收解析 ② 上传发送
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 12
                Layout.rightMargin: 12
                implicitHeight: 56
                color: page.theme.windowBase

                RowLayout {
                    anchors.fill: parent
                    spacing: 8

                    Repeater {
                        model: [
                            { title: "① 接收 · 解析手机端指令", tip: "手机 → 下位机" },
                            { title: "② 发送 · 上传数据到上位机", tip: "下位机 → 手机 / PC" }
                        ]
                        delegate: Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46
                            radius: 10
                            color: manualView.category === index
                                ? page.theme.primary : page.theme.cardBase
                            border.width: manualView.category === index ? 0 : 1
                            border.color: page.theme.cardBorder

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 1
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.title
                                    color: manualView.category === index
                                        ? page.theme.primaryText : page.theme.textPrimary
                                    font.pixelSize: 12
                                    font.weight: manualView.category === index
                                        ? Font.Bold : Font.Medium
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.tip
                                    color: manualView.category === index
                                        ? page.theme.primaryText : page.theme.textSecondary
                                    font.pixelSize: 10
                                    opacity: 0.82
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    manualView.category = index
                                    manualView.section = 0
                                }
                            }
                        }
                    }
                }
            }

            // 子章节胶囊
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 48
                color: page.theme.windowBase

                Flickable {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    contentWidth: tabsRow.implicitWidth
                    contentHeight: 48
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    RowLayout {
                        id: tabsRow
                        height: 48
                        spacing: 8

                        Repeater {
                            model: manualView.category === 0
                                ? manualView.tabsRx : manualView.tabsTx
                            delegate: Rectangle {
                                Layout.preferredHeight: 32
                                Layout.preferredWidth: labelText.implicitWidth + 24
                                radius: 16
                                color: manualView.section === index
                                    ? page.theme.primary : page.theme.cardBase
                                border.width: manualView.section === index ? 0 : 1
                                border.color: page.theme.cardBorder

                                Text {
                                    id: labelText
                                    anchors.centerIn: parent
                                    text: modelData
                                    color: manualView.section === index
                                        ? page.theme.primaryText : page.theme.textSecondary
                                    font.pixelSize: 12
                                    font.weight: manualView.section === index
                                        ? Font.Medium : Font.Normal
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: manualView.section = index
                                }
                            }
                        }
                    }
                }
            }

            // 手册正文
            ScrollView {
                id: manualScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                ColumnLayout {
                    width: Math.min(manualScroll.availableWidth, 640)
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 12
                    Layout.topMargin: 4
                    Layout.bottomMargin: 24

                    // ===== 接收类 0. 协议速查 =====
                    ColumnLayout {
                        visible: manualView.category === 0 && manualView.section === 0
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: col1.implicitHeight + 28

                            ColumnLayout {
                                id: col1
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 8

                                Text {
                                    text: "一、接收链路与帧格式（手机 → 下位机）"
                                    color: page.theme.primary
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "手机端通过 TCP 客户端 / TCP 服务端 / UDP / 蓝牙 SPP 发送的都是 UTF-8 纯文本指令，下位机把链路当作串口字节流按行解析即可。在各控件的编辑抽屉中勾选「追加换行」后，每帧以 \\r\\n 结尾；不勾选时可用空闲超时切帧。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "推荐模板速查：\n· 调试按键：按下 K:1 / 松开 K:0 → 下位机解析 K:<id>:<0|1>\n· 调试滑条：S:%1 → 下位机解析 S:<数值>\n· 手柄轮盘：J:%3,%4,%5 → 下位机解析 J:x,y,技能串\n· 手柄技能：K:1 / K:0（或独立指令 1 / 0）"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.5
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: col2.implicitHeight + 28

                            ColumnLayout {
                                id: col2
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 8

                                Text {
                                    text: "二、调试页控件指令怎么来的"
                                    color: page.theme.primary
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "· 按键：按下发送 command（默认 \"1\"），松开发送 releaseCommand（默认 \"0\"）；开启长按连发后按住期间按间隔重复发送 command。改成 K:1 / K:0 即可区分是几号按键。\n· 滑动条：把指令模板里的 %1 替换成实时数值后发送（默认模板 \"%1\" 即直接发数字，例如 64）；改成 S:%1 便于下位机区分通道。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.5
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "实际发出示例：K:1\\r\\n  →  K:0\\r\\n  →  S:64\\r\\n"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: col3.implicitHeight + 28

                            ColumnLayout {
                                id: col3
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 8

                                Text {
                                    text: "三、手柄摇杆与技能实时指令"
                                    color: page.theme.primary
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "轮盘指令模板支持 5 个占位符（在手柄编辑抽屉里设置）：\n· %1 角度 0~359（0° = 正右，逆时针增大）\n· %2 力度 0~100（中心 8% 死区内为 0）\n· %3 横向 X -100~100（向右为正）\n· %4 纵向 Y -100~100（向上为正）\n· %5 当前按住的技能序号串：0 = 无，1 = 技能1，1+2 = 技能1与技能2同时按住"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.5
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "发送节奏：按住轮盘时按设定间隔持续发送（默认 50ms 可调），手指拖动时最快每 25ms 即时补发一帧；技能按钮可多指同时按住、各自独立发送指令，且技能状态变化会立刻同步进下一帧 %5。\n推荐组合模板：J:%3,%4,%5（或 J:%1,%2,%5），一帧就能同时拿到实时摇杆和技能状态，例如 J:70,70,1+2\\r\\n。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.5
                                }
                            }
                        }
                    }

                    // ===== 接收类 1. 按键 / 滑条 C 解析 =====
                    ColumnLayout {
                        visible: manualView.category === 0 && manualView.section === 1
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: intro1.implicitHeight + 28

                            ColumnLayout {
                                id: intro1
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                Text {
                                    Layout.fillWidth: true
                                    text: "手机端把按键设为 K:1 / K:0、滑条设为 S:%1 后，下位机直接复制下面代码并实现 Ywa_RxControlsOnKey / Ywa_RxControlsOnSlider 两个回调即可；若保持默认模板（1 / 0 与纯数值），代码里的第三种分支也能兼容。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }

                        ManualCodeBlock {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            theme: page.theme
                            title: "Ywa_ProtocolRxControls.c · 按键与滑动条解析"
                            code: manualView.codeRxControls
                            onCopied: manualView.showCopied()
                            onCopyDenied: manualView.showCopyDenied()
                        }
                    }

                    // ===== 接收类 2. 手柄组合帧 C 解析 =====
                    ColumnLayout {
                        visible: manualView.category === 0 && manualView.section === 2
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: intro2.implicitHeight + 28

                            ColumnLayout {
                                id: intro2
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                Text {
                                    Layout.fillWidth: true
                                    text: "手柄轮盘模板设为 J:%3,%4,%5 后，每帧都带回 X / Y 与按住技能串（如 1+2）。下面代码把技能串解析为位掩码，并自动对比上一帧推导出哪些技能刚按下或松开，实现「边推摇杆边放技能」的多指并发。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }

                        ManualCodeBlock {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            theme: page.theme
                            title: "Ywa_ProtocolRxGamepad.c · 摇杆 + 技能组合帧解析"
                            code: manualView.codeRxGamepad
                            onCopied: manualView.showCopied()
                            onCopyDenied: manualView.showCopyDenied()
                        }
                    }

                    // ===== 接收类 3. 完整接收框架 =====
                    ColumnLayout {
                        visible: manualView.category === 0 && manualView.section === 3
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: intro3.implicitHeight + 28

                            ColumnLayout {
                                id: intro3
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                Text {
                                    Layout.fillWidth: true
                                    text: "不想分开集成时，直接复制这份完整接收框架：每收到一个字节调用 Ywa_RxFullPushByte(byte)，帧凑齐后自动分发到按键、滑条、摇杆与技能回调；未勾选「追加换行」时可在空闲超时调用 Ywa_RxFullFlush()。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }

                        ManualCodeBlock {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            theme: page.theme
                            title: "Ywa_ProtocolRxFull.c · 完整行缓冲与统一分发"
                            code: manualView.codeRxFull
                            onCopied: manualView.showCopied()
                            onCopyDenied: manualView.showCopyDenied()
                        }
                    }

                    // ===== 发送类 0. 上传格式速查 =====
                    ColumnLayout {
                        visible: manualView.category === 1 && manualView.section === 0
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: txCol1.implicitHeight + 28

                            ColumnLayout {
                                id: txCol1
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 8

                                Text {
                                    text: "一、上传链路与共同约定（下位机 → 手机 / PC）"
                                    color: page.theme.primary
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "下位机通过同一个 TCP / UDP / 蓝牙 SPP / 串口链路，把传感器或状态数据以 UTF-8 纯文本行上传。上位机按 '\\n' 切帧并自动去掉尾部 '\\r'，所以每帧务必以 \\r\\n 结尾；建议发送周期 20~100ms（10~50Hz）。\n实时视频 / 音频属于二进制帧，不按文本行解析：TCP 统一为 [4 字节大端长度 + 负载]，视频负载为完整 JPEG（FF D8 开头），音频负载为 YAUD 包；UDP 视频用 'YV' 10 字节分片头，UDP 音频直接发一个 YAUD 数据报。详见「实时视频 / 音频」章节。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "上位机调试页「数据格式」必须与下位机发送格式一致：\n· FireWater 多通道 → 只认数值列表，通道自动命名 ch0、ch1、ch2……\n· KeyValue 键值对 → 按「通道名=数值」匹配，通道名首次出现即建通道"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.5
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: txCol2.implicitHeight + 28

                            ColumnLayout {
                                id: txCol2
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 8

                                Text {
                                    text: "二、FireWater 多通道格式"
                                    color: page.theme.primary
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "格式：<any>:ch0,ch1,ch2,...\\r\\n  或  ch0,ch1,ch2,...\\r\\n\n上位机取「最后一个冒号」之后的文本作为数据区，逗号与空格分隔，所有字段都必须是纯数值。\n示例：Ywa:12.345,45.600,-8.200\\r\\n  →  ch0=12.345  ch1=45.600  ch2=-8.200"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.5
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "注意：不能写 12.3V、abc、nan、inf 这类非纯数值字段，否则整帧会被丢弃；通道顺序即数组下标顺序，每帧通道数建议固定。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: txCol3.implicitHeight + 28

                            ColumnLayout {
                                id: txCol3
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 8

                                Text {
                                    text: "三、KeyValue 键值对格式"
                                    color: page.theme.primary
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "格式：通道名=数值,通道名=数值,...\\r\\n（逗号、分号、空格均可作分隔符）\n示例：temp=36.5,volt=12.0,rpm=1200\\r\\n\n上位机首次见到某个通道名时自动新增一条曲线，之后按名字匹配，没发的通道自动补 0。"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.5
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "注意：通道名只用英文字母 / 数字 / 下划线，禁止空格、逗号、分号、冒号、等号；通道名与数量从头到尾保持固定，否则上位机通道列表会不断增长。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }
                    }

                    // ===== 发送类 1. FireWater 多通道 =====
                    ColumnLayout {
                        visible: manualView.category === 1 && manualView.section === 1
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: txIntro1.implicitHeight + 28

                            ColumnLayout {
                                id: txIntro1
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                Text {
                                    Layout.fillWidth: true
                                    text: "手机端调试页选「FireWater 多通道」时，实现 Ywa_TxFireWaterWrite() 后调用 Ywa_TxFireWaterSendChannels(values, count) 或 Ywa_TxFireWaterTick() 即可上传；默认发出 Ywa:12.345,45.600\\r\\n，上位机自动画 ch0、ch1 曲线。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }

                        ManualCodeBlock {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            theme: page.theme
                            title: "Ywa_ProtocolTxFireWater.c · 多通道数值帧上传"
                            code: manualView.codeTxFireWater
                            onCopied: manualView.showCopied()
                            onCopyDenied: manualView.showCopyDenied()
                        }
                    }

                    // ===== 发送类 2. KeyValue 键值对 =====
                    ColumnLayout {
                        visible: manualView.category === 1 && manualView.section === 2
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: txIntro2.implicitHeight + 28

                            ColumnLayout {
                                id: txIntro2
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                Text {
                                    Layout.fillWidth: true
                                    text: "手机端调试页选「KeyValue 键值对」时使用本例程：构造 Ywa_TxChannel_t 通道数组（如 temp / volt / rpm），调用 Ywa_TxKeyValueSendFrame() 即可发出带名字的通道帧，并自动校验通道名与数值合法性。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }

                        ManualCodeBlock {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            theme: page.theme
                            title: "Ywa_ProtocolTxKeyValue.c · 键值对通道帧上传"
                            code: manualView.codeTxKeyValue
                            onCopied: manualView.showCopied()
                            onCopyDenied: manualView.showCopyDenied()
                        }
                    }

                    // ===== 发送类 3. 实时视频 / 音频上传（二进制帧） =====
                    ColumnLayout {
                        visible: manualView.category === 1 && manualView.section === 3
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: txVideoIntro.implicitHeight + 28

                            ColumnLayout {
                                id: txVideoIntro
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                spacing: 8

                                Text {
                                    text: "一、实时视频 / 音频上传协议（下位机 → 手机 / PC）"
                                    color: page.theme.primary
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "手机端在调试页进入「手柄控制台」后点击顶栏「视频」「声音」即可接收（同一套协议电脑端实时视频页 / 音频播放同样识别）。下位机只需把采集到的 JPEG 与 PCM 按下面格式发出："
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "· TCP / TCP 服务端：每帧 = [4 字节大端长度 len] + [负载 len 字节]。\n"
                                        + "  – 视频负载：完整 JPEG（FF D8 开头、FF D9 结尾），单帧 ≤ 8MB，建议 10~20 fps；\n"
                                        + "  – 音频负载：YAUD 包（见下），建议每 20~40ms 发一包。\n"
                                        + "· UDP 视频：每个数据报 = 'Y''V' + 帧序号(4B 大端) + 分片序号(2B 大端) + 分片总数(2B 大端) + 分片数据，单片载荷 ≤ 1200 字节；分片对象是完整 TCP 帧包（含 4 字节长度头），接收端按帧序号重组。\n"
                                        + "· UDP 音频：直接把一个完整 YAUD 包作为一个数据报发出，不需要分片。\n"
                                        + "· YAUD 音频包 = 'Y''A''U''D'(4B) + 采样率(4B 大端，如 16000) + 声道数(1B，1/2) + 采样格式(1B) + PCM 数据。采样格式按 Qt6 QAudioFormat::SampleFormat：1=UInt8，2=Int16（最常用），4=Float32（Android 不支持 Int32=3）。\n"
                                        + "· 注意：视频 / 音频是二进制数据，不要混入文本行解析；手机端「画质」档位只影响本机解码缩放，不改变下位机上传分辨率。"
                                    color: page.theme.textPrimary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.5
                                }
                            }
                        }

                        ManualCodeBlock {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            theme: page.theme
                            title: "Ywa_ProtocolTxVideo.c · JPEG 视频帧 TCP 长度帧 / UDP YV 分片上传"
                            code: manualView.codeTxVideo
                            onCopied: manualView.showCopied()
                            onCopyDenied: manualView.showCopyDenied()
                        }

                        ManualCodeBlock {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            theme: page.theme
                            title: "Ywa_ProtocolTxAudio.c · YAUD PCM 音频包封装与上传"
                            code: manualView.codeTxAudio
                            onCopied: manualView.showCopied()
                            onCopyDenied: manualView.showCopyDenied()
                        }
                    }

                    // ===== 发送类 4. 完整上传调度框架 =====
                    ColumnLayout {
                        visible: manualView.category === 1 && manualView.section === 4
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            radius: page.theme.radiusLarge
                            color: page.theme.cardBase
                            border.width: 1
                            border.color: page.theme.cardBorder
                            implicitHeight: txIntro3.implicitHeight + 28

                            ColumnLayout {
                                id: txIntro3
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 14
                                Text {
                                    Layout.fillWidth: true
                                    text: "一份代码同时支持两种文本上传格式，运行期用 Ywa_TxFullSetFormat() 切换，并带周期节流、成功帧数与失败帧数统计；可与「接收类」的 Ywa_ProtocolRxFull.c 并存，组成完整双向调试系统。"
                                    color: page.theme.textSecondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }

                        ManualCodeBlock {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            theme: page.theme
                            title: "Ywa_ProtocolTxFull.c · 完整上传调度框架"
                            code: manualView.codeTxFull
                            onCopied: manualView.showCopied()
                            onCopyDenied: manualView.showCopyDenied()
                        }
                    }
                }
            }
        }

        // 复制成功提示
        Rectangle {
            id: copyToast
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 28
            visible: manualView.toastText.length > 0
            radius: 20
            color: page.theme.dark ? "#2A3444" : "#1F2937"
            implicitWidth: copyToastText.implicitWidth + 36
            implicitHeight: 38

            Text {
                id: copyToastText
                anchors.centerIn: parent
                text: manualView.toastText
                color: "#FFFFFF"
                font.pixelSize: 13
            }
        }
        Timer {
            id: copyToastTimer
            interval: 1800
            repeat: false
            onTriggered: manualView.toastText = ""
        }

    }

}
