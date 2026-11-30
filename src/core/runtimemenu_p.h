#ifndef QACTIONKIT_RUNTIMEMENU_P_H
#define QACTIONKIT_RUNTIMEMENU_P_H

#include <QAKCore/runtimemenu.h>

namespace QAK {

    class RuntimeMenuPrivate {
    public:
        QString id;
        bool enabled = true;
        bool visible = true;
        QVariant text;
        QVariant icon;
        int registrations = 0;
        QList<RuntimeMenu::Entry> entries;
        QList<QMetaObject::Connection> connections;
    };

}

#endif
