#ifndef QACTIONKIT_RUNTIMEACTION_P_H
#define QACTIONKIT_RUNTIMEACTION_P_H

#include <QAKCore/runtimeaction.h>

namespace QAK {

    class RuntimeActionPrivate {
    public:
        QString id;
        bool enabled = true;
        bool visible = true;
        bool checkable = false;
        bool checked = false;
        QVariant text;
        QVariant shortText;
        QVariant description;
        QVariant category;
        QStringList keywords;
        QVariant icon;
        std::optional<QAction::MenuRole> menuRoleOverride;
        int registrations = 0;
    };

}

#endif
