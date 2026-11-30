# QActionKit

Declarative menu and action framework for Qt.

QActionKit defines configurable menu layouts in XML manifests. Plugins contribute items to existing menus, and users can reorder the resulting layouts and assign shortcuts. Widgets, Quick, and native platform menus bind to a shared runtime model.

The manifests are compiled to static C++ data at build time, and no manifest is parsed at startup.

## Architecture

```
manifest.xml ──qak_aec──> qak_manifest.cpp (static data)
                                │
                                ▼
                         ActionRegistry (application scope)
                    catalog · layouts · keymap · icons
                                │
                                ▼
                  ActionContext + ActionMenuModel
                           (window scope)
                      │         │         │
                   Widgets    Quick      QPA
```

- **`ActionExtension`**: one compiled manifest. It lists the items that a component declares, the layout of the menus that the component owns, and the items that it inserts into menus owned by other components.
- **`ActionRegistry`**: merges every extension into a *catalog*, the logical tree presented in a settings page, and into *layouts*, the graph from which the menus are built. It also holds the shortcut and icon overrides of the user.
- **`ActionContext`** registers `RuntimeAction` and `RuntimeMenu` objects for an application or window. It resolves the effective layout into an observable `ActionMenuModel`.
- **`WidgetActionBinder`**, the Quick instantiators, and **`PlatformMenuAdapter`** generate and update their respective menu objects from the model. Backend registrations can also provide a widget factory, a Quick component, or an existing action.

The customizations of the user are stored as changes to the default layouts, not as whole layouts. The registry computes the default layouts from the registered extensions and replays the changes on them, so that a plugin that is added or updated shows its new items, and the customizations remain.

## Example

```xml
<!-- core-actions.xml -->
<actionExtension>
    <version>1.0</version>
    <id>com.example.application</id>
    <items>
        <action id="core.openFile" text="Open File" shortcut="Ctrl+O" />
        <menu id="core.mainMenu" topLevel="true" />
        <menu id="core.file" />
    </items>
    <layouts>
        <menu id="core.mainMenu">
            <menu id="core.file">
                <action id="core.openFile" />
            </menu>
        </menu>
    </layouts>
</actionExtension>
```

```cmake
qak_add_action_extension(_core_src "core-actions.xml" FUNCTION coreActions)
target_sources(MyApp PRIVATE ${_core_src})
target_include_directories(MyApp PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(MyApp PRIVATE QActionKit::Widgets)
```

```cpp
#include <QAKCore/actioncontext.h>
#include <QAKCore/actionregistry.h>
#include <QAKWidgets/widgetactionbinder.h>

// Generated in the binary directory, declares coreActions()
#include "core-actions.qak.h"

auto registry = new QAK::ActionRegistry(this);
registry->setExtensions({coreActions()});

auto *context = new QAK::ActionContext(registry, this);
context->setShortcutHost(this);

auto *open = new QAK::RuntimeAction(context);
open->setActionId(QStringLiteral("core.openFile"));
connect(open, &QAK::RuntimeAction::triggered, this, [this] { openFile(); });
context->registerAction(open);

auto *binder = new QAK::WidgetActionBinder(this);
binder->bind(menuBar(), context->layoutModel(QStringLiteral("core.mainMenu")));
```

The menu bar observes the model for the lifetime of the binding. The same context can bind a Quick `MenuActionInstantiator` or a native menu bar. Applications can enumerate the registered commands and the children of a `RuntimeMenu` to build a command palette.

The manifest format is specified in [docs/action-extension-spec.md](docs/action-extension-spec.md). Runnable examples are in [examples/](examples/).

## Building

Requirements:

- Qt 6, with Widgets and Quick for the corresponding modules
- CMake 3.19 or newer
- [qmsetup](https://github.com/stdware/qmsetup), which is not vendored and must be installed beforehand

Enable `QACTIONKIT_BUILD_PLATFORM` to build `QActionKit::Platform` with the Qt Gui private development headers.

```bash
cmake -S . -B build -G Ninja \
    -DCMAKE_PREFIX_PATH=<qt-prefix> \
    -Dqmsetup_DIR=<qmsetup-prefix>/lib/cmake/qmsetup
cmake --build build
cmake --install build
```

## License

QActionKit is licensed under the [Apache 2.0 License](./LICENSE).
