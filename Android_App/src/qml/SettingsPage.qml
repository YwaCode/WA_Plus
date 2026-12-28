import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

/**
 * 设置页：账号（登录 / 注册 / 编辑资料 / 从本地相册选头像）、外观深浅模式、关于信息与清空本地数据。
 */
Item {
    id: page
    property QtObject theme

    // ---------------- 账号操作 ----------------
    function openAuth(mode) {
        authOverlay.mode = mode
        authOverlay.authAccount = mode === "login" ? accountBridge.rememberedAccount : ""
        authOverlay.authUsername = ""
        authOverlay.authEmail = ""
        authOverlay.authPassword = ""
        authOverlay.authRemember = true
        authOverlay.errorText = ""
        authOverlay.visible = true
    }

    function submitAuth() {
        authOverlay.errorText = ""
        var ok = false
        if (authOverlay.mode === "login")
        {
            ok = accountBridge.login(authOverlay.authAccount, authOverlay.authPassword, authOverlay.authRemember)
        }
        else
        {
            ok = accountBridge.registerAccount(authOverlay.authUsername, authOverlay.authEmail, authOverlay.authPassword)
        }
        if (!ok)
        {
            authOverlay.errorText = accountBridge.lastError
            return
        }
        authOverlay.authPassword = ""
        authOverlay.visible = false
    }

    function openProfile() {
        profileOverlay.editNickname = accountBridge.nickname
        profileOverlay.editSignature = accountBridge.signature
        profileOverlay.errorText = ""
        profileOverlay.visible = true
    }

    function saveProfile() {
        if (!accountBridge.updateProfile(profileOverlay.editNickname, profileOverlay.editSignature))
        {
            profileOverlay.errorText = accountBridge.lastError
            return
        }
        profileOverlay.visible = false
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
            {
                profileOverlay.errorText = accountBridge.lastError
            }
        }
    }

    ScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        ColumnLayout {
            width: Math.min(scroll.availableWidth, 560)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 14

            // ---------------- 账号卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 14
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: accountColumn.implicitHeight + 36

                ColumnLayout {
                    id: accountColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    anchors.topMargin: 18
                    spacing: 10

                    // 头像：已登录且设置过头像时显示本地头像，否则用 WA+ 默认图
                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 84
                        Layout.preferredHeight: 84
                        radius: 42
                        clip: true
                        color: "#FFFFFF"
                        border.width: 2
                        border.color: page.theme.cardBorder

                        Image {
                            anchors.fill: parent
                            source: accountBridge.avatarPath.length > 0
                                ? accountBridge.avatarPath : "qrc:/icons/WAjpg.jpg"
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 168
                            sourceSize.height: 168
                            cache: false
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: accountBridge.loggedIn
                            ? (accountBridge.nickname.length > 0 ? accountBridge.nickname : accountBridge.username)
                            : "未登录"
                        color: page.theme.textPrimary
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: accountBridge.loggedIn
                            ? (accountBridge.signature.length > 0 ? accountBridge.signature : "账号：" + accountBridge.username)
                            : "登录后可设置头像、昵称与个性签名；账号与头像仅保存在本机"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 8
                        visible: !accountBridge.loggedIn

                        ElaButton {
                            theme: page.theme
                            primary: true
                            text: "登录 / 注册"
                            onClicked: page.openAuth("login")
                        }
                    }

                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 8
                        visible: accountBridge.loggedIn

                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: "编辑资料"
                            onClicked: page.openProfile()
                        }
                        ElaButton {
                            theme: page.theme
                            primary: false
                            small: true
                            text: "更换头像"
                            onClicked: page.chooseAvatar()
                        }
                        ElaButton {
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

            // ---------------- 外观卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: appearanceColumn.implicitHeight + 32

                ColumnLayout {
                    id: appearanceColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    Text {
                        text: "外观"
                        color: page.theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            Text {
                                text: "深色模式"
                                color: page.theme.textPrimary
                                font.pixelSize: 14
                            }
                            Text {
                                text: "配色跟随 Ela 浅色 / 深色主题"
                                color: page.theme.textSecondary
                                font.pixelSize: 12
                            }
                        }

                        ElaSwitch {
                            theme: page.theme
                            checked: settingsBridge.darkMode
                            onToggled: function(value) { settingsBridge.darkMode = value }
                        }
                    }
                }
            }

            // ---------------- 关于卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: aboutColumn.implicitHeight + 32

                ColumnLayout {
                    id: aboutColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 10

                    Text {
                        text: "关于"
                        color: page.theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: "运行平台"
                            color: page.theme.textSecondary
                            font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "Android · Qt 6.8.3"
                            color: page.theme.textPrimary
                            font.pixelSize: 13
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: page.theme.divider
                        opacity: 0.7
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: "版本"
                            color: page.theme.textSecondary
                            font.pixelSize: 13
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: settingsBridge.appVersion
                            color: page.theme.textPrimary
                            font.pixelSize: 13
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "与 Windows 端 WA+ 共用 TCP / UDP 通信协议与调试数据解析、命令格式，手机可直接连接桌面端服务端或下位机。"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }
            }

            // ---------------- 本地数据卡片 ----------------
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                radius: page.theme.radiusLarge
                color: page.theme.cardBase
                border.width: 1
                border.color: page.theme.cardBorder
                implicitHeight: dataColumn.implicitHeight + 32

                ColumnLayout {
                    id: dataColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    Text {
                        text: "本地数据"
                        color: page.theme.textPrimary
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "清空主题偏好、调试控件配置、波形通道绑定、接收缓存与本地账号 / 头像；不会影响系统或其他应用的数据。"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    ElaButton {
                        Layout.fillWidth: true
                        theme: page.theme
                        primary: false
                        danger: true
                        text: "清空本地数据"
                        onClicked: clearOverlay.visible = true
                    }
                }
            }

            // 底部说明
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.bottomMargin: 28
                text: "WA+ Android · 图标与配色沿用 Windows 端资源（WA.ico / WAjpg.jpg）"
                color: page.theme.textSecondary
                font.pixelSize: 12
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
            }
        }
    }

    // ---------------- 登录 / 注册浮层 ----------------
    Item {
        id: authOverlay
        anchors.fill: parent
        visible: false
        z: 22

        property string mode: "login"
        property string authAccount: ""
        property string authUsername: ""
        property string authEmail: ""
        property string authPassword: ""
        property bool authRemember: true
        property string errorText: ""

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.45

            MouseArea {
                anchors.fill: parent
                onClicked: authOverlay.visible = false
            }
        }

        Rectangle {
            width: Math.min(page.width - 40, 420)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            radius: 14
            color: page.theme.cardBase
            border.width: 1
            border.color: page.theme.cardBorder
            implicitHeight: authColumn.implicitHeight + 32
            clip: true

            ColumnLayout {
                id: authColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: authOverlay.mode === "login" ? "登录账号" : "注册新账号"
                        color: page.theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        small: true
                        text: "关闭"
                        onClicked: authOverlay.visible = false
                    }
                }

                // 登录 / 注册切换
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: page.theme.radius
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
                                radius: page.theme.radius - 2
                                color: authOverlay.mode === modelData.key ? page.theme.primary : "transparent"

                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    color: authOverlay.mode === modelData.key
                                        ? page.theme.primaryText : page.theme.textPrimary
                                    font.pixelSize: 13
                                    font.weight: authOverlay.mode === modelData.key ? Font.Medium : Font.Normal
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        authOverlay.mode = modelData.key
                                        authOverlay.errorText = ""
                                    }
                                }
                            }
                        }
                    }
                }

                // 登录字段
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    visible: authOverlay.mode === "login"

                    Text {
                        text: "账号（用户名或邮箱）"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: page.theme
                        text: authOverlay.authAccount
                        placeholderText: "输入用户名或邮箱"
                        onTextEdited: authOverlay.authAccount = text
                    }
                    Text {
                        text: "密码"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: page.theme
                        text: authOverlay.authPassword
                        echoMode: TextInput.Password
                        placeholderText: "输入密码"
                        onTextEdited: authOverlay.authPassword = text
                        onAccepted: page.submitAuth()
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            Layout.fillWidth: true
                            text: "记住登录状态（下次启动自动登录）"
                            color: page.theme.textPrimary
                            font.pixelSize: 13
                        }
                        ElaSwitch {
                            theme: page.theme
                            checked: authOverlay.authRemember
                            onToggled: function(value) { authOverlay.authRemember = value }
                        }
                    }
                }

                // 注册字段
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    visible: authOverlay.mode === "register"

                    Text {
                        text: "用户名"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: page.theme
                        text: authOverlay.authUsername
                        placeholderText: "2-20 个字符"
                        onTextEdited: authOverlay.authUsername = text
                    }
                    Text {
                        text: "邮箱"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: page.theme
                        text: authOverlay.authEmail
                        placeholderText: "例如 name@example.com"
                        inputMethodHints: Qt.ImhEmailCharactersOnly
                        onTextEdited: authOverlay.authEmail = text
                    }
                    Text {
                        text: "密码"
                        color: page.theme.textSecondary
                        font.pixelSize: 12
                    }
                    ElaTextField {
                        Layout.fillWidth: true
                        theme: page.theme
                        text: authOverlay.authPassword
                        echoMode: TextInput.Password
                        placeholderText: "6-64 个字符"
                        onTextEdited: authOverlay.authPassword = text
                        onAccepted: page.submitAuth()
                    }
                }

                Text {
                    visible: authOverlay.errorText.length > 0
                    Layout.fillWidth: true
                    text: authOverlay.errorText
                    color: page.theme.danger
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Item { Layout.fillWidth: true }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        text: "取消"
                        onClicked: authOverlay.visible = false
                    }
                    ElaButton {
                        theme: page.theme
                        primary: true
                        text: authOverlay.mode === "login" ? "登录" : "注册并登录"
                        onClicked: page.submitAuth()
                    }
                }
            }
        }
    }

    // ---------------- 编辑资料浮层 ----------------
    Item {
        id: profileOverlay
        anchors.fill: parent
        visible: false
        z: 22

        property string editNickname: ""
        property string editSignature: ""
        property string errorText: ""

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.45

            MouseArea {
                anchors.fill: parent
                onClicked: profileOverlay.visible = false
            }
        }

        Rectangle {
            width: Math.min(page.width - 40, 420)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            radius: 14
            color: page.theme.cardBase
            border.width: 1
            border.color: page.theme.cardBorder
            implicitHeight: profileColumn.implicitHeight + 32
            clip: true

            ColumnLayout {
                id: profileColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: "编辑资料"
                        color: page.theme.textPrimary
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        small: true
                        text: "关闭"
                        onClicked: profileOverlay.visible = false
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 60
                        Layout.preferredHeight: 60
                        radius: 30
                        clip: true
                        color: "#FFFFFF"
                        border.width: 1
                        border.color: page.theme.cardBorder

                        Image {
                            anchors.fill: parent
                            source: accountBridge.avatarPath.length > 0
                                ? accountBridge.avatarPath : "qrc:/icons/WAjpg.jpg"
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 120
                            sourceSize.height: 120
                            cache: false
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 5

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
                    text: profileOverlay.editNickname
                    placeholderText: "最多 36 个字符（留空显示用户名）"
                    onTextEdited: profileOverlay.editNickname = text
                }

                Text {
                    text: "个性签名"
                    color: page.theme.textSecondary
                    font.pixelSize: 12
                }
                ElaTextField {
                    Layout.fillWidth: true
                    theme: page.theme
                    text: profileOverlay.editSignature
                    placeholderText: "最多 80 个字符"
                    onTextEdited: profileOverlay.editSignature = text
                }

                Text {
                    visible: profileOverlay.errorText.length > 0
                    Layout.fillWidth: true
                    text: profileOverlay.errorText
                    color: page.theme.danger
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Item { Layout.fillWidth: true }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        text: "取消"
                        onClicked: profileOverlay.visible = false
                    }
                    ElaButton {
                        theme: page.theme
                        primary: true
                        text: "保存"
                        onClicked: page.saveProfile()
                    }
                }
            }
        }
    }

    // ---------------- 清空确认浮层 ----------------
    Item {
        id: clearOverlay
        anchors.fill: parent
        visible: false
        z: 20

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: 0.45

            MouseArea {
                anchors.fill: parent
                onClicked: clearOverlay.visible = false
            }
        }

        Rectangle {
            width: Math.min(page.width - 48, 380)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            radius: 14
            color: page.theme.cardBase
            border.width: 1
            border.color: page.theme.cardBorder
            implicitHeight: confirmColumn.implicitHeight + 32

            ColumnLayout {
                id: confirmColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 12

                Text {
                    text: "清空本地数据"
                    color: page.theme.textPrimary
                    font.pixelSize: 16
                    font.weight: Font.Bold
                }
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

                    Item { Layout.fillWidth: true }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        text: "取消"
                        onClicked: clearOverlay.visible = false
                    }
                    ElaButton {
                        theme: page.theme
                        primary: false
                        danger: true
                        text: "确定清空"
                        onClicked: {
                            settingsBridge.clearLocalData()
                            clearOverlay.visible = false
                        }
                    }
                }
            }
        }
    }
}
