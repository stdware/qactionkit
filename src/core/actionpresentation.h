#ifndef QACTIONKIT_ACTIONPRESENTATION_H
#define QACTIONKIT_ACTIONPRESENTATION_H

#include <QAction>
#include <QKeySequence>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <QAKCore/actionicon.h>

namespace QAK {

    struct QAK_CORE_EXPORT ActionPresentation {
        Q_GADGET
        Q_PROPERTY(QString text MEMBER text)
        Q_PROPERTY(QString shortText MEMBER shortText)
        Q_PROPERTY(QString description MEMBER description)
        Q_PROPERTY(QString category MEMBER category)
        Q_PROPERTY(QStringList keywords MEMBER keywords)
        Q_PROPERTY(QAK::ActionIcon icon MEMBER icon)
        Q_PROPERTY(QList<QKeySequence> shortcuts MEMBER shortcuts)
        Q_PROPERTY(QAction::MenuRole menuRole MEMBER menuRole)
        Q_PROPERTY(QVariantList attributes MEMBER attributes)
    public:
        QString text;
        QString shortText;
        QString description;
        QString category;
        QStringList keywords;
        ActionIcon icon;
        QList<QKeySequence> shortcuts;
        QAction::MenuRole menuRole = QAction::TextHeuristicRole;
        QVariantList attributes;

        bool operator==(const ActionPresentation &other) const {
            return text == other.text && shortText == other.shortText && description == other.description &&
                   category == other.category && keywords == other.keywords && icon == other.icon &&
                   shortcuts == other.shortcuts && menuRole == other.menuRole &&
                   attributes == other.attributes;
        }
        bool operator!=(const ActionPresentation &other) const {
            return !(*this == other);
        }
    };

}

Q_DECLARE_METATYPE(QAK::ActionPresentation)

#endif
