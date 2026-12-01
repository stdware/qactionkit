#include "runtimemenu.h"
#include "runtimemenu_p.h"

#include <utility>

namespace QAK {

    RuntimeMenu::Entry RuntimeMenu::Entry::action(const QString &key, RuntimeAction *command) {
        return {Action, key, command, {}, {}};
    }

    RuntimeMenu::Entry RuntimeMenu::Entry::actionReference(const QString &key, const QString &id) {
        return {ActionReference, key, {}, id, {}};
    }

    RuntimeMenu::Entry RuntimeMenu::Entry::submenu(const QString &key, RuntimeMenu *menu) {
        return {Submenu, key, {}, {}, menu};
    }

    RuntimeMenu::Entry RuntimeMenu::Entry::separator(const QString &key) {
        return {Separator, key, {}, {}, {}};
    }

    RuntimeMenuPrivate::RuntimeMenuPrivate(RuntimeMenu *menu) : q_ptr(menu) {
    }

    void RuntimeMenuPrivate::connectChild(QObject *child, qsizetype references) {
        auto &watch = children[child];
        if (watch.references == 0) {
            if (auto *command = qobject_cast<RuntimeAction *>(child)) {
                watch.connections.append(QObject::connect(command, &RuntimeAction::changed, q_ptr, &RuntimeMenu::changed));
            } else if (auto *menu = qobject_cast<RuntimeMenu *>(child)) {
                watch.connections.append(QObject::connect(menu, &RuntimeMenu::changed, q_ptr, &RuntimeMenu::changed));
                watch.connections.append(QObject::connect(menu, &RuntimeMenu::modelChanged, q_ptr, &RuntimeMenu::modelChanged));
            }
            watch.connections.append(QObject::connect(child, &QObject::destroyed, q_ptr, [this, child] {
                children.remove(child);
                if (entries.removeIf([this](const auto &entry) {
                        const bool expired = (entry.kind == RuntimeMenu::Entry::Action && !entry.command) ||
                                             (entry.kind == RuntimeMenu::Entry::Submenu && !entry.menu);
                        if (expired) {
                            keys.remove(entry.key);
                        }
                        return expired;
                    })) {
                    q_ptr->notifyEntriesChanged();
                }
            }));
        }
        watch.references += references;
    }

    void RuntimeMenuPrivate::disconnectChild(QObject *child) {
        auto it = children.find(child);
        if (it != children.end() && --it->references == 0) {
            for (const auto &connection : std::as_const(it->connections)) {
                QObject::disconnect(connection);
            }
            children.erase(it);
        }
    }

    RuntimeMenu::RuntimeMenu(QObject *parent) : QObject(parent), d_ptr(new RuntimeMenuPrivate(this)) {
    }

    RuntimeMenu::~RuntimeMenu() = default;

    QString RuntimeMenu::actionId() const {
        return d_ptr->id;
    }

    void RuntimeMenu::setActionId(const QString &id) {
        if (d_ptr->registrations == 0 && d_ptr->id != id) {
            d_ptr->id = id;
            Q_EMIT changed();
        }
    }

    bool RuntimeMenu::isEnabled() const {
        return d_ptr->enabled;
    }

    void RuntimeMenu::setEnabled(bool enabled) {
        if (d_ptr->enabled != enabled) {
            d_ptr->enabled = enabled;
            Q_EMIT modelChanged(QPrivateSignal());
            Q_EMIT changed();
        }
    }

    bool RuntimeMenu::isVisible() const {
        return d_ptr->visible;
    }

    void RuntimeMenu::setVisible(bool visible) {
        if (d_ptr->visible != visible) {
            d_ptr->visible = visible;
            Q_EMIT modelChanged(QPrivateSignal());
            Q_EMIT changed();
        }
    }

    QVariant RuntimeMenu::textOverride() const {
        return d_ptr->text;
    }

    void RuntimeMenu::setTextOverride(const QVariant &text) {
        if (d_ptr->text != text) {
            d_ptr->text = text;
            Q_EMIT modelChanged(QPrivateSignal());
            Q_EMIT changed();
        }
    }

    QVariant RuntimeMenu::iconOverride() const {
        return d_ptr->icon;
    }

    void RuntimeMenu::setIconOverride(const ActionIcon &icon) {
        setIconOverrideValue(QVariant::fromValue(icon));
    }

    void RuntimeMenu::setIconOverrideValue(const QVariant &icon) {
        if (d_ptr->icon != icon) {
            d_ptr->icon = icon;
            Q_EMIT modelChanged(QPrivateSignal());
            Q_EMIT changed();
        }
    }

    QList<RuntimeMenu::Entry> RuntimeMenu::entries() const {
        return d_ptr->entries;
    }

    static bool containsMenu(const RuntimeMenu *menu, const RuntimeMenu *target, QSet<const RuntimeMenu *> &visited) {
        if (menu == target) {
            return true;
        }
        if (!menu || visited.contains(menu)) {
            return false;
        }
        visited.insert(menu);
        for (const auto &entry : menu->entries()) {
            if (containsMenu(entry.menu, target, visited)) {
                return true;
            }
        }
        return false;
    }

    static QObject *entryChild(const RuntimeMenu::Entry &entry) {
        if (entry.kind == RuntimeMenu::Entry::Action) {
            return entry.command;
        }
        if (entry.kind == RuntimeMenu::Entry::Submenu) {
            return entry.menu;
        }
        return nullptr;
    }

    static bool isValidEntry(const RuntimeMenu::Entry &entry, const RuntimeMenu *parent,
                             QSet<const RuntimeMenu *> &visited) {
        using Entry = RuntimeMenu::Entry;
        switch (entry.kind) {
            case Entry::Action: return bool(entry.command);
            case Entry::ActionReference: return !entry.id.isEmpty();
            case Entry::Submenu: return entry.menu && !containsMenu(entry.menu, parent, visited);
            case Entry::Separator: return true;
        }
        return false;
    }

    bool RuntimeMenu::setEntries(const QList<Entry> &entries) {
        if (d_ptr->entries == entries) {
            return true;
        }
        QSet<QString> keys;
        QSet<const RuntimeMenu *> visited;
        QHash<QObject *, qsizetype> children;
        keys.reserve(entries.size());
        for (const auto &entry : entries) {
            if (entry.key.isEmpty() || keys.contains(entry.key) || !isValidEntry(entry, this, visited)) {
                return false;
            }
            keys.insert(entry.key);
            if (auto *child = entryChild(entry)) {
                ++children[child];
            }
        }
        for (auto it = d_ptr->children.begin(); it != d_ptr->children.end();) {
            const auto references = children.take(it.key());
            if (references) {
                it->references = references;
                ++it;
            } else {
                for (const auto &connection : std::as_const(it->connections)) {
                    disconnect(connection);
                }
                it = d_ptr->children.erase(it);
            }
        }
        for (auto it = children.cbegin(); it != children.cend(); ++it) {
            d_ptr->connectChild(it.key(), it.value());
        }
        d_ptr->entries = entries;
        d_ptr->keys = std::move(keys);
        notifyEntriesChanged();
        return true;
    }

    int RuntimeMenu::count() const {
        return d_ptr->entries.size();
    }

    bool RuntimeMenu::insertEntry(int index, const Entry &entry) {
        QSet<const RuntimeMenu *> visited;
        if (index < 0 || index > count() || entry.key.isEmpty() || d_ptr->keys.contains(entry.key) ||
            !isValidEntry(entry, this, visited)) {
            return false;
        }
        d_ptr->entries.insert(index, entry);
        d_ptr->keys.insert(entry.key);
        if (auto *child = entryChild(entry)) {
            d_ptr->connectChild(child);
        }
        notifyEntriesChanged();
        return true;
    }

    bool RuntimeMenu::insertAction(int index, const QString &key, RuntimeAction *command) {
        return insertEntry(index, Entry::action(key, command));
    }

    bool RuntimeMenu::insertActionReference(int index, const QString &key, const QString &id) {
        return insertEntry(index, Entry::actionReference(key, id));
    }

    bool RuntimeMenu::insertMenu(int index, const QString &key, RuntimeMenu *menu) {
        return insertEntry(index, Entry::submenu(key, menu));
    }

    bool RuntimeMenu::insertSeparator(int index, const QString &key) {
        return insertEntry(index, Entry::separator(key));
    }

    bool RuntimeMenu::removeEntry(const QString &key) {
        if (!d_ptr->keys.remove(key)) {
            return false;
        }
        qsizetype index = d_ptr->entries.size() - 1;
        if (d_ptr->entries.at(index).key != key) {
            index = 0;
            while (d_ptr->entries.at(index).key != key) {
                ++index;
            }
        }
        const auto entry = d_ptr->entries.takeAt(index);
        if (auto *child = entryChild(entry)) {
            d_ptr->disconnectChild(child);
        }
        notifyEntriesChanged();
        return true;
    }

    void RuntimeMenu::notifyEntriesChanged() {
        Q_EMIT entriesChanged();
        Q_EMIT modelChanged(QPrivateSignal());
        Q_EMIT changed();
    }

    void RuntimeMenu::setRegistered(bool registered) {
        d_ptr->registrations += registered ? 1 : -1;
    }

}
