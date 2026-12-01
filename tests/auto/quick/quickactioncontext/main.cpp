#include <QCoreApplication>
#include <QEvent>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QtTest>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionregistry.h>

#include "actions.qak.h"

// Translates every string to its context and source text joined by a vertical bar, which shows the
// context in which a string was looked up.
class ContextTranslator : public QTranslator {
public:
    QString translate(const char *context, const char *sourceText, const char *disambiguation,
                      int n) const override {
        Q_UNUSED(disambiguation);
        Q_UNUSED(n);
        return QString::fromUtf8(context) + QLatin1Char('|') + QString::fromUtf8(sourceText);
    }

    bool isEmpty() const override {
        return false;
    }
};

class Test : public QObject {
    Q_OBJECT
public:
    explicit Test(QObject *parent = nullptr) : QObject(parent) {
    }

private:
    QQmlEngine *engine = nullptr;
    QAK::ActionRegistry *registry = nullptr;
    QAK::ActionContext *context = nullptr;
    QObject *root = nullptr;

    // Returns the object at the index among those that the instantiator of main.qml created.
    QObject *objectAt(int index) const {
        const auto instantiator = root->property("instantiator").value<QObject *>();
        QObject *object = nullptr;
        QMetaObject::invokeMethod(instantiator, "objectAt", Q_RETURN_ARG(QObject *, object),
                                  Q_ARG(int, index));
        return object;
    }

    // Returns the texts of the objects that the instantiator created, with separators shown as a
    // bar and menus as their titles.
    QStringList contents() const {
        const auto instantiator = root->property("instantiator").value<QObject *>();
        const int count = instantiator->property("count").toInt();
        QStringList result;
        for (int i = 0; i < count; ++i) {
            const auto object = objectAt(i);
            if (object->inherits("QQuickMenuSeparator")) {
                result.append(QStringLiteral("|"));
            } else if (object->inherits("QQuickMenu")) {
                result.append(object->property("title").toString());
            } else {
                result.append(object->property("text").toString());
            }
        }
        return result;
    }

private Q_SLOTS:
    void init() {
        engine = new QQmlEngine;
        engine->addImportPath(QStringLiteral(QAK_TEST_QML_IMPORT_PATH));

        registry = new QAK::ActionRegistry;
        registry->setExtensions({testActions()});
        context = new QAK::ActionContext(registry, nullptr);

        QQmlComponent component(engine, QUrl::fromLocalFile(QFINDTESTDATA("main.qml")));
        root = component.createWithInitialProperties({
            {QStringLiteral("context"), QVariant::fromValue(context)}
        });
        QVERIFY2(root, qPrintable(component.errorString()));
    }

    void cleanup() {
        delete root;
        root = nullptr;
        delete context;
        context = nullptr;
        delete registry;
        registry = nullptr;
        delete engine;
        engine = nullptr;
    }

    void testLayout() {
        registry->updateContext(QAK::AE_Layouts);

        // The group adds a separator on each side. The leading one is removed at the beginning of
        // the menu, and the trailing one merges with the explicit separator.
        QCOMPARE(contents(), QStringList({"&Open File", "Save File", "|", "Recent Files", "Exit"}));
    }

    void testDescriptionIsAttached() {
        registry->updateContext(QAK::AE_Layouts);

        const auto openFile = objectAt(0);
        QVERIFY(openFile);
        QCOMPARE(root->property("actionDescription").toString(), QStringLiteral("Open a file"));
    }

    // The tool tip is the full text, stripped as QAction strips it, as in the Widgets backend.
    void testToolTipIsAttached() {
        registry->updateContext(QAK::AE_Layouts);

        const auto openFile = objectAt(0);
        QVERIFY(openFile);
        QCOMPARE(root->property("actionToolTip").toString(), QStringLiteral("Open File"));
    }

    void testTranslatedTexts() {
        ContextTranslator translator;
        QCoreApplication::installTranslator(&translator);
        const auto guard = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });

        registry->updateContext(QAK::AE_Layouts);
        const auto texts = contents();
        QCOMPARE(texts.value(0), QStringLiteral("QActionKit::ActionText|&Open File"));
        QCOMPARE(texts.value(3), QStringLiteral("QActionKit::ActionText|Recent Files"));
    }

    void testTextsAreUpdated() {
        registry->updateContext(QAK::AE_Layouts);

        ContextTranslator translator;
        QCoreApplication::installTranslator(&translator);
        const auto guard = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });

        // Both the actions and the menus that were already created are updated
        registry->updateContext(QAK::AE_Texts);
        const auto texts = contents();
        QCOMPARE(texts.value(0), QStringLiteral("QActionKit::ActionText|&Open File"));
        QCOMPARE(texts.value(3), QStringLiteral("QActionKit::ActionText|Recent Files"));
    }

    void testKeymapOverrideIsApplied() {
        registry->updateContext(QAK::AE_Layouts);
        const auto openFile = objectAt(0);
        QVERIFY(openFile);
        const QKeySequence original(QStringLiteral("Ctrl+O"));
        QCOMPARE(root->property("actionShortcut").toString(), original.toString());
        QCOMPARE(root->property("displayedShortcut").toString(), original.toString());
        QCOMPARE(root->property("menuShortcutText").toString(), original.toString(QKeySequence::NativeText));

        const QKeySequence replacement(QStringLiteral("Ctrl+Shift+O"));
        registry->setShortcuts(QStringLiteral("test.openFile"), QList<QKeySequence>{replacement});
        registry->updateContext(QAK::AE_Keymap);
        QCOMPARE(root->property("actionShortcut").toString(), replacement.toString());
        QCOMPARE(root->property("displayedShortcut").toString(), replacement.toString());
        QCOMPARE(root->property("menuShortcutText").toString(), replacement.toString(QKeySequence::NativeText));

        registry->setShortcuts(QStringLiteral("test.openFile"), QList<QKeySequence>{});
        registry->updateContext(QAK::AE_Keymap);
        QVERIFY(root->property("displayedShortcut").toString().isEmpty());
        QVERIFY(root->property("menuShortcutText").toString().isEmpty());
    }

    void testShortcutTriggersThroughCore() {
        QQuickWindow window;
        window.resize(160, 100);
        auto *item = qobject_cast<QQuickItem *>(root);
        QVERIFY(item);
        item->setParentItem(window.contentItem());
        context->setShortcutHost(&window);
        window.show();
        window.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&window));

        auto *action = context->action(QStringLiteral("test.openFile"));
        QSignalSpy activated(action, &QAK::RuntimeAction::triggered);
        QTest::keyClick(&window, Qt::Key_O, Qt::ControlModifier);
        QCOMPARE(activated.size(), 1);
        QVERIFY(root->property("triggeredFromShortcut").toBool());
        const auto trigger = root->property("lastTrigger").value<QAK::TriggerContext>();
        QCOMPARE(trigger.origin(), QAK::TriggerContext::Origin::Shortcut);
        QCOMPARE(trigger.source(), nullptr);
        QCOMPARE(trigger.shortcut(), QKeySequence(QStringLiteral("Ctrl+O")));
    }

    void testMenuStartsClosingBeforeActionDispatch_data() {
        QTest::addColumn<bool>("disableAction");
        QTest::newRow("enabled") << false;
        QTest::newRow("disabled-before-dispatch") << true;
    }

    void testMenuStartsClosingBeforeActionDispatch() {
        QFETCH(bool, disableAction);
        QQuickWindow window;
        window.resize(320, 240);
        auto *item = qobject_cast<QQuickItem *>(root);
        QVERIFY(item);
        item->setSize(window.size());
        item->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        auto *menu = root->property("commandMenu").value<QObject *>();
        auto *menuItem = root->property("openMenuItem").value<QObject *>();
        QVERIFY(menu);
        QVERIFY(menuItem);
        QVERIFY(QMetaObject::invokeMethod(menu, "open"));
        QVERIFY(menu->property("visible").toBool());

        auto *action = context->action(QStringLiteral("test.openFile"));
        QVERIFY(action);
        QSignalSpy hiding(menu, SIGNAL(aboutToHide()));
        QSignalSpy activated(action, &QAK::RuntimeAction::triggered);
        QVERIFY(QMetaObject::invokeMethod(menuItem, "click"));
        QCOMPARE(hiding.size(), 1);
        QCOMPARE(activated.size(), 0);

        if (disableAction) {
            action->setEnabled(false);
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(activated.size(), disableAction ? 0 : 1);
    }

    void testToolButtonDispatchesSynchronously() {
        auto *button = root->property("openButton").value<QObject *>();
        auto *action = context->action(QStringLiteral("test.openFile"));
        QVERIFY(button);
        QVERIFY(action);
        QSignalSpy activated(action, &QAK::RuntimeAction::triggered);
        QVERIFY(QMetaObject::invokeMethod(button, "click"));
        QCOMPARE(activated.size(), 1);
        const auto trigger = activated.first().first().value<QAK::TriggerContext>();
        QCOMPARE(trigger.source(), button);
    }

    void testRuntimeChangeKeepsActionInstance() {
        auto *command = context->action(QStringLiteral("test.openFile"));
        QVERIFY(command);
        auto *open = objectAt(0);
        command->setTextOverride(QStringLiteral("Open Project"));
        command->setEnabled(false);
        QCOMPARE(objectAt(0), open);
        QCOMPARE(open->property("text").toString(), QStringLiteral("Open Project"));
        QVERIFY(!open->property("enabled").toBool());
    }

    void testDynamicMenuAndQuickUrl() {
        QCOMPARE(root->property("recentCount").toInt(), 1);
        auto *recent = context->menu(QStringLiteral("test.recent"));
        QVERIFY(recent);
        QAK::RuntimeAction command;
        command.setTextOverride(QStringLiteral("Another Project"));
        QVERIFY(recent->insertAction(1, QStringLiteral("another"), &command));
        QCOMPARE(root->property("recentCount").toInt(), 2);
        QVERIFY(recent->removeEntry(QStringLiteral("another")));
        QCOMPARE(root->property("recentCount").toInt(), 1);

        auto *open = context->action(QStringLiteral("test.openFile"));
        QAK::ActionIcon icon(QUrl(QStringLiteral("qrc:/unchecked.svg")));
        icon.addUrl(QUrl(QStringLiteral("qrc:/checked.svg")), {}, true, true);
        icon.setTint(QColor(Qt::green));
        open->setIconOverride(icon);
        QCOMPARE(root->property("actionIconSource").toUrl(), QUrl(QStringLiteral("qrc:/unchecked.svg")));
        QCOMPARE(root->property("actionIconColor").value<QColor>(), QColor(Qt::green));
        open->setCheckable(true);
        open->setChecked(true);
        QCOMPARE(root->property("actionIconSource").toUrl(), QUrl(QStringLiteral("qrc:/checked.svg")));
    }

    void testQuickComponentPassesThrough() {
        auto *object = objectAt(4);
        QVERIFY(object);
        QCOMPARE(object->property("marker").toInt(), 42);
        QCOMPARE(object->property("text").toString(), QStringLiteral("Exit"));
    }
};

QTEST_MAIN(Test)

#include "main.moc"
