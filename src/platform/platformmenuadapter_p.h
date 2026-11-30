#ifndef QACTIONKIT_PLATFORMMENUADAPTER_P_H
#define QACTIONKIT_PLATFORMMENUADAPTER_P_H

#include <QAKPlatform/platformmenuadapter.h>

#include <functional>

#include <QtGui/qpa/qplatformmenu.h>

#include <QAKCore/private/actionview_p.h>

namespace QAK {

    class PlatformMenuBinding : public QObject {
    public:
        PlatformMenuBinding(ActionMenuModel *model, QPlatformMenu *menu, QPlatformMenuBar *bar,
                            std::function<void()> changed, QObject *parent);
        ~PlatformMenuBinding() override;

        void update();
        void synchronize(const QList<ActionViewItem> &desired);
        QObject *create(const ActionViewItem &item);
        void apply(const ActionViewItem &item, const ActionMenuModel::Entry &previous);
        void attach(int row, QObject *object);
        void detach(QObject *object);
        void assignShortcuts(QHash<QString, QKeySequence> &claims);

        QPointer<ActionMenuModel> model;
        QPointer<QPlatformMenu> menu;
        QPointer<QPlatformMenuBar> bar;
        std::function<void()> changed;
        QList<ActionViewItem> items;
        QHash<QObject *, PlatformMenuBinding *> children;
        bool updating = false;
        bool dirty = false;
        bool failed = false;
    };

    class PlatformMenuAdapterPrivate {
    public:
        QPointer<ActionContext> context;
        QScopedPointer<QPlatformMenuBar> bar;
        QScopedPointer<QPlatformMenu> menu;
        QScopedPointer<PlatformMenuBinding> binding;
        QMetaObject::Connection windowDestroyed;
    };

}

#endif
