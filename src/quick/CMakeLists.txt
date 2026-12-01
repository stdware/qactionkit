project(QAKQuick
    VERSION ${QACTIONKIT_VERSION}
    LANGUAGES CXX
)

qm_import(QtQml)

file(GLOB_RECURSE _src *.h *.cpp)

qak_add_library(${PROJECT_NAME} AUTOGEN
    SOURCES ${_src}
    FEATURES cxx_std_17
    QT_LINKS Core Gui Qml Quick QuickTemplates2
    QT_INCLUDE_PRIVATE Quick QuickTemplates2
    LINKS QAKCore
    INCLUDE_PRIVATE *
    PREFIX QAK_QUICK
)

find_path(QACTIONKIT_QT_QUICK_ACTION_PRIVATE_DIR
    NAMES qquickaction_p_p.h
    HINTS
        ${Qt6QuickTemplates2_PRIVATE_INCLUDE_DIRS}
        "${Qt6QuickTemplates2_DIR}/../../../../Src/qtdeclarative/src/quicktemplates"
    PATH_SUFFIXES QtQuickTemplates2/private
    DOC "Directory containing qquickaction_p_p.h from the matching Qt Declarative sources"
    REQUIRED
)
target_include_directories(${PROJECT_NAME} PRIVATE "${QACTIONKIT_QT_QUICK_ACTION_PRIVATE_DIR}")

if(QT_KNOWN_POLICY_QTP0001)
    qt_policy(SET QTP0001 NEW)
endif()
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_qml_module(${PROJECT_NAME}
    URI QActionKit
    NAMESPACE QAK
    OUTPUT_DIRECTORY ${QMSETUP_BUILD_DIR}/qml/QActionKit
)

set(QACTIONKIT_ENABLED_TARGETS ${QACTIONKIT_ENABLED_TARGETS} ${PROJECT_NAME} PARENT_SCOPE)
set(QACTIONKIT_ENABLED_SUBDIRECTORIES ${QACTIONKIT_ENABLED_SUBDIRECTORIES} quick PARENT_SCOPE)

qm_install_qml_modules(${PROJECT_NAME})
