#ifndef QACTIONKIT_ACTIONVIEW_P_H
#define QACTIONKIT_ACTIONVIEW_P_H

#include <algorithm>

#include <QSet>

#include <QAKCore/actioncontext.h>
#include <QAKCore/private/actionmenumodel_p.h>

namespace QAK {

    struct ActionViewItem {
        ActionMenuModel::Entry entry;
        QPointer<QObject> payload;
        QPointer<QObject> object;
        int modelRow = -1;
    };

    template <typename Accept>
    QList<ActionViewItem> actionViewItems(ActionMenuModel *model, const QByteArray &backend, Accept accept) {
        using Model = ActionMenuModel;
        QList<ActionViewItem> result;
        if (!model) {
            return result;
        }
        const int count = model->rowCount();
        result.reserve(count);
        for (int row = 0; row < count; ++row) {
            auto entry = model->entryAt(row);
            if (!entry.visible) {
                continue;
            }
            QObject *payload = entry.actionId.isEmpty() ? nullptr
                : model->context()->presentationPayload(entry.actionId, backend);
            if (!accept(entry, payload)) {
                continue;
            }
            if (entry.kind == Model::Separator && (result.isEmpty() || result.last().entry.kind == Model::Separator)) {
                continue;
            }
            result.append({entry, payload, {}, row});
        }
        if (!result.isEmpty() && result.last().entry.kind == Model::Separator) {
            result.removeLast();
        }
        return result;
    }

    template <typename Update>
    bool updateActionViewRows(QList<ActionViewItem> &items, ActionMenuModel *model, const QList<int> &rows, Update update) {
        if (!model) {
            return false;
        }
        for (const int row : rows) {
            const auto entry = model->entryAt(row);
            const auto item = std::lower_bound(items.begin(), items.end(), row, [](const auto &item, int row) {
                return item.modelRow < row;
            });
            if (item == items.end() || item->modelRow != row) {
                if (entry.visible) {
                    return false;
                }
                continue;
            }
            const auto previous = item->entry;
            if (!entry.visible || !item->object || entry.kind != previous.kind || entry.actionId != previous.actionId ||
                entry.action != previous.action || entry.submenu != previous.submenu ||
                entry.presentationRevision != previous.presentationRevision) {
                return false;
            }
            if (!sameMenuEntry(previous, entry)) {
                item->entry = entry;
                update(*item, previous);
            }
        }
        return true;
    }

    template <typename Create, typename Update, typename Attach, typename Detach, typename Destroy>
    void synchronizeActionView(QList<ActionViewItem> &items, const QList<ActionViewItem> &desired,
                               Create create, Update update, Attach attach, Detach detach, Destroy destroy) {
        QHash<QString, const ActionViewItem *> keys;
        if (!items.isEmpty()) {
            keys.reserve(desired.size());
            for (const auto &item : desired) {
                keys.insert(item.entry.positionKey, &item);
            }
        }
        int objectIndex = std::count_if(items.cbegin(), items.cend(), [](const auto &item) { return bool(item.object); });
        QSet<QString> retainedKeys;
        retainedKeys.reserve(items.size());
        const auto canRetain = [&keys](const ActionViewItem &item) {
            const auto *next = keys.value(item.entry.positionKey);
            return next && item.object && item.entry.kind == next->entry.kind &&
                   item.payload == next->payload && item.entry.presentationRevision == next->entry.presentationRevision &&
                   item.entry.action == next->entry.action && item.entry.submenu == next->entry.submenu;
        };
        for (int last = items.size() - 1; last >= 0;) {
            if (canRetain(items.at(last))) {
                retainedKeys.insert(items.at(last).entry.positionKey);
                --objectIndex;
                --last;
                continue;
            }
            int first = last;
            while (first > 0 && !canRetain(items.at(first - 1))) {
                --first;
            }
            for (int row = last; row >= first; --row) {
                const auto removed = items.at(row);
                if (removed.object) {
                    items[row].object.clear();
                    detach(row, removed.object.data(), --objectIndex);
                    if (removed.object) {
                        destroy(removed);
                    }
                }
            }
            items.remove(first, last - first + 1);
            last = first - 1;
        }
        objectIndex = 0;
        items.reserve(desired.size());
        for (int row = 0; row < desired.size();) {
            const auto &key = desired.at(row).entry.positionKey;
            if (!retainedKeys.contains(key)) {
                int end = row + 1;
                while (end < desired.size() && !retainedKeys.contains(desired.at(end).entry.positionKey)) {
                    ++end;
                }
                const bool append = row == items.size();
                if (!append) {
                    items.insert(row, end - row, ActionViewItem{});
                }
                for (; row < end; ++row) {
                    auto item = desired.at(row);
                    item.object = create(item);
                    if (append) {
                        items.append(item);
                    } else {
                        items[row] = item;
                    }
                    if (item.object) {
                        update(item, ActionMenuModel::Entry{});
                        if (item.object) {
                            attach(row, item.object.data(), objectIndex, append ? row + 1 : end);
                            objectIndex += bool(item.object);
                        }
                    }
                }
                continue;
            }
            auto item = desired.at(row);
            const auto first = items.cbegin() + row;
            const auto found = first->entry.positionKey == key ? first
                : std::find_if(first + 1, items.cend(), [&key](const auto &existing) {
                    return existing.entry.positionKey == key;
                });
            const int previous = found - items.cbegin();
            item.object = found->object;
            const auto previousEntry = found->entry;
            if (previous != row) {
                const int previousIndex = objectIndex + std::count_if(first, found, [](const auto &existing) {
                    return bool(existing.object);
                });
                items[previous].object.clear();
                if (item.object) {
                    detach(previous, item.object.data(), previousIndex);
                }
                items.move(previous, row);
            }
            items[row] = item;
            if (item.object && previous != row) {
                attach(row, item.object.data(), objectIndex, row + 1);
            }
            if (item.object) {
                if (!sameMenuEntry(item.entry, previousEntry)) {
                    update(item, previousEntry);
                }
                objectIndex += bool(item.object);
            }
            ++row;
        }
    }

    template <typename Observer>
    void observeActionView(ActionMenuModel *model, QObject *receiver, Observer observer) {
        QObject::connect(model, &ActionMenuModel::modelUpdated, receiver, observer);
    }

}

#endif
