#include "actionmenumodel.h"
#include "actionmenumodel_p.h"

#include <algorithm>

#include <QSet>

namespace QAK {

    ActionMenuModel::ActionMenuModel(ActionContext *context, QObject *parent)
        : QAbstractListModel(parent), d_ptr(new ActionMenuModelPrivate) {
        d_ptr->context = context;
    }

    ActionMenuModel::~ActionMenuModel() = default;

    ActionContext *ActionMenuModel::context() const {
        return d_ptr->context;
    }

    ActionPresentation ActionMenuModel::presentation() const {
        return d_ptr->presentation;
    }

    ActionMenuModel::Entry ActionMenuModel::entryAt(int row) const {
        return d_ptr->entries.at(row);
    }

    int ActionMenuModel::rowCount(const QModelIndex &parent) const {
        return parent.isValid() ? 0 : d_ptr->entries.size();
    }

    QVariant ActionMenuModel::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() >= rowCount()) {
            return {};
        }
        const auto &entry = d_ptr->entries.at(index.row());
        switch (role) {
            case KindRole:         return entry.kind;
            case ActionIdRole:     return entry.actionId;
            case ActionRole:       return QVariant::fromValue(entry.action.data());
            case SubmenuRole:      return QVariant::fromValue(entry.submenu.data());
            case PresentationRole: return QVariant::fromValue(entry.presentation);
            case EnabledRole:      return entry.enabled;
            case VisibleRole:      return entry.visible;
            case PositionKeyRole:  return entry.positionKey;
            default:               return {};
        }
    }

    QHash<int, QByteArray> ActionMenuModel::roleNames() const {
        return {
            {KindRole, "kind"}, {ActionIdRole, "actionId"}, {ActionRole, "action"},
            {SubmenuRole, "submenu"}, {PresentationRole, "presentation"},
            {EnabledRole, "enabled"}, {VisibleRole, "visible"}, {PositionKeyRole, "positionKey"},
        };
    }

    bool ActionMenuModel::trigger(const QString &positionKey, RuntimeAction *expected, QObject *source) {
        for (const auto &entry : d_ptr->entries) {
            if (entry.positionKey == positionKey && entry.visible && entry.enabled &&
                entry.action && entry.action == expected && expected->isVisible()) {
                return entry.action->trigger(source);
            }
        }
        return false;
    }

    static bool sameEntry(const ActionMenuModel::Entry &left, const ActionMenuModel::Entry &right) {
        return left.kind == right.kind && left.actionId == right.actionId &&
               left.action == right.action && left.submenu == right.submenu &&
               left.presentation == right.presentation && left.enabled == right.enabled &&
               left.visible == right.visible && left.checkable == right.checkable &&
               left.checked == right.checked && left.presentationRevision == right.presentationRevision;
    }

    void ActionMenuModel::synchronize(const ActionPresentation &presentation, const QList<ActionMenuNode> &nodes) {
        if (d_ptr->presentation != presentation) {
            d_ptr->presentation = presentation;
            Q_EMIT presentationChanged();
        }
        QSet<QString> keys;
        for (const auto &node : nodes) {
            keys.insert(node.entry.positionKey);
        }
        auto &entries = d_ptr->entries;
        for (int row = entries.size() - 1; row >= 0; --row) {
            if (!keys.contains(entries.at(row).positionKey)) {
                beginRemoveRows({}, row, row);
                const auto entry = entries.takeAt(row);
                endRemoveRows();
                if (entry.submenu) {
                    entry.submenu->deleteLater();
                }
            }
        }
        for (int row = 0; row < nodes.size(); ++row) {
            const auto &node = nodes.at(row);
            const auto first = entries.cbegin() + row;
            const auto found = std::find_if(first, entries.cend(), [&node](const Entry &entry) {
                return entry.positionKey == node.entry.positionKey;
            });
            const bool inserted = found == entries.cend();
            if (!inserted && found != first) {
                const int previous = found - entries.cbegin();
                beginMoveRows({}, previous, previous, {}, row);
                entries.move(previous, row);
                endMoveRows();
            }
            auto entry = node.entry;
            const auto oldSubmenu = inserted ? QPointer<ActionMenuModel>() : entries.at(row).submenu;
            if (entry.kind == Submenu) {
                entry.submenu = oldSubmenu;
                if (!entry.submenu) {
                    entry.submenu = new ActionMenuModel(context(), this);
                }
                entry.submenu->synchronize(entry.presentation, node.children);
            }
            if (inserted) {
                beginInsertRows({}, row, row);
                entries.insert(row, entry);
                endInsertRows();
            } else if (!sameEntry(entries.at(row), entry)) {
                entries[row] = entry;
                Q_EMIT dataChanged(index(row), index(row));
                if (oldSubmenu && oldSubmenu != entry.submenu) {
                    oldSubmenu->deleteLater();
                }
            }
        }
    }

}
