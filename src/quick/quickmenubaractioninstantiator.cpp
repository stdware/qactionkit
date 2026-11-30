#include "quickmenubaractioninstantiator_p.h"

#include <QQmlComponent>
#include <QtQuickTemplates2/private/qquickmenu_p.h>
#include <QtQuickTemplates2/private/qquickmenubar_p.h>

namespace QAK {

    namespace {

        bool acceptsMenuBarEntry(const ActionMenuModel::Entry &entry, QObject *payload) {
            return entry.kind == ActionMenuModel::Submenu || qobject_cast<QQmlComponent *>(payload);
        }

        bool acceptsMenuBarObject(QObject *object) {
            return qobject_cast<QQuickMenu *>(object);
        }

        int menuBarObjectIndex(QObject *target, QObject *object) {
            auto *menuBar = qobject_cast<QQuickMenuBar *>(target);
            if (!menuBar) {
                return -1;
            }
            for (int index = 0; index < menuBar->count(); ++index) {
                if (object == menuBar->menuAt(index)) {
                    return index;
                }
            }
            return -1;
        }

        void insertMenuBarObject(QObject *target, int index, QObject *object) {
            if (auto *menuBar = qobject_cast<QQuickMenuBar *>(target)) {
                menuBar->insertMenu(index < 0 ? menuBar->count() : index, static_cast<QQuickMenu *>(object));
            }
        }

        void takeMenuBarObject(QObject *target, int index, QObject *) {
            if (auto *menuBar = qobject_cast<QQuickMenuBar *>(target)) {
                menuBar->takeMenu(index);
            }
        }

    }

    const QuickMenuBarActionInstantiator::TargetOperations QuickMenuBarActionInstantiator::s_targetOperations{
        acceptsMenuBarEntry, acceptsMenuBarObject, menuBarObjectIndex, insertMenuBarObject, takeMenuBarObject,
    };

    QuickMenuBarActionInstantiator::QuickMenuBarActionInstantiator(QObject *parent)
        : AbstractQuickMenuActionInstantiator(s_targetOperations, parent) {
    }

}
