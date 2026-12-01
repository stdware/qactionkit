#include "actioncontext.h"
#include "actioncontext_p.h"

#include <utility>

#include <QPointer>
#include <QScopedValueRollback>
#include <QSet>
#include <QShortcut>
#include <QShortcutEvent>
#include <QtAlgorithms>

#include <QAKCore/actionregistry.h>
#include <QAKCore/private/actionmenumodel_p.h>

namespace QAK {

    namespace {

        class ActionShortcut : public QShortcut {
        public:
            explicit ActionShortcut(QObject *parent) : QShortcut(parent) {
            }

            QKeySequence matchedKey() const {
                return m_event ? m_event->key() : QKeySequence();
            }

        protected:
            bool event(QEvent *event) override {
                if (event->type() != QEvent::Shortcut) {
                    return QShortcut::event(event);
                }
                const QPointer<ActionShortcut> guard(this);
                const auto *previousEvent = m_event;
                m_event = static_cast<QShortcutEvent *>(event);
                const bool handled = QShortcut::event(event);
                if (guard) {
                    m_event = previousEvent;
                }
                return handled;
            }

        private:
            const QShortcutEvent *m_event = nullptr;
        };

    }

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
        if (entry.action && commandModels.contains(entry.action)) {
            dirtyCommands.insert(entry.action, entry.action);
        }
        if (entry.action || shortcuts.contains(id)) {
            dirtyShortcuts.insert(id);
        }
        Q_EMIT q->registrationsChanged();
        invalidateId(id);
    }

    void ActionContextPrivate::updateShortcut(const QString &id) {
        Q_Q(ActionContext);
        const QPointer<RuntimeAction> command = q->action(id);
        QList<QKeySequence> keys;
        if (command && shortcutHost && registry) {
            if (const auto info = registry->actionInfo(id); info && info->isCommand()) {
                keys = registry->actionShortcuts(id);
            }
        }
        if (keys.isEmpty()) {
            delete shortcuts.take(id);
            return;
        }
        auto &shortcut = shortcuts[id];
        if (!shortcut) {
            auto *actionShortcut = new ActionShortcut(shortcutHost);
            shortcut = actionShortcut;
            QObject::connect(actionShortcut, &QShortcut::activated, q, [q, id, actionShortcut] {
                if (auto *command = q->action(id); command && command->isVisible()) {
                    command->trigger(TriggerContext(TriggerContext::Origin::Shortcut, nullptr, actionShortcut->matchedKey()));
                }
            });
        }
        shortcut->setKeys(keys);
        shortcut->setEnabled(command->isEnabled() && command->isVisible());
    }

    void ActionContextPrivate::updateShortcuts() {
        if (!shortcutHost) {
            return;
        }
        const auto currentShortcuts = shortcuts.keys();
        for (const auto &id : currentShortcuts) {
            if (!registrations.value(id).action) {
                delete shortcuts.take(id);
            }
        }
        for (auto it = registrations.cbegin(); it != registrations.cend(); ++it) {
            if (it->action) {
                updateShortcut(it.key());
            }
        }
    }

    void ActionContextPrivate::invalidateId(const QString &id) {
        Q_Q(ActionContext);
        dirtyIds.insert(id);
        if (auto *command = q->action(id); command && commandModels.contains(command)) {
            dirtyCommands.insert(command, command);
        }
        flush();
    }

    void ActionContextPrivate::invalidateCommand(RuntimeAction *command) {
        dirtyCommands.insert(command, command);
        flush();
    }

    void ActionContextPrivate::watchCommand(RuntimeAction *command, ActionMenuModel *model) {
        auto &watch = commandModels[command];
        if (!watch.command) {
            watch.command = command;
            watch.changed = QObject::connect(command, &RuntimeAction::changed, q_ptr, [this, command] {
                invalidateCommand(command);
            });
        }
        watch.models.insert(model);
    }

    void ActionContextPrivate::unwatchCommand(RuntimeAction *command, ActionMenuModel *model) {
        auto it = commandModels.find(command);
        if (it != commandModels.end()) {
            it->models.remove(model);
            if (it->models.isEmpty()) {
                QObject::disconnect(it->changed);
                commandModels.erase(it);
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

    void ActionContext::updateElement(ActionElement element) {
        Q_EMIT presentationChanged();
        if (element == AE_Keymap || element == AE_Layouts) {
            d_ptr->allShortcutsDirty = true;
        }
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
        registration.changed = connect(action, &RuntimeAction::changed, this, [this, id, action] {
            if (const auto shortcut = d_ptr->shortcuts.value(id)) {
                if (d_ptr->updateDepth) {
                    d_ptr->dirtyShortcuts.insert(id);
                } else {
                    shortcut->setEnabled(action->isEnabled() && action->isVisible());
                }
            }
        });
        registration.destroyed = connect(action, &QObject::destroyed, this, [this, id] {
            d_ptr->removeRegistration(id, true);
        });
        d_ptr->registrations.insert(id, registration);
        d_ptr->dirtyShortcuts.insert(id);
        Q_EMIT registrationsChanged();
        d_ptr->invalidateId(id);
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
        registration.changed = connect(menu, &RuntimeMenu::modelChanged, this, [this, id] {
            d_ptr->invalidateId(id);
        });
        registration.destroyed = connect(menu, &QObject::destroyed, this, [this, id] {
            d_ptr->removeRegistration(id, true);
        });
        d_ptr->registrations.insert(id, registration);
        Q_EMIT registrationsChanged();
        d_ptr->invalidateId(id);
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

    bool ActionContext::trigger(const QString &id, const TriggerContext &context) {
        auto *command = action(id);
        return command && command->trigger(context);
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
        d_ptr->dirtyModels.insert(model);
        d_ptr->flush();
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
        d_ptr->dirtyModels.insert(model);
        d_ptr->flush();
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
        } else {
            ++d_ptr->presentationCounts[id];
        }
        const auto remove = [this, id, backend, owner] {
            unregisterPresentation(id, backend, owner);
        };
        d_ptr->presentations.insert(key, {payload, owner,
                                          connect(payload, &QObject::destroyed, this, remove),
                                          connect(owner, &QObject::destroyed, this, remove)});
        ++d_ptr->presentationRevisions[id];
        d_ptr->invalidateId(id);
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
        auto count = d_ptr->presentationCounts.find(id);
        if (--count.value() == 0) {
            d_ptr->presentationCounts.erase(count);
        }
        ++d_ptr->presentationRevisions[id];
        d_ptr->invalidateId(id);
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
        d_ptr->allShortcutsDirty = true;
        d_ptr->flush();
    }

    void ActionContext::beginUpdate() {
        ++d_ptr->updateDepth;
    }

    void ActionContext::endUpdate() {
        Q_ASSERT(d_ptr->updateDepth > 0);
        if (d_ptr->updateDepth > 0 && --d_ptr->updateDepth == 0) {
            d_ptr->flush();
        }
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
            QSet<QString> dependencies;

            ActionMenuNode command(RuntimeAction *action, const QString &key, const QString &id,
                                   bool enabled, bool visible) const {
                return {{Model::Command, key, id, action, {}, context->presentation(action),
                         enabled && action->isEnabled(), visible && action->isVisible(),
                         action->isCheckable(), action->isChecked(), data->presentationRevisions.value(id)}, {},
                        enabled, visible};
            }

            ActionMenuNode dynamicMenu(RuntimeMenu *menu, const QString &key, const QString &id,
                                       bool enabled, bool visible) {
                enabled = enabled && menu->isEnabled();
                visible = visible && menu->isVisible();
                QList<ActionMenuNode> result;
                for (const auto &item : menu->entries()) {
                    const auto position = childKey(key, item.key);
                    switch (item.kind) {
                        case RuntimeMenu::Entry::Action:
                            if (item.command) {
                                const auto actionId = item.command->actionId();
                                if (!actionId.isEmpty()) {
                                    dependencies.insert(actionId);
                                }
                                result.append(command(item.command, position,
                                                      context->action(actionId) == item.command ? actionId : QString(),
                                                      enabled, visible));
                            }
                            break;
                        case RuntimeMenu::Entry::ActionReference:
                            dependencies.insert(item.id);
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

            QList<ActionMenuNode> staticEntries(const QString &id, const QString &parent, QSet<QString> &ancestors) {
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
                            dependencies.insert(item.id());
                            if (auto *action = context->action(item.id())) {
                                result.append(command(action, key, item.id(), true, true));
                            } else if (auto *menu = context->menu(item.id())) {
                                result.append(dynamicMenu(menu, key, item.id(), true, true));
                            } else if (data->presentationCounts.contains(item.id())) {
                                result.append(ActionMenuNode{{Model::Component, key, item.id(), {}, {},
                                    context->presentation(item.id()), true, true, false, false,
                                    data->presentationRevisions.value(item.id())}, {}});
                            }
                            break;
                        case ActionLayoutEntry::Menu:
                            dependencies.insert(item.id());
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
        d_ptr->allModelsDirty = true;
        d_ptr->flush();
    }

    void ActionContextPrivate::flush() {
        if (refreshing || updateDepth) {
            return;
        }
        Q_Q(ActionContext);
        QScopedValueRollback<bool> guard(refreshing, true);
        while (!updateDepth && (allModelsDirty || allShortcutsDirty || !dirtyModels.isEmpty() ||
                                !dirtyIds.isEmpty() || !dirtyCommands.isEmpty() || !dirtyShortcuts.isEmpty())) {
            const bool rebuildAll = std::exchange(allModelsDirty, false);
            const bool refreshAllShortcuts = std::exchange(allShortcutsDirty, false);
            const auto requested = std::exchange(dirtyModels, {});
            const auto ids = std::exchange(dirtyIds, {});
            const auto commands = std::exchange(dirtyCommands, {});
            const auto shortcutIds = std::exchange(dirtyShortcuts, {});
            if (rebuildAll || !requested.isEmpty() || !ids.isEmpty()) {
                const auto needsRebuild = [&](ActionMenuModel *model) {
                    return rebuildAll || requested.contains(model) || modelDependencies.value(model).intersects(ids);
                };
                MenuResolver resolver{q, this, {}, {}};
                const auto layouts = layoutModels;
                for (auto it = layouts.cbegin(); it != layouts.cend(); ++it) {
                    if (!needsRebuild(it.value())) {
                        continue;
                    }
                    if (resolver.layout.isEmpty() && registry) {
                        resolver.layout = registry->layouts().adjacencyMap();
                    }
                    resolver.dependencies = {it.key()};
                    QSet<QString> ancestors;
                    auto nodes = resolver.staticEntries(it.key(), it.key(), ancestors);
                    modelDependencies.insert(it.value(), std::move(resolver.dependencies));
                    it.value()->synchronize(q->presentation(it.key()), nodes);
                }
                const auto menus = menuModels;
                for (auto it = menus.cbegin(); it != menus.cend(); ++it) {
                    if (!needsRebuild(it.value())) {
                        continue;
                    }
                    resolver.dependencies = {it.key()};
                    if (auto *menu = q->menu(it.key())) {
                        const auto node = resolver.dynamicMenu(menu, it.key(), it.key(), true, true);
                        modelDependencies.insert(it.value(), std::move(resolver.dependencies));
                        it.value()->synchronize(node.entry.presentation, node.children);
                    } else {
                        modelDependencies.insert(it.value(), std::move(resolver.dependencies));
                        it.value()->synchronize({}, {});
                    }
                }
            }
            for (const auto &command : commands) {
                if (!command) {
                    continue;
                }
                const auto watch = commandModels.constFind(command);
                if (watch == commandModels.cend()) {
                    continue;
                }
                QList<QPointer<ActionMenuModel>> models;
                models.reserve(watch->models.size());
                for (auto *model : watch->models) {
                    models.append(model);
                }
                auto id = command->actionId();
                if (q->action(id) != command) {
                    id.clear();
                }
                const Model::Entry state{Model::Command, {}, id, command, {}, q->presentation(command),
                                         command->isEnabled(), command->isVisible(), command->isCheckable(),
                                         command->isChecked(), presentationRevisions.value(id)};
                for (const auto &model : models) {
                    if (model && command) {
                        model->updateCommand(command, state);
                    }
                }
            }
            if (refreshAllShortcuts) {
                updateShortcuts();
            } else {
                for (const auto &id : shortcutIds) {
                    updateShortcut(id);
                }
            }
            const auto updates = std::exchange(viewUpdates, {});
            for (const auto &model : updates) {
                if (model) {
                    model->notifyViews();
                }
            }
        }
    }

}
