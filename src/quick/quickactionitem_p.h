#ifndef QUICKACTIONITEM_P_H
#define QUICKACTIONITEM_P_H

#include <QtCore/QObject>
#include <QtCore/QScopedPointer>
#include <QtQml/QQmlComponent>
#include <QtQmlIntegration/qqmlintegration.h>

namespace QAK {

    class ActionContext;
    class QuickActionItemPrivate;

    class QuickActionItem : public QObject {
        Q_OBJECT
        QML_NAMED_ELEMENT(ActionItem)
        Q_PROPERTY(QString actionId READ actionId WRITE setActionId NOTIFY actionIdChanged)
        Q_PROPERTY(QQmlComponent *actionComponent READ actionComponent WRITE setActionComponent NOTIFY actionComponentChanged)
        Q_DECLARE_PRIVATE(QuickActionItem)
        Q_CLASSINFO("DefaultProperty", "actionComponent")
    public:
        explicit QuickActionItem(QObject *parent = nullptr);
        ~QuickActionItem() override;

        QString actionId() const;
        void setActionId(const QString &actionId);

        QQmlComponent *actionComponent() const;
        void setActionComponent(QQmlComponent *component);
        bool setContext(ActionContext *context);

    Q_SIGNALS:
        void actionIdChanged();
        void actionComponentChanged();

    private:
        bool synchronizeRegistration();

        QScopedPointer<QuickActionItemPrivate> d_ptr;
    };

}

#endif // QUICKACTIONITEM_P_H
