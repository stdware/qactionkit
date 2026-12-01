import QtQml
import QtQuick
import QtQuick.Controls.Basic

import QActionKit

Item {
    id: root

    required property ActionContext context
    property triggerContext lastTrigger
    readonly property bool triggeredFromShortcut: lastTrigger.origin === TriggerContext.Shortcut
    readonly property QtObject instantiator: fileMenu
    readonly property var openAction: fileMenu.count ? fileMenu.objectAt(0) : null
    readonly property string actionDescription: openAction?.ActionInstantiator.description ?? ""
    readonly property string actionToolTip: openAction?.ActionInstantiator.toolTip ?? ""
    readonly property string actionShortcut: openAction?.ActionInstantiator.shortcuts[0]?.toString() ?? ""
    readonly property string displayedShortcut: openAction?.shortcut ?? ""
    readonly property string menuShortcutText: openMenuItem?.shortcutText ?? ""
    readonly property url actionIconSource: openAction?.icon.source ?? ""
    readonly property color actionIconColor: openAction?.icon.color ?? "transparent"
    readonly property int recentCount: fileMenu.count > 3 ? fileMenu.objectAt(3).count : 0
    readonly property QtObject openButton: toolButton
    readonly property QtObject commandMenu: popupMenu
    readonly property QtObject openMenuItem: popupMenu.count ? popupMenu.itemAt(0) : null

    ToolButton {
        id: toolButton
        action: root.openAction
    }

    ActionCollection {
        context: root.context

        RuntimeAction {
            actionId: "test.openFile"
            onTriggered: context => root.lastTrigger = context
        }

        RuntimeAction {
            actionId: "test.saveFile"
        }

        RuntimeMenu {
            actionId: "test.recent"

            property RuntimeAction firstProject: RuntimeAction {
                textOverride: "First Project"
            }

            Component.onCompleted: insertAction(0, "first", firstProject)
        }

        ActionItem {
            actionId: "test.exit"
            Action {
                readonly property int marker: 42
                text: ActionInstantiator.text
            }
        }
    }

    ActionInstantiator {
        id: fileMenu
        actionId: "test.file"
        context: root.context
        menuComponent: Menu { }
        separatorComponent: MenuSeparator { }
    }

    Menu {
        id: popupMenu
        popupType: Popup.Item

        delegate: MenuItem {
            id: menuItem
            readonly property string shortcutText: menuShortcut.nativeText

            Shortcut {
                id: menuShortcut
                enabled: false
                sequence: menuItem.action?.shortcut ?? ""
            }
        }

        MenuActionInstantiator {
            target: popupMenu
            context: root.context
            actionId: "test.file"
            menuComponent: Menu { }
            separatorComponent: MenuSeparator { }
        }
    }
}
