#ifndef QACTIONKIT_QUICKACTIONINSTANTIATOR_P_P_H
#define QACTIONKIT_QUICKACTIONINSTANTIATOR_P_P_H

#include <QAKQuick/private/quickactioninstantiator_p.h>

#include <QAKCore/private/actionview_p.h>

namespace QAK {

    class QuickActionInstantiatorPrivate {
        Q_DECLARE_PUBLIC(QuickActionInstantiator)
    public:
        void bind();
        void update(bool structureChanged = true, const QList<int> &rows = {});
        void synchronize(const QList<ActionViewItem> &desired);
        QQmlEngine *engine() const;
        QObject *createComponent(QQmlComponent *component, const QString &defaultType) const;
        QObject *create(const ActionViewItem &item);
        void apply(const ActionViewItem &item) const;
        void attach(QObject *object, int objectIndex, int nextRow);
        void detach(QObject *object, int objectIndex);

        QuickActionInstantiator *q_ptr = nullptr;
        const QuickActionInstantiator::TargetOperations *targetOperations = nullptr;
        QString id;
        QPointer<ActionContext> context;
        QPointer<ActionMenuModel> explicitModel;
        QPointer<ActionMenuModel> model;
        QPointer<QObject> target;
        QPointer<QQmlComponent> menuComponent;
        QPointer<QQmlComponent> separatorComponent;
        QPointer<QQmlComponent> stretchComponent;
        QScopedPointer<QObject> observer;
        QList<ActionViewItem> items;
        bool complete = false;
        bool updating = false;
        bool dirty = false;
    };

}

#endif
