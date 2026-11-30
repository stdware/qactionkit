#ifndef QACTIONKIT_QUICKACTIONINSTANTIATOR_P_H
#define QACTIONKIT_QUICKACTIONINSTANTIATOR_P_H

#include <QScopedPointer>
#include <QQmlComponent>
#include <QQmlParserStatus>
#include <QtQmlIntegration/qqmlintegration.h>

#include <QAKCore/actioncontext.h>
#include <QAKQuick/private/quickactioninstantiatorattachedtype_p.h>

namespace QAK {

    class QuickActionInstantiatorPrivate;

    class QuickActionInstantiator : public QObject, public QQmlParserStatus {
        Q_OBJECT
        Q_DECLARE_PRIVATE(QuickActionInstantiator)
        Q_INTERFACES(QQmlParserStatus)
        QML_NAMED_ELEMENT(ActionInstantiator)
        QML_ATTACHED(QuickActionInstantiatorAttachedType)
        Q_PROPERTY(QString actionId READ id WRITE setId NOTIFY idChanged)
        Q_PROPERTY(QAK::ActionContext *context READ context WRITE setContext NOTIFY contextChanged)
        Q_PROPERTY(QAK::ActionMenuModel *model READ model WRITE setModel NOTIFY modelChanged)
        Q_PROPERTY(int count READ count NOTIFY countChanged)
        Q_PROPERTY(QQmlComponent *menuComponent READ menuComponent WRITE setMenuComponent NOTIFY templatesChanged)
        Q_PROPERTY(QQmlComponent *separatorComponent READ separatorComponent WRITE setSeparatorComponent NOTIFY templatesChanged)
        Q_PROPERTY(QQmlComponent *stretchComponent READ stretchComponent WRITE setStretchComponent NOTIFY templatesChanged)
    public:
        explicit QuickActionInstantiator(QObject *parent = nullptr);
        ~QuickActionInstantiator() override;

        static QuickActionInstantiatorAttachedType *qmlAttachedProperties(QObject *object);

        QString id() const;
        void setId(const QString &id);
        ActionContext *context() const;
        void setContext(ActionContext *context);
        ActionMenuModel *model() const;
        void setModel(ActionMenuModel *model);
        int count() const;
        Q_INVOKABLE QObject *objectAt(int index) const;
        QQmlComponent *menuComponent() const;
        void setMenuComponent(QQmlComponent *component);
        QQmlComponent *separatorComponent() const;
        void setSeparatorComponent(QQmlComponent *component);
        QQmlComponent *stretchComponent() const;
        void setStretchComponent(QQmlComponent *component);

        void classBegin() override;
        void componentComplete() override;

    Q_SIGNALS:
        void idChanged();
        void contextChanged();
        void modelChanged();
        void countChanged();
        void templatesChanged();
        void objectAdded(int index, QObject *object);
        void objectRemoved(int index, QObject *object);

    protected:
        struct TargetOperations {
            bool (*acceptsEntry)(const ActionMenuModel::Entry &entry, QObject *payload);
            bool (*acceptsObject)(QObject *object);
            int (*indexOf)(QObject *target, QObject *object);
            void (*insert)(QObject *target, int index, QObject *object);
            void (*take)(QObject *target, int index, QObject *object);
        };

        QuickActionInstantiator(const TargetOperations *targetOperations, QObject *parent);
        virtual QObject *target() const;
        void rebind();

    private:
        QScopedPointer<QuickActionInstantiatorPrivate> d_ptr;
    };

}

#endif
