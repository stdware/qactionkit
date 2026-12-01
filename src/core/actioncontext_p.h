#ifndef ACTIONCONTEXT_P_H
#define ACTIONCONTEXT_P_H

#include <QAKCore/actioncontext.h>

#include <QHash>
#include <QMap>
#include <QSet>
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

        struct CommandModels {
            QPointer<RuntimeAction> command;
            QSet<ActionMenuModel *> models;
            QMetaObject::Connection changed;
        };

        ActionPresentation staticPresentation(const QString &id) const;
        ActionPresentation menuPresentation(const RuntimeMenu *menu, const QString &id) const;
        void removeRegistration(const QString &id, bool destroyed);
        void invalidateId(const QString &id);
        void invalidateCommand(RuntimeAction *command);
        void watchCommand(RuntimeAction *command, ActionMenuModel *model);
        void unwatchCommand(RuntimeAction *command, ActionMenuModel *model);
        void updateShortcut(const QString &id);
        void updateShortcuts();
        void flush();

        ActionContext *q_ptr = nullptr;
        ActionRegistry *registry = nullptr;
        QMap<QString, Registration> registrations;
        QHash<QPair<QString, QByteArray>, Presentation> presentations;
        QHash<QString, int> presentationCounts;
        QHash<QString, quint64> presentationRevisions;
        QMap<QString, ActionMenuModel *> layoutModels;
        QMap<QString, ActionMenuModel *> menuModels;
        QHash<ActionMenuModel *, QSet<QString>> modelDependencies;
        QHash<RuntimeAction *, CommandModels> commandModels;
        QHash<RuntimeAction *, QPointer<RuntimeAction>> dirtyCommands;
        QSet<ActionMenuModel *> dirtyModels;
        QSet<QString> dirtyIds;
        QSet<QString> dirtyShortcuts;
        QList<QPointer<ActionMenuModel>> viewUpdates;
        QString iconTheme;
        QPointer<QObject> shortcutHost;
        QHash<QString, QPointer<QShortcut>> shortcuts;
        int updateDepth = 0;
        bool refreshing = false;
        bool allModelsDirty = false;
        bool allShortcutsDirty = false;
    };

}

#endif
