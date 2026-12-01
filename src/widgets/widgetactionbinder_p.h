#ifndef QACTIONKIT_WIDGETACTIONBINDER_P_H
#define QACTIONKIT_WIDGETACTIONBINDER_P_H

#include <QAKWidgets/widgetactionbinder.h>

#include <QBoxLayout>
#include <QPointer>
#include <QWidget>

#include <QAKCore/private/actionview_p.h>

namespace QAK {

    class WidgetActionBinderPrivate {
        Q_DECLARE_PUBLIC(WidgetActionBinder)
    public:
        enum Target { Menu, MenuBar, ToolBar, Layout };

        void start(QWidget *widget, QBoxLayout *layout, ActionMenuModel *model, Target target);
        void update(bool structureChanged = true, const QList<int> &rows = {});
        void synchronize(const QList<ActionViewItem> &desired);
        QObject *create(const ActionViewItem &item);
        void apply(const ActionViewItem &item, const ActionMenuModel::Entry &previous);
        void attach(int row, QObject *object, int nextRow);
        void detach(QObject *object);

        WidgetActionBinder *q_ptr = nullptr;
        QPointer<ActionMenuModel> model;
        QPointer<QWidget> widget;
        QPointer<QBoxLayout> layout;
        Target target = Menu;
        QScopedPointer<QObject> observer;
        QList<ActionViewItem> items;
        bool updating = false;
        bool dirty = false;
    };

}

#endif
