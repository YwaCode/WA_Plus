#ifndef YWA_MANUALCONTENT_H
#define YWA_MANUALCONTENT_H

#include <QString>
#include <QVector>

/**
 * @brief 手册中一段可一键复制的 C 语言代码示例
 */
struct Ywa_ManualCode
{
    QString title;
    QString description;
    QString code;
};

/**
 * @brief 手册中的一个主题（一个协议格式或一个对接环节）
 */
struct Ywa_ManualTopic
{
    QString title;     // 子类完整标题（内容区显示）
    QString navTitle;  // 子类短标题（左侧导航显示）
    QString summary;
    QVector<Ywa_ManualCode> codes;
};

/**
 * @brief 手册顶部分类，对应界面上的一个标签页
 */
struct Ywa_ManualCategory
{
    QString title;
    QString description;
    QVector<Ywa_ManualTopic> topics;
};

/**
 * @brief 下位机 C 语言协议对接手册的纯数据层
 * @details 不依赖任何界面控件，只提供分类、说明与可复制代码文本；
 *          协议内容与 Windows 端 Ywa_DebugDataEngine / Ywa_ExternalVision /
 *          Ywa_CameraStreamManager / Ywa_UdpManager / Ywa_PageCommBase 实现一致。
 */
namespace Ywa_ManualContent
{
QVector<Ywa_ManualCategory> categories();
} // namespace Ywa_ManualContent

#endif // YWA_MANUALCONTENT_H
