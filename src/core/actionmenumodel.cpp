#include "actionmenumodel.h"
#include "actionmenumodel_p.h"

#include <algorithm>
#include <utility>

#include <QSet>

#include <QAKCore/private/actioncontext_p.h>

namespace QAK {

    ActionMenuModel::ActionMenuModel(ActionContext *context, QObject *parent)
        : QAbstractListModel(parent), d_ptr(new ActionMenuModelPrivate) {
        d_ptr->context = context;
    }

    ActionMenuModel::~ActionMenuModel() {
        auto *contextData = context()->d_func();
        for (auto it = d_ptr->commandRows.cbegin(); it != d_ptr->commandRows.cend(); ++it) {
            contextData->unwatchCommand(it.key(), this);
        }
    }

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

    bool ActionMenuModel::trigger(const QString &positionKey, RuntimeAction *expected, const TriggerContext &context) {
        for (const auto &entry : d_ptr->entries) {
            if (entry.positionKey == positionKey && entry.visible && entry.enabled &&
                entry.action && entry.action == expected && expected->isVisible()) {
                return entry.action->trigger(context);
            }
        }
        return false;
    }

    void ActionMenuModel::scheduleViewUpdate(bool structureChanged) {
        d_ptr->structureChanged |= structureChanged;
        if (!d_ptr->viewUpdatePending) {
            d_ptr->viewUpdatePending = true;
            context()->d_func()->viewUpdates.append(this);
        }
    }

    void ActionMenuModel::notifyViews() {
        d_ptr->viewUpdatePending = false;
        const bool structureChanged = std::exchange(d_ptr->structureChanged, false);
        const auto rows = std::exchange(d_ptr->updatedRows, {});
        Q_EMIT modelUpdated(structureChanged, rows);
    }

    void ActionMenuModel::updateCommand(RuntimeAction *command, const Entry &state) {
        const auto rows = d_ptr->commandRows.value(command);
        for (const auto &occurrence : rows) {
            auto &previous = d_ptr->entries[occurrence.row];
            auto entry = state;
            entry.positionKey = previous.positionKey;
            entry.enabled = entry.enabled && occurrence.parentEnabled;
            entry.visible = entry.visible && occurrence.parentVisible;
            if (!sameMenuEntry(previous, entry)) {
                previous = std::move(entry);
                if (!d_ptr->structureChanged) {
                    d_ptr->updatedRows.append(occurrence.row);
                }
                scheduleViewUpdate();
                Q_EMIT dataChanged(index(occurrence.row), index(occurrence.row));
            }
        }
    }

    void ActionMenuModel::synchronize(const ActionPresentation &presentation, const QList<ActionMenuNode> &nodes) {
        auto *contextData = context()->d_func();
        QHash<RuntimeAction *, QList<ActionMenuModelPrivate::CommandRow>> commandRows;
        for (int row = 0; row < nodes.size(); ++row) {
            const auto &node = nodes.at(row);
            if (auto *command = node.entry.action.data()) {
                commandRows[command].append({row, node.parentEnabled, node.parentVisible});
                contextData->watchCommand(command, this);
            }
        }
        if (d_ptr->presentation != presentation) {
            d_ptr->presentation = presentation;
            scheduleViewUpdate();
            Q_EMIT presentationChanged();
        }
        QSet<QString> keys;
        keys.reserve(nodes.size());
        for (const auto &node : nodes) {
            keys.insert(node.entry.positionKey);
        }
        auto &entries = d_ptr->entries;
        for (int last = entries.size() - 1; last >= 0;) {
            if (keys.contains(entries.at(last).positionKey)) {
                --last;
                continue;
            }
            int first = last;
            while (first > 0 && !keys.contains(entries.at(first - 1).positionKey)) {
                --first;
            }
            beginRemoveRows({}, first, last);
            QList<QPointer<ActionMenuModel>> removedSubmenus;
            for (int row = first; row <= last; ++row) {
                if (const auto submenu = entries.at(row).submenu) {
                    removedSubmenus.append(submenu);
                }
            }
            entries.remove(first, last - first + 1);
            endRemoveRows();
            for (const auto &submenu : removedSubmenus) {
                if (submenu) {
                    submenu->deleteLater();
                }
            }
            scheduleViewUpdate(true);
            last = first - 1;
        }

        QSet<QString> retainedKeys;
        retainedKeys.reserve(entries.size());
        for (const auto &entry : std::as_const(entries)) {
            retainedKeys.insert(entry.positionKey);
        }
        entries.reserve(nodes.size());
        const auto resolveSubmenu = [this](const ActionMenuNode &node, QPointer<ActionMenuModel> submenu) {
            auto entry = node.entry;
            if (entry.kind == Submenu) {
                if (!submenu) {
                    submenu = new ActionMenuModel(context(), this);
                }
                entry.submenu = submenu;
                entry.submenu->synchronize(entry.presentation, node.children);
            }
            return entry;
        };
        for (int row = 0; row < nodes.size();) {
            const auto &node = nodes.at(row);
            const auto &key = node.entry.positionKey;
            if (!retainedKeys.contains(key)) {
                int end = row + 1;
                while (end < nodes.size() && !retainedKeys.contains(nodes.at(end).entry.positionKey)) {
                    ++end;
                }
                beginInsertRows({}, row, end - 1);
                if (row != entries.size()) {
                    entries.insert(row, end - row, Entry{});
                    for (int index = row; index < end; ++index) {
                        entries[index] = resolveSubmenu(nodes.at(index), {});
                    }
                } else {
                    for (int index = row; index < end; ++index) {
                        entries.append(resolveSubmenu(nodes.at(index), {}));
                    }
                }
                endInsertRows();
                scheduleViewUpdate(true);
                row = end;
                continue;
            }
            if (entries.at(row).positionKey != key) {
                const auto found = std::find_if(entries.cbegin() + row + 1, entries.cend(), [&key](const Entry &entry) {
                    return entry.positionKey == key;
                });
                const int previous = found - entries.cbegin();
                int count = 1;
                while (previous + count < entries.size() && row + count < nodes.size() &&
                       entries.at(previous + count).positionKey == nodes.at(row + count).entry.positionKey) {
                    ++count;
                }
                beginMoveRows({}, previous, previous + count - 1, {}, row);
                if (count == 1) {
                    entries.move(previous, row);
                } else {
                    std::rotate(entries.begin() + row, entries.begin() + previous, entries.begin() + previous + count);
                }
                endMoveRows();
                scheduleViewUpdate(true);
            }
            const auto oldSubmenu = entries.at(row).submenu;
            auto entry = resolveSubmenu(node, oldSubmenu);
            if (!sameMenuEntry(entries.at(row), entry)) {
                entries[row] = std::move(entry);
                if (!d_ptr->structureChanged) {
                    d_ptr->updatedRows.append(row);
                }
                scheduleViewUpdate();
                Q_EMIT dataChanged(index(row), index(row));
                if (oldSubmenu && oldSubmenu != entries.at(row).submenu) {
                    oldSubmenu->deleteLater();
                }
            }
            ++row;
        }

        for (auto it = d_ptr->commandRows.cbegin(); it != d_ptr->commandRows.cend(); ++it) {
            if (!commandRows.contains(it.key())) {
                contextData->unwatchCommand(it.key(), this);
            }
        }
        d_ptr->commandRows = std::move(commandRows);
    }

}
