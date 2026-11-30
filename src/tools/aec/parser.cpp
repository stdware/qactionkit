#include "parser.h"

#include <algorithm>
#include <utility>

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QStringView>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QVersionNumber>

#include <qmxmladaptor/qmxmladaptor.h>

#include <stdcorelib/linked_map.h>

#include <QAKCore/private/actionextension_p.h>

#include <util/util.h>

static const QVersionNumber &parserVersion() {
    static const QVersionNumber version{1, 0};
    return version;
}

void error(const char *fmt, ...) {
    fprintf(stderr, "%s: ", qPrintable(qApp->applicationName()));

    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
}

static QString parseItemId(const QString &id) {
    QString parsed(id.size(), QChar::Null);
    int idx = 0;
    bool previousSectionContainsSpecialCharactor = false;
    bool currentSectionContainsSpecialCharactor = false;
    for (int pos = 0; pos < id.size(); pos++) {
        QChar ch = id[pos];
        if (ch.unicode() > 0x7f) {
            return {};
        }
        if (ch == QLatin1Char('&')) {
            if (pos != 0 && id[pos - 1] == QLatin1Char('&')) {
                return {};
            }
            currentSectionContainsSpecialCharactor = true;
            continue;
        }
        if (ch == QLatin1Char('^')) {
            currentSectionContainsSpecialCharactor = true;
            if (pos == id.size() - 1) {
                continue;
            } else {
                return {};
            }
        }
        if (ch == QLatin1Char('.')) {
            if (idx == 0 || parsed[idx - 1] == QLatin1Char('.')) {
                return {};
            }

            previousSectionContainsSpecialCharactor = previousSectionContainsSpecialCharactor || currentSectionContainsSpecialCharactor;
            currentSectionContainsSpecialCharactor = false;
            parsed[idx++] = QLatin1Char('.');
            continue;
        }
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_')) {
            parsed[idx++] = ch;
            continue;
        }
        return {};
    }
    if (previousSectionContainsSpecialCharactor) {
        return {};
    }
    parsed.truncate(idx);
    return parsed;
}

static QString itemIdToText(const QString &id, int sectionIndex = -1) {
    static QSet<QString> lowerCase {

        QStringLiteral("a"),
        QStringLiteral("an"),
        QStringLiteral("the"),

        QStringLiteral("for"),
        QStringLiteral("and"),
        QStringLiteral("nor"),
        QStringLiteral("but"),
        QStringLiteral("or"),

        QStringLiteral("amid"),
        QStringLiteral("as"),
        QStringLiteral("at"),
        QStringLiteral("by"),
        QStringLiteral("down"),
        QStringLiteral("from"),
        QStringLiteral("in"),
        QStringLiteral("into"),
        QStringLiteral("near"),
        QStringLiteral("of"),
        QStringLiteral("off"),
        QStringLiteral("on"),
        QStringLiteral("onto"),
        QStringLiteral("out"),
        QStringLiteral("over"),
        QStringLiteral("per"),
        QStringLiteral("than"),
        QStringLiteral("till"),
        QStringLiteral("to"),
        QStringLiteral("up"),
        QStringLiteral("upon"),
        QStringLiteral("via"),
        QStringLiteral("with"),
    };
    QStringView idView(id);
    auto sections = idView.split(QLatin1Char('.'));
    if (sections.size() + sectionIndex < 0) {
        return {};
    }
    idView = sections[sections.size() + sectionIndex];
    static const auto rx = QRegularExpression("(?<=.)(?=(?:[A-Z]|&[A-Z]))(?<!(?:^|[^&])&)");
    QList<QStringView> parts = idView.split(rx, Qt::SkipEmptyParts);
    QStringList convertedParts;
    for (int i = 0; i < parts.size(); ++i) {
        auto part = parts[i];
        QString prefix;
        QString suffix;
        if (part.startsWith(QLatin1Char('&'))) {
            prefix = QStringLiteral("&");
            part = part.mid(1);
        }
        if (part.endsWith(QLatin1Char('^'))) {
            suffix = QStringLiteral("...");
            part = part.mid(0, part.size() - 1);
        }
        auto s = part.toString().toLower();
        if (i == 0 || i == parts.size() - 1 || !lowerCase.contains(s)) {
            if (!s.isEmpty())
                s[0] = s[0].toUpper();
        }
        convertedParts.append(prefix + s + suffix);
    }
    return convertedParts.join(" ");
}

static QStringList parseStringList(const QString &s) {
    QStringList parts;
    QString currentPart;

    for (int i = 0; i < s.size(); ++i) {
        const QChar &ch = s[i];
        if (ch == '\\') {
            if (i + 1 < s.size()) {
                i++;
                currentPart += s[i];
            }
            continue;
        }
        if (ch == ';') {
            parts.append(currentPart);
            currentPart.clear();
            continue;
        }
        currentPart += ch;
    }
    parts.append(currentPart);
    return parts;
}

static bool interpretBoolean(const QString &s) {
    auto lower = s.toLower();
    if (lower.isEmpty() ||
        lower == QStringLiteral("false") ||
        lower == QStringLiteral("no") ||
        lower == QStringLiteral("0") ||
        lower == QStringLiteral("n") ||
        lower == QStringLiteral("off")) {
        return false;
    }
    return true;
}

struct ParserPrivate {
    Parser &q;
    ParserPrivate(Parser &q) : q(q) {
    }

    // Configuration
    QString defaultCatalog;

    // Parse configuration, fix parser members
    void parseConfiguration(const QMXmlAdaptorElement &e,
                            const QHash<QString, QString> &reservedVars) {
        QHash<QString, QString> vars;
        for (const auto &item : e.children) {
            if (item->name == QStringLiteral("defaultCatalog") && item->namespaceUri.isEmpty()) {
                defaultCatalog = resolve(item->value);
                continue;
            }

            if (item->name == QStringLiteral("translationContext") && item->namespaceUri.isEmpty()) {
                auto &properties = item->properties;
                if (auto it = properties.find(QStringLiteral("text")); it != properties.end()) {
                    result.textTranslationContext = resolve(it.value());
                }
                if (auto it = properties.find(QStringLiteral("category")); it != properties.end()) {
                    result.categoryTranslationContext = resolve(it.value());
                }
                if (auto it = properties.find(QStringLiteral("description"));
                    it != properties.end()) {
                    result.descriptionTranslationContext = resolve(it.value());
                }
                continue;
            }

            if (item->name == QStringLiteral("vars") && item->namespaceUri.isEmpty()) {
                QSet<QString> commandLineKeys;
                for (auto it = q.variables.begin(); it != q.variables.end(); ++it) {
                    commandLineKeys.insert(it.key());
                }

                for (const auto &subItem : item->children) {
                    const auto &key = subItem->properties.value(QStringLiteral("key"));
                    if (commandLineKeys.contains(key))
                        continue;

                    auto value = resolve(subItem->properties.value(QStringLiteral("value")));
                    if (!key.isEmpty() && !reservedVars.contains(key)) {
                        q.variables.insert(key, value);
                    }
                }
            }
        }
    }

    // Intermediate data
    stdc::linked_map<QString, ActionItemInfoMessage> itemInfoMap;
    // Ids of declarations skipped by their if attribute, for the message on a reference to one
    QSet<QString> skippedIds;

    ParseResult result;

    inline QString resolve(const QString &s) const {
        return Util::parseExpression(s, q.variables);
    }

    inline bool shouldSkipElement(const QMXmlAdaptorElement &e) const {
        if (!e.properties.contains(QStringLiteral("if"))) {
            return false;
        }
        auto varName = e.properties.value(QStringLiteral("if"));
        auto varValue = q.variables.value(varName);
        return !interpretBoolean(varValue);
    }

    // Reads the type and the attributes of an item declaration
    void parseItemAttrs(const QMXmlAdaptorElement &e, ActionItemInfoMessage &info) const {
        const auto &readTopLevel = [&]() {
            if (resolve(e.properties.value(QStringLiteral("topLevel"))) == QStringLiteral("true")) {
                info.topLevel = true;
            }
        };

        info.id = parseItemId(info.rawId);
        if (info.id.isEmpty()) {
            error("%s: item \"%s\" has an invalid \"id\" value \"%s\"\n", qPrintable(q.fileName),
                  qPrintable(e.name), qPrintable(info.rawId));
            std::exit(1);
        }

        const auto &name = e.name;
        const auto &namespaceUri = e.namespaceUri;
        if (name == QStringLiteral("action") && namespaceUri.isEmpty()) {
            info.type = QAK::ActionItemInfo::Action;
        } else if (name == QStringLiteral("group") && namespaceUri.isEmpty()) {
            info.type = QAK::ActionItemInfo::Group;
            readTopLevel();
        } else if (name == QStringLiteral("menu") && namespaceUri.isEmpty()) {
            info.type = QAK::ActionItemInfo::Menu;
            readTopLevel();
        } else if (name == QStringLiteral("phony") && namespaceUri.isEmpty()) {
            info.type = QAK::ActionItemInfo::Phony;
        } else {
            error("%s: item \"%s\" has an unknown tag \"%s\"\n", qPrintable(q.fileName),
                  qPrintable(info.id), qPrintable(e.name));
            std::exit(1);
        }

        info.tag = e.name;

        // text
        if (auto text = resolve(e.properties.value(QStringLiteral("text"))); !text.isEmpty()) {
            info.text = text;
        } else {
            info.text = itemIdToText(info.rawId);
        }

        // short text and category
        if (info.type == QAK::ActionItemInfo::Action) {
            info.shortText = resolve(e.properties.value(QStringLiteral("shortText")));
            info.category = resolve(e.properties.value(QStringLiteral("category")));
        }

        // description
        if (auto description = resolve(e.properties.value(QStringLiteral("description")));
            !description.isEmpty()) {
            info.description = description;
        }

        // icon
        if (auto icon = resolve(e.properties.value(QStringLiteral("icon"))); !icon.isEmpty()) {
            info.icon = icon;
        } else {
            info.icon = info.id;
        }

        // shortcuts
        if (info.type == QAK::ActionItemInfo::Action) {
            if (auto shortcuts = resolve(e.properties.value(QStringLiteral("shortcuts")));
                !shortcuts.isEmpty()) {
                info.shortcutTokens = parseStringList(shortcuts);
            } else if (shortcuts = resolve(e.properties.value(QStringLiteral("shortcut")));
                       !shortcuts.isEmpty()) {
                info.shortcutTokens = parseStringList(shortcuts);
            }
        }

        // triggerable, false for an action that stands for an object provided by the application.
        // Such an action takes no shortcut.
        if (info.type == QAK::ActionItemInfo::Action) {
            info.triggerable = resolve(e.properties.value(QStringLiteral("triggerable"))) !=
                               QStringLiteral("false");
            if (!info.triggerable && (e.properties.contains(QStringLiteral("shortcut")) ||
                                      e.properties.contains(QStringLiteral("shortcuts")))) {
                error("%s: item \"%s\" is not triggerable and cannot have a shortcut\n",
                      qPrintable(q.fileName), qPrintable(info.id));
                std::exit(1);
            }
        }

        if (info.type == QAK::ActionItemInfo::Action && e.properties.contains(QStringLiteral("menuRole"))) {
            if (!info.triggerable) {
                error("%s: item \"%s\" is not triggerable and cannot have a menu role\n",
                      qPrintable(q.fileName), qPrintable(info.id));
                std::exit(1);
            }
            static const QHash<QString, QAction::MenuRole> roles = {
                {QStringLiteral("noRole"), QAction::NoRole},
                {QStringLiteral("textHeuristic"), QAction::TextHeuristicRole},
                {QStringLiteral("applicationSpecific"), QAction::ApplicationSpecificRole},
                {QStringLiteral("aboutQt"), QAction::AboutQtRole},
                {QStringLiteral("about"), QAction::AboutRole},
                {QStringLiteral("preferences"), QAction::PreferencesRole},
                {QStringLiteral("quit"), QAction::QuitRole},
            };
            const auto roleName = resolve(e.properties.value(QStringLiteral("menuRole")));
            const auto it = roles.constFind(roleName);
            if (it == roles.cend()) {
                error("%s: item \"%s\" has an invalid menu role \"%s\"\n",
                      qPrintable(q.fileName), qPrintable(info.id), qPrintable(roleName));
                std::exit(1);
            }
            info.menuRole = it.value();
        }

        // catalog
        if (auto catalog = resolve(e.properties.value(QStringLiteral("catalog")));
            !catalog.isEmpty()) {
            info.catalog = resolve(catalog);
        }

        // translation contexts
        info.textContext = resolve(e.properties.value(QStringLiteral("textTr")));
        info.categoryContext = resolve(e.properties.value(QStringLiteral("categoryTr")));
        info.descriptionContext = resolve(e.properties.value(QStringLiteral("descriptionTr")));

        // An attribute without a namespace must be one that the format defines for the type of the
        // item, and a custom attribute must have a namespace
        static const QSet<QString> commonKeys = {
            QStringLiteral("id"),
            QStringLiteral("text"),
            QStringLiteral("description"),
            QStringLiteral("icon"),
            QStringLiteral("catalog"),
            QStringLiteral("textTr"),
            QStringLiteral("descriptionTr"),
            QStringLiteral("if"),
        };
        static const QSet<QString> actionKeys = {
            QStringLiteral("shortText"), QStringLiteral("category"),  QStringLiteral("categoryTr"),
            QStringLiteral("shortcut"),  QStringLiteral("shortcuts"), QStringLiteral("triggerable"),
            QStringLiteral("menuRole"),
        };
        static const QSet<QString> containerKeys = {
            QStringLiteral("topLevel"),
        };
        for (auto it = e.properties.begin(); it != e.properties.end(); ++it) {
            const auto &key = it.key();
            if (!key.namespaceUri.isEmpty()) {
                info.attributes.insert(QAK::ActionAttributeKey(key.name, key.namespaceUri),
                                       resolve(it.value()));
                continue;
            }
            if (commonKeys.contains(key.name)) {
                continue;
            }
            if (actionKeys.contains(key.name)) {
                if (info.type == QAK::ActionItemInfo::Action) {
                    continue;
                }
                error("%s: item \"%s\" has the attribute \"%s\", which only applies to actions\n",
                      qPrintable(q.fileName), qPrintable(info.id), qPrintable(key.name));
                std::exit(1);
            }
            if (containerKeys.contains(key.name)) {
                if (info.type == QAK::ActionItemInfo::Group ||
                    info.type == QAK::ActionItemInfo::Menu) {
                    continue;
                }
                error("%s: item \"%s\" has the attribute \"%s\", which only applies to groups and "
                      "menus\n",
                      qPrintable(q.fileName), qPrintable(info.id), qPrintable(key.name));
                std::exit(1);
            }
            error("%s: item \"%s\" has an unknown attribute \"%s\", and a custom attribute needs "
                  "a namespace\n",
                  qPrintable(q.fileName), qPrintable(info.id), qPrintable(key.name));
            std::exit(1);
        }
    }

    ActionItemInfoMessage parseItem(const QMXmlAdaptorElement &e) const {
        ActionItemInfoMessage info;
        auto id = resolve(e.properties.value(QStringLiteral("id")));
        if (id.isEmpty()) {
            error("%s: item element \"%s\" doesn't have an \"id\" field\n", qPrintable(q.fileName),
                  qPrintable(e.name));
            std::exit(1);
        }
        info.rawId = id;

        parseItemAttrs(e, info);

        if (!e.children.isEmpty()) {
            error("%s: item declaration element \"%s\" shouldn't have children\n",
                  qPrintable(q.fileName), qPrintable(id));
            std::exit(1);
        }
        return info;
    }

    // Returns the form that a declared item takes where an element refers to it. The menu and
    // group tags give that form, and the action and item tags the declared type, which
    // findItemInfo() has checked against the tag.
    static QAK::ActionLayoutEntry::Type entryType(const ActionItemInfoMessage &info,
                                                  const QString &tag) {
        if (tag == QStringLiteral("menu")) {
            return QAK::ActionLayoutEntry::Menu;
        }
        if (tag == QStringLiteral("group")) {
            return QAK::ActionLayoutEntry::Group;
        }
        switch (info.type) {
            case QAK::ActionItemInfo::Action:
                return QAK::ActionLayoutEntry::Action;
            case QAK::ActionItemInfo::Menu:
                return QAK::ActionLayoutEntry::Menu;
            case QAK::ActionItemInfo::Group:
                return QAK::ActionLayoutEntry::Group;
            default:
                Q_UNREACHABLE();
        }
        return {};
    }

    // Returns the declaration of the item that a layout or insertion element refers to. The element
    // only carries the id and a condition, and its tag must agree with the declared type.
    ActionItemInfoMessage &findItemInfo(const QMXmlAdaptorElement *e, const QString &upperCatalog,
                                        const char *field) {
        auto id = resolve(e->properties.value(QStringLiteral("id")));
        if (id.isEmpty()) {
            error("%s: %s element \"%s\" doesn't have an \"id\" field\n", qPrintable(q.fileName),
                  field, qPrintable(e->name));
            std::exit(1);
        }

        for (auto it = e->properties.begin(); it != e->properties.end(); ++it) {
            const auto &key = it.key();
            if (key.namespaceUri.isEmpty() &&
                (key.name == QStringLiteral("id") || key.name == QStringLiteral("if"))) {
                continue;
            }
            error("%s: %s element \"%s\" has the attribute \"%s\", which belongs to the item "
                  "declaration\n",
                  qPrintable(q.fileName), field, qPrintable(id), qPrintable(key.name));
            std::exit(1);
        }

        auto it = itemInfoMap.find(id);
        if (it == itemInfoMap.end()) {
            if (skippedIds.contains(id)) {
                error("%s: %s element \"%s\" refers to an item whose declaration is skipped by "
                      "its \"if\" attribute, which the reference needs as well\n",
                      qPrintable(q.fileName), field, qPrintable(id));
            } else {
                error("%s: %s element \"%s\" refers to an undeclared item\n",
                      qPrintable(q.fileName), field, qPrintable(id));
            }
            std::exit(1);
        }
        auto &info = it->second;

        // The action tag requires an action, and the menu and group tags give the item that form,
        // which an action cannot take. The item tag accepts any declared type.
        const auto &tag = e->name;
        if (!e->namespaceUri.isEmpty() ||
            (tag != QStringLiteral("action") && tag != QStringLiteral("menu") &&
             tag != QStringLiteral("group") && tag != QStringLiteral("item"))) {
            error("%s: %s element \"%s\" has an unknown tag \"%s\"\n", qPrintable(q.fileName),
                  field, qPrintable(id), qPrintable(tag));
            std::exit(1);
        }
        switch (info.type) {
            case QAK::ActionItemInfo::Phony: {
                error("%s: %s element \"%s\" shouldn't have a phony type\n", qPrintable(q.fileName),
                      field, qPrintable(id));
                std::exit(1);
            }
            case QAK::ActionItemInfo::Action: {
                if (tag == QStringLiteral("menu") || tag == QStringLiteral("group")) {
                    error("%s: %s element \"%s\" refers to an action, which cannot take the form "
                          "of a %s\n",
                          qPrintable(q.fileName), field, qPrintable(id), qPrintable(tag));
                    std::exit(1);
                }
                break;
            }
            case QAK::ActionItemInfo::Group:
            case QAK::ActionItemInfo::Menu: {
                if (tag == QStringLiteral("action")) {
                    error("%s: %s element \"%s\" refers to a %s, which is not an action\n",
                          qPrintable(q.fileName), field, qPrintable(id), qPrintable(info.tag));
                    std::exit(1);
                }
                break;
            }
            default:
                Q_UNREACHABLE();
                break;
        }

        if (info.catalog.isEmpty()) {
            // The item doesn't have a specified category, use the current one
            info.catalog = upperCatalog;
        }
        return info;
    }

    ActionLayoutEntryMessage
        parseLayoutRecursively(const QMXmlAdaptorElement *e, const QString &upperCatalog,
                               stdc::linked_map<QString, int /*NOT USED*/> &path) {
        const auto &checkChildren = [this, e](const char *typeName) {
            if (!e->children.isEmpty()) {
                error("%s: layout element of %s type shouldn't have children\n",
                      qPrintable(q.fileName), typeName);
                std::exit(1);
            }
        };

        ActionLayoutEntryMessage entry;
        if (e->name == QStringLiteral("separator") && e->namespaceUri.isEmpty()) {
            checkChildren("separator");
            entry.type = QAK::ActionLayoutEntry::Separator;
            return entry;
        } else if (e->name == QStringLiteral("stretch") && e->namespaceUri.isEmpty()) {
            checkChildren("stretch");
            entry.type = QAK::ActionLayoutEntry::Stretch;
            return entry;
        }

        auto &info = findItemInfo(e, upperCatalog, "layout");
        QString id = info.id;

        // Recursive path chain detected?
        if (path.contains(id)) {
            error("%s: recursive chain in layout: %s\n", qPrintable(q.fileName),
                  qPrintable((QStringList(path.keys_qlist()) << id).join(", ")));
            std::exit(1);
        }
        entry.id = id;
        entry.type = entryType(info, e->name);
        if (entry.type == QAK::ActionLayoutEntry::Action) {
            checkChildren(qPrintable(QString(R"("%1")").arg(id)));
            return entry;
        }

        if (!e->children.isEmpty()) {
            if (!info.children.isEmpty()) {
                error("%s: layout element \"%s\" has been declared more than once\n",
                      qPrintable(q.fileName), qPrintable(id));
                std::exit(1);
            }

            path.append(id, {});

            QVector<ActionLayoutEntryMessage> children;
            QSet<QString> childIds;
            for (const auto &child : e->children) {
                if (shouldSkipElement(*child)) {
                    continue;
                }
                auto childEntry = parseLayoutRecursively(child.data(), id, path);
                if (!childEntry.id.isEmpty()) {
                    if (childIds.contains(childEntry.id)) {
                        error("%s: layout element \"%s\" contains \"%s\" more than once\n",
                              qPrintable(q.fileName), qPrintable(id), qPrintable(childEntry.id));
                        std::exit(1);
                    }
                    childIds.insert(childEntry.id);
                }
                children.append(std::move(childEntry));
            }
            path.erase(std::prev(path.end()));

            info.children = std::move(children);
        }
        return entry;
    }

    ActionInsertionMessage parseInsertion(const QMXmlAdaptorElement &root) {
        if (const auto &rootName = root.name; rootName != QStringLiteral("insertion") || !root.namespaceUri.isEmpty()) {
            error("%s: unknown insertion element tag \"%s\"\n", qPrintable(q.fileName),
                  qPrintable(rootName));
            std::exit(1);
        }

        auto target = resolve(root.properties.value(QStringLiteral("target")));
        if (target.isEmpty()) {
            error("%s: insertion doesn't have a target\n", qPrintable(q.fileName));
            std::exit(1);
        }

        auto anchorToken = root.properties.value(QStringLiteral("anchor"));
        QAK::ActionInsertion::Anchor anchor;
        bool needRelative = false;
        if (anchorToken.isEmpty() || anchorToken == QStringLiteral("last") ||
            anchorToken == QStringLiteral("back")) {
            // "last" is the documented default
            anchor = QAK::ActionInsertion::Last;
        } else if (anchorToken == QStringLiteral("first") ||
                   anchorToken == QStringLiteral("front")) {
            anchor = QAK::ActionInsertion::First;
        } else if (anchorToken == QStringLiteral("before")) {
            anchor = QAK::ActionInsertion::Before;
            needRelative = true;
        } else if (anchorToken == QStringLiteral("after")) {
            anchor = QAK::ActionInsertion::After;
            needRelative = true;
        } else {
            error("%s: unknown insertion anchor \"%s\"\n", qPrintable(q.fileName),
                  qPrintable(anchorToken));
            std::exit(1);
        }

        auto relative = resolve(root.properties.value(QStringLiteral("relativeTo")));
        if (needRelative && relative.isEmpty()) {
            error("%s: insertion with anchor \"%s\" must have a relative sibling\n",
                  qPrintable(q.fileName), qPrintable(anchorToken));
            std::exit(1);
        }
        // A relative sibling has no effect at either end, which suggests a mistaken anchor
        if (!needRelative && root.properties.contains(QStringLiteral("relativeTo"))) {
            error("%s: insertion with anchor \"%s\" shouldn't have a relative sibling\n",
                  qPrintable(q.fileName), anchorToken.isEmpty() ? "last" : qPrintable(anchorToken));
            std::exit(1);
        }

        ActionInsertionMessage insertion;
        insertion.anchor = anchor;
        insertion.target = target;
        insertion.relativeTo = relative;
        insertion.priority = QAK::ActionInsertionData::defaultPriority;
        if (root.properties.contains(QStringLiteral("priority"))) {
            const auto priority = resolve(root.properties.value(QStringLiteral("priority")));
            bool ok;
            insertion.priority = priority.toInt(&ok);
            if (!ok) {
                error("%s: insertion has an invalid priority \"%s\"\n", qPrintable(q.fileName),
                      qPrintable(priority));
                std::exit(1);
            }
        }

        QSet<QString> itemIds;
        for (const auto &item : root.children) {
            auto &e = *item;
            if (shouldSkipElement(e)) {
                continue;
            }
            ActionLayoutEntryMessage entry;
            if (e.name == QStringLiteral("separator") && e.namespaceUri.isEmpty()) {
                entry.type = QAK::ActionLayoutEntry::Separator;
            } else if (e.name == QStringLiteral("stretch") && e.namespaceUri.isEmpty()) {
                entry.type = QAK::ActionLayoutEntry::Stretch;
            } else {
                auto &info = findItemInfo(&e, {}, "insertion");
                auto id = info.id;
                if (!e.children.isEmpty()) {
                    error("%s: insertion element \"%s\" shouldn't have children\n",
                          qPrintable(q.fileName), qPrintable(id));
                    std::exit(1);
                }
                if (itemIds.contains(id)) {
                    error("%s: insertion into \"%s\" contains \"%s\" more than once\n",
                          qPrintable(q.fileName), qPrintable(target), qPrintable(id));
                    std::exit(1);
                }
                itemIds.insert(id);
                entry.id = id;
                entry.type = entryType(info, e.name);
            }
            insertion.items.append(entry);
        }
        return insertion;
    }

    void parse(const QByteArray &data) {
        QMXmlAdaptor xml;

        // Read file
        if (!xml.loadData(data)) {
            error("%s: invalid format\n", qPrintable(q.fileName));
            std::exit(1);
        }

        // Check root name and namespace
        const auto &root = xml.root;
        if (const auto &rootName = root.name; rootName != QStringLiteral("actionExtension") || !root.namespaceUri.isEmpty()) {
            error("%s: unknown root element tag \"%s\"\n", qPrintable(q.fileName),
                  qPrintable(rootName));
            std::exit(1);
        }

        QList<QMXmlAdaptorElement *> objElements;
        QList<QMXmlAdaptorElement *> layoutElements;
        QList<QMXmlAdaptorElement *> insertionElements;

        // Collect elements and attributes
        QString version;
        QString id;
        const QMXmlAdaptorElement *configElement = nullptr;
        for (const auto &item : std::as_const(root.children)) {
            if (item->name == QStringLiteral("items") && item->namespaceUri.isEmpty()) {
                for (const auto &subItem : std::as_const(item->children)) {
                    objElements.append(subItem.data());
                }
                continue;
            }
            if (item->name == QStringLiteral("layouts") && item->namespaceUri.isEmpty()) {
                for (const auto &subItem : std::as_const(item->children)) {
                    layoutElements.append(subItem.data());
                }
                continue;
            }
            if (item->name == QStringLiteral("insertions") && item->namespaceUri.isEmpty()) {
                for (const auto &subItem : std::as_const(item->children)) {
                    insertionElements.append(subItem.data());
                }
                continue;
            }
            if (item->name == QStringLiteral("id") && item->namespaceUri.isEmpty()) {
                id = item->value;
                continue;
            }
            if (item->name == QStringLiteral("version") && item->namespaceUri.isEmpty()) {
                version = item->value;
                continue;
            }
            if (item->name == QStringLiteral("configuration") && item->namespaceUri.isEmpty()) {
                if (configElement) {
                    error("%s: duplicated configuration elements\n", qPrintable(q.fileName));
                    std::exit(1);
                }
                configElement = item.data();
                continue;
            }
        }

        if (version.isEmpty()) {
            error("%s: extension version is not specified\n", qPrintable(q.fileName));
            std::exit(1);
        }
        // Parsing stops at the first character that is not part of a version number, such as the a
        // of 1.0a, and the whole string must be parsed
        qsizetype suffixIndex = 0;
        const auto versionNumber = QVersionNumber::fromString(version, &suffixIndex);
        if (suffixIndex != version.size()) {
            error("%s: extension version \"%s\" is not a valid version number\n",
                  qPrintable(q.fileName), qPrintable(version));
            std::exit(1);
        }
        if (parserVersion() < versionNumber) {
            error("%s: extension version \"%s\" is not supported\n", qPrintable(q.fileName),
                  qPrintable(version));
            std::exit(1);
        }

        if (id.isEmpty()) {
            error("%s: extension id is not specified\n", qPrintable(q.fileName));
            std::exit(1);
        }

        // Build result
        result.extension.version = version;
        result.extension.id = id;

        // Parse configuration
        const auto isPlatform = [this](const char *platform) {
            return q.platform == QLatin1String(platform) ? QStringLiteral("true")
                                                         : QStringLiteral("false");
        };
        const QHash<QString, QString> reservedVars = {
            {QStringLiteral("_ID_"),           id                              },
            {QStringLiteral("_VERSION_"),      version                         },
            {QStringLiteral("_FILENAME_"),     QFileInfo(q.fileName).fileName()},
            {QStringLiteral("_FILEBASENAME_"), QFileInfo(q.fileName).baseName()},
            {QStringLiteral("_OS_WINDOWS_"),   isPlatform("windows")           },
            {QStringLiteral("_OS_MACOS_"),     isPlatform("macos")             },
            {QStringLiteral("_OS_LINUX_"),     isPlatform("linux")             },
        };
        q.variables.insert(reservedVars);
        if (configElement) {
            parseConfiguration(*configElement, reservedVars);
        }

        // Parse items
        for (const auto &item : std::as_const(objElements)) {
            if (shouldSkipElement(*item)) {
                skippedIds.insert(
                    parseItemId(resolve(item->properties.value(QStringLiteral("id")))));
                // The strings of the declaration are extracted as well, because the translation
                // files also serve the builds in which the declaration is not skipped.
                result.skippedItems.append(parseItem(*item));
                continue;
            }
            auto entity = parseItem(*item);
            if (itemInfoMap.contains(entity.id)) {
                error("%s: duplicated item id %s\n", qPrintable(q.fileName), qPrintable(entity.id));
                std::exit(1);
            }
            std::ignore = itemInfoMap.append(entity.id, entity);
        }

        // Check the catalogs, which must be declared in this extension. A node of another extension
        // is declared again as a phony, which supplies its text if that extension is absent. The
        // catalogs written on the items are the only ones before the layouts are parsed.
        const auto checkCatalog = [this](const QString &catalog, const QString &user) {
            auto it = itemInfoMap.find(catalog);
            if (it == itemInfoMap.end()) {
                error("%s: %s has the undeclared catalog \"%s\"\n", qPrintable(q.fileName),
                      qPrintable(user), qPrintable(catalog));
                std::exit(1);
            }
            if (it->second.type == QAK::ActionItemInfo::Action) {
                error("%s: %s has the catalog \"%s\", which is an action\n", qPrintable(q.fileName),
                      qPrintable(user), qPrintable(catalog));
                std::exit(1);
            }
        };
        if (!defaultCatalog.isEmpty()) {
            checkCatalog(defaultCatalog, QStringLiteral("the configuration"));
        }
        for (const auto &pair : itemInfoMap) {
            const auto &info = pair.second;
            if (!info.catalog.isEmpty()) {
                checkCatalog(info.catalog, QStringLiteral("item \"%1\"").arg(info.id));
            }
        }

        // Parse layouts
        for (const auto &item : std::as_const(layoutElements)) {
            if (shouldSkipElement(*item)) {
                continue;
            }
            stdc::linked_map<QString, int /*NOT USED*/> path;
            std::ignore = parseLayoutRecursively(item, {}, path);
        }

        // Parse insertions
        for (const auto &item : std::as_const(insertionElements)) {
            if (shouldSkipElement(*item)) {
                continue;
            }
            result.extension.insertions.append(parseInsertion(*item));
        }

        // An item without a catalog belongs to the default catalog, except a phony and a top-level
        // item, which are roots, and the default catalog itself
        for (auto &pair : itemInfoMap) {
            auto &info = pair.second;
            if (info.type != QAK::ActionItemInfo::Phony && !info.topLevel &&
                info.catalog.isEmpty() && info.id != defaultCatalog) {
                info.catalog = defaultCatalog;
            }
        }

        // A catalog attribute can close a cycle, with other catalog attributes or with the
        // catalogs taken from the layouts. Every catalog is declared, as checked above.
        for (const auto &pair : itemInfoMap) {
            QStringList chain{pair.first};
            QString current = pair.second.catalog;
            while (!current.isEmpty()) {
                if (const auto index = chain.indexOf(current); index >= 0) {
                    chain.append(current);
                    error("%s: cycle of catalogs: %s\n", qPrintable(q.fileName),
                          qPrintable(chain.mid(index).join(QStringLiteral(" -> "))));
                    std::exit(1);
                }
                chain.append(current);
                current = itemInfoMap.find(current)->second.catalog;
            }
        }

        for (const auto &pair : itemInfoMap) {
            result.extension.items.append(pair.second);
        }
    }
};

ParseResult Parser::parse(const QByteArray &data) {
    ParserPrivate d(*this);
    d.parse(data);
    return d.result;
}
