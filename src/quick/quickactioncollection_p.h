#ifndef QACTIONKIT_QUICKACTIONCOLLECTION_P_H
#define QACTIONKIT_QUICKACTIONCOLLECTION_P_H

#include <QPointer>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QtQmlIntegration/qqmlintegration.h>

#include <QAKCore/actioncontext.h>

namespace QAK {

    class QuickActionCollection : public QObject, public QQmlParserStatus {
        Q_OBJECT
        Q_INTERFACES(QQmlParserStatus)
        QML_NAMED_ELEMENT(ActionCollection)
        Q_CLASSINFO("DefaultProperty", "data")
        Q_PROPERTY(QQmlListProperty<QObject> data READ data)
        Q_PROPERTY(QAK::ActionContext *context READ context WRITE setContext NOTIFY contextChanged)
    public:
        explicit QuickActionCollection(QObject *parent = nullptr);
        ~QuickActionCollection() override;

        QQmlListProperty<QObject> data();
        ActionContext *context() const;
        void setContext(ActionContext *context);
        void classBegin() override;
        void componentComplete() override;

    Q_SIGNALS:
        void contextChanged();

    private:
        void registerItems();
        void unregisterItems();
        void registerItem(QObject *item);
        void unregisterItem(QObject *item);

        QPointer<ActionContext> m_context;
        QList<QPointer<QObject>> m_items;
        bool m_complete = false;
    };

}

#endif
