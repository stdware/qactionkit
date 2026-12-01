import QtQml

import QActionKit

ActionCollection {
    RuntimeAction {
        actionId: "core.openFile"
        onTriggered: context => {
            if (context.origin === TriggerContext.Shortcut) {
                console.log("Open file", context.shortcut.toString())
            } else {
                console.log("Open file")
            }
        }
    }

    RuntimeAction {
        actionId: "core.saveFile"
        onTriggered: console.log("Save file")
    }

    RuntimeAction {
        actionId: "core.aboutApp"
        onTriggered: console.log("About the application")
    }

    RuntimeAction {
        actionId: "core.aboutQt"
        onTriggered: console.log("About Qt")
    }

    RuntimeAction {
        actionId: "plugin.showHello"
        onTriggered: console.log("Hello")
    }

    RuntimeMenu {
        actionId: "core.recentFiles"

        property RuntimeAction exampleProject: RuntimeAction {
            textOverride: qsTr("Example Project")
            onTriggered: console.log("Open the example project")
        }

        Component.onCompleted: insertAction(0, "example", exampleProject)
    }
}
