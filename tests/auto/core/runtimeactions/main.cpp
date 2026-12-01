#include <memory>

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

    void triggerContextCapturesRequestedStateAndGuardsSource() {
        ActionContext context;
        RuntimeAction action;
        action.setActionId(QStringLiteral("test.toggle"));
        action.setCheckable(true);
        QVERIFY(context.registerAction(&action));
        QSignalSpy triggered(&action, &RuntimeAction::triggered);

        auto source = std::make_unique<QObject>();
        const TriggerContext request(TriggerContext::Origin::Application, source.get());
        QVERIFY(context.trigger(action.actionId(), request));
        QCOMPARE(triggered.size(), 1);
        const auto received = triggered.first().first().value<TriggerContext>();
        QCOMPARE(received.origin(), TriggerContext::Origin::Application);
        QCOMPARE(received.source(), source.get());
        QVERIFY(received.requestedChecked());
        QVERIFY(received.shortcut().isEmpty());
        QVERIFY(!request.requestedChecked());
        QVERIFY(!action.isChecked());

        source.reset();
        QCOMPARE(received.source(), nullptr);
        action.setChecked(true);
        QVERIFY(action.trigger());
        QCOMPARE(triggered.size(), 2);
        QVERIFY(!triggered.last().first().value<TriggerContext>().requestedChecked());
        QVERIFY(action.isChecked());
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
        QVERIFY(!triggers.first().first().value<TriggerContext>().requestedChecked());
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

    void batchesRegistrationsAndUpdatesOnlyAffectedActions() {
        ActionContext context;
        RuntimeMenu menu;
        RuntimeMenu unrelatedMenu;
        RuntimeAction first;
        RuntimeAction second;
        RuntimeAction unrelated;
        menu.setActionId(QStringLiteral("test.menu"));
        unrelatedMenu.setActionId(QStringLiteral("test.unrelated"));
        first.setActionId(QStringLiteral("test.first"));
        second.setActionId(QStringLiteral("test.second"));
        QVERIFY(menu.insertActionReference(0, QStringLiteral("first"), first.actionId()));
        QVERIFY(menu.insertActionReference(1, QStringLiteral("second"), second.actionId()));
        QVERIFY(unrelatedMenu.insertAction(0, QStringLiteral("unrelated"), &unrelated));
        QVERIFY(context.registerMenu(&menu));
        QVERIFY(context.registerMenu(&unrelatedMenu));
        auto *model = context.menuModel(menu.actionId());
        auto *unrelatedModel = context.menuModel(unrelatedMenu.actionId());
        QSignalSpy inserted(model, &ActionMenuModel::rowsInserted);
        QSignalSpy updated(model, &ActionMenuModel::modelUpdated);
        QSignalSpy unrelatedUpdates(unrelatedModel, &ActionMenuModel::modelUpdated);

        context.beginUpdate();
        QVERIFY(context.registerAction(&first));
        context.beginUpdate();
        QVERIFY(context.registerAction(&second));
        context.endUpdate();
        QCOMPARE(context.action(second.actionId()), &second);
        QCOMPARE(model->rowCount(), 0);
        context.endUpdate();
        QCOMPARE(model->rowCount(), 2);
        QCOMPARE(inserted.size(), 1);
        QCOMPARE(updated.size(), 1);

        updated.clear();
        first.setEnabled(false);
        QCOMPARE(updated.size(), 1);
        const auto update = updated.first();
        QVERIFY(!update.at(0).toBool());
        QCOMPARE(update.at(1).value<QList<int>>(), QList<int>{0});
        QVERIFY(!model->entryAt(0).enabled);
        QVERIFY(model->entryAt(1).enabled);
        QVERIFY(unrelatedUpdates.isEmpty());
    }

    void duplicateMenuEntriesRetainTheirSharedChildConnection() {
        RuntimeMenu menu;
        auto command = std::make_unique<RuntimeAction>();
        QVERIFY(menu.insertAction(0, QStringLiteral("first"), command.get()));
        QVERIFY(menu.insertAction(1, QStringLiteral("second"), command.get()));
        QSignalSpy changed(&menu, &RuntimeMenu::changed);
        command->setEnabled(false);
        QCOMPARE(changed.size(), 1);
        QVERIFY(menu.removeEntry(QStringLiteral("first")));
        changed.clear();
        command->setEnabled(true);
        QCOMPARE(changed.size(), 1);
        command.reset();
        QCOMPARE(menu.count(), 0);
        QCOMPARE(changed.size(), 2);
    }

    void handlesActionChangesDuringRowInsertion() {
        ActionContext context;
        RuntimeMenu menu;
        RuntimeAction command;
        menu.setActionId(QStringLiteral("test.menu"));
        QVERIFY(context.registerMenu(&menu));
        auto *model = context.menuModel(menu.actionId());
        connect(model, &ActionMenuModel::rowsInserted, &command, [&command] {
            command.setEnabled(false);
        });
        QVERIFY(menu.insertAction(0, QStringLiteral("item"), &command));
        QVERIFY(!model->entryAt(0).enabled);
    }

    void insertsAndMovesContiguousRowsTogether() {
        ActionContext context;
        RuntimeMenu menu;
        RuntimeAction action;
        using Entry = RuntimeMenu::Entry;
        const auto a = Entry::action(QStringLiteral("a"), &action);
        const auto b = Entry::action(QStringLiteral("b"), &action);
        const auto c = Entry::action(QStringLiteral("c"), &action);
        const auto d = Entry::action(QStringLiteral("d"), &action);
        menu.setActionId(QStringLiteral("test.menu"));
        QVERIFY(menu.setEntries({a, d}));
        QVERIFY(context.registerMenu(&menu));
        auto *model = context.menuModel(menu.actionId());
        QPersistentModelIndex last(model->index(1, 0));
        QSignalSpy inserted(model, &ActionMenuModel::rowsInserted);
        QSignalSpy moved(model, &ActionMenuModel::rowsMoved);

        QVERIFY(menu.setEntries({a, b, c, d}));
        QCOMPARE(inserted.size(), 1);
        QCOMPARE(inserted.first().at(1).toInt(), 1);
        QCOMPARE(inserted.first().at(2).toInt(), 2);
        QCOMPARE(last.row(), 3);

        QVERIFY(menu.setEntries({c, d, a, b}));
        QCOMPARE(moved.size(), 1);
        QCOMPARE(moved.first().at(1).toInt(), 2);
        QCOMPARE(moved.first().at(2).toInt(), 3);
        QCOMPARE(last.row(), 1);
    }
};

QTEST_APPLESS_MAIN(Test)

#include "main.moc"
