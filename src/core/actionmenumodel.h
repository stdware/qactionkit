#ifndef QACTIONKIT_ACTIONMENUMODEL_H
#define QACTIONKIT_ACTIONMENUMODEL_H

#include <QAbstractListModel>
#include <QPointer>
#include <QScopedPointer>

#include <QAKCore/actionpresentation.h>
#include <QAKCore/runtimeaction.h>
#include <QAKCore/triggercontext.h>

namespace QAK {

    class ActionContext;
    class ActionContextPrivate;
    class ActionMenuModelPrivate;
    struct ActionMenuNode;

    class QAK_CORE_EXPORT ActionMenuModel : public QAbstractListModel {
        Q_OBJECT
        Q_DECLARE_PRIVATE(ActionMenuModel)
        Q_PROPERTY(QAK::ActionPresentation presentation READ presentation NOTIFY presentationChanged)
    public:
        enum Kind { Command, Submenu, Separator, Stretch, Component };
        Q_ENUM(Kind)

        enum Role { KindRole = Qt::UserRole + 1, ActionIdRole, ActionRole, SubmenuRole,
                    PresentationRole, EnabledRole, VisibleRole, PositionKeyRole };

        struct Entry {
            Kind kind = Separator;
            QString positionKey;
            QString actionId;
            QPointer<RuntimeAction> action;
            QPointer<ActionMenuModel> submenu;
            ActionPresentation presentation;
            bool enabled = true;
            bool visible = true;
            bool checkable = false;
            bool checked = false;
            quint64 presentationRevision = 0;
        };

        ~ActionMenuModel() override;

        ActionContext *context() const;
        ActionPresentation presentation() const;
        Entry entryAt(int row) const;
        int rowCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &index, int role) const override;
        QHash<int, QByteArray> roleNames() const override;
        bool trigger(const QString &positionKey, RuntimeAction *expected, const TriggerContext &context = {});

    Q_SIGNALS:
        void presentationChanged();
        void modelUpdated(bool structureChanged, const QList<int> &changedRows);

    private:
        friend class ActionContext;
        friend class ActionContextPrivate;
        explicit ActionMenuModel(ActionContext *context, QObject *parent);
        void synchronize(const ActionPresentation &presentation, const QList<ActionMenuNode> &nodes);
        void updateCommand(RuntimeAction *command, const Entry &state);
        void scheduleViewUpdate(bool structureChanged = false);
        void notifyViews();

        QScopedPointer<ActionMenuModelPrivate> d_ptr;
    };

}

#endif
