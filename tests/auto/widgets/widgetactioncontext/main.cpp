#include <QtTest/QtTest>

#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QStyleOption>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QWidgetAction>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionextension.h>
#include <QAKCore/actionregistry.h>
#include <QAKWidgets/widgetactionbinder.h>

#include "actions.qak.h"

class Test : public QObject {
    Q_OBJECT
public:
    explicit Test(QObject *parent = nullptr) : QObject(parent) {
    }

private:
    QAK::ActionRegistry *registry = nullptr;
    QAK::ActionContext *context = nullptr;
    QMenuBar *menuBar = nullptr;
    QToolBar *toolBar = nullptr;

    // Returns the texts of the actions of the widget, with separators shown as a bar and widget
    // actions as an ellipsis.
    static QStringList contents(const QWidget *widget) {
        QStringList result;
        const auto actions = widget->actions();
        for (const auto &action : actions) {
            if (action->isSeparator()) {
                result.append(QStringLiteral("|"));
            } else if (qobject_cast<QWidgetAction *>(action)) {
                result.append(QStringLiteral("..."));
            } else {
                result.append(action->text());
            }
        }
        return result;
    }

    QMenu *subMenu(const QString &title) const {
        for (auto *action : menuBar->actions()) {
            if (action->text() == title) {
                return action->menu();
            }
        }
        return nullptr;
    }

    static QAction *findAction(QMenu *menu, const QString &text) {
        for (auto *action : menu->actions()) {
            if (action->text() == text) {
                return action;
            }
        }
        return nullptr;
    }

private Q_SLOTS:
    void init() {
        registry = new QAK::ActionRegistry;
        registry->setExtensions({testActions()});

        context = new QAK::ActionContext(registry, nullptr);
        for (const auto &id : registry->actionIds()) {
            if (registry->actionInfo(id)->isCommand()) {
                auto *action = new QAK::RuntimeAction(context);
                action->setActionId(id);
                QVERIFY(context->registerAction(action));
            }
        }

        menuBar = new QMenuBar;
        toolBar = new QToolBar;
        (new QAK::WidgetActionBinder(menuBar))->bind(menuBar, context->layoutModel(QStringLiteral("test.mainMenu")));
        (new QAK::WidgetActionBinder(toolBar))->bind(toolBar, context->layoutModel(QStringLiteral("test.mainToolBar")));
    }

    void cleanup() {
        delete menuBar;
        menuBar = nullptr;
        delete toolBar;
        toolBar = nullptr;
        delete context;
        context = nullptr;
        delete registry;
        registry = nullptr;
    }

    void testMenuBar() {
        QCOMPARE(contents(menuBar), QStringList({"File", "Help"}));
    }

    void testSubMenusAreCreated() {
        QVERIFY(subMenu(QStringLiteral("File")));
        QVERIFY(subMenu(QStringLiteral("Help")));
        QCOMPARE(menuBar->actions().at(0)->menu(), subMenu(QStringLiteral("File")));
    }

    void testGroupSeparatorsAreCollapsed() {
        // The group adds a separator on each side. The leading one is removed at the beginning of
        // the menu, and the trailing one merges with the explicit separator.
        QCOMPARE(contents(subMenu(QStringLiteral("File"))),
                 QStringList({"Open File", "Save File", "|", "Exit"}));
    }

    void testInsertionWithoutAnchorAppends() {
        QCOMPARE(contents(subMenu(QStringLiteral("Help"))),
                 QStringList({"About", "&Envelopes", "Check Update"}));
    }

    // The menu shows the short text of an action, and the text remains for a command palette.
    void testShortTextInMenus() {
        QCOMPARE(findAction(subMenu(QStringLiteral("Help")), QStringLiteral("Check Update"))->text(),
                 QStringLiteral("Check Update"));
        QCOMPARE(registry->actionInfo(QStringLiteral("test.checkUpdate"))->text().source,
                 QStringLiteral("Check for Updates"));
    }

    // An action with a short text has its full text as its tool tip, stripped as QAction strips
    // the text of an action without a tool tip.
    void testShortTextUsesFullTextAsToolTip() {
        auto action = findAction(subMenu(QStringLiteral("Help")), QStringLiteral("Check Update"));
        QVERIFY(action);
        QCOMPARE(action->toolTip(), QStringLiteral("Check for Updates"));

        action = findAction(subMenu(QStringLiteral("Help")), QStringLiteral("&Envelopes"));
        QVERIFY(action);
        QCOMPARE(action->toolTip(), QStringLiteral("Reset Envelopes"));
    }

    void testToolBarStretch() {
        QCOMPARE(contents(toolBar), QStringList({"Open File", "...", "About"}));
    }

    void testToolTipFromDescription() {
        auto action = findAction(subMenu(QStringLiteral("File")), QStringLiteral("Exit"));
        QVERIFY(action);
        QCOMPARE(action->toolTip(), QStringLiteral("Exit the application"));
    }

    void testMenuRoleDefaultsAndRuntimeOverride() {
        auto *open = findAction(subMenu(QStringLiteral("File")), QStringLiteral("Open File"));
        auto *about = findAction(subMenu(QStringLiteral("Help")), QStringLiteral("About"));
        QVERIFY(open);
        QVERIFY(about);
        QCOMPARE(open->menuRole(), QAction::TextHeuristicRole);
        QCOMPARE(about->menuRole(), QAction::AboutQtRole);

        auto *runtimeAbout = context->action(QStringLiteral("test.about"));
        runtimeAbout->setMenuRoleOverride(QAction::NoRole);
        QCOMPARE(about->menuRole(), QAction::NoRole);
        runtimeAbout->resetMenuRoleOverride();
        QCOMPARE(about->menuRole(), QAction::AboutQtRole);
    }

    void testShortcutsFromManifest() {
        class ContextMenu : public QMenu {
        public:
            using QMenu::initStyleOption;
        };
        ContextMenu menu;
        QAK::WidgetActionBinder binder;
        binder.bind(&menu, context->layoutModel(QStringLiteral("test.file")));
        auto *action = findAction(&menu, QStringLiteral("Open File"));
        QVERIFY(action);
        const QKeySequence shortcut(QStringLiteral("Ctrl+O"));
        QCOMPARE(action->shortcut(), shortcut);

        QStyleOptionMenuItem option;
        action->setShortcutVisibleInContextMenu(false);
        menu.initStyleOption(&option, action);
        QCOMPARE(option.text, QStringLiteral("Open File"));
        action->setShortcutVisibleInContextMenu(true);
        menu.initStyleOption(&option, action);
        QCOMPARE(option.text, QStringLiteral("Open File\t") + shortcut.toString(QKeySequence::NativeText));
    }

    void testKeymapOverrideIsApplied() {
        const QList<QKeySequence> shortcuts{QKeySequence(QStringLiteral("Ctrl+Shift+O")), QKeySequence(QStringLiteral("Ctrl+Alt+O"))};
        registry->setShortcuts(QStringLiteral("test.openFile"), shortcuts);
        registry->updateContext(QAK::AE_Keymap);

        auto action = findAction(subMenu(QStringLiteral("File")), QStringLiteral("Open File"));
        QVERIFY(action);
        QCOMPARE(action->shortcuts(), shortcuts);
    }

    void testShortcutTriggersThroughCore() {
        auto *proxy = findAction(subMenu(QStringLiteral("File")), QStringLiteral("Open File"));
        QVERIFY(proxy);
        const QKeySequence alternate(QStringLiteral("Ctrl+Shift+O"));
        registry->setShortcuts(QStringLiteral("test.openFile"),
                               QList<QKeySequence>{QKeySequence(QStringLiteral("Ctrl+O")), alternate});
        registry->updateContext(QAK::AE_Keymap);
        QWidget window;
        window.addAction(proxy);
        context->setShortcutHost(&window);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));

        auto *runtime = context->action(QStringLiteral("test.openFile"));
        QSignalSpy activated(runtime, &QAK::RuntimeAction::triggered);
        QSignalSpy proxyActivated(proxy, &QAction::triggered);
        QTest::keyClick(&window, Qt::Key_O, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(activated.size(), 1);
        QCOMPARE(proxyActivated.size(), 0);
        const auto trigger = activated.first().first().value<QAK::TriggerContext>();
        QCOMPARE(trigger.origin(), QAK::TriggerContext::Origin::Shortcut);
        QCOMPARE(trigger.source(), nullptr);
        QCOMPARE(trigger.shortcut(), alternate);
    }

    void testProxyTriggersTheRegisteredAction() {
        auto *runtime = context->action(QStringLiteral("test.saveFile"));
        QSignalSpy spy(runtime, &QAK::RuntimeAction::triggered);
        auto *action = findAction(subMenu(QStringLiteral("File")), QStringLiteral("Save File"));
        QVERIFY(action);
        action->trigger();

        QCOMPARE(spy.count(), 1);
        const auto trigger = spy.first().first().value<QAK::TriggerContext>();
        QCOMPARE(trigger.origin(), QAK::TriggerContext::Origin::Application);
        QCOMPARE(trigger.source(), static_cast<QObject *>(action));
        QVERIFY(trigger.shortcut().isEmpty());
    }

    void testRebuildDoesNotDuplicate() {
        const auto menuBarBefore = contents(menuBar);
        const auto fileBefore = contents(subMenu(QStringLiteral("File")));
        const auto toolBarBefore = contents(toolBar);

        registry->updateContext(QAK::AE_Layouts);
        registry->updateContext(QAK::AE_Layouts);

        QCOMPARE(contents(menuBar), menuBarBefore);
        QCOMPARE(contents(subMenu(QStringLiteral("File"))), fileBefore);
        QCOMPARE(contents(toolBar), toolBarBefore);
    }

    // Returns the change that removes the help menu from the menu bar
    static QAK::ActionLayoutChange removeHelpMenu() {
        QAK::ActionLayoutChange change;
        change.kind = QAK::ActionLayoutChange::Remove;
        change.container = QStringLiteral("test.mainMenu");
        change.entry =
            QAK::ActionLayoutEntry(QStringLiteral("test.help"), QAK::ActionLayoutEntry::Menu);
        return change;
    }

    void testLayoutChangeIsReflected() {
        registry->addLayoutChange(removeHelpMenu());
        registry->updateContext(QAK::AE_Layouts);

        QCOMPARE(contents(menuBar), QStringList({"File"}));
        QVERIFY(!subMenu(QStringLiteral("Help")));

        // Without changes, the default layouts are restored
        registry->setLayoutChanges({});
        registry->updateContext(QAK::AE_Layouts);
        QCOMPARE(contents(menuBar), QStringList({"File", "Help"}));
    }

    void testLayoutChangesSurviveJsonRoundTrip() {
        const auto restored =
            QAK::ActionLayoutChange::fromJsonObject(removeHelpMenu().toJsonObject());
        QVERIFY(restored);
        registry->setLayoutChanges({*restored});
        registry->updateContext(QAK::AE_Layouts);

        QCOMPARE(contents(menuBar), QStringList({"File"}));
    }

    void testDynamicMenuMovesExistingActions() {
        using Entry = QAK::RuntimeMenu::Entry;
        QAK::RuntimeMenu recent;
        recent.setActionId(QStringLiteral("test.recent"));
        QAK::RuntimeAction first;
        first.setTextOverride(QStringLiteral("First"));
        QAK::RuntimeAction second;
        second.setTextOverride(QStringLiteral("Second"));
        const auto one = Entry::action(QStringLiteral("one"), &first);
        const auto two = Entry::action(QStringLiteral("two"), &second);
        QVERIFY(recent.setEntries({one, two}));
        QVERIFY(context->registerMenu(&recent));

        auto *menu = subMenu(QStringLiteral("File"))->actions().last()->menu();
        QVERIFY(menu);
        auto *firstProxy = menu->actions().first();
        QSignalSpy spy(&first, &QAK::RuntimeAction::triggered);
        QVERIFY(recent.setEntries({two, one}));
        QCOMPARE(contents(menu), QStringList({"Second", "First"}));
        QCOMPARE(menu->actions().last(), firstProxy);
        first.setEnabled(false);
        QVERIFY(!firstProxy->isEnabled());
        firstProxy->trigger();
        QCOMPARE(spy.count(), 0);
        first.setEnabled(true);
        firstProxy->trigger();
        QCOMPARE(spy.count(), 1);
    }

    void testOneCommandUpdatesMenuAndToolbar() {
        auto *command = context->action(QStringLiteral("test.openFile"));
        auto *menuAction = findAction(subMenu(QStringLiteral("File")), QStringLiteral("Open File"));
        auto *toolAction = toolBar->actions().first();
        QVERIFY(menuAction != toolAction);
        command->setCheckable(true);
        command->setChecked(true);
        command->setTextOverride(QStringLiteral("Open Project"));
        QCOMPARE(findAction(subMenu(QStringLiteral("File")), QStringLiteral("Open Project")), menuAction);
        QCOMPARE(toolAction->text(), QStringLiteral("Open Project"));
        QVERIFY(menuAction->isChecked());
        QVERIFY(toolAction->isChecked());
    }

    void testWidgetFactoryReceivesTheTargetParent() {
        auto *owner = new QObject(context);
        QVERIFY(QAK::WidgetActionBinder::registerWidgetFactory(context, QStringLiteral("test.status"), owner,
            [](QWidget *parent) { return new QLabel(QStringLiteral("Ready"), parent); }));

        auto *item = toolBar->actions().last();
        QVERIFY(qobject_cast<QWidgetAction *>(item));
        const auto *label = qobject_cast<QLabel *>(toolBar->widgetForAction(item));
        QVERIFY(label);
        QCOMPARE(label->text(), QStringLiteral("Ready"));
        QCOMPARE(label->parentWidget(), toolBar);
        delete owner;
        QCOMPARE(contents(toolBar), QStringList({"Open File", "...", "About"}));
    }
};

QTEST_MAIN(Test)

#include "main.moc"
