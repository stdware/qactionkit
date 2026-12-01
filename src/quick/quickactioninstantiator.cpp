#include "quickactioninstantiator_p.h"
#include "quickactioninstantiator_p_p.h"

#include <algorithm>

#include <QJSPrimitiveValue>
#include <QMetaObject>
#include <QQmlInfo>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QVariant>
#include <QtQml/qqml.h>
#include <QtQuick/QQuickItem>
#include <QtQuickTemplates2/private/qquickaction_p.h>
#include <QtQuickTemplates2/private/qquickmenu_p.h>
#include <QtQuickTemplates2/private/qquickmenuitem_p.h>

#include <QAKCore/triggercontext.h>
#include <QAKQuick/private/quickmenuactioninstantiator_p.h>

namespace QAK {

    void QuickActionInstantiatorPrivate::bind() {
        Q_Q(QuickActionInstantiator);
        if (!complete) {
            return;
        }
        observer.reset();
        synchronize({});
        target = q->target();
        model = explicitModel ? explicitModel.data() : context ? context->layoutModel(id) : nullptr;
        if (!model) {
            return;
        }
        observer.reset(new QObject);
        observeActionView(model, observer.data(), [this](bool structureChanged, const QList<int> &rows) {
            update(structureChanged, rows);
        });
        QObject::connect(model, &QObject::destroyed, observer.data(), [this] { update(); });
        if (target) {
            QObject::connect(target, &QObject::destroyed, observer.data(), [this] { update(); });
        }
        update();
    }

    QQmlEngine *QuickActionInstantiatorPrivate::engine() const {
        for (auto *object = static_cast<QObject *>(q_ptr); object; object = object->parent()) {
            if (auto *engine = qmlEngine(object)) {
                return engine;
            }
        }
        return nullptr;
    }

    QObject *QuickActionInstantiatorPrivate::createComponent(QQmlComponent *component, const QString &defaultType) const {
        if (component) {
            if (auto *object = component->create(component->creationContext())) {
                return object;
            }
            qmlWarning(q_ptr) << component->errorString();
            return nullptr;
        }
        if (!engine() || defaultType.isEmpty()) {
            return nullptr;
        }
        QQmlComponent fallback(engine(), "QtQuick.Controls", defaultType);
        if (fallback.isError()) {
            qFatal() << fallback.errorString();
        }
        auto *object = fallback.create(qmlContext(q_ptr));
        if (!object) {
            qFatal() << fallback.errorString();
        }
        return object;
    }

    void QuickActionInstantiatorPrivate::update(bool structureChanged, const QList<int> &rows) {
        dirty = true;
        if (updating) {
            return;
        }
        QScopedValueRollback<bool> guard(updating, true);
        if (!structureChanged && (!targetOperations || target)) {
            dirty = false;
            if (updateActionViewRows(items, model, rows, [this](const auto &item, const auto &) { apply(item); }) && !dirty) {
                return;
            }
            dirty = true;
        }
        while (dirty) {
            dirty = false;
            const auto desired = (!targetOperations || target)
                ? actionViewItems(model, QByteArrayLiteral("quick"), [this](const auto &entry, QObject *payload) {
                    if (entry.kind == ActionMenuModel::Component && !qobject_cast<QQmlComponent *>(payload)) {
                        return false;
                    }
                    return !targetOperations || targetOperations->acceptsEntry(entry, payload);
                }) : QList<ActionViewItem>();
            synchronize(desired);
        }
    }

    void QuickActionInstantiatorPrivate::synchronize(const QList<ActionViewItem> &desired) {
        synchronizeActionView(items, desired,
                              [this](const auto &item) { return create(item); },
                              [this](const auto &item, const auto &) { apply(item); },
                              [this](int, QObject *object, int index, int next) { attach(object, index, next); },
                              [this](int, QObject *object, int index) { detach(object, index); },
                              [](const auto &item) { item.object->deleteLater(); });
    }

    QObject *QuickActionInstantiatorPrivate::create(const ActionViewItem &item) {
        Q_Q(QuickActionInstantiator);
        using Model = ActionMenuModel;
        QObject *object = nullptr;
        const auto &entry = item.entry;
        if (auto *component = qobject_cast<QQmlComponent *>(item.payload.data())) {
            object = createComponent(component, {});
        } else if (entry.kind == Model::Separator) {
            if (!targetOperations && !separatorComponent) {
                return nullptr;
            }
            object = createComponent(separatorComponent, QStringLiteral("MenuSeparator"));
        } else if (entry.kind == Model::Stretch) {
            object = stretchComponent ? createComponent(stretchComponent, {}) : new QQuickItem;
        } else if (entry.kind == Model::Submenu) {
            object = createComponent(menuComponent, QStringLiteral("Menu"));
            if (auto *menu = qobject_cast<QQuickMenu *>(object)) {
                auto *instantiator = new QuickMenuActionInstantiator(menu);
                instantiator->setMenuComponent(menuComponent);
                instantiator->setSeparatorComponent(separatorComponent);
                instantiator->setModel(entry.submenu);
                instantiator->componentComplete();
            } else if (!menuComponent && object) {
                qFatal("Menu in QtQuick.Controls is not QQuickMenu");
            }
        } else if (entry.kind == Model::Command) {
            auto *action = new QQuickAction(q);
            const auto runtime = entry.action;
            const auto key = entry.positionKey;
            const auto model = this->model;
            QObject::connect(action, &QQuickAction::triggered, q, [model, key, runtime, action](QObject *source) {
                const TriggerContext context(TriggerContext::Origin::Application, source ? source : action);
                const auto dispatch = [model, key, runtime, proxy = QPointer<QQuickAction>(action), context] {
                    if (model && runtime) {
                        model->trigger(key, runtime, context);
                    }
                    if (proxy && runtime) {
                        proxy->setChecked(runtime->isChecked());
                    }
                };
                const auto *menuItem = qobject_cast<QQuickMenuItem *>(source);
                const auto *menu = menuItem ? menuItem->menu() : nullptr;
                if (model && menu && menu->isVisible() && !menuItem->subMenu() && menuItem->action() == action) {
                    // The menu starts dismissal after the action signal handler returns.
                    QMetaObject::invokeMethod(model.data(), dispatch, Qt::QueuedConnection);
                    return;
                }
                dispatch();
            });
            object = action;
        }
        if (!object) {
            return nullptr;
        }
        if (targetOperations && !targetOperations->acceptsObject(object)) {
            qmlWarning(q) << "The component cannot appear in the target menu.";
            delete object;
            return nullptr;
        }
        object->setParent(q);
        return object;
    }

    void QuickActionInstantiatorPrivate::apply(const ActionViewItem &item) const {
        const auto &entry = item.entry;
        if (entry.kind == ActionMenuModel::Separator || entry.kind == ActionMenuModel::Stretch) {
            return;
        }
        auto *attached = qobject_cast<QuickActionInstantiatorAttachedType *>(
            qmlAttachedPropertiesObject<QuickActionInstantiator>(item.object));
        attached->setEntry(entry, q_ptr, engine());
        if (item.payload) {
            return;
        }
        if (auto *action = qobject_cast<QQuickAction *>(item.object.data())) {
            action->setText(entry.presentation.shortText);
            action->setEnabled(entry.enabled);
            action->setCheckable(entry.checkable);
            action->setChecked(entry.checked);
            action->setIcon(attached->controlIcon());
#if QT_CONFIG(shortcut)
            const auto shortcut = entry.presentation.shortcuts.value(0);
            // QML unwraps the JS string. QVariant::toString() yields an empty string for Qt's shortcut registration.
            const auto value = shortcut.isEmpty() ? QVariant(QString())
                                                  : QVariant::fromValue(QJSPrimitiveValue(shortcut.toString()));
            const auto current = action->property("shortcut");
            if (current != value && (current.isValid() || !shortcut.isEmpty())) {
                {
                    const QSignalBlocker blocker(action);
                    action->setProperty("shortcut", value);
                }
                Q_EMIT action->shortcutChanged(shortcut);
            }
#endif
        } else if (auto *menu = qobject_cast<QQuickMenu *>(item.object.data())) {
            menu->setTitle(entry.presentation.shortText);
            menu->setEnabled(entry.enabled);
            auto icon = attached->controlIcon();
            icon.setSource(icon.source());
            menu->setIcon(icon.resolve(menu->icon()));
        }
    }

    void QuickActionInstantiatorPrivate::attach(QObject *object, int objectIndex, int nextRow) {
        Q_Q(QuickActionInstantiator);
        if (target && targetOperations) {
            int index = -1;
            for (int next = nextRow; next < items.size() && index == -1; ++next) {
                if (items.at(next).object) {
                    index = targetOperations->indexOf(target, items.at(next).object);
                }
            }
            targetOperations->insert(target, index, object);
        }
        Q_EMIT q->objectAdded(objectIndex, object);
        Q_EMIT q->countChanged();
    }

    void QuickActionInstantiatorPrivate::detach(QObject *object, int objectIndex) {
        Q_Q(QuickActionInstantiator);
        if (target && targetOperations) {
            const auto index = targetOperations->indexOf(target, object);
            if (index >= 0) {
                targetOperations->take(target, index, object);
            }
        }
        Q_EMIT q->objectRemoved(objectIndex, object);
        Q_EMIT q->countChanged();
    }

    QuickActionInstantiator::QuickActionInstantiator(QObject *parent) : QuickActionInstantiator(nullptr, parent) {
    }

    QuickActionInstantiator::QuickActionInstantiator(const TargetOperations *targetOperations, QObject *parent)
        : QObject(parent), d_ptr(new QuickActionInstantiatorPrivate) {
        d_ptr->q_ptr = this;
        d_ptr->targetOperations = targetOperations;
    }

    QuickActionInstantiator::~QuickActionInstantiator() {
        d_ptr->observer.reset();
        d_ptr->synchronize({});
    }

    QuickActionInstantiatorAttachedType *QuickActionInstantiator::qmlAttachedProperties(QObject *object) {
        return new QuickActionInstantiatorAttachedType(object);
    }

    QString QuickActionInstantiator::id() const {
        return d_ptr->id;
    }

    void QuickActionInstantiator::setId(const QString &id) {
        if (d_ptr->id != id) {
            d_ptr->id = id;
            d_ptr->bind();
            Q_EMIT idChanged();
        }
    }

    ActionContext *QuickActionInstantiator::context() const {
        return d_ptr->context;
    }

    void QuickActionInstantiator::setContext(ActionContext *context) {
        if (d_ptr->context != context) {
            d_ptr->context = context;
            d_ptr->bind();
            Q_EMIT contextChanged();
        }
    }

    ActionMenuModel *QuickActionInstantiator::model() const {
        return d_ptr->explicitModel;
    }

    void QuickActionInstantiator::setModel(ActionMenuModel *model) {
        if (d_ptr->explicitModel != model) {
            d_ptr->explicitModel = model;
            d_ptr->bind();
            Q_EMIT modelChanged();
        }
    }

    QObject *QuickActionInstantiator::target() const {
        return nullptr;
    }

    void QuickActionInstantiator::rebind() {
        d_ptr->bind();
    }

    int QuickActionInstantiator::count() const {
        return std::count_if(d_ptr->items.cbegin(), d_ptr->items.cend(), [](const auto &item) {
            return bool(item.object);
        });
    }

    QObject *QuickActionInstantiator::objectAt(int index) const {
        for (const auto &item : d_ptr->items) {
            if (item.object && index-- == 0) {
                return item.object;
            }
        }
        return nullptr;
    }

    QQmlComponent *QuickActionInstantiator::menuComponent() const {
        return d_ptr->menuComponent;
    }

    void QuickActionInstantiator::setMenuComponent(QQmlComponent *component) {
        if (d_ptr->menuComponent != component) {
            d_ptr->menuComponent = component;
            d_ptr->bind();
            Q_EMIT templatesChanged();
        }
    }

    QQmlComponent *QuickActionInstantiator::separatorComponent() const {
        return d_ptr->separatorComponent;
    }

    void QuickActionInstantiator::setSeparatorComponent(QQmlComponent *component) {
        if (d_ptr->separatorComponent != component) {
            d_ptr->separatorComponent = component;
            d_ptr->bind();
            Q_EMIT templatesChanged();
        }
    }

    QQmlComponent *QuickActionInstantiator::stretchComponent() const {
        return d_ptr->stretchComponent;
    }

    void QuickActionInstantiator::setStretchComponent(QQmlComponent *component) {
        if (d_ptr->stretchComponent != component) {
            d_ptr->stretchComponent = component;
            d_ptr->bind();
            Q_EMIT templatesChanged();
        }
    }

    void QuickActionInstantiator::classBegin() {
    }

    void QuickActionInstantiator::componentComplete() {
        d_ptr->complete = true;
        d_ptr->bind();
    }

}
