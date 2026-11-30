#ifndef QACTIONKIT_QUICKACTIONTYPES_P_H
#define QACTIONKIT_QUICKACTIONTYPES_P_H

#include <QtQmlIntegration/qqmlintegration.h>

#include <QAKCore/actioncontext.h>

namespace QAK {

    struct QuickActionContextType {
        Q_GADGET
        QML_FOREIGN(ActionContext)
        QML_NAMED_ELEMENT(ActionContext)
        QML_UNCREATABLE("ActionContext is provided by the application")
    };

    struct QuickRuntimeActionType {
        Q_GADGET
        QML_FOREIGN(RuntimeAction)
        QML_NAMED_ELEMENT(RuntimeAction)
    };

    struct QuickRuntimeMenuType {
        Q_GADGET
        QML_FOREIGN(RuntimeMenu)
        QML_NAMED_ELEMENT(RuntimeMenu)
    };

    struct QuickActionMenuModelType {
        Q_GADGET
        QML_FOREIGN(ActionMenuModel)
        QML_ANONYMOUS
    };

    struct QuickActionPresentationType {
        Q_GADGET
        QML_FOREIGN(ActionPresentation)
        QML_VALUE_TYPE(actionPresentation)
    };

}

#endif
