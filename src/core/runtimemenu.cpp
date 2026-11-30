#include "runtimemenu.h"
#include "runtimemenu_p.h"

#include <algorithm>

#include <QSet>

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

    RuntimeMenu::RuntimeMenu(QObject *parent) : QObject(parent), d_ptr(new RuntimeMenuPrivate) {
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
            Q_EMIT changed();
        }
    }

    bool RuntimeMenu::isVisible() const {
        return d_ptr->visible;
    }

    void RuntimeMenu::setVisible(bool visible) {
        if (d_ptr->visible != visible) {
            d_ptr->visible = visible;
            Q_EMIT changed();
        }
    }

    QVariant RuntimeMenu::textOverride() const {
        return d_ptr->text;
    }

    void RuntimeMenu::setTextOverride(const QVariant &text) {
        if (d_ptr->text != text) {
            d_ptr->text = text;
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

    bool RuntimeMenu::setEntries(const QList<Entry> &entries) {
        QSet<QString> keys;
        QSet<const RuntimeMenu *> visited;
        for (const auto &entry : entries) {
            if (entry.key.isEmpty() || keys.contains(entry.key) ||
                (entry.kind == Entry::Action && !entry.command) ||
                (entry.kind == Entry::ActionReference && entry.id.isEmpty()) ||
                (entry.kind == Entry::Submenu && (!entry.menu || containsMenu(entry.menu, this, visited)))) {
                return false;
            }
            keys.insert(entry.key);
        }
        for (const auto &connection : d_ptr->connections) {
            disconnect(connection);
        }
        d_ptr->connections.clear();
        d_ptr->entries = entries;
        for (const auto &entry : entries) {
            QObject *object = nullptr;
            if (entry.command) {
                object = entry.command;
                d_ptr->connections.append(connect(entry.command, &RuntimeAction::changed, this, &RuntimeMenu::changed));
            } else if (entry.menu) {
                object = entry.menu;
                d_ptr->connections.append(connect(entry.menu, &RuntimeMenu::changed, this, &RuntimeMenu::changed));
            }
            if (object) {
                d_ptr->connections.append(connect(object, &QObject::destroyed, this, [this] {
                    auto entries = d_ptr->entries;
                    entries.removeIf([](const Entry &entry) {
                        return (entry.kind == Entry::Action && !entry.command) ||
                               (entry.kind == Entry::Submenu && !entry.menu);
                    });
                    setEntries(entries);
                }));
            }
        }
        Q_EMIT entriesChanged();
        Q_EMIT changed();
        return true;
    }

    int RuntimeMenu::count() const {
        return d_ptr->entries.size();
    }

    bool RuntimeMenu::insertEntry(int index, const Entry &entry) {
        if (index < 0 || index > count()) {
            return false;
        }
        auto entries = d_ptr->entries;
        entries.insert(index, entry);
        return setEntries(entries);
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
        auto entries = d_ptr->entries;
        if (entries.removeIf([&key](const Entry &entry) { return entry.key == key; }) == 0) {
            return false;
        }
        return setEntries(entries);
    }

    void RuntimeMenu::setRegistered(bool registered) {
        d_ptr->registrations += registered ? 1 : -1;
    }

}
