#ifndef PARSER_H
#define PARSER_H

#include <QtCore/QHash>
#include <QtCore/QMap>

#include <QAKCore/actionextension.h>

void error(const char *fmt, ...) QACTIONKIT_PRINTF_FORMAT(1, 2);

struct ActionLayoutEntryMessage {
    QString id;
    QAK::ActionLayoutEntry::Type type;
};

struct ActionItemInfoMessage {
    QString id;
    QString rawId;
    QAK::ActionItemInfo::Type type;

    QString text;
    // The text of an action in menus, empty if the manifest specifies none
    QString shortText;
    QString category;
    QString description;

    // Translation contexts written on the item, each empty if that of the extension applies
    QString textContext;
    QString categoryContext;
    QString descriptionContext;

    QString icon;
    QStringList shortcutTokens;
    QString catalog;

    bool topLevel = false;
    bool triggerable = false;
    QAction::MenuRole menuRole = QAction::TextHeuristicRole;

    QMap<QAK::ActionAttributeKey, QString> attributes;

    QVector<ActionLayoutEntryMessage> children;

    // Metadata
    QString tag;
};

struct ActionInsertionMessage {
    QAK::ActionInsertion::Anchor anchor;
    QString target;
    QString relativeTo;
    int priority;
    QVector<ActionLayoutEntryMessage> items;
};

struct ActionExtensionMessage {
    QString version;

    QString id;

    QVector<ActionItemInfoMessage> items;
    QVector<ActionInsertionMessage> insertions;
};

struct ParseResult {
    QString textTranslationContext;
    QString categoryTranslationContext;
    QString descriptionTranslationContext;

    ActionExtensionMessage extension;

    // The declarations skipped by their if attribute, whose strings are written to the
    // translations only
    QVector<ActionItemInfoMessage> skippedItems;
};

class Parser {
public:
    inline Parser() = default;
    ParseResult parse(const QByteArray &data);

    QString fileName;
    QHash<QString, QString> variables;
    // The target platform, windows, macos or linux, which gives the values of the reserved
    // variables _OS_WINDOWS_, _OS_MACOS_ and _OS_LINUX_
    QString platform;
};

#endif // PARSER_H
