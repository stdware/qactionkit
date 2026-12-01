#ifndef QACTIONKIT_RUNTIMEMENU_P_H
#define QACTIONKIT_RUNTIMEMENU_P_H

#include <QAKCore/runtimemenu.h>

#include <QHash>
#include <QSet>

namespace QAK {

    class RuntimeMenuPrivate {
    public:
        struct ChildConnections {
            QList<QMetaObject::Connection> connections;
            qsizetype references = 0;
        };

        explicit RuntimeMenuPrivate(RuntimeMenu *menu);
        void connectChild(QObject *child, qsizetype references = 1);
        void disconnectChild(QObject *child);

        RuntimeMenu *q_ptr;
        QString id;
        bool enabled = true;
        bool visible = true;
        QVariant text;
        QVariant icon;
        int registrations = 0;
        QList<RuntimeMenu::Entry> entries;
        QSet<QString> keys;
        QHash<QObject *, ChildConnections> children;
    };

}

#endif
