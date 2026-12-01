#include "platformmenuadapter.h"
#include "platformmenuadapter_p.h"

#include <QGuiApplication>
#include <QIcon>
#include <QScopedValueRollback>
#include <QWindow>
#include <QtGui/qpa/qplatformtheme.h>
#include <QtGui/private/qguiapplication_p.h>

#if defined(Q_OS_LINUX) && __has_include(<QtGui/private/qdesktopunixservices_p.h>) && __has_include(<QtGui/private/qgenericunixtheme_p.h>)
#  include <QtGui/private/qdesktopunixservices_p.h>
#  include <QtGui/private/qgenericunixtheme_p.h>
#  include <QtGui/qpa/qplatformintegration.h>
#  define QAK_HAS_GENERIC_UNIX_THEME
#endif

#include <QAKCore/triggercontext.h>

namespace QAK {

    static QIcon platformMenuIcon(const ActionMenuModel::Entry &entry) {
        const auto &source = entry.presentation.icon;
        if (source.isNull()) {
            return {};
        }
        const auto mode = source.tintMode();
        if (QGuiApplication::platformName() != QStringLiteral("cocoa") ||
            (mode != ActionIcon::Automatic && mode != ActionIcon::ThemeAlpha)) {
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

    PlatformMenuBinding::PlatformMenuBinding(ActionMenuModel *model, QPlatformMenu *menu, QPlatformMenuBar *bar, QObject *parent)
        : QObject(parent), model(model), menu(menu), bar(bar) {
        observeActionView(model, this, [this](bool structureChanged, const QList<int> &rows) {
            update(structureChanged, rows);
        });
        connect(model, &QObject::destroyed, this, [this] { update(); });
    }

    PlatformMenuBinding::~PlatformMenuBinding() {
        synchronize({});
    }

    void PlatformMenuBinding::update(bool structureChanged, const QList<int> &rows) {
        dirty = true;
        if (updating) {
            return;
        }
        QScopedValueRollback<bool> guard(updating, true);
        const auto syncTitle = [this] {
            if (menu && model) {
                const auto text = model->presentation().shortText;
                if (menuText != text) {
                    menuText = text;
                    menu->setText(text);
                }
            }
        };
        if (!structureChanged) {
            dirty = false;
            syncTitle();
            const auto applyRow = [this](const auto &item, const auto &previous) { apply(item, previous); };
            if (updateActionViewRows(items, model, rows, applyRow) && !dirty) {
                return;
            }
            dirty = true;
        }
        while (dirty) {
            dirty = false;
            syncTitle();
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
    }

    void PlatformMenuBinding::synchronize(const QList<ActionViewItem> &desired) {
        synchronizeActionView(items, desired,
                              [this](const auto &item) {
                                  auto *object = create(item);
                                  failed = failed || !object;
                                  return object;
                              },
                              [this](const auto &item, const auto &previous) { apply(item, previous); },
                              [this](int, QObject *object, int, int next) { attach(object, next); },
                              [this](int, QObject *object, int) { detach(object); },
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
            auto *binding = new PlatformMenuBinding(entry.submenu, sub, nullptr, this);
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
            auto *binding = new PlatformMenuBinding(entry.submenu, sub, nullptr, this);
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
                    model->trigger(position, expected, TriggerContext(TriggerContext::Origin::PlatformMenu));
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
        const bool attached = !previous.positionKey.isEmpty();
        const bool newIcon = !attached || previous.presentation.icon != presentation.icon ||
                             previous.enabled != entry.enabled || previous.checked != entry.checked;
        const bool commonChanged = newIcon || previous.visible != entry.visible ||
                                   previous.presentation.shortText != presentation.shortText;
        if (bar) {
            if (!commonChanged) {
                return;
            }
            auto *sub = static_cast<QPlatformMenu *>(item.object.data());
            sub->setText(presentation.shortText);
            sub->setEnabled(entry.enabled);
            sub->setVisible(entry.visible);
            if (newIcon) {
                sub->setIcon(platformMenuIcon(entry));
            }
            if (attached) {
                bar->syncMenu(sub);
            }
        } else {
            const bool commandChanged = entry.kind == ActionMenuModel::Command &&
                (previous.presentation.menuRole != presentation.menuRole ||
                 previous.presentation.shortcuts.value(0) != presentation.shortcuts.value(0));
            if (!commonChanged && previous.checkable == entry.checkable && !commandChanged) {
                return;
            }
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
#if QT_CONFIG(shortcut)
            if (entry.kind == ActionMenuModel::Command) {
                auto shortcut = presentation.shortcuts.value(0);
                if (QGuiApplication::platformName() == QStringLiteral("cocoa")) {
                    if (presentation.menuRole == QAction::QuitRole) {
                        shortcut = QKeySequence(QKeySequence::Quit);
                    } else if (presentation.menuRole == QAction::PreferencesRole) {
                        shortcut = QKeySequence(QKeySequence::Preferences);
                    }
                }
                native->setShortcut(shortcut);
            }
#endif
            if (attached) {
                menu->syncMenuItem(native);
            }
        }
    }

    void PlatformMenuBinding::attach(QObject *object, int nextRow) {
        QObject *next = nullptr;
        for (int i = nextRow; i < items.size() && !next; ++i) {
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
#ifdef QAK_HAS_GENERIC_UNIX_THEME
        if (!d_ptr->bar && window &&
            dynamic_cast<QDesktopUnixServices *>(QGuiApplicationPrivate::platformIntegration()->services())) {
            d_ptr->bar.reset(QGenericUnixTheme().createPlatformMenuBar());
        }
#endif
        if (!d_ptr->bar) {
            return false;
        }
        d_ptr->binding.reset(new PlatformMenuBinding(model, nullptr, d_ptr->bar.data(), nullptr));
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
        d_ptr->binding.reset(new PlatformMenuBinding(model, d_ptr->menu.data(), nullptr, nullptr));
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
        dismiss();
        d_ptr->binding.reset();
        d_ptr->bar.reset();
        d_ptr->menu.reset();
    }

}
