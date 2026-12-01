#ifndef QACTIONKIT_TRIGGERCONTEXT_H
#define QACTIONKIT_TRIGGERCONTEXT_H

#include <QKeySequence>
#include <QMetaType>
#include <QObject>
#include <QPointer>

#include <QAKCore/qakglobal.h>

namespace QAK {

    class QAK_CORE_EXPORT TriggerContext {
        Q_GADGET
        Q_PROPERTY(Origin origin READ origin)
        Q_PROPERTY(QObject *source READ source)
        Q_PROPERTY(bool requestedChecked READ requestedChecked)
        Q_PROPERTY(QKeySequence shortcut READ shortcut)
    public:
        enum class Origin { Application, Shortcut, PlatformMenu };
        Q_ENUM(Origin)

        TriggerContext() = default;
        explicit TriggerContext(Origin origin, QObject *source = nullptr, const QKeySequence &shortcut = {})
            : m_origin(origin), m_source(source), m_shortcut(shortcut) {
        }

        Origin origin() const {
            return m_origin;
        }

        QObject *source() const {
            return m_source.data();
        }

        bool requestedChecked() const {
            return m_requestedChecked;
        }

        QKeySequence shortcut() const {
            return m_shortcut;
        }

    private:
        friend class RuntimeAction;

        Origin m_origin = Origin::Application;
        QPointer<QObject> m_source;
        bool m_requestedChecked = false;
        QKeySequence m_shortcut;
    };

}

Q_DECLARE_METATYPE(QAK::TriggerContext)

#endif
