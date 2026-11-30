#ifndef QACTIONKIT_QUICKMENUBARACTIONINSTANTIATOR_P_H
#define QACTIONKIT_QUICKMENUBARACTIONINSTANTIATOR_P_H

#include <QtQmlIntegration/qqmlintegration.h>

#include <QAKQuick/private/abstractquickmenuactioninstantiator_p.h>

namespace QAK {

    class QuickMenuBarActionInstantiator : public AbstractQuickMenuActionInstantiator {
        Q_OBJECT
        QML_NAMED_ELEMENT(MenuBarActionInstantiator)
    public:
        explicit QuickMenuBarActionInstantiator(QObject *parent = nullptr);

    private:
        static const TargetOperations s_targetOperations;
    };

}

#endif
