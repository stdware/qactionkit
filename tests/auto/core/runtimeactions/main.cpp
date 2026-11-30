#include <QMetaProperty>
#include <QtTest/QtTest>

#include <QAKCore/actioncontext.h>

using namespace QAK;

class Test : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void registrationFollowsObjectLifetime() {
        ActionContext context;
        auto *action = new RuntimeAction;
        action->setActionId(QStringLiteral("test.action"));
        QVERIFY(context.registerAction(action));
        QVERIFY(!context.registerAction(action));
        action->setActionId(QStringLiteral("different"));
        QCOMPARE(action->actionId(), QStringLiteral("test.action"));
        QCOMPARE(context.action(action->actionId()), action);
        delete action;
        QCOMPARE(context.action(QStringLiteral("test.action")), nullptr);
    }

    void menuRoleOverridePropertyCanInheritOrSetARole() {
        RuntimeAction action;
        const auto *metaObject = action.metaObject();
        const auto property = metaObject->property(metaObject->indexOfProperty("menuRoleOverride"));
        QVERIFY(property.isValid());
        QVERIFY(!action.menuRoleOverride());
        QVERIFY(!property.read(&action).isValid());

        QVERIFY(property.write(&action, QVariant::fromValue(QAction::TextHeuristicRole)));
        QVERIFY(action.menuRoleOverride().has_value());
        QCOMPARE(*action.menuRoleOverride(), QAction::TextHeuristicRole);
        QCOMPARE(property.read(&action).value<QAction::MenuRole>(), QAction::TextHeuristicRole);

        QVERIFY(property.write(&action, QVariant(int(QAction::NoRole))));
        QVERIFY(action.menuRoleOverride().has_value());
        QCOMPARE(*action.menuRoleOverride(), QAction::NoRole);

        QVERIFY(property.write(&action, QVariant::fromValue(nullptr)));
        QVERIFY(!action.menuRoleOverride());
        QVERIFY(!property.read(&action).isValid());

        action.setMenuRoleOverride(QAction::AboutRole);
        QVERIFY(property.reset(&action));
        QVERIFY(!action.menuRoleOverride());
    }

    void dynamicTreeObservesStateAndMoves() {
        ActionContext context;
        RuntimeMenu menu;
        RuntimeMenu child;
        RuntimeAction first;
        RuntimeAction second;
        menu.setActionId(QStringLiteral("test.menu"));
        first.setTextOverride(QStringLiteral("First"));
        second.setTextOverride(QStringLiteral("Second"));
        using Entry = RuntimeMenu::Entry;
        const Entry a = Entry::action(QStringLiteral("a"), &first);
        const Entry b = Entry::action(QStringLiteral("b"), &second);
        QVERIFY(child.setEntries({a, b}));
        QVERIFY(menu.setEntries({Entry::submenu(QStringLiteral("child"), &child)}));
        QVERIFY(context.registerMenu(&menu));

        auto *root = context.menuModel(menu.actionId());
        auto *model = root->entryAt(0).submenu.data();
        QVERIFY(model);
        const auto position = model->entryAt(0).positionKey;
        QSignalSpy changes(model, &ActionMenuModel::dataChanged);
        first.setCheckable(true);
        first.setChecked(true);
        QCOMPARE(changes.count(), 2);
        QVERIFY(model->entryAt(0).checked);

        QSignalSpy moves(model, &ActionMenuModel::rowsMoved);
        QVERIFY(child.setEntries({b, a}));
        QCOMPARE(moves.count(), 1);
        QCOMPARE(model->entryAt(1).positionKey, position);
        QCOMPARE(model->entryAt(1).action.data(), &first);

        QSignalSpy triggers(&first, &RuntimeAction::triggered);
        QVERIFY(model->trigger(position, &first));
        QCOMPARE(triggers.count(), 1);
        QVERIFY(!triggers.first().at(1).toBool());
        child.setEnabled(false);
        QVERIFY(!model->trigger(position, &first));
        QCOMPARE(triggers.count(), 1);

        QVERIFY(!child.setEntries({Entry::submenu(QStringLiteral("cycle"), &menu)}));
        QCOMPARE(model->rowCount(), 2);
    }

    void actionReferencesFollowRegistration() {
        ActionContext context;
        RuntimeMenu menu;
        menu.setActionId(QStringLiteral("test.menu"));
        QVERIFY(menu.insertActionReference(0, QStringLiteral("item"), QStringLiteral("test.action")));
        QVERIFY(context.registerMenu(&menu));
        auto *model = context.menuModel(menu.actionId());
        QCOMPARE(model->rowCount(), 0);

        RuntimeAction action;
        action.setActionId(QStringLiteral("test.action"));
        QVERIFY(context.registerAction(&action));
        QCOMPARE(model->rowCount(), 1);
        QCOMPARE(model->entryAt(0).action.data(), &action);
        context.unregisterAction(&action);
        QCOMPARE(model->rowCount(), 0);
    }
};

QTEST_APPLESS_MAIN(Test)

#include "main.moc"
