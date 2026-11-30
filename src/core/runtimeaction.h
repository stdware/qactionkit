#ifndef QACTIONKIT_RUNTIMEACTION_H
#define QACTIONKIT_RUNTIMEACTION_H

#include <optional>

#include <QAction>
#include <QScopedPointer>
#include <QStringList>
#include <QVariant>

#include <QAKCore/actionicon.h>
#include <QAKCore/qakglobal.h>

namespace QAK {

    class ActionContext;
    class ActionContextPrivate;
    class RuntimeActionPrivate;

    class QAK_CORE_EXPORT RuntimeAction : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(RuntimeAction)
        Q_PROPERTY(QString actionId READ actionId WRITE setActionId NOTIFY changed)
        Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY changed)
        Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY changed)
        Q_PROPERTY(bool checkable READ isCheckable WRITE setCheckable NOTIFY changed)
        Q_PROPERTY(bool checked READ isChecked WRITE setChecked NOTIFY changed)
        Q_PROPERTY(QVariant textOverride READ textOverride WRITE setTextOverride NOTIFY changed)
        Q_PROPERTY(QVariant shortTextOverride READ shortTextOverride WRITE setShortTextOverride NOTIFY changed)
        Q_PROPERTY(QVariant descriptionOverride READ descriptionOverride WRITE setDescriptionOverride NOTIFY changed)
        Q_PROPERTY(QVariant categoryOverride READ categoryOverride WRITE setCategoryOverride NOTIFY changed)
        Q_PROPERTY(QStringList keywords READ keywords WRITE setKeywords NOTIFY changed)
        Q_PROPERTY(QVariant iconOverride READ iconOverride WRITE setIconOverrideValue NOTIFY changed)
        Q_PROPERTY(QVariant menuRoleOverride READ menuRoleOverrideValue WRITE setMenuRoleOverrideValue RESET resetMenuRoleOverride NOTIFY changed)
    public:
        explicit RuntimeAction(QObject *parent = nullptr);
        ~RuntimeAction() override;

        QString actionId() const;
        void setActionId(const QString &id);
        bool isEnabled() const;
        void setEnabled(bool enabled);
        bool isVisible() const;
        void setVisible(bool visible);
        bool isCheckable() const;
        void setCheckable(bool checkable);
        bool isChecked() const;
        void setChecked(bool checked);
        QVariant textOverride() const;
        void setTextOverride(const QVariant &text);
        QVariant shortTextOverride() const;
        void setShortTextOverride(const QVariant &text);
        QVariant descriptionOverride() const;
        void setDescriptionOverride(const QVariant &text);
        QVariant categoryOverride() const;
        void setCategoryOverride(const QVariant &text);
        QStringList keywords() const;
        void setKeywords(const QStringList &keywords);
        QVariant iconOverride() const;
        void setIconOverride(const ActionIcon &icon);
        void resetIconOverride();
        void setIconOverrideValue(const QVariant &icon);
        std::optional<QAction::MenuRole> menuRoleOverride() const;
        void setMenuRoleOverride(std::optional<QAction::MenuRole> role);
        void resetMenuRoleOverride();

        Q_INVOKABLE bool trigger(QObject *source = nullptr);

    Q_SIGNALS:
        void changed();
        void triggered(QObject *source, bool requestedChecked);

    private:
        friend class ActionContext;
        friend class ActionContextPrivate;
        QVariant menuRoleOverrideValue() const;
        void setMenuRoleOverrideValue(const QVariant &role);
        void setRegistered(bool registered);

        QScopedPointer<RuntimeActionPrivate> d_ptr;
    };

}

#endif
