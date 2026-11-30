#ifndef QACTIONKIT_ACTIONVIEW_P_H
#define QACTIONKIT_ACTIONVIEW_P_H

#include <algorithm>

#include <QSet>

#include <QAKCore/actioncontext.h>

namespace QAK {

    struct ActionViewItem {
        ActionMenuModel::Entry entry;
        QPointer<QObject> payload;
        QPointer<QObject> object;
    };

    template <typename Accept>
    QList<ActionViewItem> actionViewItems(ActionMenuModel *model, const QByteArray &backend, Accept accept) {
        using Model = ActionMenuModel;
        QList<ActionViewItem> result;
        if (!model) {
            return result;
        }
        for (int row = 0; row < model->rowCount(); ++row) {
            auto entry = model->entryAt(row);
            QObject *payload = entry.actionId.isEmpty() ? nullptr
                : model->context()->presentationPayload(entry.actionId, backend);
            if (!entry.visible || !accept(entry, payload)) {
                continue;
            }
            if (entry.kind == Model::Separator && (result.isEmpty() || result.last().entry.kind == Model::Separator)) {
                continue;
            }
            result.append({entry, payload, {}});
        }
        if (!result.isEmpty() && result.last().entry.kind == Model::Separator) {
            result.removeLast();
        }
        return result;
    }

    template <typename Create, typename Update, typename Attach, typename Detach, typename Destroy>
    void synchronizeActionView(QList<ActionViewItem> &items, const QList<ActionViewItem> &desired,
                               Create create, Update update, Attach attach, Detach detach, Destroy destroy) {
        QHash<QString, const ActionViewItem *> keys;
        for (const auto &item : desired) {
            keys.insert(item.entry.positionKey, &item);
        }
        for (int row = items.size() - 1; row >= 0; --row) {
            const auto &item = items.at(row);
            const auto *next = keys.value(item.entry.positionKey);
            if (!next || !item.object || item.entry.kind != next->entry.kind ||
                item.payload != next->payload || item.entry.presentationRevision != next->entry.presentationRevision ||
                item.entry.action != next->entry.action || item.entry.submenu != next->entry.submenu) {
                const auto removed = items.takeAt(row);
                if (removed.object) {
                    detach(row, removed.object.data());
                    if (removed.object) {
                        destroy(removed);
                    }
                }
            }
        }
        for (int row = 0; row < desired.size(); ++row) {
            auto item = desired.at(row);
            const auto first = items.cbegin() + row;
            const auto found = std::find_if(first, items.cend(), [&item](const ActionViewItem &existing) {
                return existing.entry.positionKey == item.entry.positionKey;
            });
            if (found == items.cend()) {
                item.object = create(item);
                items.insert(row, item);
                if (item.object) {
                    update(item, ActionMenuModel::Entry{});
                    attach(row, item.object.data());
                }
            } else {
                const int previous = found - items.cbegin();
                item.object = found->object;
                const auto previousEntry = found->entry;
                if (previous != row) {
                    items.removeAt(previous);
                    if (item.object) {
                        detach(previous, item.object.data());
                    }
                    items.insert(row, item);
                    if (item.object) {
                        attach(row, item.object.data());
                    }
                } else {
                    items[row] = item;
                }
                if (item.object) {
                    update(item, previousEntry);
                }
            }
        }
    }

    template <typename Observer>
    void observeActionView(ActionMenuModel *model, QObject *receiver, Observer observer) {
        QObject::connect(model, &ActionMenuModel::rowsInserted, receiver, observer);
        QObject::connect(model, &ActionMenuModel::rowsRemoved, receiver, observer);
        QObject::connect(model, &ActionMenuModel::rowsMoved, receiver, observer);
        QObject::connect(model, &ActionMenuModel::dataChanged, receiver, observer);
        QObject::connect(model, &ActionMenuModel::modelReset, receiver, observer);
    }

}

#endif
