#ifndef QACTIONKIT_ABSTRACTQUICKMENUACTIONINSTANTIATOR_P_H
#define QACTIONKIT_ABSTRACTQUICKMENUACTIONINSTANTIATOR_P_H

#include <QPointer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <QAKQuick/private/quickactioninstantiator_p.h>

namespace QAK {

    class AbstractQuickMenuActionInstantiator : public QuickActionInstantiator {
        Q_OBJECT
        QML_ANONYMOUS
        Q_PROPERTY(QObject *target READ target WRITE setTarget NOTIFY targetChanged)
    public:
        QObject *target() const override;
        void setTarget(QObject *target);

    Q_SIGNALS:
        void targetChanged();

    protected:
        AbstractQuickMenuActionInstantiator(const TargetOperations &targetOperations, QObject *parent);

    private:
        QPointer<QObject> m_explicitTarget;
    };

}

#endif
