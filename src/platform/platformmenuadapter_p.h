#ifndef QACTIONKIT_PLATFORMMENUADAPTER_P_H
#define QACTIONKIT_PLATFORMMENUADAPTER_P_H

#include <QAKPlatform/platformmenuadapter.h>

#include <QtGui/qpa/qplatformmenu.h>

#include <QAKCore/private/actionview_p.h>

namespace QAK {

    class PlatformMenuBinding : public QObject {
    public:
        PlatformMenuBinding(ActionMenuModel *model, QPlatformMenu *menu, QPlatformMenuBar *bar, QObject *parent);
        ~PlatformMenuBinding() override;

        void update(bool structureChanged = true, const QList<int> &rows = {});
        void synchronize(const QList<ActionViewItem> &desired);
        QObject *create(const ActionViewItem &item);
        void apply(const ActionViewItem &item, const ActionMenuModel::Entry &previous);
        void attach(QObject *object, int nextRow);
        void detach(QObject *object);

        QPointer<ActionMenuModel> model;
        QPointer<QPlatformMenu> menu;
        QPointer<QPlatformMenuBar> bar;
        QList<ActionViewItem> items;
        QHash<QObject *, PlatformMenuBinding *> children;
        QString menuText;
        bool updating = false;
        bool dirty = false;
        bool failed = false;
    };

    class PlatformMenuAdapterPrivate {
    public:
        QScopedPointer<QPlatformMenuBar> bar;
        QScopedPointer<QPlatformMenu> menu;
        QScopedPointer<PlatformMenuBinding> binding;
        QMetaObject::Connection windowDestroyed;
    };

}

#endif
