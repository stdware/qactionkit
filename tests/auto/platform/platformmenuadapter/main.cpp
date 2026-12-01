#include <algorithm>
#include <memory>

#include <QEvent>
#include <QGuiApplication>
#include <QImage>
#include <QPixmap>
#include <QScopedValueRollback>
#include <QShortcut>
#include <QWindow>
#include <QtTest/QtTest>
#include <QtGui/qpa/qplatformmenu.h>
#include <QtGui/qpa/qplatformtheme.h>
#include <QtGui/private/qguiapplication_p.h>

#include <QAKCore/actioncontext.h>
#include <QAKCore/actionregistry.h>
#include <QAKPlatform/platformmenuadapter.h>

#include "actions.qak.h"

namespace {

    template <typename T>
    void insertBefore(QList<T *> &items, T *item, T *before) {
        const auto index = before ? items.indexOf(before) : items.size();
        Q_ASSERT(index >= 0);
        items.insert(index, item);
    }

    template <typename T>
    T *findByTag(const QList<T *> &items, quintptr tag) {
        const auto it = std::find_if(items.cbegin(), items.cend(), [tag](const T *item) {
            return item->tag() == tag;
        });
        return it == items.cend() ? nullptr : *it;
    }

    class RecordingItem : public QPlatformMenuItem {
    public:
        void setText(const QString &value) override { text = value; }
        void setIcon(const QIcon &value) override { icon = value; }
        void setMenu(QPlatformMenu *value) override { submenu = value; }
        void setVisible(bool) override {}
        void setIsSeparator(bool value) override { separator = value; }
        void setFont(const QFont &) override {}
        void setRole(MenuRole value) override { role = value; }
        void setCheckable(bool value) override { checkable = value; }
        void setChecked(bool value) override { checked = value; }
#if QT_CONFIG(shortcut)
        void setShortcut(const QKeySequence &value) override { shortcut = value; }
#endif
        void setEnabled(bool value) override { enabled = value; }
        void setIconSize(int) override {}

        QString text;
        QIcon icon;
        QPlatformMenu *submenu = nullptr;
        MenuRole role = NoRole;
        bool separator = false;
        bool checkable = false;
        bool checked = false;
        bool enabled = true;
        QKeySequence shortcut;
    };

    class RecordingMenu : public QPlatformMenu {
    public:
        void insertMenuItem(QPlatformMenuItem *item, QPlatformMenuItem *before) override {
            insertBefore(items, item, before);
        }

        void removeMenuItem(QPlatformMenuItem *item) override { items.removeOne(item); }

        void syncMenuItem(QPlatformMenuItem *item) override {
            Q_ASSERT(items.contains(item));
            lastSynced = item;
        }

        void syncSeparatorsCollapsible(bool) override {}
        void setText(const QString &value) override { text = value; }
        void setIcon(const QIcon &) override {}
        void setEnabled(bool) override {}
        void setVisible(bool) override {}

        void showPopup(const QWindow *window, const QRect &anchor, const QPlatformMenuItem *) override {
            popupWindow = window;
            popupAnchor = anchor;
            opened = true;
        }

        void dismiss() override { opened = false; }

        QPlatformMenuItem *menuItemAt(int position) const override { return items.value(position); }
        QPlatformMenuItem *menuItemForTag(quintptr tag) const override { return findByTag(items, tag); }

        RecordingItem *itemAt(int position) const {
            return static_cast<RecordingItem *>(menuItemAt(position));
        }

        QList<QPlatformMenuItem *> items;
        QPointer<QPlatformMenuItem> lastSynced;
        QString text;
        const QWindow *popupWindow = nullptr;
        QRect popupAnchor;
        bool opened = false;
    };

    class RecordingMenuBar : public QPlatformMenuBar {
    public:
        void insertMenu(QPlatformMenu *menu, QPlatformMenu *before) override { insertBefore(menus, menu, before); }
        void removeMenu(QPlatformMenu *menu) override { menus.removeOne(menu); }

        void syncMenu(QPlatformMenu *menu) override {
            Q_ASSERT(menus.contains(menu));
            lastSynced = menu;
        }

        void handleReparent(QWindow *value) override { window = value; }
        QWindow *parentWindow() const override { return window; }
        QPlatformMenu *menuForTag(quintptr tag) const override { return findByTag(menus, tag); }

        QList<QPlatformMenu *> menus;
        QPointer<QPlatformMenu> lastSynced;
        QPointer<QWindow> window;
    };

    class RecordingTheme : public QPlatformTheme {
    public:
        QPlatformMenuItem *createPlatformMenuItem() const override {
            return itemAvailable ? new RecordingItem : nullptr;
        }

        QPlatformMenu *createPlatformMenu() const override {
            if (!menuAvailable) {
                return nullptr;
            }
            auto *menu = new RecordingMenu;
            menus.append(menu);
            return menu;
        }

        QPlatformMenuBar *createPlatformMenuBar() const override {
            if (!barAvailable) {
                return nullptr;
            }
            bar = new RecordingMenuBar;
            return bar;
        }

        mutable QList<QPointer<RecordingMenu>> menus;
        mutable QPointer<RecordingMenuBar> bar;
        bool menuAvailable = true;
        bool itemAvailable = true;
        bool barAvailable = true;
    };

}

class Test : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void popupBindsNestedMenuAndSynchronizesState() {
        RecordingTheme theme;
        const QScopedValueRollback<QPlatformTheme *> themeGuard(QGuiApplicationPrivate::platform_theme, &theme);
        QAK::ActionContext context;
        QAK::RuntimeMenu root;
        QAK::RuntimeMenu child;
        QAK::RuntimeAction plain;
        QAK::RuntimeAction checkable;
        using Entry = QAK::RuntimeMenu::Entry;

        root.setActionId(QStringLiteral("test.popup"));
        root.setTextOverride(QStringLiteral("Popup"));
        child.setTextOverride(QStringLiteral("Recent"));
        plain.setTextOverride(QStringLiteral("Open"));
        checkable.setTextOverride(QStringLiteral("First Project"));
        checkable.setCheckable(true);
        QVERIFY(child.setEntries({Entry::action(QStringLiteral("first"), &checkable)}));
        QVERIFY(root.setEntries({Entry::separator(QStringLiteral("leading")), Entry::action(QStringLiteral("open"), &plain),
                                 Entry::separator(QStringLiteral("between")), Entry::submenu(QStringLiteral("recent"), &child),
                                 Entry::separator(QStringLiteral("trailing"))}));
        QVERIFY(context.registerMenu(&root));

        QAK::PlatformMenuAdapter adapter;
        QVERIFY(adapter.bindPopup(context.menuModel(root.actionId())));
        QCOMPARE(theme.menus.size(), 2);
        auto *popup = theme.menus.first().data();
        auto *nested = theme.menus.last().data();
        QCOMPARE(popup->text, QStringLiteral("Popup"));
        QCOMPARE(popup->items.size(), 3);
        QCOMPARE(popup->itemAt(0)->text, QStringLiteral("Open"));
        QVERIFY(popup->itemAt(1)->separator);
        QCOMPARE(popup->itemAt(2)->text, QStringLiteral("Recent"));
        QCOMPARE(popup->itemAt(2)->submenu, static_cast<QPlatformMenu *>(nested));
        QCOMPARE(nested->text, QStringLiteral("Recent"));
        auto *item = nested->itemAt(0);
        QVERIFY(item);
        QVERIFY(item->checkable);
        QVERIFY(!item->checked);
        QCOMPARE(item->role, QPlatformMenuItem::TextHeuristicRole);

        QPixmap pixmap(16, 16);
        pixmap.fill(Qt::blue);
        const QIcon nativeIcon(pixmap);
        checkable.setIconOverride(QAK::ActionIcon(nativeIcon));
        checkable.setTextOverride(QStringLiteral("Renamed Project"));
        checkable.setChecked(true);
        checkable.setEnabled(false);
        checkable.setMenuRoleOverride(QAction::AboutRole);
        QCOMPARE(nested->itemAt(0), item);
        QCOMPARE(item->text, QStringLiteral("Renamed Project"));
        if (QGuiApplication::platformName() == QStringLiteral("cocoa")) {
            QVERIFY(item->icon.isMask());
        } else {
            QCOMPARE(item->icon.cacheKey(), nativeIcon.cacheKey());
        }
        QVERIFY(item->checked);
        QVERIFY(!item->enabled);
        QCOMPARE(item->role, QPlatformMenuItem::AboutRole);
        QCOMPARE(nested->lastSynced.data(), static_cast<QPlatformMenuItem *>(item));

        QWindow window;
        const QRect anchor(4, 8, 16, 24);
        adapter.popup(&window, anchor);
        QVERIFY(popup->opened);
        QCOMPARE(popup->popupWindow, static_cast<const QWindow *>(&window));
        QCOMPARE(popup->popupAnchor, anchor);
        adapter.dismiss();
        QVERIFY(!popup->opened);
    }

    void preservesItemsOnMoveAndDropsStaleActivations() {
        RecordingTheme theme;
        const QScopedValueRollback<QPlatformTheme *> themeGuard(QGuiApplicationPrivate::platform_theme, &theme);
        QAK::ActionContext context;
        QAK::RuntimeMenu root;
        QAK::RuntimeAction first;
        QAK::RuntimeAction second;
        using Entry = QAK::RuntimeMenu::Entry;

        root.setActionId(QStringLiteral("test.popup"));
        const auto one = Entry::action(QStringLiteral("one"), &first);
        const auto two = Entry::action(QStringLiteral("two"), &second);
        QVERIFY(root.setEntries({one, two}));
        QVERIFY(context.registerMenu(&root));
        QAK::PlatformMenuAdapter adapter;
        QVERIFY(adapter.bindPopup(context.menuModel(root.actionId())));
        auto *popup = theme.menus.first().data();
        const QPointer<RecordingItem> firstItem(popup->itemAt(0));
        auto *secondItem = popup->itemAt(1);

        QVERIFY(root.setEntries({two, one}));
        QCOMPARE(popup->itemAt(0), secondItem);
        QCOMPARE(popup->itemAt(1), firstItem.data());
        QSignalSpy activated(&first, &QAK::RuntimeAction::triggered);

        first.setEnabled(false);
        Q_EMIT firstItem->activated();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(activated.count(), 0);

        first.setEnabled(true);
        Q_EMIT firstItem->activated();
        QCOMPARE(activated.count(), 0);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(activated.count(), 1);
        const auto trigger = activated.first().first().value<QAK::TriggerContext>();
        QCOMPARE(trigger.origin(), QAK::TriggerContext::Origin::PlatformMenu);
        QCOMPARE(trigger.source(), nullptr);
        QVERIFY(trigger.shortcut().isEmpty());

        Q_EMIT firstItem->activated();
        QVERIFY(root.removeEntry(QStringLiteral("one")));
        QVERIFY(!firstItem);
        QVERIFY(root.setEntries({two, one}));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        QCOMPARE(activated.count(), 1);
    }

    void cocoaUsesSystemTemplateTintByDefault() {
        RecordingTheme theme;
        const QScopedValueRollback<QPlatformTheme *> themeGuard(QGuiApplicationPrivate::platform_theme, &theme);
        QString cocoa = QStringLiteral("cocoa");
        const QScopedValueRollback<QString *> platformGuard(QGuiApplicationPrivate::platform_name, &cocoa);
        QAK::ActionContext context;
        QAK::RuntimeMenu root;
        QAK::RuntimeAction action;
        root.setActionId(QStringLiteral("test.popup"));
        action.setCheckable(true);

        const QUrl unchecked(QStringLiteral("image://test-icons/unchecked"));
        const QUrl checked(QStringLiteral("image://test-icons/checked"));
        QAK::ActionIcon icon(unchecked);
        icon.addUrl(checked, {}, true, true);
        icon.setImageResolver([unchecked](const QUrl &url, const QSize &, qreal) {
            const bool isUnchecked = url == unchecked;
            QImage image(2, 1, QImage::Format_ARGB32);
            image.fill(Qt::transparent);
            image.setPixelColor(isUnchecked ? 0 : 1, 0, isUnchecked ? QColor(255, 0, 0, 128) : QColor(Qt::blue));
            return image;
        });
        action.setIconOverride(icon);
        QVERIFY(root.setEntries({QAK::RuntimeMenu::Entry::action(QStringLiteral("action"), &action)}));
        QVERIFY(context.registerMenu(&root));

        QAK::PlatformMenuAdapter adapter;
        QVERIFY(adapter.bindPopup(context.menuModel(root.actionId())));
        auto *item = theme.menus.first()->itemAt(0);
        QVERIFY(item);
        QVERIFY(item->icon.isMask());
        auto image = item->icon.pixmap(QSize(2, 1), 1.0).toImage();
        QCOMPARE(image.size(), QSize(2, 1));
        QCOMPARE(image.pixelColor(0, 0), QColor(0, 0, 0, 128));
        QCOMPARE(image.pixelColor(1, 0).alpha(), 0);

        action.setChecked(true);
        QVERIFY(item->icon.isMask());
        image = item->icon.pixmap(QSize(2, 1), 1.0).toImage();
        QCOMPARE(image.size(), QSize(2, 1));
        QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
        QCOMPARE(image.pixelColor(1, 0), QColor(Qt::black));

        icon.setOriginal();
        action.setIconOverride(icon);
        QVERIFY(!item->icon.isMask());
        image = item->icon.pixmap(QSize(2, 1), 1.0).toImage();
        QCOMPARE(image.size(), QSize(2, 1));
        QCOMPARE(image.pixelColor(1, 0), QColor(Qt::blue));

        icon.clearTint();
        action.setIconOverride(icon);
        QVERIFY(item->icon.isMask());

        icon.setTint(Qt::magenta);
        action.setIconOverride(icon);
        QVERIFY(!item->icon.isMask());
        image = item->icon.pixmap(QSize(2, 1), 1.0).toImage();
        QCOMPARE(image.size(), QSize(2, 1));
        QCOMPARE(image.pixelColor(1, 0), QColor(Qt::magenta));
    }

    void resolvesDeclaredMenuRoles() {
        RecordingTheme theme;
        const QScopedValueRollback<QPlatformTheme *> themeGuard(QGuiApplicationPrivate::platform_theme, &theme);
        QAK::ActionRegistry registry;
        registry.addExtension(platformActions());
        QAK::ActionContext context(&registry, nullptr);
        QAK::RuntimeAction open;
        open.setActionId(QStringLiteral("test.open"));
        QAK::RuntimeAction about;
        about.setActionId(QStringLiteral("test.about"));
        QVERIFY(context.registerAction(&open));
        QVERIFY(context.registerAction(&about));

        QAK::PlatformMenuAdapter adapter;
        QVERIFY(adapter.bindPopup(context.layoutModel(QStringLiteral("test.file"))));
        auto *menu = theme.menus.first().data();
        QCOMPARE(menu->items.size(), 2);
        QCOMPARE(menu->itemAt(0)->role, QPlatformMenuItem::TextHeuristicRole);
        QCOMPARE(menu->itemAt(1)->role, QPlatformMenuItem::AboutRole);

        about.setMenuRoleOverride(QAction::TextHeuristicRole);
        QCOMPARE(menu->itemAt(1)->role, QPlatformMenuItem::TextHeuristicRole);
        about.resetMenuRoleOverride();
        QCOMPARE(menu->itemAt(1)->role, QPlatformMenuItem::AboutRole);
    }

    void bindsWindowAndApplicationMenuBars() {
        RecordingTheme theme;
        const QScopedValueRollback<QPlatformTheme *> themeGuard(QGuiApplicationPrivate::platform_theme, &theme);
        QAK::ActionContext context;
        QAK::RuntimeMenu root;
        QAK::RuntimeMenu file;
        QAK::RuntimeAction quit;
        using Entry = QAK::RuntimeMenu::Entry;

        root.setActionId(QStringLiteral("test.bar"));
        file.setTextOverride(QStringLiteral("File"));
        quit.setActionId(QStringLiteral("test.quit"));
        quit.setTextOverride(QStringLiteral("Quit"));
        quit.setMenuRoleOverride(QAction::QuitRole);
        QVERIFY(context.registerAction(&quit));
        QVERIFY(file.setEntries({Entry::actionReference(QStringLiteral("quit"), quit.actionId())}));
        QVERIFY(root.setEntries({Entry::actionReference(QStringLiteral("unsupportedAtRoot"), quit.actionId()),
                                 Entry::submenu(QStringLiteral("file"), &file)}));
        QVERIFY(context.registerMenu(&root));

        auto window = std::make_unique<QWindow>();
        auto *model = context.menuModel(root.actionId());
        QAK::PlatformMenuAdapter adapter;
        QVERIFY(adapter.bindMenuBar(window.get(), model));
        QCOMPARE(theme.bar->parentWindow(), window.get());
        QCOMPARE(theme.bar->menus.size(), 1);
        auto *fileMenu = static_cast<RecordingMenu *>(theme.bar->menus.first());
        QCOMPARE(fileMenu->text, QStringLiteral("File"));
        QCOMPARE(fileMenu->itemAt(0)->role, QPlatformMenuItem::QuitRole);
#if QT_CONFIG(shortcut)
        if (QGuiApplication::platformName() == QStringLiteral("cocoa")) {
            QCOMPARE(fileMenu->itemAt(0)->shortcut, QKeySequence(QKeySequence::Quit));
        }
#endif
        file.setTextOverride(QStringLiteral("Project"));
        QCOMPARE(theme.bar->menus.first(), static_cast<QPlatformMenu *>(fileMenu));
        QCOMPARE(fileMenu->text, QStringLiteral("Project"));
        QCOMPARE(theme.bar->lastSynced.data(), static_cast<QPlatformMenu *>(fileMenu));
        window.reset();
        QVERIFY(!theme.bar);
        QVERIFY(!theme.menus.first());

        QVERIFY(adapter.bindMenuBar(nullptr, model));
        QVERIFY(!theme.bar->parentWindow());
        QCOMPARE(theme.bar->menus.size(), 1);
        adapter.unbind();
        QVERIFY(!theme.bar);
    }

    void platformMenusKeepCoreShortcuts() {
        RecordingTheme theme;
        const QScopedValueRollback<QPlatformTheme *> themeGuard(QGuiApplicationPrivate::platform_theme, &theme);
        QString cocoa = QStringLiteral("cocoa");
        const QScopedValueRollback<QString *> platformGuard(QGuiApplicationPrivate::platform_name, &cocoa);
        QWindow window;
        QAK::ActionRegistry registry;
        registry.setExtensions({platformActions()});
        QAK::ActionContext context(&registry, nullptr);
        QAK::RuntimeAction open;
        QAK::RuntimeMenu root;
        QAK::RuntimeMenu file;
        using Entry = QAK::RuntimeMenu::Entry;

        open.setActionId(QStringLiteral("test.open"));
        root.setActionId(QStringLiteral("test.bar"));
        const QKeySequence primary(QStringLiteral("Ctrl+O"));
        const QKeySequence alternate(QStringLiteral("Ctrl+Shift+O"));
        const QList<QKeySequence> shortcuts{primary, alternate};
        registry.setShortcuts(open.actionId(), shortcuts);
        context.setShortcutHost(&window);
        QVERIFY(context.registerAction(&open));
        QVERIFY(file.setEntries({Entry::actionReference(QStringLiteral("open"), open.actionId())}));
        QVERIFY(root.setEntries({Entry::submenu(QStringLiteral("file"), &file)}));
        QVERIFY(context.registerMenu(&root));

        const auto coreShortcuts = window.findChildren<QShortcut *>();
        QCOMPARE(coreShortcuts.size(), 1);
        auto *coreShortcut = coreShortcuts.first();
        QCOMPARE(coreShortcut->keys(), shortcuts);

        QAK::PlatformMenuAdapter adapter;
        QVERIFY(adapter.bindPopup(context.layoutModel(QStringLiteral("test.file"))));
        QCOMPARE(theme.menus.last()->itemAt(0)->shortcut, primary);
        QCOMPARE(coreShortcut->keys(), shortcuts);

        QVERIFY(adapter.bindMenuBar(&window, context.menuModel(root.actionId())));
        auto *fileMenu = static_cast<RecordingMenu *>(theme.bar->menus.first());
        QCOMPARE(fileMenu->itemAt(0)->shortcut, primary);
        QCOMPARE(coreShortcut->keys(), shortcuts);

        const QList<QKeySequence> overrideShortcuts{alternate, primary};
        registry.setShortcuts(open.actionId(), overrideShortcuts);
        registry.updateContext(QAK::AE_Keymap);
        QCOMPARE(fileMenu->itemAt(0)->shortcut, alternate);
        QCOMPARE(coreShortcut->keys(), overrideShortcuts);

        adapter.unbind();
        QCOMPARE(coreShortcut->keys(), overrideShortcuts);
    }

    void reportsUnavailablePlatformFactories() {
        RecordingTheme theme;
        const QScopedValueRollback<QPlatformTheme *> themeGuard(QGuiApplicationPrivate::platform_theme, &theme);
        QAK::ActionContext context;
        QAK::RuntimeMenu root;
        QAK::RuntimeAction open;
        using Entry = QAK::RuntimeMenu::Entry;
        root.setActionId(QStringLiteral("test.popup"));
        QVERIFY(root.setEntries({Entry::action(QStringLiteral("open"), &open)}));
        QVERIFY(context.registerMenu(&root));
        auto *model = context.menuModel(root.actionId());

        QAK::PlatformMenuAdapter adapter;
        theme.barAvailable = false;
        QVERIFY(!adapter.bindMenuBar(nullptr, model));
        theme.menuAvailable = false;
        QVERIFY(!adapter.bindPopup(model));
        theme.menuAvailable = true;
        theme.itemAvailable = false;
        QVERIFY(!adapter.bindPopup(model));
        QCOMPARE(theme.menus.size(), 1);
        QVERIFY(!theme.menus.first());

        theme.itemAvailable = true;
        QVERIFY(adapter.bindPopup(model));
        QVERIFY(theme.menus.last());
    }

    void bindsOnCocoa() {
        if (QGuiApplication::platformName() != QStringLiteral("cocoa")) {
            QSKIP("The Cocoa platform plugin is required.");
        }

        QAK::ActionContext context;
        QAK::RuntimeMenu root;
        QAK::RuntimeMenu file;
        QAK::RuntimeAction open;
        using Entry = QAK::RuntimeMenu::Entry;
        root.setActionId(QStringLiteral("test.bar"));
        file.setTextOverride(QStringLiteral("File"));
        open.setTextOverride(QStringLiteral("Open"));
        QVERIFY(file.setEntries({Entry::action(QStringLiteral("open"), &open)}));
        QVERIFY(root.setEntries({Entry::submenu(QStringLiteral("file"), &file)}));
        QVERIFY(context.registerMenu(&root));
        auto *model = context.menuModel(root.actionId());

        QWindow window;
        QAK::PlatformMenuAdapter adapter;
        QVERIFY(adapter.bindMenuBar(&window, model));
        open.setEnabled(false);
        adapter.unbind();
        QVERIFY(adapter.bindPopup(model));
    }
};

QTEST_MAIN(Test)

#include "main.moc"
