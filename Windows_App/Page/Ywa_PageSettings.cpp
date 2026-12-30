#include "Ywa_PageSettings.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QPainter>
#include <QUrl>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QVBoxLayout>

#include "ElaApplication.h"
#include "ElaContentDialog.h"
#include "ElaLineEdit.h"
#include "ElaMessageBar.h"
#include "ElaPushButton.h"
#include "ElaRadioButton.h"
#include "ElaScrollArea.h"
#include "ElaScrollPageArea.h"
#include "ElaText.h"
#include "ElaTheme.h"
#include "ElaWindow.h"
#include "Ywa_ConfigManager.h"
#include "Ywa_UpdateManager.h"
#include "Ywa_UserManager.h"

namespace
{
constexpr int kControlHeight = 32;
constexpr int kButtonWidth = 104;
constexpr int kMessageDisplayMsec = 2600;
constexpr int kContentMaxWidth = 920;
constexpr int kCardHeight = 62;

/**
 * @brief “清空本地记录”按钮
 * @details 默认白色底 + 深色文字；鼠标悬停或按下时变为主题警示红底 + 白色文字
 *          （ElaPushButton 的文字颜色不随状态变化，这里继承后按状态自绘）
 */
class Ywa_ClearRecordsButton : public ElaPushButton
{
public:
    explicit Ywa_ClearRecordsButton(const QString& text, QWidget* parent = nullptr)
        : ElaPushButton(text, parent)
    {
        setBorderRadius(6);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

        const ElaThemeType::ThemeMode themeMode = eTheme->getThemeMode();
        const bool isActive = underMouse() || isDown();
        const QColor dangerColor = ElaThemeColor(themeMode, StatusDanger);

        // 背景与边框：默认白色，悬停 / 按下显示红色
        const QRectF foregroundRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(isActive ? Qt::NoPen : QPen(ElaThemeColor(themeMode, BasicBorder)));
        if (isDown())
        {
            painter.setBrush(dangerColor.darker(115));
        }
        else if (isActive)
        {
            painter.setBrush(dangerColor);
        }
        else
        {
            painter.setBrush(QColor(Qt::white));
        }
        painter.drawRoundedRect(foregroundRect, 6, 6);

        // 文字：默认深色，红色状态下改为白色
        painter.setPen(isActive ? QColor(Qt::white) : QColor(0x33, 0x33, 0x33));
        painter.drawText(rect(), Qt::AlignCenter, text());
    }
};

// 创建一行“路径显示（只读）+ 更改路径按钮”
QWidget* createPathEditor(QWidget* parent, ElaLineEdit*& edit, ElaPushButton*& button)
{
    auto* row = new QWidget(parent);
    row->setObjectName(QStringLiteral("YwaPathEditor"));
    row->setStyleSheet(QStringLiteral("#YwaPathEditor{background:transparent;}"));
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    edit = new ElaLineEdit(row);
    edit->setReadOnly(true);
    edit->setFixedHeight(kControlHeight);

    button = new ElaPushButton(QStringLiteral("更改路径"), row);
    button->setFixedHeight(kControlHeight);
    button->setFixedWidth(kButtonWidth);

    layout->addWidget(edit, 1);
    layout->addWidget(button);
    return row;
}

// 创建一个 Ela 卡片行：左侧标题 + 右侧单选项
ElaScrollPageArea* createOptionCard(QWidget* parent, const QString& title, QHBoxLayout*& layout)
{
    auto* area = new ElaScrollPageArea(parent);
    area->setFixedHeight(kCardHeight);
    layout = new QHBoxLayout(area);
    layout->setContentsMargins(20, 0, 20, 0);
    layout->setSpacing(18);

    auto* label = new ElaText(title, area);
    label->setTextPixelSize(15);
    label->setWordWrap(false);
    layout->addWidget(label);
    layout->addStretch(1);
    return area;
}

// 往卡片行右侧添加一个 Ela 单选项
void addOption(ElaRadioButton*& button, QButtonGroup* group, QHBoxLayout* layout,
               QWidget* parent, const QString& text, int id, const QString& toolTip)
{
    button = new ElaRadioButton(text, parent);
    button->setToolTip(toolTip);
    group->addButton(button, id);
    layout->addWidget(button);
}

// 分组标题（左对齐，略加粗）
ElaText* createSectionTitle(QWidget* parent, const QString& text)
{
    auto* label = new ElaText(text, parent);
    label->setTextPixelSize(16);
    label->setWordWrap(false);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}
} // namespace

Ywa_PageSettings::Ywa_PageSettings(QWidget* parent)
    : QWidget(parent)
{
    _elaWindow = qobject_cast<ElaWindow*>(window());
    initUi();
    syncAppearanceFromConfig();
    refreshPaths();
}

/**
 * @brief 构建设置页：标题居中 + 居中的卡片列（外观与交互 / 存储路径 / 数据清理）
 */
void Ywa_PageSettings::initUi()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 竖向滚动区域：窗口高度不足时可滚动查看全部设置
    auto* scrollArea = new ElaScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;border:none;}"));
    rootLayout->addWidget(scrollArea, 1);

    auto* content = new QWidget(scrollArea);
    content->setObjectName(QStringLiteral("YwaSettingsContent"));
    content->setStyleSheet(QStringLiteral("#YwaSettingsContent{background:transparent;}"));
    auto* contentOuter = new QVBoxLayout(content);
    contentOuter->setContentsMargins(24, 22, 24, 24);
    contentOuter->setSpacing(0);

    // 内容列水平居中，最大宽度 920
    auto* centerRow = new QHBoxLayout();
    centerRow->setContentsMargins(0, 0, 0, 0);
    centerRow->setSpacing(0);
    centerRow->addStretch(1);
    auto* column = new QWidget(content);
    column->setMaximumWidth(kContentMaxWidth);
    column->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    column->setObjectName(QStringLiteral("YwaSettingsColumn"));
    column->setStyleSheet(QStringLiteral("#YwaSettingsColumn{background:transparent;}"));
    auto* columnLayout = new QVBoxLayout(column);
    columnLayout->setContentsMargins(0, 0, 0, 0);
    columnLayout->setSpacing(12);
    centerRow->addWidget(column, 100);
    centerRow->addStretch(1);
    contentOuter->addLayout(centerRow);
    contentOuter->addStretch(1);
    scrollArea->setWidget(content);

    // 页面标题与说明（居中）
    auto* title = new ElaText(QStringLiteral("设置"), column);
    title->setTextPixelSize(24);
    title->setAlignment(Qt::AlignCenter);
    title->setWordWrap(false);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    columnLayout->addWidget(title);

    auto* description = new ElaText(QStringLiteral("调整主窗口外观、交互效果与本地数据存储位置"), column);
    description->setTextPixelSize(13);
    description->setAlignment(Qt::AlignCenter);
    description->setWordWrap(true);
    columnLayout->addWidget(description);
    columnLayout->addSpacing(6);

    initAppearanceSection(column);
    columnLayout->addSpacing(4);
    initStorageSection(column);
    columnLayout->addSpacing(4);
    initUpdateSection(column);
    columnLayout->addSpacing(4);
    initCleanSection(column);
}

/**
 * @brief 外观与交互：主窗口绘制 / 窗口效果 / 导航栏模式 / 堆栈切换模式（Ela 单选卡片）
 */
void Ywa_PageSettings::initAppearanceSection(QWidget* column)
{
    auto* columnLayout = qobject_cast<QVBoxLayout*>(column->layout());
    columnLayout->addWidget(createSectionTitle(column, QStringLiteral("外观与交互")));

    // 1) 主窗口绘制设置
    QHBoxLayout* paintLayout = nullptr;
    ElaScrollPageArea* paintCard = createOptionCard(column, QStringLiteral("主窗口绘制设置"), paintLayout);
    _paintGroup = new QButtonGroup(this);
    ElaRadioButton* normalPaint = nullptr;
    ElaRadioButton* pixmapPaint = nullptr;
    ElaRadioButton* moviePaint = nullptr;
    addOption(normalPaint, _paintGroup, paintLayout, paintCard, QStringLiteral("Normal"), 0,
              QStringLiteral("纯色主题背景"));
    addOption(pixmapPaint, _paintGroup, paintLayout, paintCard, QStringLiteral("Pixmap"), 1,
              QStringLiteral("静态背景：白天主题 Miku.png，黑夜主题 WorldTree.jpg"));
    addOption(moviePaint, _paintGroup, paintLayout, paintCard, QStringLiteral("Movie"), 2,
              QStringLiteral("动态背景：白天主题 Miku.gif，黑夜主题 WorldTree.gif"));
    columnLayout->addWidget(paintCard);

    // 2) 窗口效果
    QHBoxLayout* displayLayout = nullptr;
    ElaScrollPageArea* displayCard = createOptionCard(column, QStringLiteral("窗口效果"), displayLayout);
    _displayGroup = new QButtonGroup(this);
    ElaRadioButton* normalDisplay = nullptr;
    ElaRadioButton* elaMica = nullptr;
    addOption(normalDisplay, _displayGroup, displayLayout, displayCard, QStringLiteral("Normal"), 0,
              QStringLiteral("Ela 自绘窗口背景"));
    addOption(elaMica, _displayGroup, displayLayout, displayCard, QStringLiteral("ElaMica"), 1,
              QStringLiteral("Ela 模拟云母半透明背景"));
#if defined(Q_OS_WIN)
    ElaRadioButton* mica = nullptr;
    ElaRadioButton* micaAlt = nullptr;
    ElaRadioButton* acrylic = nullptr;
    addOption(mica, _displayGroup, displayLayout, displayCard, QStringLiteral("Mica"), 2,
              QStringLiteral("Windows 11 云母效果"));
    addOption(micaAlt, _displayGroup, displayLayout, displayCard, QStringLiteral("Mica-Alt"), 3,
              QStringLiteral("Windows 11 云母变体效果"));
    addOption(acrylic, _displayGroup, displayLayout, displayCard, QStringLiteral("Acrylic"), 4,
              QStringLiteral("Windows 11 亚克力效果"));
#endif
    columnLayout->addWidget(displayCard);

    // 3) 导航栏模式选择
    QHBoxLayout* navLayout = nullptr;
    ElaScrollPageArea* navCard = createOptionCard(column, QStringLiteral("导航栏模式选择"), navLayout);
    _navigationGroup = new QButtonGroup(this);
    ElaRadioButton* minimumButton = nullptr;
    ElaRadioButton* compactButton = nullptr;
    ElaRadioButton* maximumButton = nullptr;
    ElaRadioButton* autoButton = nullptr;
    addOption(minimumButton, _navigationGroup, navLayout, navCard, QStringLiteral("Minimum"), 1,
              QStringLiteral("最小化导航栏，仅显示图标"));
    addOption(compactButton, _navigationGroup, navLayout, navCard, QStringLiteral("Compact"), 2,
              QStringLiteral("紧凑导航栏"));
    addOption(maximumButton, _navigationGroup, navLayout, navCard, QStringLiteral("Maximum"), 3,
              QStringLiteral("完整展开导航栏"));
    addOption(autoButton, _navigationGroup, navLayout, navCard, QStringLiteral("Auto"), 0,
              QStringLiteral("根据窗口宽度自动调整导航栏"));
    columnLayout->addWidget(navCard);

    // 4) 堆栈切换模式选择
    QHBoxLayout* stackLayout = nullptr;
    ElaScrollPageArea* stackCard = createOptionCard(column, QStringLiteral("堆栈切换模式选择"), stackLayout);
    _stackGroup = new QButtonGroup(this);
    ElaRadioButton* noneButton = nullptr;
    ElaRadioButton* popupButton = nullptr;
    ElaRadioButton* scaleButton = nullptr;
    ElaRadioButton* flipButton = nullptr;
    ElaRadioButton* blurButton = nullptr;
    addOption(noneButton, _stackGroup, stackLayout, stackCard, QStringLiteral("None"), 0,
              QStringLiteral("无切换动画"));
    addOption(popupButton, _stackGroup, stackLayout, stackCard, QStringLiteral("Popup"), 1,
              QStringLiteral("弹出式切换"));
    addOption(scaleButton, _stackGroup, stackLayout, stackCard, QStringLiteral("Scale"), 2,
              QStringLiteral("缩放式切换"));
    addOption(flipButton, _stackGroup, stackLayout, stackCard, QStringLiteral("Flip"), 3,
              QStringLiteral("翻页式切换"));
    addOption(blurButton, _stackGroup, stackLayout, stackCard, QStringLiteral("Blur"), 4,
              QStringLiteral("模糊过渡切换"));
    columnLayout->addWidget(stackCard);

    // 选择即生效并保存到配置文件
    connect(_paintGroup, &QButtonGroup::buttonToggled, this, [this](QAbstractButton* button, bool checked) {
        if (!checked || !_paintGroup)
        {
            return;
        }
        const int mode = _paintGroup->id(button);
        if (_elaWindow)
        {
            _elaWindow->setWindowPaintMode(static_cast<ElaWindowType::PaintMode>(mode));
        }
        Ywa_ConfigManager::instance()->saveWindowPaintMode(mode);
    });

    connect(_displayGroup, &QButtonGroup::buttonToggled, this, [this](QAbstractButton* button, bool checked) {
        if (!checked || !_displayGroup)
        {
            return;
        }
        const int mode = _displayGroup->id(button);
        eApp->setWindowDisplayMode(static_cast<ElaApplicationType::WindowDisplayMode>(mode));
        Ywa_ConfigManager::instance()->saveWindowDisplayMode(mode);
    });

    connect(_navigationGroup, &QButtonGroup::buttonToggled, this, [this](QAbstractButton* button, bool checked) {
        if (!checked || !_navigationGroup)
        {
            return;
        }
        const int mode = _navigationGroup->id(button);
        if (_elaWindow)
        {
            _elaWindow->setNavigationBarDisplayMode(
                static_cast<ElaNavigationType::NavigationDisplayMode>(mode));
        }
        Ywa_ConfigManager::instance()->saveNavigationBarDisplayMode(mode);
    });

    connect(_stackGroup, &QButtonGroup::buttonToggled, this, [this](QAbstractButton* button, bool checked) {
        if (!checked || !_stackGroup)
        {
            return;
        }
        const int mode = _stackGroup->id(button);
        if (_elaWindow)
        {
            _elaWindow->setStackSwitchMode(static_cast<ElaWindowType::StackSwitchMode>(mode));
        }
        Ywa_ConfigManager::instance()->saveStackSwitchMode(mode);
    });
}

/**
 * @brief 存储路径：缓存 / 图片 / 视频 / 模型 / 视觉模型目录（每行一张 Ela 卡片）
 */
void Ywa_PageSettings::initStorageSection(QWidget* column)
{
    auto* columnLayout = qobject_cast<QVBoxLayout*>(column->layout());
    columnLayout->addWidget(createSectionTitle(column, QStringLiteral("存储路径")));

    auto addPathCard = [this, column, columnLayout](const QString& labelText, ElaLineEdit*& edit,
                                                    ElaPushButton*& button, const QString& title,
                                                    DirKind kind) {
        auto* card = new ElaScrollPageArea(column);
        card->setFixedHeight(58);
        auto* layout = new QHBoxLayout(card);
        layout->setContentsMargins(20, 0, 20, 0);
        layout->setSpacing(14);

        auto* label = new ElaText(labelText, card);
        label->setTextPixelSize(14);
        label->setWordWrap(false);
        label->setFixedWidth(104);
        layout->addWidget(label);

        QWidget* editor = createPathEditor(card, edit, button);
        layout->addWidget(editor, 1);
        columnLayout->addWidget(card);

        connect(button, &ElaPushButton::clicked, this, [this, title, kind]() {
            chooseDirectory(kind, title);
        });
    };

    ElaPushButton* cacheButton = nullptr;
    addPathCard(QStringLiteral("缓存目录"), _cacheEdit, cacheButton,
                QStringLiteral("选择缓存目录所在的文件夹"), DirKind::Cache);
    ElaPushButton* imageButton = nullptr;
    addPathCard(QStringLiteral("图片目录"), _imageEdit, imageButton,
                QStringLiteral("选择图片目录所在的文件夹"), DirKind::Image);
    ElaPushButton* videoButton = nullptr;
    addPathCard(QStringLiteral("视频目录"), _videoEdit, videoButton,
                QStringLiteral("选择视频目录所在的文件夹"), DirKind::Video);
    ElaPushButton* modelButton = nullptr;
    addPathCard(QStringLiteral("模型目录"), _modelEdit, modelButton,
                QStringLiteral("选择模型目录所在的文件夹"), DirKind::Model);
    ElaPushButton* visionButton = nullptr;
    addPathCard(QStringLiteral("视觉模型目录"), _visionEdit, visionButton,
                QStringLiteral("选择视觉模型目录所在的文件夹"), DirKind::Vision);
}

/**
 * @brief 数据清理：清空模型数据 / 清空本地记录（放在设置页最下方）
 */
/**
 * @brief 版本与更新：显示当前版本与检测状态，支持手动检查更新或打开 GitHub Release 下载页
 */
void Ywa_PageSettings::initUpdateSection(QWidget* column)
{
    auto* columnLayout = qobject_cast<QVBoxLayout*>(column->layout());
    columnLayout->addWidget(createSectionTitle(column, QStringLiteral("版本与更新")));

    Ywa_UpdateManager* updater = Ywa_UpdateManager::instance();

    auto* versionCard = new ElaScrollPageArea(column);
    versionCard->setFixedHeight(kCardHeight);
    auto* versionLayout = new QHBoxLayout(versionCard);
    versionLayout->setContentsMargins(20, 0, 20, 0);
    versionLayout->setSpacing(14);

    auto* versionLabel = new ElaText(QStringLiteral("当前版本"), versionCard);
    versionLabel->setTextPixelSize(15);
    versionLayout->addWidget(versionLabel);
    versionLayout->addStretch(1);

    auto* versionValue = new ElaText(QStringLiteral("WA+ v%1").arg(updater->currentVersion()), versionCard);
    versionValue->setTextPixelSize(14);
    versionLayout->addWidget(versionValue);
    columnLayout->addWidget(versionCard);

    auto* checkCard = new ElaScrollPageArea(column);
    checkCard->setFixedHeight(66);
    auto* checkLayout = new QHBoxLayout(checkCard);
    checkLayout->setContentsMargins(20, 0, 20, 0);
    checkLayout->setSpacing(12);

    _updateStatusText = new ElaText(updater->statusText().isEmpty()
                                        ? QStringLiteral("启动后自动检测新版本，也可手动检查更新")
                                        : updater->statusText(), checkCard);
    _updateStatusText->setTextPixelSize(13);
    _updateStatusText->setWordWrap(true);
    checkLayout->addWidget(_updateStatusText, 1);

    auto* webButton = new ElaPushButton(QStringLiteral("前往下载页"), checkCard);
    webButton->setFixedHeight(kControlHeight);
    webButton->setFixedWidth(112);
    connect(webButton, &ElaPushButton::clicked, this, [updater]() {
        QDesktopServices::openUrl(QUrl(updater->releasePageUrl()));
    });
    checkLayout->addWidget(webButton);

    _checkUpdateButton = new ElaPushButton(QStringLiteral("检查更新"), checkCard);
    _checkUpdateButton->setFixedHeight(kControlHeight);
    _checkUpdateButton->setFixedWidth(kButtonWidth);
    connect(_checkUpdateButton, &ElaPushButton::clicked, this, [updater]() {
        updater->checkNow();
    });
    checkLayout->addWidget(_checkUpdateButton);
    columnLayout->addWidget(checkCard);

    connect(updater, &Ywa_UpdateManager::statusTextChanged, this, [this, updater]() {
        _updateStatusText->setText(updater->statusText());
    });
    connect(updater, &Ywa_UpdateManager::checkingChanged, this, [this, updater]() {
        _checkUpdateButton->setEnabled(!updater->checking());
        _checkUpdateButton->setText(updater->checking() ? QStringLiteral("检查中…") : QStringLiteral("检查更新"));
    });
    connect(updater, &Ywa_UpdateManager::checkFinished, this, [this](bool ok, const QString& message) {
        if (ok)
        {
            ElaMessageBar::success(ElaMessageBarType::TopRight, QStringLiteral("检查更新"), message, 3000, this);
        }
        else
        {
            ElaMessageBar::warning(ElaMessageBarType::TopRight, QStringLiteral("检查更新"), message, 3600, this);
        }
    });
}

void Ywa_PageSettings::initCleanSection(QWidget* column)
{
    auto* columnLayout = qobject_cast<QVBoxLayout*>(column->layout());
    columnLayout->addWidget(createSectionTitle(column, QStringLiteral("数据清理")));

    auto* clearCard = new ElaScrollPageArea(column);
    clearCard->setFixedHeight(66);
    auto* clearLayout = new QHBoxLayout(clearCard);
    clearLayout->setContentsMargins(20, 0, 20, 0);
    clearLayout->setSpacing(14);

    auto* hint = new ElaText(
        QStringLiteral("清空模型数据只删除视觉模型；清空本地记录会删除全部账号与本地数据（不可恢复）"), clearCard);
    hint->setTextPixelSize(13);
    hint->setWordWrap(true);
    clearLayout->addWidget(hint, 1);

    auto* clearModelButton = new Ywa_ClearRecordsButton(QStringLiteral("清空模型数据"), clearCard);
    clearModelButton->setFixedHeight(kControlHeight);
    clearModelButton->setFixedWidth(160);
    connect(clearModelButton, &ElaPushButton::clicked, this, &Ywa_PageSettings::confirmClearModelData);
    clearLayout->addWidget(clearModelButton);

    auto* clearButton = new Ywa_ClearRecordsButton(QStringLiteral("清空本地记录"), clearCard);
    clearButton->setFixedHeight(kControlHeight);
    clearButton->setFixedWidth(160);
    connect(clearButton, &ElaPushButton::clicked, this, &Ywa_PageSettings::confirmClearLocalData);
    clearLayout->addWidget(clearButton);

    columnLayout->addWidget(clearCard);
}

/**
 * @brief 按配置文件中的外观设置勾选对应单选项（不触发应用与再次保存）
 */
void Ywa_PageSettings::syncAppearanceFromConfig()
{
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    auto checkById = [](QButtonGroup* group, int id) {
        if (!group)
        {
            return;
        }
        QSignalBlocker blocker(group);
        QAbstractButton* button = group->button(id);
        if (!button)
        {
            button = group->button(0);
        }
        if (button)
        {
            button->setChecked(true);
        }
    };
    checkById(_paintGroup, config->windowPaintMode());
    checkById(_displayGroup, config->windowDisplayMode());
    checkById(_navigationGroup, config->navigationBarDisplayMode());
    checkById(_stackGroup, config->stackSwitchMode());
}

/**
 * @brief 刷新界面上的路径显示
 */
void Ywa_PageSettings::refreshPaths()
{
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    _cacheEdit->setText(config->cacheDir());
    _imageEdit->setText(config->imageDir());
    _videoEdit->setText(config->videoDir());
    _modelEdit->setText(config->modelDir());
    _visionEdit->setText(config->visionDir());
}

/**
 * @brief 选择新的存储目录（选择的是父文件夹，程序会自动续接 config / image / video 子文件夹）
 */
void Ywa_PageSettings::chooseDirectory(DirKind kind, const QString& title)
{
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    QString currentDir;
    switch (kind)
    {
    case DirKind::Cache:
        currentDir = config->cacheDir();
        break;
    case DirKind::Image:
        currentDir = config->imageDir();
        break;
    case DirKind::Video:
        currentDir = config->videoDir();
        break;
    case DirKind::Model:
        currentDir = config->modelDir();
        break;
    case DirKind::Vision:
        currentDir = config->visionDir();
        break;
    }

    // 从当前目录的上一级开始浏览，方便直接选中同级的父文件夹
    const QString dialogStartDir = QFileInfo(currentDir).absolutePath();
    const QString dir = QFileDialog::getExistingDirectory(this,
                                                          title,
                                                          dialogStartDir,
                                                          QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (dir.isEmpty())
    {
        return;
    }
    applyChange(kind, dir);
}

/**
 * @brief 应用新的存储目录：自动续接子文件夹 → 迁移旧目录全部内容 → 删除原目录 → 更新配置
 */
void Ywa_PageSettings::applyChange(DirKind kind, const QString& selectedDir)
{
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();

    QString errorMessage;
    bool succeeded = false;
    switch (kind)
    {
    case DirKind::Cache:
        succeeded = config->setCacheDir(selectedDir, &errorMessage);
        break;
    case DirKind::Image:
        succeeded = config->setImageDir(selectedDir, &errorMessage);
        break;
    case DirKind::Video:
        succeeded = config->setVideoDir(selectedDir, &errorMessage);
        break;
    case DirKind::Model:
        succeeded = config->setModelDir(selectedDir, &errorMessage);
        break;
    case DirKind::Vision:
        succeeded = config->setVisionDir(selectedDir, &errorMessage);
        break;
    }

    // 无论成功与否都刷新显示：即使仅原目录删除告警，新路径也已生效
    refreshPaths();

    if (succeeded)
    {
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               QStringLiteral("路径已更新"),
                               QStringLiteral("已在所选目录下自动续接对应子文件夹（config / image / video / model / vision），原有文件已全部迁移，原目录已删除"),
                               kMessageDisplayMsec,
                               this);
        return;
    }

    ElaMessageBar::warning(ElaMessageBarType::TopRight,
                           QStringLiteral("更改路径未完成"),
                           errorMessage.isEmpty() ? QStringLiteral("无法更改存储路径") : errorMessage,
                           3200,
                           this);
}

/**
 * @brief 弹出确认窗：清空本地记录（不可恢复）
 */
void Ywa_PageSettings::confirmClearLocalData()
{
    auto* dialog = new ElaContentDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("清空全部"));

    auto* content = new QWidget(dialog);
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(15, 25, 15, 10);
    contentLayout->setSpacing(6);

    auto* title = new ElaText(QStringLiteral("清空本地记录？"), content);
    title->setTextStyle(ElaTextType::Title);

    auto* detail = new ElaText(
        QStringLiteral("将删除全部账号、登录状态、配置文本、用户头像图片、视频、3D 模型与视觉模型数据（手势训练模型 / 外部模型库），"
                       "并恢复默认存储路径（软件安装目录下的 config / image / video / model / vision）。此操作不可恢复。"),
        content);
    detail->setTextStyle(ElaTextType::Body);
    detail->setWordWrap(true);

    contentLayout->addWidget(title);
    contentLayout->addWidget(detail);
    contentLayout->addStretch();

    dialog->setCentralWidget(content);
    dialog->resize(440, 230);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, &Ywa_PageSettings::clearLocalData);
    dialog->show();
}

/**
 * @brief 执行清空：删除账号资料、所有存储目录（config / image / video）及旧数据，并恢复默认配置
 */
void Ywa_PageSettings::clearLocalData()
{
    // 1. 清空账号资料与登录状态
    Ywa_UserManager* userManager = Ywa_UserManager::instance();
    userManager->clearAllData();

    // 2. 删除全部存储目录（config / image / video / model）与旧版遗留数据，恢复默认路径
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    QString errorMessage;
    const bool succeeded = config->clearLocalData(&errorMessage);

    // 3. 主题恢复为默认浅色
    eTheme->setThemeMode(ElaThemeType::Light);

    refreshPaths();

    if (succeeded)
    {
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               QStringLiteral("本地记录已清空"),
                               QStringLiteral("账号、配置、头像、视频、3D 模型与视觉模型数据均已删除，已在软件安装目录下重建默认目录与配置"),
                               2800,
                               this);
        return;
    }
    ElaMessageBar::warning(ElaMessageBarType::TopRight,
                           QStringLiteral("部分数据未能完全删除"),
                           errorMessage.isEmpty() ? QStringLiteral("清空本地记录未完全成功") : errorMessage,
                           3200,
                           this);
}

/**
 * @brief 弹出确认窗：清空视觉模型数据（手势训练模型 / 样本 / 导入的外部模型库）
 */
void Ywa_PageSettings::confirmClearModelData()
{
    auto* dialog = new ElaContentDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setLeftButtonText(QStringLiteral("取消"));
    dialog->setMiddleButtonVisible(false);
    dialog->setRightButtonText(QStringLiteral("清空"));

    auto* content = new QWidget(dialog);
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(15, 25, 15, 10);
    contentLayout->setSpacing(6);

    auto* title = new ElaText(QStringLiteral("清空模型数据？"), content);
    title->setTextStyle(ElaTextType::Title);

    auto* detail = new ElaText(
        QStringLiteral("将删除视觉模型目录下的全部内容：手势训练模型、训练样本、已导入的外部视觉模型及配置文件，"
                       "并重建空的视觉模型目录。账号、其它配置与其它目录不受影响，此操作不可恢复。"),
        content);
    detail->setTextStyle(ElaTextType::Body);
    detail->setWordWrap(true);

    contentLayout->addWidget(title);
    contentLayout->addWidget(detail);
    contentLayout->addStretch();

    dialog->setCentralWidget(content);
    dialog->resize(440, 230);

    connect(dialog, &ElaContentDialog::rightButtonClicked, this, &Ywa_PageSettings::clearModelData);
    dialog->show();
}

/**
 * @brief 清空视觉模型目录下的全部模型数据
 */
void Ywa_PageSettings::clearModelData()
{
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    QString errorMessage;
    const bool succeeded = config->clearModelData(&errorMessage);
    refreshPaths();
    if (succeeded)
    {
        ElaMessageBar::success(ElaMessageBarType::TopRight,
                               QStringLiteral("模型数据已清空"),
                               QStringLiteral("手势训练模型、样本与导入的外部视觉模型均已删除，视觉模型目录已重建为空目录"),
                               2800,
                               this);
        return;
    }
    ElaMessageBar::warning(ElaMessageBarType::TopRight,
                           QStringLiteral("模型数据未能完全清空"),
                           errorMessage.isEmpty() ? QStringLiteral("清空模型数据未完全成功") : errorMessage,
                           3200,
                           this);
}
