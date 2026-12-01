#ifndef QACTIONKIT_QUICKPRESENTATION_H
#define QACTIONKIT_QUICKPRESENTATION_H

#include <QAKQuick/qakquickglobal.h>

class QObject;
class QQmlComponent;
class QString;

namespace QAK {

    class ActionContext;

    QAK_QUICK_EXPORT bool registerQuickComponent(ActionContext *context, const QString &id,
                                                QQmlComponent *component, QObject *owner);
    QAK_QUICK_EXPORT void attachQuickComponentInfo(ActionContext *context, const QString &id, QObject *object);

}

#endif
