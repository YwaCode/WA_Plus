#include "Ywa_PageInterfaceConfig.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

#include "ElaText.h"

namespace
{
constexpr int kLabelWidth = 92;
constexpr int kLabelPixelSize = 14;
} // namespace

Ywa_PageInterfaceConfig::Ywa_PageInterfaceConfig(const QString& title,
                                                 const QString& description,
                                                 QWidget* parent)
    : QWidget(parent)
    , _title(title)
    , _description(description)
{
    initUi();
}

/**
 * @brief 构建配置页基础排版：标题、说明与空表单区域
 */
void Ywa_PageInterfaceConfig::initUi()
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(24, 20, 24, 20);
    rootLayout->setSpacing(8);

    auto* titleText = new ElaText(_title, this);
    titleText->setTextStyle(ElaTextType::Subtitle);
    rootLayout->addWidget(titleText);

    if (!_description.isEmpty())
    {
        auto* descriptionText = new ElaText(_description, this);
        descriptionText->setTextStyle(ElaTextType::Caption);
        descriptionText->setWordWrap(true);
        rootLayout->addWidget(descriptionText);
    }

    _formLayout = new QVBoxLayout();
    _formLayout->setContentsMargins(0, 12, 0, 0);
    _formLayout->setSpacing(12);
    rootLayout->addLayout(_formLayout);

    // 剩余空间留在底部，表单整体靠上排列
    rootLayout->addStretch(1);
}

/**
 * @brief 添加“标签 + 控件”表单行
 */
void Ywa_PageInterfaceConfig::addRow(const QString& label, QWidget* editor)
{
    if (!editor)
    {
        return;
    }

    auto* row = new QHBoxLayout();
    row->setSpacing(12);
    row->setContentsMargins(0, 0, 0, 0);

    auto* labelText = new ElaText(label, this);
    labelText->setTextPixelSize(kLabelPixelSize);
    labelText->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    labelText->setFixedWidth(kLabelWidth);

    row->addWidget(labelText);
    row->addWidget(editor);
    row->addStretch(1);
    _formLayout->addLayout(row);
}

/**
 * @brief 添加整行控件（无左侧标签）
 */
void Ywa_PageInterfaceConfig::addWidgetRow(QWidget* widget)
{
    if (!widget)
    {
        return;
    }

    auto* row = new QHBoxLayout();
    row->setSpacing(12);
    row->setContentsMargins(0, 0, 0, 0);

    // 用缩进与带标签的行保持左对齐
    row->addSpacing(kLabelWidth + 12);
    row->addWidget(widget);
    row->addStretch(1);
    _formLayout->addLayout(row);
}
