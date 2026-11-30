#include "quickactionitem_p.h"
#include "quickactionitem_p_p.h"

#include <QAKQuick/quickpresentation.h>

namespace QAK {

    QuickActionItem::QuickActionItem(QObject *parent) : QObject(parent), d_ptr(new QuickActionItemPrivate) {
        Q_D(QuickActionItem);
        d->q_ptr = this;
    }
    QuickActionItem::~QuickActionItem() {
        setContext(nullptr);
    }

    QString QuickActionItem::actionId() const {
        Q_D(const QuickActionItem);
        return d->actionId;
    }

    void QuickActionItem::setActionId(const QString &actionId) {
        Q_D(QuickActionItem);
        if (d->actionId != actionId) {
            d->actionId = actionId;
            synchronizeRegistration();
            Q_EMIT actionIdChanged();
        }
    }

    QQmlComponent *QuickActionItem::actionComponent() const {
        Q_D(const QuickActionItem);
        return d->actionComponent;
    }

    void QuickActionItem::setActionComponent(QQmlComponent *component) {
        Q_D(QuickActionItem);
        if (d->actionComponent != component) {
            d->actionComponent = component;
            synchronizeRegistration();
            Q_EMIT actionComponentChanged();
        }
    }

    bool QuickActionItem::setContext(ActionContext *context) {
        Q_D(QuickActionItem);
        if (d->context != context) {
            if (d->context && !d->registeredId.isEmpty()) {
                d->context->unregisterPresentation(d->registeredId, QByteArrayLiteral("quick"), this);
            }
            d->registeredId.clear();
            d->context = context;
        }
        return synchronizeRegistration();
    }

    bool QuickActionItem::synchronizeRegistration() {
        Q_D(QuickActionItem);
        if (!d->context) {
            return false;
        }
        if (!d->registeredId.isEmpty() && (d->registeredId != d->actionId || !d->actionComponent)) {
            d->context->unregisterPresentation(d->registeredId, QByteArrayLiteral("quick"), this);
            d->registeredId.clear();
        }
        if (!d->actionComponent || !registerQuickComponent(d->context, d->actionId, d->actionComponent, this)) {
            return false;
        }
        d->registeredId = d->actionId;
        return true;
    }

}

#include "moc_quickactionitem_p.cpp"
