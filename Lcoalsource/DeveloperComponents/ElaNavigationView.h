#ifndef ELANAVIGATIONVIEW_H
#define ELANAVIGATIONVIEW_H

#include "ElaDef.h"
#include "ElaNavigationBarPrivate.h"
#include <QObject>
#include <QTreeView>
class ElaScrollBar;
class ElaNavigationStyle;
class ElaToolTip;
class ElaNavigationNode;
class QKeyEvent;
class ElaNavigationView : public QTreeView
{
    Q_OBJECT
    Q_PRIVATE_CREATE(const ElaNavigationBarPrivate*, NavigationBarPrivate)
public:
    explicit ElaNavigationView(QWidget* parent = nullptr);
    ~ElaNavigationView() override;
    void navigationNodeStateChange(QVariantMap data);

    Q_SLOT void onCustomContextMenuRequested(const QPoint& pos);
Q_SIGNALS:
    Q_SIGNAL void navigationClicked(const QModelIndex& index);
    Q_SIGNAL void navigationOpenNewWindow(QString nodeKey);

protected:
    virtual void mouseMoveEvent(QMouseEvent* event) override;
    virtual void mouseDoubleClickEvent(QMouseEvent* event) override;
    virtual void mouseReleaseEvent(QMouseEvent* event) override;
    virtual bool eventFilter(QObject* watched, QEvent* event) override;
    virtual void keyPressEvent(QKeyEvent* event) override;

private:
    ElaNavigationStyle* _navigationStyle{nullptr};
    ElaToolTip* _compactToolTip{nullptr};
    // 最近一次鼠标点击的节点，作为上下键导航的锚点
    ElaNavigationNode* _lastClickedNode{nullptr};
    void _doCompactToolTip();
    // 在当前列表（点击节点所属的同类列表）内按 step 移动并跳转对应页面
    void _navigateSiblingNode(int step);
};

#endif // ELANAVIGATIONVIEW_H
