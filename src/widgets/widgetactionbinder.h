#ifndef QACTIONKIT_WIDGETACTIONBINDER_H
#define QACTIONKIT_WIDGETACTIONBINDER_H

#include <functional>

#include <QObject>
#include <QScopedPointer>

#include <QAKWidgets/qakwidgetsglobal.h>

class QAction;
class QBoxLayout;
class QMenu;
class QMenuBar;
class QToolBar;
class QWidget;

namespace QAK {

    class ActionContext;
    class ActionMenuModel;
    class WidgetActionBinderPrivate;

    class QAK_WIDGETS_EXPORT WidgetActionBinder : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(WidgetActionBinder)
    public:
        using WidgetFactory = std::function<QWidget *(QWidget *)>;

        explicit WidgetActionBinder(QObject *parent = nullptr);
        ~WidgetActionBinder() override;

        void bind(QMenu *menu, ActionMenuModel *model);
        void bind(QMenuBar *menuBar, ActionMenuModel *model);
        void bind(QToolBar *toolBar, ActionMenuModel *model);
        void bind(QBoxLayout *layout, ActionMenuModel *model);
        void unbind();

        static bool registerWidgetFactory(ActionContext *context, const QString &id, QObject *owner,
                                          WidgetFactory factory);
        static bool registerActionObject(ActionContext *context, const QString &id, QObject *owner,
                                         QAction *action);

    private:
        QScopedPointer<WidgetActionBinderPrivate> d_ptr;
    };

}

#endif
