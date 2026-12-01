#ifndef QACTIONKIT_ACTIONMENUMODEL_P_H
#define QACTIONKIT_ACTIONMENUMODEL_P_H

#include <QAKCore/actionmenumodel.h>

#include <QHash>

namespace QAK {

    struct ActionMenuNode {
        ActionMenuModel::Entry entry;
        QList<ActionMenuNode> children;
        bool parentEnabled = true;
        bool parentVisible = true;
    };

    inline bool sameMenuEntry(const ActionMenuModel::Entry &left, const ActionMenuModel::Entry &right) {
        return left.kind == right.kind && left.actionId == right.actionId &&
               left.action == right.action && left.submenu == right.submenu &&
               left.presentation == right.presentation && left.enabled == right.enabled &&
               left.visible == right.visible && left.checkable == right.checkable &&
               left.checked == right.checked && left.presentationRevision == right.presentationRevision;
    }

    class ActionMenuModelPrivate {
    public:
        struct CommandRow {
            int row;
            bool parentEnabled;
            bool parentVisible;
        };

        ActionContext *context = nullptr;
        ActionPresentation presentation;
        QList<ActionMenuModel::Entry> entries;
        QHash<RuntimeAction *, QList<CommandRow>> commandRows;
        QList<int> updatedRows;
        bool viewUpdatePending = false;
        bool structureChanged = false;
    };

}

#endif
