#include "actioncontext.h"
#include "actioncontext_p.h"

#include <utility>

#include <QScopedValueRollback>
#include <QSet>
#include <QtAlgorithms>

#include <QAKCore/actionregistry.h>
#include <QAKCore/private/actionmenumodel_p.h>

namespace QAK {

    static bool hasOverride(const QVariant &value) {
        return value.isValid() && !value.isNull();
    }

    static ActionIcon iconOverride(const QVariant &value) {
        if (value.canConvert<ActionIcon>()) {
            return value.value<ActionIcon>();
        }
        const auto properties = value.toMap();
        const auto url = properties.value(QStringLiteral("source")).toUrl();
        ActionIcon result(url);
        auto color = properties.value(QStringLiteral("color")).value<QColor>();
        if (!color.isValid()) {
            color = QColor::fromString(properties.value(QStringLiteral("color")).toString());
        }
        const auto mask = properties.value(QStringLiteral("mask")).toUrl();
        if (color.isValid()) {
            if (mask.isEmpty()) {
                result.setTint(color);
            } else {
                result.setTintMask(mask, color);
            }
        }
        return result;
    }

    ActionPresentation ActionContextPrivate::staticPresentation(const QString &id) const {
        ActionPresentation result;
        result.text = id;
        result.shortText = id;
        if (!registry) {
            return result;
        }
        const auto info = registry->actionInfo(id);
        if (info) {
            result.text = info->text().toString();
            result.shortText = info->shortText().toString();
            result.description = info->description().toString();
            result.category = info->category().toString();
            result.icon = registry->actionIcon(iconTheme, id, info->icon()).value_or(ActionIcon());
            if (info->isCommand()) {
                result.shortcuts = registry->actionShortcuts(id);
                result.menuRole = info->menuRole();
            }
            const auto attributes = info->attributes();
            for (auto it = attributes.cbegin(); it != attributes.cend(); ++it) {
                result.attributes.append(QVariantMap{{"name", it.key().name}, {"namespace", it.key().namespaceUri},
                                                    {"value", it.value()}});
            }
        }
        return result;
    }

    ActionPresentation ActionContextPrivate::menuPresentation(const RuntimeMenu *menu, const QString &id) const {
        auto result = staticPresentation(id);
        if (menu) {
            if (hasOverride(menu->textOverride())) {
                result.text = menu->textOverride().toString();
                result.shortText = result.text;
            }
            if (hasOverride(menu->iconOverride())) {
                result.icon = iconOverride(menu->iconOverride());
            }
        }
        return result;
    }

    void ActionContextPrivate::removeRegistration(const QString &id, bool destroyed) {
        Q_Q(ActionContext);
        auto entry = registrations.take(id);
        QObject::disconnect(entry.changed);
        QObject::disconnect(entry.destroyed);
        if (!destroyed && entry.action) {
            entry.action->setRegistered(false);
        }
        if (!destroyed && entry.menu) {
            entry.menu->setRegistered(false);
        }
        Q_EMIT q->registrationsChanged();
        q->refresh();
    }

    void ActionContextPrivate::updateShortcuts() {
        Q_Q(ActionContext);
        for (auto it = shortcuts.begin(); it != shortcuts.end();) {
            if (!shortcutHost || !registrations.value(it.key()).action || !it.value()) {
                delete it.value();
                it = shortcuts.erase(it);
            } else {
                ++it;
            }
        }
        if (!shortcutHost) {
            return;
        }
        for (auto it = registrations.cbegin(); it != registrations.cend(); ++it) {
            auto command = it.value().action;
            if (!command) {
                continue;
            }
            auto keys = q->presentation(command).shortcuts;
            for (const auto &claims : std::as_const(nativeShortcuts)) {
                const auto key = claims.value(it.key());
                if (!key.isEmpty()) {
                    keys.removeAll(key);
                }
            }
            auto &shortcut = shortcuts[it.key()];
            if (!shortcut && !keys.isEmpty()) {
                shortcut = new QShortcut(shortcutHost);
                QObject::connect(shortcut, &QShortcut::activated, q, [command] {
                    if (command && command->isVisible()) {
                        command->trigger();
                    }
                });
            }
            if (shortcut) {
                shortcut->setKeys(keys);
                shortcut->setEnabled(command->isEnabled() && command->isVisible());
            }
        }
    }

    ActionContext::ActionContext(QObject *parent) : QObject(parent), d_ptr(std::make_unique<ActionContextPrivate>()) {
        d_ptr->q_ptr = this;
    }

    ActionContext::ActionContext(ActionRegistry *registry, QObject *parent) : ActionContext(parent) {
        if (registry) {
            registry->addContext(this);
        }
    }

    ActionContext::~ActionContext() {
        if (d_ptr->registry) {
            d_ptr->registry->removeContext(this);
        }
        for (const auto &entry : std::as_const(d_ptr->registrations)) {
            disconnect(entry.changed);
            disconnect(entry.destroyed);
            if (entry.action) {
                entry.action->setRegistered(false);
            }
            if (entry.menu) {
                entry.menu->setRegistered(false);
            }
        }
        for (const auto &entry : std::as_const(d_ptr->presentations)) {
            disconnect(entry.payloadDestroyed);
            disconnect(entry.ownerDestroyed);
        }
        for (const auto &connection : d_ptr->nativeShortcutOwners) {
            disconnect(connection);
        }
        for (const auto &shortcut : std::as_const(d_ptr->shortcuts)) {
            delete shortcut;
        }
        const auto layoutModels = std::move(d_ptr->layoutModels);
        const auto menuModels = std::move(d_ptr->menuModels);
        qDeleteAll(layoutModels);
        qDeleteAll(menuModels);
    }

    ActionRegistry *ActionContext::registry() const {
        return d_ptr->registry;
    }

    void ActionContext::updateElement(ActionElement) {
        Q_EMIT presentationChanged();
        refresh();
    }

    bool ActionContext::registerAction(RuntimeAction *action) {
        if (!action || action->actionId().isEmpty() || d_ptr->registrations.contains(action->actionId())) {
            return false;
        }
        const auto id = action->actionId();
        const auto info = registry() ? registry()->actionInfo(id) : std::nullopt;
        if (info && !info->isCommand()) {
            return false;
        }
        action->setRegistered(true);
        ActionContextPrivate::Registration registration;
        registration.action = action;
        registration.changed = connect(action, &RuntimeAction::changed, this, &ActionContext::refresh);
        registration.destroyed = connect(action, &QObject::destroyed, this, [this, id] {
            d_ptr->removeRegistration(id, true);
        });
        d_ptr->registrations.insert(id, registration);
        Q_EMIT registrationsChanged();
        refresh();
        return true;
    }

    bool ActionContext::registerMenu(RuntimeMenu *menu) {
        if (!menu || menu->actionId().isEmpty() || d_ptr->registrations.contains(menu->actionId())) {
            return false;
        }
        const auto id = menu->actionId();
        const auto info = registry() ? registry()->actionInfo(id) : std::nullopt;
        if (info && (info->type() != ActionItemInfo::Action || info->isCommand())) {
            return false;
        }
        menu->setRegistered(true);
        ActionContextPrivate::Registration registration;
        registration.menu = menu;
        registration.changed = connect(menu, &RuntimeMenu::changed, this, &ActionContext::refresh);
        registration.destroyed = connect(menu, &QObject::destroyed, this, [this, id] {
            d_ptr->removeRegistration(id, true);
        });
        d_ptr->registrations.insert(id, registration);
        Q_EMIT registrationsChanged();
        refresh();
        return true;
    }

    void ActionContext::unregisterAction(RuntimeAction *action) {
        if (action && this->action(action->actionId()) == action) {
            d_ptr->removeRegistration(action->actionId(), false);
        }
    }

    void ActionContext::unregisterMenu(RuntimeMenu *menu) {
        if (menu && this->menu(menu->actionId()) == menu) {
            d_ptr->removeRegistration(menu->actionId(), false);
        }
    }

    RuntimeAction *ActionContext::action(const QString &id) const {
        return d_ptr->registrations.value(id).action;
    }

    RuntimeMenu *ActionContext::menu(const QString &id) const {
        return d_ptr->registrations.value(id).menu;
    }

    QList<RuntimeAction *> ActionContext::registeredActions() const {
        QList<RuntimeAction *> result;
        for (const auto &registration : std::as_const(d_ptr->registrations)) {
            if (registration.action) {
                result.append(registration.action);
            }
        }
        return result;
    }

    QList<RuntimeMenu *> ActionContext::registeredMenus() const {
        QList<RuntimeMenu *> result;
        for (const auto &registration : std::as_const(d_ptr->registrations)) {
            if (registration.menu) {
                result.append(registration.menu);
            }
        }
        return result;
    }

    bool ActionContext::trigger(const QString &id, QObject *source) {
        auto *command = action(id);
        return command && command->trigger(source);
    }

    ActionPresentation ActionContext::presentation(const QString &id) const {
        if (auto *command = action(id)) {
            return presentation(command);
        }
        return d_ptr->menuPresentation(menu(id), id);
    }

    ActionPresentation ActionContext::presentation(const RuntimeAction *command) const {
        if (!command) {
            return {};
        }
        const auto id = command->actionId();
        auto result = d_ptr->staticPresentation(action(id) == command ? id : QString());
        const auto name = command->textOverride();
        const auto shortName = command->shortTextOverride();
        if (hasOverride(name)) {
            result.text = name.toString();
            result.shortText = result.text;
        }
        if (hasOverride(shortName)) {
            result.shortText = shortName.toString();
        }
        if (hasOverride(command->descriptionOverride())) {
            result.description = command->descriptionOverride().toString();
        }
        if (hasOverride(command->categoryOverride())) {
            result.category = command->categoryOverride().toString();
        }
        result.keywords = command->keywords();
        result.menuRole = command->menuRoleOverride().value_or(result.menuRole);
        if (hasOverride(command->iconOverride())) {
            result.icon = iconOverride(command->iconOverride());
        }
        return result;
    }

    ActionMenuModel *ActionContext::layoutModel(const QString &rootId) {
        const auto info = registry() ? registry()->actionInfo(rootId) : std::nullopt;
        if (!info || (info->type() != ActionItemInfo::Menu && info->type() != ActionItemInfo::Group)) {
            return nullptr;
        }
        if (auto *model = d_ptr->layoutModels.value(rootId)) {
            return model;
        }
        auto *model = new ActionMenuModel(this, this);
        d_ptr->layoutModels.insert(rootId, model);
        refresh();
        return model;
    }

    ActionMenuModel *ActionContext::menuModel(const QString &id) {
        if (!menu(id)) {
            return nullptr;
        }
        if (auto *model = d_ptr->menuModels.value(id)) {
            return model;
        }
        auto *model = new ActionMenuModel(this, this);
        d_ptr->menuModels.insert(id, model);
        refresh();
        return model;
    }

    void ActionContext::setIconTheme(const QString &theme) {
        if (d_ptr->iconTheme != theme) {
            d_ptr->iconTheme = theme;
            updateElement(AE_Icons);
        }
    }

    bool ActionContext::registerPresentation(const QString &id, const QByteArray &backend, QObject *payload, QObject *owner) {
        const auto key = qMakePair(id, backend);
        if (id.isEmpty() || backend.isEmpty() || !payload || !owner) {
            return false;
        }
        auto existing = d_ptr->presentations.find(key);
        if (existing != d_ptr->presentations.end()) {
            if (existing->owner != owner) {
                return false;
            }
            if (existing->payload == payload) {
                return true;
            }
            disconnect(existing->payloadDestroyed);
            disconnect(existing->ownerDestroyed);
            d_ptr->presentations.erase(existing);
        }
        const auto remove = [this, id, backend, owner] {
            unregisterPresentation(id, backend, owner);
        };
        d_ptr->presentations.insert(key, {payload, owner,
                                          connect(payload, &QObject::destroyed, this, remove),
                                          connect(owner, &QObject::destroyed, this, remove)});
        ++d_ptr->presentationRevisions[id];
        refresh();
        return true;
    }

    void ActionContext::unregisterPresentation(const QString &id, const QByteArray &backend, QObject *owner) {
        const auto key = qMakePair(id, backend);
        auto it = d_ptr->presentations.find(key);
        if (it == d_ptr->presentations.end() || it->owner != owner) {
            return;
        }
        disconnect(it->payloadDestroyed);
        disconnect(it->ownerDestroyed);
        d_ptr->presentations.erase(it);
        ++d_ptr->presentationRevisions[id];
        refresh();
    }

    QObject *ActionContext::presentationPayload(const QString &id, const QByteArray &backend) const {
        return d_ptr->presentations.value(qMakePair(id, backend)).payload;
    }

    void ActionContext::setShortcutHost(QObject *window) {
        if (d_ptr->shortcutHost == window) {
            return;
        }
        for (const auto &shortcut : std::as_const(d_ptr->shortcuts)) {
            delete shortcut;
        }
        d_ptr->shortcuts.clear();
        d_ptr->shortcutHost = window;
        d_ptr->updateShortcuts();
    }

    void ActionContext::setNativeShortcuts(QObject *owner, const QHash<QString, QKeySequence> &shortcuts) {
        if (!owner || d_ptr->nativeShortcuts.value(owner) == shortcuts) {
            return;
        }
        if (shortcuts.isEmpty()) {
            d_ptr->nativeShortcuts.remove(owner);
            disconnect(d_ptr->nativeShortcutOwners.take(owner));
        } else {
            if (!d_ptr->nativeShortcuts.contains(owner)) {
                d_ptr->nativeShortcutOwners.insert(owner, connect(owner, &QObject::destroyed, this, [this, owner] {
                    setNativeShortcuts(owner, {});
                }));
            }
            d_ptr->nativeShortcuts.insert(owner, shortcuts);
        }
        d_ptr->updateShortcuts();
    }

    namespace {

        using Model = ActionMenuModel;
        using Layout = QMap<QString, QVector<ActionLayoutEntry>>;

        QString childKey(const QString &parent, const QString &key) {
            return parent + QLatin1Char('/') + QString::number(key.size()) + QLatin1Char(':') + key;
        }

        class MenuResolver {
        public:
            ActionContext *context;
            ActionContextPrivate *data;
            Layout layout;
            QSet<QString> componentIds;

            ActionMenuNode command(RuntimeAction *action, const QString &key, const QString &id,
                                   bool enabled, bool visible) const {
                return {{Model::Command, key, id, action, {}, context->presentation(action),
                         enabled && action->isEnabled(), visible && action->isVisible(),
                         action->isCheckable(), action->isChecked(), data->presentationRevisions.value(id)}, {}};
            }

            ActionMenuNode dynamicMenu(RuntimeMenu *menu, const QString &key, const QString &id,
                                       bool enabled, bool visible) const {
                enabled = enabled && menu->isEnabled();
                visible = visible && menu->isVisible();
                QList<ActionMenuNode> result;
                for (const auto &item : menu->entries()) {
                    const auto position = childKey(key, item.key);
                    switch (item.kind) {
                        case RuntimeMenu::Entry::Action:
                            if (item.command) {
                                const auto actionId = item.command->actionId();
                                result.append(command(item.command, position,
                                                      context->action(actionId) == item.command ? actionId : QString(),
                                                      enabled, visible));
                            }
                            break;
                        case RuntimeMenu::Entry::ActionReference:
                            if (auto *action = context->action(item.id)) {
                                result.append(command(action, position, item.id, enabled, visible));
                            }
                            break;
                        case RuntimeMenu::Entry::Submenu:
                            if (item.menu) {
                                result.append(dynamicMenu(item.menu, position, {}, enabled, visible));
                            }
                            break;
                        case RuntimeMenu::Entry::Separator:
                            result.append(ActionMenuNode{{Model::Separator, position}, {}});
                            break;
                    }
                }
                return {{Model::Submenu, key, id, {}, {}, data->menuPresentation(menu, id),
                         enabled, visible, false, false, data->presentationRevisions.value(id)}, result};
            }

            QList<ActionMenuNode> staticEntries(const QString &id, const QString &parent, QSet<QString> &ancestors) const {
                if (ancestors.contains(id)) {
                    return {};
                }
                ancestors.insert(id);
                QList<ActionMenuNode> result;
                QHash<QString, int> occurrences;
                for (const auto &item : layout.value(id)) {
                    const auto tag = QString::number(item.type()) + item.id();
                    const auto key = childKey(childKey(parent, tag), QString::number(occurrences[tag]++));
                    switch (item.type()) {
                        case ActionLayoutEntry::Separator:
                            result.append(ActionMenuNode{{Model::Separator, key}, {}});
                            break;
                        case ActionLayoutEntry::Stretch:
                            result.append(ActionMenuNode{{Model::Stretch, key}, {}});
                            break;
                        case ActionLayoutEntry::Action:
                            if (auto *action = context->action(item.id())) {
                                result.append(command(action, key, item.id(), true, true));
                            } else if (auto *menu = context->menu(item.id())) {
                                result.append(dynamicMenu(menu, key, item.id(), true, true));
                            } else if (componentIds.contains(item.id())) {
                                result.append(ActionMenuNode{{Model::Component, key, item.id(), {}, {},
                                    context->presentation(item.id()), true, true, false, false,
                                    data->presentationRevisions.value(item.id())}, {}});
                            }
                            break;
                        case ActionLayoutEntry::Menu:
                            result.append(ActionMenuNode{{Model::Submenu, key, item.id(), {}, {},
                                data->staticPresentation(item.id()), true, true, false, false,
                                data->presentationRevisions.value(item.id())}, staticEntries(item.id(), key, ancestors)});
                            break;
                        case ActionLayoutEntry::Group:
                            result.append(ActionMenuNode{{Model::Separator, childKey(key, QStringLiteral("start"))}, {}});
                            result.append(staticEntries(item.id(), key, ancestors));
                            result.append(ActionMenuNode{{Model::Separator, childKey(key, QStringLiteral("end"))}, {}});
                            break;
                    }
                }
                ancestors.remove(id);
                return result;
            }
        };
    }

    void ActionContext::refresh() {
        d_ptr->dirty = true;
        if (d_ptr->refreshing) {
            return;
        }
        QScopedValueRollback<bool> guard(d_ptr->refreshing, true);
        while (d_ptr->dirty) {
            d_ptr->dirty = false;
            MenuResolver resolver{this, d_ptr.get(), registry() ? registry()->layouts().adjacencyMap() : Layout(), {}};
            for (auto it = d_ptr->presentations.cbegin(); it != d_ptr->presentations.cend(); ++it) {
                resolver.componentIds.insert(it.key().first);
            }
            const auto layoutModels = d_ptr->layoutModels;
            for (auto it = layoutModels.cbegin(); it != layoutModels.cend(); ++it) {
                QSet<QString> ancestors;
                it.value()->synchronize(presentation(it.key()), resolver.staticEntries(it.key(), it.key(), ancestors));
            }
            const auto menuModels = d_ptr->menuModels;
            for (auto it = menuModels.cbegin(); it != menuModels.cend(); ++it) {
                auto *menu = this->menu(it.key());
                if (menu) {
                    const auto node = resolver.dynamicMenu(menu, it.key(), it.key(), true, true);
                    it.value()->synchronize(node.entry.presentation, node.children);
                } else {
                    it.value()->synchronize({}, {});
                }
            }
            d_ptr->updateShortcuts();
        }
    }

}
