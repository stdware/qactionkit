#ifndef QUICKACTIONITEM_P_P_H
#define QUICKACTIONITEM_P_P_H

#include <QAKQuick/private/quickactionitem_p.h>

#include <QPointer>

#include <QAKCore/actioncontext.h>

namespace QAK {
    class QuickActionItemPrivate {
        Q_DECLARE_PUBLIC(QuickActionItem)
    public:
        QuickActionItem *q_ptr;
        QString actionId;
        QPointer<QQmlComponent> actionComponent;
        QPointer<ActionContext> context;
        QString registeredId;
    };
}

#endif // QUICKACTIONITEM_P_P_H
