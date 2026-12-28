#ifndef YWA_PAGEINTERFACECONFIG_H
#define YWA_PAGEINTERFACECONFIG_H

#include <QString>
#include <QWidget>

class QVBoxLayout;

/**
 * @brief 数据接口配置页容器（串口 / TCP 客户端 / TCP 服务端 / UDP 共用）
 * @details 只负责标题、说明与表单排版，具体的配置控件由各通信页面创建后
 *          通过 addRow / addWidgetRow 放进来，控件本身仍然由通信页面持有和响应。
 */
class Ywa_PageInterfaceConfig : public QWidget
{
    Q_OBJECT

public:
    explicit Ywa_PageInterfaceConfig(const QString& title,
                                     const QString& description,
                                     QWidget* parent = nullptr);

    // 添加一行“标签 + 配置控件”
    void addRow(const QString& label, QWidget* editor);
    // 添加一整行控件（不显示左侧标签，常用于状态文本等控件）
    void addWidgetRow(QWidget* widget);

private:
    void initUi();

    QString _title;
    QString _description;
    QVBoxLayout* _formLayout{nullptr};
};

#endif // YWA_PAGEINTERFACECONFIG_H
