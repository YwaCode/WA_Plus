#include "Ywa_PageManual.h"

#include <QClipboard>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>

#include "ElaMessageBar.h"
#include "ElaPlainTextEdit.h"
#include "ElaPushButton.h"
#include "ElaScrollArea.h"
#include "ElaTabWidget.h"
#include "ElaText.h"
#include "ElaTheme.h"

namespace
{
constexpr int kCopyButtonWidth = 108;
constexpr int kCopyButtonHeight = 34;
constexpr int kMessageDisplayMsec = 1800;
constexpr int kTabWidth = 200;
constexpr int kTabHeight = 40;
constexpr int kCardRadius = 8;
constexpr int kJumpColumns = 4;
constexpr int kJumpButtonHeight = 36;

ElaText* createTitle(QWidget* parent, const QString& text, int pixelSize, bool bold = false)
{
    auto* label = new ElaText(text, parent);
    label->setTextPixelSize(pixelSize);
    label->setWordWrap(true);
    if (bold)
    {
        QFont font = label->font();
        font.setBold(true);
        label->setFont(font);
    }
    return label;
}

QFont codeFont()
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPixelSize(13);
    return font;
}

/**
 * @brief 从代码卡片标题中提取例程文件名，作为快速跳转按钮文字
 * @details 数据层标题形如 "Ywa_RxLine.c · 行缓冲 + 大小端辅助（所有例程共用）"，
 *          取分隔符 " · " 之前的部分即为可跳转的例程代码名。
 */
QString shortCodeName(const QString& title)
{
    const int sep = title.indexOf(QStringLiteral(" · "));
    return sep > 0 ? title.left(sep) : title;
}

/**
 * @brief 自适应高度的圆角卡片，配色与 ElaScrollPageArea 保持一致
 *
 * ElaScrollPageArea 固定高度 75px，仅适合单行列表项；手册卡片内容长度不定，
 * 因此按相同 ElaThemeColor 绘制圆角背景与描边，高度随内容自动伸展。
 */
class YwaManualCard : public QWidget
{
public:
    explicit YwaManualCard(QWidget* parent = nullptr)
        : QWidget(parent), _themeMode(eTheme->getThemeMode())
    {
        connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode mode) {
            _themeMode = mode;
            update();
        });
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(ElaThemeColor(_themeMode, BasicBorder));
        painter.setBrush(ElaThemeColor(_themeMode, BasicBaseAlpha));
        painter.drawRoundedRect(QRect(1, 1, width() - 2, height() - 2), kCardRadius, kCardRadius);
    }

private:
    ElaThemeType::ThemeMode _themeMode;
};

/**
 * @brief 代码块底色层，跟随 Ela 主题色与代码卡片区分层次
 */
class YwaCodeSurface : public QWidget
{
public:
    explicit YwaCodeSurface(QWidget* parent = nullptr)
        : QWidget(parent), _themeMode(eTheme->getThemeMode())
    {
        connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode mode) {
            _themeMode = mode;
            update();
        });
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(ElaThemeColor(_themeMode, BasicBaseDeepAlpha));
        painter.drawRoundedRect(rect(), 6, 6);
    }

private:
    ElaThemeType::ThemeMode _themeMode;
};
} // namespace

Ywa_PageManual::Ywa_PageManual(QWidget* parent)
    : QWidget(parent)
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 页面标题与总说明：字号放大、文案精简
    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("YwaManualHeader"));
    header->setStyleSheet(QStringLiteral("#YwaManualHeader{background:transparent;}"));
    auto* headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(24, 14, 24, 10);
    headerLayout->setSpacing(4);

    auto* title = createTitle(header, QStringLiteral("用户使用手册"), 28, true);
    title->setAlignment(Qt::AlignCenter);
    headerLayout->addWidget(title);

    auto* subtitle = createTitle(header,
                                 QStringLiteral("两大类 · 11 段 C 例程，点名称跳转，一键复制即用"),
                                 16);
    subtitle->setAlignment(Qt::AlignCenter);
    headerLayout->addWidget(subtitle);
    rootLayout->addWidget(header);

    // 顶部分类标签页：两大类
    _tabWidget = new ElaTabWidget(this);
    _tabWidget->setTabsClosable(false);
    _tabWidget->setMovable(false);
    _tabWidget->setTabSize(QSize(kTabWidth, kTabHeight));
    rootLayout->addWidget(_tabWidget, 1);

    const QVector<Ywa_ManualCategory> categories = Ywa_ManualContent::categories();
    for (const Ywa_ManualCategory& category : categories)
    {
        QWidget* page = buildCategoryPage(category, _tabWidget);
        _tabWidget->addTab(page, category.title);
    }
    _tabWidget->setCurrentIndex(0);
}

/**
 * @brief 构建一个大类页：整页单一滚动 + 顶部例程快速跳转条
 * @details 不再使用左侧子类导航，全部例程按顺序平铺在同一滚动区域内；
 *          顶部按例程文件名生成按钮，点击后滚动到对应代码卡片，方便直接跳转。
 */
QWidget* Ywa_PageManual::buildCategoryPage(const Ywa_ManualCategory& category, QWidget* parent)
{
    auto* scrollArea = new ElaScrollArea(parent);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;border:none;}"));

    auto* content = new QWidget(scrollArea);
    content->setObjectName(QStringLiteral("YwaManualCategoryContent"));
    content->setStyleSheet(QStringLiteral("#YwaManualCategoryContent{background:transparent;}"));
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 12, 20, 28);
    layout->setSpacing(14);

    // ---------------------------------------------------------------- 大类说明卡
    auto* introCard = new YwaManualCard(content);
    auto* introLayout = new QVBoxLayout(introCard);
    introLayout->setContentsMargins(18, 14, 18, 14);
    introLayout->setSpacing(6);
    introLayout->addWidget(createTitle(introCard, category.title, 22, true));
    introLayout->addWidget(createTitle(introCard, category.description, 17));
    layout->addWidget(introCard);

    // ---------------------------------------------------------------- 快速跳转卡
    auto* jumpCard = new YwaManualCard(content);
    auto* jumpLayout = new QVBoxLayout(jumpCard);
    jumpLayout->setContentsMargins(18, 14, 18, 14);
    jumpLayout->setSpacing(10);
    jumpLayout->addWidget(createTitle(jumpCard, QStringLiteral("快速跳转到例程代码"), 18, true));
    jumpLayout->addWidget(createTitle(jumpCard,
                                      QStringLiteral("点击例程名称，页面自动滚动到对应代码；代码右上角可一键复制。"),
                                      14));

    auto* grid = new QGridLayout();
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(8);
    for (int column = 0; column < kJumpColumns; ++column)
    {
        grid->setColumnStretch(column, 1);
    }
    jumpLayout->addLayout(grid);
    layout->addWidget(jumpCard);

    // ---------------------------------------------------------------- 主题与代码平铺
    struct JumpTarget
    {
        QString name;
        QWidget* widget;
    };
    QVector<JumpTarget> targets;

    for (const Ywa_ManualTopic& topic : category.topics)
    {
        layout->addSpacing(6);
        layout->addWidget(createTitle(content, topic.title, 19, true));
        layout->addWidget(createTitle(content, topic.summary, 16));
        for (const Ywa_ManualCode& code : topic.codes)
        {
            QWidget* card = buildCodeCard(code, content);
            layout->addWidget(card);
            targets.append({shortCodeName(code.title), card});
        }
    }
    layout->addStretch(1);

    // ---------------------------------------------------------------- 生成跳转按钮
    for (int i = 0; i < targets.size(); ++i)
    {
        auto* button = new ElaPushButton(targets.at(i).name, jumpCard);
        button->setFixedHeight(kJumpButtonHeight);
        button->setToolTip(QStringLiteral("跳转到 %1").arg(targets.at(i).name));
        QFont font = button->font();
        font.setPixelSize(14);
        button->setFont(font);

        const QString jumpName = targets.at(i).name;
        QWidget* target = targets.at(i).widget;
        connect(button, &ElaPushButton::clicked, this, [this, scrollArea, target, jumpName]() {
            // 延迟一帧执行，确保 ElaScrollArea 的布局与滚动条 range 已完成更新；
            // ensureWidgetVisible 会把对应代码卡片滚动到视口顶部，避免手动计算偏差。
            QTimer::singleShot(0, this, [scrollArea, target]() {
                scrollArea->ensureWidgetVisible(target, 0, 16);
            });
            ElaMessageBar::success(ElaMessageBarType::TopRight,
                                   QStringLiteral("已跳转到"),
                                   jumpName,
                                   kMessageDisplayMsec,
                                   this);
        });
        grid->addWidget(button, i / kJumpColumns, i % kJumpColumns);
    }

    scrollArea->setWidget(content);
    return scrollArea;
}

/**
 * @brief 构建一段可一键复制的代码卡片
 */
QWidget* Ywa_PageManual::buildCodeCard(const Ywa_ManualCode& code, QWidget* parent)
{
    auto* card = new YwaManualCard(parent);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(14, 12, 14, 12);
    cardLayout->setSpacing(8);

    auto* headRow = new QHBoxLayout();
    headRow->setContentsMargins(0, 0, 0, 0);
    headRow->setSpacing(12);

    auto* headText = new QVBoxLayout();
    headText->setContentsMargins(0, 0, 0, 0);
    headText->setSpacing(3);
    headText->addWidget(createTitle(card, code.title, 17, true));
    if (!code.description.isEmpty())
    {
        headText->addWidget(createTitle(card, code.description, 14));
    }
    headRow->addLayout(headText, 1);

    auto* copyButton = new ElaPushButton(QStringLiteral("一键复制"), card);
    copyButton->setFixedSize(kCopyButtonWidth, kCopyButtonHeight);
    copyButton->setToolTip(QStringLiteral("复制这段代码到下位机工程"));
    headRow->addWidget(copyButton);
    cardLayout->addLayout(headRow);

    const QFont font = codeFont();
    auto* codeSurface = new YwaCodeSurface(card);
    auto* surfaceLayout = new QVBoxLayout(codeSurface);
    surfaceLayout->setContentsMargins(8, 6, 8, 6);
    surfaceLayout->setSpacing(0);

    auto* codeEdit = new ElaPlainTextEdit(codeSurface);
    codeEdit->setReadOnly(true);
    codeEdit->setFont(font);
    codeEdit->setFrameShape(QFrame::NoFrame);
    codeEdit->setLineWrapMode(QPlainTextEdit::NoWrap);
    codeEdit->setPlainText(code.code);

    // 代码按行完整展开，整页只保留一条纵向滚动条，避免双层滚动嵌套
    const int lineCount = code.code.count(QLatin1Char('\n')) + 1;
    const int codeHeight = qMax(96, lineCount * QFontMetrics(font).lineSpacing() + 20);
    codeEdit->setFixedHeight(codeHeight);
    codeEdit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    codeEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    surfaceLayout->addWidget(codeEdit);
    cardLayout->addWidget(codeSurface);

    connect(copyButton, &ElaPushButton::clicked, this, [this, code]() {
        copyCode(code.code, code.title);
    });
    return card;
}

/**
 * @brief 复制代码到系统剪贴板并给出反馈
 */
void Ywa_PageManual::copyCode(const QString& code, const QString& title)
{
    if (code.isEmpty())
    {
        return;
    }
    QGuiApplication::clipboard()->setText(code);
    ElaMessageBar::success(ElaMessageBarType::TopRight,
                           QStringLiteral("已复制到剪贴板"),
                           title,
                           kMessageDisplayMsec,
                           this);
}
