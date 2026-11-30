import QtQml
import QtQuick
import QtQuick.Controls.Basic

import QActionKit

ApplicationWindow {
    id: main
    width: 800
    height: 600
    visible: true

    required property ActionContext context

    menuBar: MenuBar {
        MenuBarActionInstantiator {
            target: main.menuBar
            actionId: "core.mainMenu"
            context: main.context
            menuComponent: Menu { }
            separatorComponent: MenuSeparator { }
        }
    }

}
