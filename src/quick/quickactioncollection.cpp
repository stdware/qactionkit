#include "quickactioncollection_p.h"

#include <QQmlComponent>
#include <QQmlInfo>

#include <QAKQuick/private/quickactionitem_p.h>
#include <QAKQuick/quickpresentation.h>

namespace QAK {

    bool registerQuickComponent(ActionContext *context, const QString &id, QQmlComponent *component, QObject *owner) {
        return context && context->registerPresentation(id, QByteArrayLiteral("quick"), component, owner);
    }

    QuickActionCollection::QuickActionCollection(QObject *parent) : QObject(parent) {
    }

    QuickActionCollection::~QuickActionCollection() {
        unregisterItems();
    }

    QQmlListProperty<QObject> QuickActionCollection::data() {
        return {
            this, nullptr,
            [](QQmlListProperty<QObject> *property, QObject *item) {
                auto *collection = static_cast<QuickActionCollection *>(property->object);
                collection->m_items.append(item);
                collection->registerItem(item);
            },
            [](QQmlListProperty<QObject> *property) -> qsizetype {
                return static_cast<QuickActionCollection *>(property->object)->m_items.size();
            },
            [](QQmlListProperty<QObject> *property, qsizetype index) -> QObject * {
                return static_cast<QuickActionCollection *>(property->object)->m_items.value(index);
            },
            [](QQmlListProperty<QObject> *property) {
                auto *collection = static_cast<QuickActionCollection *>(property->object);
                collection->unregisterItems();
                collection->m_items.clear();
            },
        };
    }

    ActionContext *QuickActionCollection::context() const {
        return m_context;
    }

    void QuickActionCollection::setContext(ActionContext *context) {
        if (m_context == context) {
            return;
        }
        unregisterItems();
        m_context = context;
        registerItems();
        Q_EMIT contextChanged();
    }

    void QuickActionCollection::classBegin() {
    }

    void QuickActionCollection::componentComplete() {
        m_complete = true;
        registerItems();
    }

    void QuickActionCollection::registerItems() {
        const auto context = m_context;
        if (!context || !m_complete) {
            return;
        }
        context->beginUpdate();
        const auto items = m_items;
        for (const auto &item : items) {
            registerItem(item);
        }
        if (context) {
            context->endUpdate();
        }
    }

    void QuickActionCollection::unregisterItems() {
        const auto context = m_context;
        if (!context || !m_complete) {
            return;
        }
        context->beginUpdate();
        const auto items = m_items;
        for (const auto &item : items) {
            unregisterItem(item);
        }
        if (context) {
            context->endUpdate();
        }
    }

    void QuickActionCollection::registerItem(QObject *item) {
        if (!item || !m_context || !m_complete) {
            return;
        }
        bool registered = false;
        if (auto *action = qobject_cast<RuntimeAction *>(item)) {
            registered = m_context->registerAction(action);
        } else if (auto *menu = qobject_cast<RuntimeMenu *>(item)) {
            registered = m_context->registerMenu(menu);
        } else if (auto *component = qobject_cast<QuickActionItem *>(item)) {
            registered = component->setContext(m_context);
        }
        if (!registered) {
            qmlWarning(item) << "The action collection could not register this item.";
        }
    }

    void QuickActionCollection::unregisterItem(QObject *item) {
        if (!item || !m_context || !m_complete) {
            return;
        }
        if (auto *action = qobject_cast<RuntimeAction *>(item)) {
            m_context->unregisterAction(action);
        } else if (auto *menu = qobject_cast<RuntimeMenu *>(item)) {
            m_context->unregisterMenu(menu);
        } else if (auto *component = qobject_cast<QuickActionItem *>(item)) {
            component->setContext(nullptr);
        }
    }

}
