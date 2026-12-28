#include "Ywa_LoginDialog.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLineEdit>
#include <QVBoxLayout>

#include "ElaCheckBox.h"
#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "Ywa_UserManager.h"

namespace
{
constexpr int kDialogWidth = 460;
constexpr int kLoginDialogHeight = 430;
constexpr int kRegisterDialogHeight = 600;
constexpr int kControlHeight = 46;
constexpr int kButtonHeight = 46;
constexpr int kFieldLabelPixelSize = 14;
constexpr int kMessageDisplayMsec = 2600;

// 创建“标签 + 输入框”的一行表单字段，返回可整体显示/隐藏的容器
QWidget* createField(QWidget* parent, const QString& label, const QString& placeholder, ElaLineEdit*& edit)
{
    auto* field = new QWidget(parent);
    auto* layout = new QVBoxLayout(field);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto* labelText = new ElaText(label, field);
    labelText->setTextPixelSize(kFieldLabelPixelSize);

    edit = new ElaLineEdit(field);
    edit->setFixedHeight(kControlHeight);
    QFont editFont = edit->font();
    editFont.setPixelSize(15);
    edit->setFont(editFont);
    edit->setPlaceholderText(placeholder);

    layout->addWidget(labelText);
    layout->addWidget(edit);
    return field;
}
} // namespace

Ywa_LoginDialog::Ywa_LoginDialog(QWidget* parent)
    : ElaDialog(parent)
{
    setWindowTitle(QStringLiteral("用户登录"));
    setWindowIcon(QIcon(QStringLiteral(":/logos/WA.ico")));
    setIsFixedSize(true);
    setWindowModality(Qt::ApplicationModal);
    // 小窗只保留关闭按钮
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);

    initUi();
    setRegisterMode(false);
}

Ywa_LoginDialog::~Ywa_LoginDialog() = default;

/**
 * @brief 构建登录 / 注册表单界面
 */
void Ywa_LoginDialog::initUi()
{
    // 顶部留出 Ela 标题栏高度；去掉内部大标题与说明文字，表单整体居中显示
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(38, 56, 38, 28);
    mainLayout->setSpacing(12);

    mainLayout->addStretch(1);

    // 登录：账号（用户名或邮箱）
    _accountField = createField(this, QStringLiteral("账号"), QStringLiteral("用户名或邮箱"), _accountEdit);
    // 注册：用户名 / 邮箱 / 确认密码
    _usernameField = createField(this, QStringLiteral("用户名"), QStringLiteral("2-20 个字符，不含空格"), _usernameEdit);
    _emailField = createField(this, QStringLiteral("邮箱"), QStringLiteral("name@example.com"), _emailEdit);
    _passwordField = createField(this, QStringLiteral("密码"), QStringLiteral("至少 6 位"), _passwordEdit);
    _passwordEdit->setEchoMode(QLineEdit::Password);
    _confirmField = createField(this, QStringLiteral("确认密码"), QStringLiteral("再次输入密码"), _confirmEdit);
    _confirmEdit->setEchoMode(QLineEdit::Password);

    mainLayout->addWidget(_accountField);
    mainLayout->addWidget(_usernameField);
    mainLayout->addWidget(_emailField);
    mainLayout->addWidget(_passwordField);
    mainLayout->addWidget(_confirmField);

    _rememberCheck = new ElaCheckBox(QStringLiteral("记住登录状态"), this);
    _rememberCheck->setFixedHeight(24);
    // 默认勾选：登录或注册成功后保持登录状态，下次启动自动恢复
    _rememberCheck->setChecked(true);
    mainLayout->addWidget(_rememberCheck);

    mainLayout->addSpacing(8);

    // 底部操作区：切换登录/注册 + 主操作按钮（按钮加大）
    auto* buttonRow = new QHBoxLayout();
    buttonRow->setContentsMargins(0, 0, 0, 0);
    buttonRow->setSpacing(12);

    _switchButton = new ElaPushButton(QStringLiteral("注册账号"), this);
    _switchButton->setFixedHeight(kButtonHeight);
    _switchButton->setMinimumWidth(130);

    _submitButton = new ElaPushButton(QStringLiteral("登录"), this);
    _submitButton->setFixedHeight(kButtonHeight);
    _submitButton->setMinimumWidth(140);
    _submitButton->setBorderRadius(6);
    // 主按钮使用主题主色
    _submitButton->setLightDefaultColor(ElaThemeColor(ElaThemeType::Light, PrimaryNormal));
    _submitButton->setLightHoverColor(ElaThemeColor(ElaThemeType::Light, PrimaryHover));
    _submitButton->setLightPressColor(ElaThemeColor(ElaThemeType::Light, PrimaryPress));
    _submitButton->setLightTextColor(Qt::white);
    _submitButton->setDarkDefaultColor(ElaThemeColor(ElaThemeType::Dark, PrimaryNormal));
    _submitButton->setDarkHoverColor(ElaThemeColor(ElaThemeType::Dark, PrimaryHover));
    _submitButton->setDarkPressColor(ElaThemeColor(ElaThemeType::Dark, PrimaryPress));
    _submitButton->setDarkTextColor(Qt::black);

    buttonRow->addWidget(_switchButton);
    buttonRow->addStretch(1);
    buttonRow->addWidget(_submitButton);
    mainLayout->addLayout(buttonRow);

    mainLayout->addStretch(1);

    // 交互：切换模式、按钮提交、回车提交
    connect(_switchButton, &ElaPushButton::clicked, this, [this]() {
        setRegisterMode(!_isRegisterMode);
    });
    connect(_submitButton, &ElaPushButton::clicked, this, &Ywa_LoginDialog::onSubmit);
    connect(_accountEdit, &QLineEdit::returnPressed, this, &Ywa_LoginDialog::onSubmit);
    connect(_usernameEdit, &QLineEdit::returnPressed, this, &Ywa_LoginDialog::onSubmit);
    connect(_emailEdit, &QLineEdit::returnPressed, this, &Ywa_LoginDialog::onSubmit);
    connect(_passwordEdit, &QLineEdit::returnPressed, this, &Ywa_LoginDialog::onSubmit);
    connect(_confirmEdit, &QLineEdit::returnPressed, this, &Ywa_LoginDialog::onSubmit);
}

/**
 * @brief 在登录模式与注册模式之间切换
 */
void Ywa_LoginDialog::setRegisterMode(bool isRegister)
{
    _isRegisterMode = isRegister;

    _accountField->setVisible(!isRegister);
    _usernameField->setVisible(isRegister);
    _emailField->setVisible(isRegister);
    _confirmField->setVisible(isRegister);
    _rememberCheck->setVisible(!isRegister);

    if (isRegister)
    {
        setWindowTitle(QStringLiteral("用户注册"));
        _submitButton->setText(QStringLiteral("注册并登录"));
        _switchButton->setText(QStringLiteral("返回登录"));
        setFixedSize(kDialogWidth, kRegisterDialogHeight);
        _usernameEdit->setFocus();
    }
    else
    {
        setWindowTitle(QStringLiteral("用户登录"));
        _submitButton->setText(QStringLiteral("登录"));
        _switchButton->setText(QStringLiteral("注册账号"));
        setFixedSize(kDialogWidth, kLoginDialogHeight);
        _accountEdit->setFocus();
    }
}

/**
 * @brief 每次打开前复位界面：回到登录模式，清空输入并回填记住的账号
 */
void Ywa_LoginDialog::resetToLoginMode()
{
    Ywa_UserManager* manager = Ywa_UserManager::instance();

    _accountEdit->clear();
    _usernameEdit->clear();
    _emailEdit->clear();
    _passwordEdit->clear();
    _confirmEdit->clear();

    // 回填上次保持登录的账号；默认勾选“记住登录状态”
    const QString remembered = manager->rememberedAccount();
    _accountEdit->setText(remembered);
    _rememberCheck->setChecked(true);

    setRegisterMode(false);
    _accountEdit->setFocus();
}

/**
 * @brief 提交：登录或注册
 */
void Ywa_LoginDialog::onSubmit()
{
    Ywa_UserManager* manager = Ywa_UserManager::instance();

    if (_isRegisterMode)
    {
        const QString password = _passwordEdit->text();
        if (password != _confirmEdit->text())
        {
            showError(QStringLiteral("两次输入的密码不一致"));
            _confirmEdit->setFocus();
            return;
        }
        if (!manager->registerUser(_usernameEdit->text(), _emailEdit->text(), password))
        {
            showError(manager->lastError());
            return;
        }
        const QString username = manager->currentUsername();
        accept();
        Q_EMIT loginSucceeded(username);
        return;
    }

    if (!manager->login(_accountEdit->text(), _passwordEdit->text(), _rememberCheck->isChecked()))
    {
        showError(manager->lastError());
        _passwordEdit->setFocus();
        _passwordEdit->selectAll();
        return;
    }
    const QString username = manager->currentUsername();
    accept();
    Q_EMIT loginSucceeded(username);
}

/**
 * @brief 用 Ela 消息条提示校验 / 登录失败原因
 */
void Ywa_LoginDialog::showError(const QString& message)
{
    ElaMessageBar::warning(ElaMessageBarType::Top,
                           _isRegisterMode ? QStringLiteral("无法注册") : QStringLiteral("无法登录"),
                           message,
                           kMessageDisplayMsec,
                           this);
}
