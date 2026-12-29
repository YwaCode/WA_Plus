#ifndef YWA_PAGEMANUAL_H
#define YWA_PAGEMANUAL_H

#include <QWidget>

#include "Ywa_ManualContent.h"

class ElaTabWidget;

/**
 * @brief 用户使用手册页面（UI 层）
 * @details 与「通信助手」「视觉识别」并列的顶层导航页，按分类展示下位机 C 语言
 *          收发协议说明与可一键复制的代码示例；手册数据来自 Ywa_ManualContent。
 */
class Ywa_PageManual : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_PageManual(QWidget* parent = nullptr);

private:
    QWidget* buildCategoryPage(const Ywa_ManualCategory& category, QWidget* parent);
    QWidget* buildCodeCard(const Ywa_ManualCode& code, QWidget* parent);
    void copyCode(const QString& code, const QString& title);

    ElaTabWidget* _tabWidget{nullptr};
};

#endif // YWA_PAGEMANUAL_H
