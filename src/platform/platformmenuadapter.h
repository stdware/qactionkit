#ifndef QACTIONKIT_PLATFORMMENUADAPTER_H
#define QACTIONKIT_PLATFORMMENUADAPTER_H

#include <QObject>
#include <QRect>
#include <QScopedPointer>

#include <QAKPlatform/qakplatformglobal.h>

class QWindow;

namespace QAK {

    class ActionMenuModel;
    class PlatformMenuAdapterPrivate;

    class QAK_PLATFORM_EXPORT PlatformMenuAdapter : public QObject {
        Q_OBJECT
        Q_DECLARE_PRIVATE(PlatformMenuAdapter)
    public:
        explicit PlatformMenuAdapter(QObject *parent = nullptr);
        ~PlatformMenuAdapter() override;

        bool bindMenuBar(QWindow *window, ActionMenuModel *model);
        bool bindPopup(ActionMenuModel *model);
        void popup(QWindow *window, const QRect &anchor);
        void dismiss();
        void unbind();

    private:
        QScopedPointer<PlatformMenuAdapterPrivate> d_ptr;
    };

}

#endif
