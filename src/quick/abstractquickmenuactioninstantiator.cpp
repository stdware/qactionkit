#include "abstractquickmenuactioninstantiator_p.h"

namespace QAK {

    AbstractQuickMenuActionInstantiator::AbstractQuickMenuActionInstantiator(
        const TargetOperations &targetOperations, QObject *parent)
        : QuickActionInstantiator(&targetOperations, parent) {
    }

    QObject *AbstractQuickMenuActionInstantiator::target() const {
        return m_explicitTarget ? m_explicitTarget.data() : parent();
    }

    void AbstractQuickMenuActionInstantiator::setTarget(QObject *target) {
        if (m_explicitTarget != target) {
            m_explicitTarget = target;
            rebind();
            Q_EMIT targetChanged();
        }
    }

}
