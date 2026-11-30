#ifndef ACTIONCONTEXT_P_H
#define ACTIONCONTEXT_P_H

#include <QAKCore/actioncontext.h>

#include <QMap>
#include <QShortcut>

namespace QAK {

    class ActionContextPrivate {
        Q_DECLARE_PUBLIC(ActionContext)
    public:
        struct Registration {
            QPointer<RuntimeAction> action;
            QPointer<RuntimeMenu> menu;
            QMetaObject::Connection changed;
            QMetaObject::Connection destroyed;
        };

        struct Presentation {
            QPointer<QObject> payload;
            QObject *owner;
            QMetaObject::Connection payloadDestroyed;
            QMetaObject::Connection ownerDestroyed;
        };

        ActionPresentation staticPresentation(const QString &id) const;
        ActionPresentation menuPresentation(const RuntimeMenu *menu, const QString &id) const;
        void removeRegistration(const QString &id, bool destroyed);
        void updateShortcuts();

        ActionContext *q_ptr = nullptr;
        ActionRegistry *registry = nullptr;
        QMap<QString, Registration> registrations;
        QHash<QPair<QString, QByteArray>, Presentation> presentations;
        QHash<QString, quint64> presentationRevisions;
        QMap<QString, ActionMenuModel *> layoutModels;
        QMap<QString, ActionMenuModel *> menuModels;
        QString iconTheme;
        QPointer<QObject> shortcutHost;
        QHash<QString, QPointer<QShortcut>> shortcuts;
        QHash<QObject *, QHash<QString, QKeySequence>> nativeShortcuts;
        QHash<QObject *, QMetaObject::Connection> nativeShortcutOwners;
        bool refreshing = false;
        bool dirty = false;
    };

}

#endif
