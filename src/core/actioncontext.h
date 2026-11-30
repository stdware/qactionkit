#ifndef ACTIONCONTEXT_H
#define ACTIONCONTEXT_H

#include <memory>

#include <QHash>

#include <QAKCore/actionmenumodel.h>
#include <QAKCore/qakglobal.h>
#include <QAKCore/runtimemenu.h>

namespace QAK {

    class ActionRegistry;
    class ActionContextPrivate;

    class QAK_CORE_EXPORT ActionContext : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(ActionContext)
    public:
        explicit ActionContext(QObject *parent = nullptr);
        ActionContext(ActionRegistry *registry, QObject *parent);
        ~ActionContext() override;

        ActionRegistry *registry() const;
        virtual void updateElement(ActionElement element);

        bool registerAction(RuntimeAction *action);
        bool registerMenu(RuntimeMenu *menu);
        void unregisterAction(RuntimeAction *action);
        void unregisterMenu(RuntimeMenu *menu);
        Q_INVOKABLE RuntimeAction *action(const QString &id) const;
        Q_INVOKABLE RuntimeMenu *menu(const QString &id) const;
        QList<RuntimeAction *> registeredActions() const;
        QList<RuntimeMenu *> registeredMenus() const;
        Q_INVOKABLE bool trigger(const QString &id, QObject *source = nullptr);

        ActionPresentation presentation(const QString &id) const;
        ActionPresentation presentation(const RuntimeAction *action) const;
        Q_INVOKABLE ActionMenuModel *layoutModel(const QString &rootId);
        Q_INVOKABLE ActionMenuModel *menuModel(const QString &id);
        void setIconTheme(const QString &theme);

        bool registerPresentation(const QString &id, const QByteArray &backend, QObject *payload, QObject *owner);
        void unregisterPresentation(const QString &id, const QByteArray &backend, QObject *owner);
        QObject *presentationPayload(const QString &id, const QByteArray &backend) const;

        void setShortcutHost(QObject *window);
        void setNativeShortcuts(QObject *owner, const QHash<QString, QKeySequence> &shortcuts);

    Q_SIGNALS:
        void registrationsChanged();
        void presentationChanged();

    private:
        friend class ActionRegistry;
        void refresh();

        std::unique_ptr<ActionContextPrivate> d_ptr;
    };

}

#endif
