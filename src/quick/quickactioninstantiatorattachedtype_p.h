#ifndef QACTIONKIT_QUICKACTIONINSTANTIATORATTACHEDTYPE_P_H
#define QACTIONKIT_QUICKACTIONINSTANTIATORATTACHEDTYPE_P_H

#include <QQmlEngine>
#include <QtQmlIntegration/qqmlintegration.h>
#include <QtQuickTemplates2/private/qquickicon_p.h>

#include <QAKCore/actionmenumodel.h>

namespace QAK {

    class QuickActionInstantiator;

    class QuickActionInstantiatorAttachedType : public QObject {
        Q_OBJECT
        QML_ANONYMOUS
        Q_PROPERTY(QString id READ id NOTIFY changed)
        Q_PROPERTY(QString text READ text NOTIFY changed)
        Q_PROPERTY(QString description READ description NOTIFY changed)
        Q_PROPERTY(QString toolTip READ toolTip NOTIFY changed)
        Q_PROPERTY(QQuickIcon icon READ icon NOTIFY changed)
        Q_PROPERTY(QList<QKeySequence> shortcuts READ shortcuts NOTIFY changed)
        Q_PROPERTY(QVariantList attributes READ attributes NOTIFY changed)
        Q_PROPERTY(QAK::RuntimeAction *runtimeAction READ runtimeAction NOTIFY changed)
        Q_PROPERTY(QObject *instantiator READ instantiator NOTIFY changed)
    public:
        explicit QuickActionInstantiatorAttachedType(QObject *parent = nullptr);
        ~QuickActionInstantiatorAttachedType() override;

        QString id() const;
        QString text() const;
        QString description() const;
        QString toolTip() const;
        QQuickIcon icon() const;
        QList<QKeySequence> shortcuts() const;
        QVariantList attributes() const;
        RuntimeAction *runtimeAction() const;
        QObject *instantiator() const;

        QQuickIcon controlIcon() const;
        void setEntry(const ActionMenuModel::Entry &entry, QuickActionInstantiator *instantiator, QQmlEngine *engine);
        void bindComponentInfo(ActionContext *context, const QString &id);

    Q_SIGNALS:
        void changed();

    private:
        void updateIcon(QQmlEngine *engine, const ActionMenuModel::Entry &entry);
        void releaseImage();

        ActionMenuModel::Entry m_entry;
        QMetaObject::Connection m_componentInfoConnection;
        QQuickIcon m_icon;
        QPointer<QQmlEngine> m_engine;
        QString m_imageId;
        QPointer<QObject> m_instantiator;
        bool m_initialized = false;
    };

}

#endif
