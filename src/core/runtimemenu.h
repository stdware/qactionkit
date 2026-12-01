#ifndef QACTIONKIT_RUNTIMEMENU_H
#define QACTIONKIT_RUNTIMEMENU_H

#include <QPointer>
#include <QScopedPointer>

#include <QAKCore/runtimeaction.h>

namespace QAK {

    class RuntimeMenuPrivate;

    class QAK_CORE_EXPORT RuntimeMenu : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(RuntimeMenu)
        Q_PROPERTY(QString actionId READ actionId WRITE setActionId NOTIFY changed)
        Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY changed)
        Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY changed)
        Q_PROPERTY(QVariant textOverride READ textOverride WRITE setTextOverride NOTIFY changed)
        Q_PROPERTY(QVariant iconOverride READ iconOverride WRITE setIconOverrideValue NOTIFY changed)
        Q_PROPERTY(int count READ count NOTIFY entriesChanged)
    public:
        struct QAK_CORE_EXPORT Entry {
            enum Kind { Action, ActionReference, Submenu, Separator };

            Kind kind;
            QString key;
            QPointer<RuntimeAction> command;
            QString id;
            QPointer<RuntimeMenu> menu;

            bool operator==(const Entry &other) const {
                return kind == other.kind && key == other.key && command == other.command &&
                       id == other.id && menu == other.menu;
            }

            static Entry action(const QString &key, RuntimeAction *command);
            static Entry actionReference(const QString &key, const QString &id);
            static Entry submenu(const QString &key, RuntimeMenu *menu);
            static Entry separator(const QString &key);
        };

        explicit RuntimeMenu(QObject *parent = nullptr);
        ~RuntimeMenu() override;

        QString actionId() const;
        void setActionId(const QString &id);
        bool isEnabled() const;
        void setEnabled(bool enabled);
        bool isVisible() const;
        void setVisible(bool visible);
        QVariant textOverride() const;
        void setTextOverride(const QVariant &text);
        QVariant iconOverride() const;
        void setIconOverride(const ActionIcon &icon);
        void setIconOverrideValue(const QVariant &icon);

        QList<Entry> entries() const;
        bool setEntries(const QList<Entry> &entries);
        int count() const;
        Q_INVOKABLE bool insertAction(int index, const QString &key, RuntimeAction *command);
        Q_INVOKABLE bool insertActionReference(int index, const QString &key, const QString &id);
        Q_INVOKABLE bool insertMenu(int index, const QString &key, RuntimeMenu *menu);
        Q_INVOKABLE bool insertSeparator(int index, const QString &key);
        Q_INVOKABLE bool removeEntry(const QString &key);

    Q_SIGNALS:
        void changed();
        void entriesChanged();
        void modelChanged(QPrivateSignal);

    private:
        friend class ActionContext;
        friend class ActionContextPrivate;
        friend class RuntimeMenuPrivate;
        void setRegistered(bool registered);
        bool insertEntry(int index, const Entry &entry);
        void notifyEntriesChanged();

        QScopedPointer<RuntimeMenuPrivate> d_ptr;
    };

}

#endif
