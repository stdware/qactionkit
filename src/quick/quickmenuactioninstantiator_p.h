#ifndef QACTIONKIT_QUICKMENUACTIONINSTANTIATOR_P_H
#define QACTIONKIT_QUICKMENUACTIONINSTANTIATOR_P_H

#include <QtQmlIntegration/qqmlintegration.h>

#include <QAKQuick/private/abstractquickmenuactioninstantiator_p.h>

namespace QAK {

    class QuickMenuActionInstantiator : public AbstractQuickMenuActionInstantiator {
        Q_OBJECT
        QML_NAMED_ELEMENT(MenuActionInstantiator)
    public:
        explicit QuickMenuActionInstantiator(QObject *parent = nullptr);

    private:
        static const TargetOperations s_targetOperations;
    };

}

#endif
