#include "widgetactionbinder.h"
#include "widgetactionbinder_p.h"

#include <utility>

#include <QAction>
#include <QFrame>
#include <QMenu>
#include <QMenuBar>
#include <QScopedValueRollback>
#include <QToolBar>
#include <QToolButton>
#include <QWidgetAction>
#include <QtWidgets/private/qaction_widgets_p.h>

#include <QAKCore/actionextension.h>
#include <QAKCore/triggercontext.h>

namespace QAK {

    namespace {

        const QByteArray widgetsBackend("widgets");

        class WidgetPresentationActionPrivate : public QtWidgetsActionPrivate {
        public:
            QShortcutMap::ContextMatcher contextMatcher() const override {
                return [](QObject *, Qt::ShortcutContext) { return false; };
            }
        };

        class WidgetPresentationAction : public QAction {
        public:
            explicit WidgetPresentationAction(QObject *parent)
                : QAction(*new WidgetPresentationActionPrivate, parent) {
            }
        };

        class Factory : public QObject {
        public:
            Factory(WidgetActionBinder::WidgetFactory factory, QObject *parent)
                : QObject(parent), create(std::move(factory)) {
            }
            WidgetActionBinder::WidgetFactory create;
        };

        class FactoryAction : public QWidgetAction {
        public:
            FactoryAction(Factory *factory, QObject *parent) : QWidgetAction(parent), m_factory(factory) {
            }

        protected:
            QWidget *createWidget(QWidget *parent) override {
                return m_factory ? m_factory->create(parent) : nullptr;
            }

        private:
            QPointer<Factory> m_factory;
        };

        QAction *actionFor(QObject *object) {
            if (auto *menu = qobject_cast<QMenu *>(object)) {
                return menu->menuAction();
            }
            if (auto *button = qobject_cast<QToolButton *>(object)) {
                if (auto *menu = button->menu()) {
                    return menu->menuAction();
                }
                return button->defaultAction();
            }
            return qobject_cast<QAction *>(object);
        }

    }

    void WidgetActionBinderPrivate::start(QWidget *widget, QBoxLayout *layout, ActionMenuModel *model, Target target) {
        this->widget = widget;
        this->layout = layout;
        this->model = model;
        this->target = target;
        if (!model || (!widget && !layout)) {
            return;
        }
        observer.reset(new QObject);
        observeActionView(model, observer.data(), [this](bool structureChanged, const QList<int> &rows) {
            update(structureChanged, rows);
        });
        QObject::connect(model, &QObject::destroyed, observer.data(), [this] { update(); });
        if (widget) {
            QObject::connect(widget, &QObject::destroyed, observer.data(), [this] { update(); });
        }
        if (layout) {
            QObject::connect(layout, &QObject::destroyed, observer.data(), [this] { update(); });
        }
        update();
    }

    void WidgetActionBinderPrivate::update(bool structureChanged, const QList<int> &rows) {
        dirty = true;
        if (updating) {
            return;
        }
        QScopedValueRollback<bool> guard(updating, true);
        if (!structureChanged && (widget || layout)) {
            dirty = false;
            const auto applyRow = [this](const auto &item, const auto &previous) { apply(item, previous); };
            if (updateActionViewRows(items, model, rows, applyRow) && !dirty) {
                return;
            }
            dirty = true;
        }
        while (dirty) {
            dirty = false;
            const auto desired = (widget || layout) ? actionViewItems(model, widgetsBackend,
                [this](const auto &entry, QObject *payload) {
                    if (target == MenuBar) {
                        return entry.kind == ActionMenuModel::Submenu;
                    }
                    if (entry.kind == ActionMenuModel::Stretch) {
                        return target == ToolBar || target == Layout;
                    }
                    return entry.kind != ActionMenuModel::Component ||
                           dynamic_cast<Factory *>(payload) || (target != Layout && qobject_cast<QAction *>(payload));
                }) : QList<ActionViewItem>();
            synchronize(desired);
        }
    }

    void WidgetActionBinderPrivate::synchronize(const QList<ActionViewItem> &desired) {
        synchronizeActionView(items, desired,
                              [this](const auto &item) { return create(item); },
                              [this](const auto &item, const auto &previous) { apply(item, previous); },
                              [this](int row, QObject *object, int, int next) { attach(row, object, next); },
                              [this](int, QObject *object, int) { detach(object); },
                              [](const auto &item) {
                                  if (item.object != item.payload) {
                                      item.object->deleteLater();
                                  }
                              });
    }

    QObject *WidgetActionBinderPrivate::create(const ActionViewItem &item) {
        Q_Q(WidgetActionBinder);
        using Model = ActionMenuModel;
        if (auto *factory = dynamic_cast<Factory *>(item.payload.data())) {
            if (layout) {
                return factory->create(layout->parentWidget());
            }
            return new FactoryAction(factory, q);
        }
        if (auto *action = qobject_cast<QAction *>(item.payload.data()); action && !layout) {
            return action;
        }

        const auto &entry = item.entry;
        auto *parent = layout ? layout->parentWidget() : widget.data();
        if (entry.kind == Model::Submenu) {
            auto *menu = new QMenu(parent);
            auto *binder = new WidgetActionBinder(menu);
            binder->bind(menu, entry.submenu);
            if (layout) {
                auto *button = new QToolButton(parent);
                menu->setParent(button, menu->windowFlags());
                button->setMenu(menu);
                button->setDefaultAction(menu->menuAction());
                return button;
            }
            return menu;
        }
        if (entry.kind == Model::Stretch) {
            const auto makeSpacer = [](QWidget *parent) -> QWidget * {
                auto *spacer = new QWidget(parent);
                spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
                return spacer;
            };
            if (layout) {
                return makeSpacer(parent);
            }
            auto *factory = new Factory(makeSpacer, q);
            auto *action = new FactoryAction(factory, q);
            factory->setParent(action);
            return action;
        }
        if (entry.kind == Model::Separator && layout) {
            auto *separator = new QFrame(parent);
            separator->setFrameShape(layout->direction() == QBoxLayout::LeftToRight ||
                                     layout->direction() == QBoxLayout::RightToLeft ? QFrame::VLine : QFrame::HLine);
            return separator;
        }
        auto *action = new WidgetPresentationAction(q);
        if (entry.kind == Model::Separator) {
            action->setSeparator(true);
        }
        if (entry.kind == Model::Command) {
            const auto runtime = entry.action;
            const auto key = entry.positionKey;
            const auto model = this->model;
            QObject::connect(action, &QAction::triggered, q, [model, key, runtime, action] {
                const QPointer<QAction> guard(action);
                if (model && runtime) {
                    model->trigger(key, runtime, TriggerContext(TriggerContext::Origin::Application, action));
                }
                if (guard && runtime) {
                    action->setChecked(runtime->isChecked());
                }
            });
        }
        if (layout) {
            auto *button = new QToolButton(parent);
            action->setParent(button);
            button->setDefaultAction(action);
            return button;
        }
        return action;
    }

    void WidgetActionBinderPrivate::apply(const ActionViewItem &item, const ActionMenuModel::Entry &previous) {
        auto *action = actionFor(item.object);
        if (!action || item.payload || item.entry.kind == ActionMenuModel::Separator ||
            item.entry.kind == ActionMenuModel::Stretch) {
            return;
        }
        const auto &entry = item.entry;
        const auto &presentation = entry.presentation;
        action->setText(presentation.shortText);
        action->setToolTip(presentation.description.isEmpty()
                               ? ActionText{presentation.text, std::nullopt}.strippedText()
                               : presentation.description);
        action->setEnabled(entry.enabled);
        action->setCheckable(entry.checkable);
        action->setChecked(entry.checked);
        if (entry.kind == ActionMenuModel::Command) {
            action->setMenuRole(presentation.menuRole);
            action->setShortcuts(presentation.shortcuts);
        }
        if (previous.positionKey.isEmpty() || previous.presentation.icon != presentation.icon ||
            previous.enabled != entry.enabled || previous.checked != entry.checked) {
            action->setIcon(presentation.icon.icon(entry.enabled, entry.checked));
        }
    }

    void WidgetActionBinderPrivate::attach(int row, QObject *object, int nextRow) {
        if (layout) {
            const auto next = std::find_if(items.cbegin() + nextRow, items.cend(), [this](const auto &item) {
                auto *widget = qobject_cast<QWidget *>(item.object.data());
                return widget && layout->indexOf(widget) >= 0;
            });
            auto *control = qobject_cast<QWidget *>(object);
            const int position = next == items.cend() ? layout->count()
                : layout->indexOf(qobject_cast<QWidget *>(next->object.data()));
            layout->insertWidget(position, control);
            control->show();
        } else if (widget) {
            const auto next = std::find_if(items.cbegin() + nextRow, items.cend(), [this](const auto &item) {
                auto *action = actionFor(item.object);
                return action && (item.object != item.payload || widget->actions().contains(action));
            });
            auto *action = actionFor(object);
            if (action && (items.at(row).payload != object || !widget->actions().contains(action))) {
                widget->insertAction(next == items.cend() ? nullptr : actionFor(next->object), action);
            }
        }
    }

    void WidgetActionBinderPrivate::detach(QObject *object) {
        if (layout) {
            if (auto *control = qobject_cast<QWidget *>(object)) {
                layout->removeWidget(control);
                control->hide();
            }
        } else if (widget) {
            if (auto *action = actionFor(object)) {
                widget->removeAction(action);
            }
        }
    }

    WidgetActionBinder::WidgetActionBinder(QObject *parent) : QObject(parent), d_ptr(new WidgetActionBinderPrivate) {
        d_ptr->q_ptr = this;
    }

    WidgetActionBinder::~WidgetActionBinder() {
        unbind();
    }

    void WidgetActionBinder::bind(QMenu *menu, ActionMenuModel *model) {
        unbind();
        d_ptr->start(menu, nullptr, model, WidgetActionBinderPrivate::Menu);
    }

    void WidgetActionBinder::bind(QMenuBar *menuBar, ActionMenuModel *model) {
        unbind();
        d_ptr->start(menuBar, nullptr, model, WidgetActionBinderPrivate::MenuBar);
    }

    void WidgetActionBinder::bind(QToolBar *toolBar, ActionMenuModel *model) {
        unbind();
        d_ptr->start(toolBar, nullptr, model, WidgetActionBinderPrivate::ToolBar);
    }

    void WidgetActionBinder::bind(QBoxLayout *layout, ActionMenuModel *model) {
        unbind();
        d_ptr->start(nullptr, layout, model, WidgetActionBinderPrivate::Layout);
    }

    void WidgetActionBinder::unbind() {
        d_ptr->observer.reset();
        d_ptr->model.clear();
        d_ptr->update();
        d_ptr->widget.clear();
        d_ptr->layout.clear();
    }

    bool WidgetActionBinder::registerWidgetFactory(ActionContext *context, const QString &id,
                                                   QObject *owner, WidgetFactory factory) {
        if (!context || !owner || !factory) {
            return false;
        }
        const QPointer<Factory> previous(dynamic_cast<Factory *>(context->presentationPayload(id, widgetsBackend)));
        auto *payload = new Factory(std::move(factory), owner);
        if (!context->registerPresentation(id, widgetsBackend, payload, owner)) {
            delete payload;
            return false;
        }
        if (previous) {
            previous->deleteLater();
        }
        return true;
    }

    bool WidgetActionBinder::registerActionObject(ActionContext *context, const QString &id,
                                                  QObject *owner, QAction *action) {
        return context && context->registerPresentation(id, widgetsBackend, action, owner);
    }

}
