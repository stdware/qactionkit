#include "quickmenuactioninstantiator_p.h"

#include <QtQuick/QQuickItem>
#include <QtQuickTemplates2/private/qquickaction_p.h>
#include <QtQuickTemplates2/private/qquickmenu_p.h>

namespace QAK {

    namespace {

        bool acceptsMenuEntry(const ActionMenuModel::Entry &entry, QObject *) {
            return entry.kind != ActionMenuModel::Stretch;
        }

        bool acceptsMenuObject(QObject *object) {
            return qobject_cast<QQuickAction *>(object) || qobject_cast<QQuickMenu *>(object) ||
                   qobject_cast<QQuickItem *>(object);
        }

        int menuObjectIndex(QObject *target, QObject *object) {
            auto *menu = qobject_cast<QQuickMenu *>(target);
            if (!menu) {
                return -1;
            }
            for (int index = 0; index < menu->count(); ++index) {
                if (object == menu->actionAt(index) || object == menu->menuAt(index) ||
                    object == menu->itemAt(index)) {
                    return index;
                }
            }
            return -1;
        }

        void insertMenuObject(QObject *target, int index, QObject *object) {
            auto *menu = qobject_cast<QQuickMenu *>(target);
            if (!menu) {
                return;
            }
            index = index < 0 ? menu->count() : index;
            if (auto *action = qobject_cast<QQuickAction *>(object)) {
                menu->insertAction(index, action);
            } else if (auto *subMenu = qobject_cast<QQuickMenu *>(object)) {
                menu->insertMenu(index, subMenu);
            } else {
                menu->insertItem(index, static_cast<QQuickItem *>(object));
            }
        }

        void takeMenuObject(QObject *target, int index, QObject *object) {
            auto *menu = qobject_cast<QQuickMenu *>(target);
            if (!menu) {
                return;
            }
            if (qobject_cast<QQuickAction *>(object)) {
                menu->takeAction(index);
            } else if (qobject_cast<QQuickMenu *>(object)) {
                menu->takeMenu(index);
            } else {
                menu->takeItem(index);
            }
        }

    }

    const QuickMenuActionInstantiator::TargetOperations QuickMenuActionInstantiator::s_targetOperations{
        acceptsMenuEntry, acceptsMenuObject, menuObjectIndex, insertMenuObject, takeMenuObject,
    };

    QuickMenuActionInstantiator::QuickMenuActionInstantiator(QObject *parent)
        : AbstractQuickMenuActionInstantiator(s_targetOperations, parent) {
    }

}
