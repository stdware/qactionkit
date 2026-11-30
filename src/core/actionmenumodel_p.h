#ifndef QACTIONKIT_ACTIONMENUMODEL_P_H
#define QACTIONKIT_ACTIONMENUMODEL_P_H

#include <QAKCore/actionmenumodel.h>

namespace QAK {

    struct ActionMenuNode {
        ActionMenuModel::Entry entry;
        QList<ActionMenuNode> children;
    };

    class ActionMenuModelPrivate {
    public:
        ActionContext *context = nullptr;
        ActionPresentation presentation;
        QList<ActionMenuModel::Entry> entries;
    };

}

#endif
