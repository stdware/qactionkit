project(tst_PlatformMenuAdapter)

find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)

qak_add_action_extension(_action_src "actions.xml" FUNCTION platformActions)

qak_add_auto_test(
    SOURCES ${_action_src}
    LINKS QAKPlatform Qt6::GuiPrivate
    QT_LINKS Gui
)
