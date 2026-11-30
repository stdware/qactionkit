#include "platformmenuadapter.h"
#include "platformmenuadapter_p.h"

#include <utility>

#include <QGuiApplication>
#include <QIcon>
#include <QScopedValueRollback>
#include <QWindow>
#include <QtGui/qpa/qplatformtheme.h>
#include <QtGui/private/qguiapplication_p.h>

namespace QAK {

    static QIcon platformMenuIcon(const ActionMenuModel::Entry &entry) {
        const auto &source = entry.presentation.icon;
        if (source.isNull()) {
            return {};
        }
        if (QGuiApplication::platformName() != QStringLiteral("cocoa") ||
            source.tintMode() != ActionIcon::Automatic) {
            return source.icon(entry.enabled, entry.checked);
        }
        if (source.url(entry.enabled, entry.checked).isEmpty()) {
            const auto icon = source.icon(entry.enabled, entry.checked);
            if (icon.isMask()) {
                return icon;
            }
        }

        auto templateSource = source;
        templateSource.setTint(Qt::black);
        auto icon = templateSource.icon(entry.enabled, entry.checked);
        icon.setIsMask(true);
        return icon;
    }

    PlatformMenuBinding::PlatformMenuBinding(ActionMenuModel *model, QPlatformMenu *menu,
                                             QPlatformMenuBar *bar, std::function<void()> changed, QObject *parent)
        : QObject(parent), model(model), menu(menu), bar(bar), changed(std::move(changed)) {
        observeActionView(model, this, [this] { update(); });
        connect(model, &QObject::destroyed, this, [this] { update(); });
        connect(model, &ActionMenuModel::presentationChanged, this, [this] { update(); });
    }

    PlatformMenuBinding::~PlatformMenuBinding() {
        synchronize({});
    }

    void PlatformMenuBinding::update() {
        dirty = true;
        if (updating) {
            return;
        }
        QScopedValueRollback<bool> guard(updating, true);
        while (dirty) {
            dirty = false;
            if (menu && model) {
                menu->setText(model->presentation().shortText);
            }
            const auto desired = actionViewItems(model, QByteArrayLiteral("platform"),
                [this](const auto &entry, QObject *payload) {
                    using Model = ActionMenuModel;
                    if (bar) {
                        return entry.kind == Model::Submenu || qobject_cast<QPlatformMenu *>(payload);
                    }
                    return entry.kind != Model::Stretch &&
                           (entry.kind != Model::Component || qobject_cast<QPlatformMenuItem *>(payload));
                });
            synchronize(desired);
        }
        if (changed) {
            changed();
        }
    }

    void PlatformMenuBinding::synchronize(const QList<ActionViewItem> &desired) {
        synchronizeActionView(items, desired,
                              [this](const auto &item) {
                                  auto *object = create(item);
                                  failed = failed || !object;
                                  return object;
                              },
                              [this](const auto &item, const auto &previous) { apply(item, previous); },
                              [this](int row, QObject *object) { attach(row, object); },
                              [this](int, QObject *object) { detach(object); },
                              [this](const auto &item) {
                                  delete children.take(item.object);
                                  if (item.object != item.payload) {
                                      delete item.object.data();
                                  }
                              });
    }

    QObject *PlatformMenuBinding::create(const ActionViewItem &item) {
        using Model = ActionMenuModel;
        const auto &entry = item.entry;
        if (bar) {
            if (auto *native = qobject_cast<QPlatformMenu *>(item.payload.data())) {
                return native;
            }
            auto *sub = bar->createMenu();
            if (!sub) {
                return nullptr;
            }
            sub->setParent(this);
            sub->setTag(reinterpret_cast<quintptr>(sub));
            auto *binding = new PlatformMenuBinding(entry.submenu, sub, nullptr, changed, this);
            children.insert(sub, binding);
            binding->update();
            failed = failed || binding->failed;
            return sub;
        }

        if (auto *native = qobject_cast<QPlatformMenuItem *>(item.payload.data())) {
            return native;
        }
        auto *native = menu->createMenuItem();
        if (!native) {
            return nullptr;
        }
        native->setParent(this);
        native->setTag(reinterpret_cast<quintptr>(native));
        if (entry.kind == Model::Submenu) {
            auto *sub = menu->createSubMenu();
            if (!sub) {
                delete native;
                return nullptr;
            }
            sub->setParent(native);
            sub->setTag(reinterpret_cast<quintptr>(sub));
            native->setMenu(sub);
            auto *binding = new PlatformMenuBinding(entry.submenu, sub, nullptr, changed, this);
            children.insert(native, binding);
            binding->update();
            failed = failed || binding->failed;
        } else if (entry.kind == Model::Command) {
            const auto expected = entry.action;
            const auto position = entry.positionKey;
            const auto model = this->model;
            const QPointer<QPlatformMenuItem> proxy(native);
            connect(native, &QPlatformMenuItem::activated, this, [model, expected, position, proxy] {
                if (model && expected && proxy) {
                    model->trigger(position, expected);
                }
            }, Qt::QueuedConnection);
        }
        return native;
    }

    void PlatformMenuBinding::apply(const ActionViewItem &item, const ActionMenuModel::Entry &previous) {
        if (item.payload) {
            return;
        }
        const auto &entry = item.entry;
        const auto &presentation = entry.presentation;
        const bool newIcon = previous.positionKey.isEmpty() || previous.presentation.icon != presentation.icon ||
                             previous.enabled != entry.enabled || previous.checked != entry.checked;
        if (bar) {
            auto *sub = static_cast<QPlatformMenu *>(item.object.data());
            sub->setText(presentation.shortText);
            sub->setEnabled(entry.enabled);
            sub->setVisible(entry.visible);
            if (newIcon) {
                sub->setIcon(platformMenuIcon(entry));
            }
            if (bar->menuForTag(sub->tag()) == sub) {
                bar->syncMenu(sub);
            }
        } else {
            auto *native = static_cast<QPlatformMenuItem *>(item.object.data());
            native->setText(presentation.shortText);
            native->setEnabled(entry.enabled);
            native->setVisible(entry.visible);
            native->setIsSeparator(entry.kind == ActionMenuModel::Separator);
            native->setCheckable(entry.checkable);
            native->setChecked(entry.checked);
            if (newIcon) {
                native->setIcon(platformMenuIcon(entry));
            }
            native->setRole(entry.kind == ActionMenuModel::Command
                                ? static_cast<QPlatformMenuItem::MenuRole>(presentation.menuRole)
                                : QPlatformMenuItem::NoRole);
            if (menu->menuItemForTag(native->tag()) == native) {
                menu->syncMenuItem(native);
            }
        }
    }

    void PlatformMenuBinding::attach(int row, QObject *object) {
        QObject *next = nullptr;
        for (int i = row + 1; i < items.size() && !next; ++i) {
            next = items.at(i).object;
        }
        if (bar) {
            bar->insertMenu(static_cast<QPlatformMenu *>(object), static_cast<QPlatformMenu *>(next));
        } else if (menu) {
            menu->insertMenuItem(static_cast<QPlatformMenuItem *>(object), static_cast<QPlatformMenuItem *>(next));
        }
    }

    void PlatformMenuBinding::detach(QObject *object) {
        if (bar) {
            bar->removeMenu(static_cast<QPlatformMenu *>(object));
        } else if (menu) {
            menu->removeMenuItem(static_cast<QPlatformMenuItem *>(object));
        }
    }

    void PlatformMenuBinding::assignShortcuts(QHash<QString, QKeySequence> &claims) {
        for (const auto &item : std::as_const(items)) {
            if (!item.object) {
                continue;
            }
            if (auto *child = children.value(item.object)) {
                child->assignShortcuts(claims);
            } else if (!item.payload && item.entry.action && !item.entry.actionId.isEmpty()) {
                auto *native = qobject_cast<QPlatformMenuItem *>(item.object.data());
                if (!native) {
                    continue;
                }
                QKeySequence sequence;
                const auto &id = item.entry.actionId;
                if (item.entry.enabled && !claims.contains(id)) {
                    const auto shortcuts = item.entry.presentation.shortcuts;
                    const auto role = item.entry.presentation.menuRole;
                    if (role == QAction::QuitRole) {
                        sequence = QKeySequence(QKeySequence::Quit);
                    } else if (role == QAction::PreferencesRole) {
                        sequence = QKeySequence(QKeySequence::Preferences);
                    } else if (!shortcuts.isEmpty() && shortcuts.first().count() == 1) {
                        sequence = shortcuts.first();
                    }
                    if (!sequence.isEmpty()) {
                        claims.insert(id, sequence);
                    }
                }
#if QT_CONFIG(shortcut)
                native->setShortcut(sequence);
#endif
                if (menu) {
                    menu->syncMenuItem(native);
                }
            }
        }
    }

    PlatformMenuAdapter::PlatformMenuAdapter(QObject *parent) : QObject(parent), d_ptr(new PlatformMenuAdapterPrivate) {
    }

    PlatformMenuAdapter::~PlatformMenuAdapter() {
        unbind();
    }

    bool PlatformMenuAdapter::bindMenuBar(QWindow *window, ActionMenuModel *model) {
        unbind();
        auto *theme = QGuiApplicationPrivate::platformTheme();
        if (!model || !theme) {
            return false;
        }
        d_ptr->bar.reset(theme->createPlatformMenuBar());
        if (!d_ptr->bar) {
            return false;
        }
        d_ptr->context = model->context();
        auto updateShortcuts = [this] {
            if (d_ptr->binding && d_ptr->context && QGuiApplication::platformName() == QStringLiteral("cocoa")) {
                QHash<QString, QKeySequence> claims;
                d_ptr->binding->assignShortcuts(claims);
                d_ptr->context->setNativeShortcuts(this, claims);
            }
        };
        d_ptr->binding.reset(new PlatformMenuBinding(model, nullptr, d_ptr->bar.data(), updateShortcuts, nullptr));
        d_ptr->binding->update();
        if (d_ptr->binding->failed) {
            unbind();
            return false;
        }
        d_ptr->bar->handleReparent(window);
        if (window) {
            d_ptr->windowDestroyed = connect(window, &QObject::destroyed, this, &PlatformMenuAdapter::unbind);
        }
        return true;
    }

    bool PlatformMenuAdapter::bindPopup(ActionMenuModel *model) {
        unbind();
        auto *theme = QGuiApplicationPrivate::platformTheme();
        if (!model || !theme) {
            return false;
        }
        d_ptr->menu.reset(theme->createPlatformMenu());
        if (!d_ptr->menu) {
            return false;
        }
        d_ptr->binding.reset(new PlatformMenuBinding(model, d_ptr->menu.data(), nullptr, {}, nullptr));
        d_ptr->binding->update();
        if (d_ptr->binding->failed) {
            unbind();
            return false;
        }
        return true;
    }

    void PlatformMenuAdapter::popup(QWindow *window, const QRect &anchor) {
        if (d_ptr->menu) {
            d_ptr->menu->showPopup(window, anchor, nullptr);
        }
    }

    void PlatformMenuAdapter::dismiss() {
        if (d_ptr->menu) {
            d_ptr->menu->dismiss();
        }
    }

    void PlatformMenuAdapter::unbind() {
        disconnect(d_ptr->windowDestroyed);
        if (d_ptr->context) {
            d_ptr->context->setNativeShortcuts(this, {});
            d_ptr->context.clear();
        }
        dismiss();
        d_ptr->binding.reset();
        d_ptr->bar.reset();
        d_ptr->menu.reset();
    }

}
