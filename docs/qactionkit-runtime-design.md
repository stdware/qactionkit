# QActionKit 运行时菜单与动作重构方案

## 架构决定

在 `QAKCore` 中增加窗口级运行时动作和可观察的菜单表示。应用程序以 C++ 或 QML 注册命令、动态子菜单和原样交付给后端的组件。Widgets、Quick、QPA 和命令面板读取同一运行时上下文。菜单栏、上下文菜单、工具栏和普通组件容器可各自选择呈现方式。

静态清单回答「有哪些可配置的条目、默认如何排列」。运行时上下文回答「当前窗口有哪些可用的操作、此刻显示什么、触发后执行什么」。运行时菜单投影将已生效的静态布局与当前注册项结合。图标资源保留来源格式，由目标后端在必要时转换。

`QAction` 已经属于 Qt Gui，可以承载命令状态，但其图标和快捷键接口面向 Qt 的动作系统。以它作为公共命令实现仍需额外表达动态子菜单、Quick 的 URL 图标、按容器实例化的组件以及 QPA 的菜单所有权。以 QML `Action` 为共同对象也仍需实例化 Quick 组件。三端分别解析布局并共享一套回调，会留下动态树遍历、状态同步和快捷键分派的重复实现。窗口级运行时表示可以直接覆盖三项需求，现有 `ActionRegistry` 和两端生成器提供了重构边界。

```mermaid
flowchart LR
    X[XML 扩展及用户配置] --> S[ActionRegistry 有效静态布局]
    A[窗口 AddOn 和全局服务] --> C[ActionContext 运行时注册]
    S --> M[按布局根解析的运行时菜单投影]
    C --> M
    M --> W[Widgets 菜单及组件]
    M --> Q[Quick 菜单及组件]
    M --> N[QPA 原生菜单]
    C --> P[命令面板与按 ID 触发]
```

## 现有 QActionKit

| 层 | 现有职责与行为 |
| --- | --- |
| AEC 与 `ActionExtension` | AEC 将 XML 编译为静态元数据、默认布局及插件插入。`ActionItemInfo` 保存 ID、完整文本、菜单短文本、目录、类别、说明、图标 ID、默认快捷键及 `isCommand()` 所需的声明属性。Menu 与 Group 的声明身份和布局中的出现形态分别记录。顶层容器也由布局声明，实际用途由调用方选择。 [清单规范](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/docs/action-extension-spec.md) · [静态元数据](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/core/actionextension.h) |
| `ActionRegistry` 与 `ActionFamily` | Registry 计算目录及默认布局，应用插件插入，再重放用户的布局改动，以 `layouts()` 提供生效布局。Family 解析默认图标、图标主题及用户覆盖，并提供快捷键覆盖。现有 `ActionContext` 基类主要保留 registry 关联和 `updateElement()`，registry 通过 `updateContext()` 分发指定类别的刷新。 [Registry](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/core/actionregistry.cpp) · [Family](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/core/actionfamily.h) · [Context](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/core/actioncontext.h) |
| Widgets | `WidgetActionContext` 按 ID 登记 `QAction`、容器或 `QWidget` 工厂。构建时递归读取布局、展开 Group、折叠分隔符并填充 `QMenu`、`QMenuBar` 和 `QToolBar`。缺少显式登记的动作可自动生成 `QAction`，子菜单也可自动生成。应用维护的子菜单可登记其 `menuAction()`。布局刷新清空受管容器并重插，部分动作和子菜单对象按 ID 复用。自定义工厂通过 `QWidgetAction` 接入，伸缩项由工具栏处理。 [Widgets 生成器](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/widgets/widgetactioncontext.cpp) |
| Quick | `ActionCollection` 中的 `ActionItem` 向 `QuickActionContext` 登记 `ID → QQmlComponent`。`ActionInstantiator` 从布局递归生成对象，跳过缺少组件的动作引用，展开 Group，创建菜单、分隔符和伸缩项，并提供 `objectAt()` 及对象增删信号。专用菜单实例化器插入 Quick `Action`、`Menu` 或 `Item`。附加对象把静态文本、图标和首个快捷键写入具体 Quick 对象。普通实例化器也供面板、工具栏、状态栏和扩展轨道消费。 [注册](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/quick/quickactioncontext.cpp) · [布局实例化](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/quick/quickactioninstantiator.cpp) · [菜单插入](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/quick/quickmenuactioninstantiator.cpp) · [附加属性](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/quick/quickactioninstantiatorattachedtype.cpp) |
| 图标 | `ActionIcon` 同时保存 URL 状态表和 `QIcon`，`addUrl()` 只在 `isLocalFile()` 成立时向 `QIcon` 加入图片。Quick 附加对象根据动作的 `enabled`、`checked` 选 URL，并应用 `currentColor`。Widgets 直接取得 `QIcon`，`currentColor` 没有进这条路径。 [ActionIcon 实现](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/core/actionicon.cpp) · [Widgets 图标应用](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/widgets/widgetactioncontext.cpp) |

`componentType="menu"` 是 DiffScope 的扩展属性。它目前描述某个 Action 引用最终生成的组件类型。相应的 `triggerable="false"` 禁止将菜单入口作为可绑定快捷键的命令。动态菜单内部的条目由应用的 Quick 组件生成，所以既不在 `ActionRegistry::layouts()` 中，也不在 `QuickActionContext::actions()` 的顶层登记清单中。 [Core 清单](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/res/org.diffscope.core_actions.xml) · [命令面板模型](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/internal/actions/FindActionsModel.cpp)

## Qt 6.11.2 接口比较

以下结论以本机 Qt 6.11.2 的 `qtbase` 与 `qtdeclarative` 源码为依据。表内源文件路径相对于相应模块根目录。

| 目标 | 对象、插入和状态 | 组件与所有权 |
| --- | --- | --- |
| Qt Widgets 菜单及动作容器 | `QWidget::insertAction()` 插入 `QAction`，加入既有对象时不转移所有权。`QMenu::menuAction()` 表示一个子菜单，`QMenuBar`、`QToolBar` 也以动作列表作为入口。`QAction` 管理启用、可见、勾选、组及快捷键，原生菜单路径由 `QMenuPrivate` 将属性同步到 QPA。 | `QWidgetAction::createWidget(parent)` 按容器创建控件。`QMenu` 等容器通过 `requestWidget()` 与 `releaseWidget()` 配合。独立的 `QWidget` 工厂也可直接向布局提供控件，由目标容器设置父对象、安排几何并负责移除。源码 `src/gui/kernel/qaction.cpp`、`src/widgets/widgets/qmenu.cpp`、`src/widgets/kernel/qwidgetaction.cpp`。 [QAction](https://doc.qt.io/qt-6/qaction.html) · [QWidgetAction](https://doc.qt.io/qt-6/qwidgetaction.html) |
| Qt Quick 菜单及动作 | `Menu` 通过 `insertAction()`、`insertMenu()`、`insertItem()` 接入对应类型，为动作和子菜单创建菜单委托。`Action` 可绑定到 `AbstractButton`，只有一个 `shortcut`，激活可携带来源对象。`remove*()` 与 `take*()` 有不同生命周期语义，适配器需要按对象所有权选用。 | `Menu` 与 `MenuBar` 的 C++ 实现位于 Quick Templates 私有 API。Qt 自身的原生菜单路径为 `QQuickMenuBar`、`QQuickMenu` 及 `QQuickNativeMenuItem` 创建 QPA 对象。源码 `src/quicktemplates/qquickaction.cpp`、`qquickmenu.cpp`、`qquickmenubar.cpp`、`qquicknativemenuitem.cpp`。 [Quick Menu](https://doc.qt.io/qt-6/qml-qtquick-controls-menu.html) |
| Qt Quick 普通组件 | QtQml `Instantiator` 从模型和委托创建 `QObject`，发出 `objectAdded`、`objectRemoved`。`Repeater` 面向 Item，在视觉父项内插入委托并管理释放。 | `QQmlComponent` 是工厂。实例使用有效的创建上下文，显式区分 QObject 父对象与 `QQuickItem::parentItem`。面板、状态栏、附加轨道和向导可继续接收其本身的组件类型。源码 `src/qmlmodels/qqmlinstantiator.cpp`、`src/quick/items/qquickrepeater.cpp`。 [Instantiator](https://doc.qt.io/qt-6/qml-qtqml-models-instantiator.html) · [QQmlComponent](https://doc.qt.io/qt-6/qqmlcomponent.html) |
| QPA 原生菜单 | `QPlatformTheme` 可创建 `QPlatformMenuBar`、`QPlatformMenu`、`QPlatformMenuItem`，默认工厂可返回空。菜单栏只接收子菜单。平台项承载标题、图标、子菜单、菜单角色、可见、启用、勾选和单个快捷键，并发出 `activated()` 和 `hovered()`。调用对应的 `syncMenuItem()` 或 `syncMenu()` 同步属性。 | 使用平台工厂及父菜单的 `createMenuItem()`、`createSubMenu()`，以 `QWindow` 绑定菜单栏或定位原生弹出菜单。各对象和连接由适配器管理。`setNativeContents(WId)` 是平台扩展点，没有通用的 Quick Item 或 QWidget 工厂语义。源码 `src/gui/kernel/qplatformmenu.h`、`qplatformtheme.cpp`、`src/plugins/platforms/cocoa/qcocoamenu*.mm`。 [Qt Platform Abstraction](https://doc.qt.io/qt-6.11/qpa.html) |

Cocoa 使用焦点窗口对应的菜单栏，并可在缺少窗口菜单栏时使用未绑定窗口的全局菜单栏。它会按菜单角色合并 About、Preferences 和 Quit，且只有单组合键写入 AppKit 的 key equivalent。Quick 的 Qt 6.11.2 原生菜单同步路径使用 `TextHeuristicRole`，可见属性同步在 `QQuickNativeMenuItem::sync()` 中被注释，`QQuickNativeIconLoader::toQIcon()` 使用主题名和源图像，未应用 `icon.color`。这些是直接使用 QPA 可避开的 Quick 代理限制。Cocoa 本身的焦点、模态及角色行为仍由平台实现决定。源码 `qcocoamenubar.mm`、`qcocoamenuitem.mm`、`qquicknativemenuitem.cpp`、`qquicknativeiconloader.cpp`。

## DiffScope 使用场景

| 场景 | 现有路径 | 重构后的入口 |
| --- | --- | --- |
| 全局和窗口作用域 | `CoreInterface` 和 `ActionWindowInterfaceBase` 分别创建 `QuickActionContext`。各窗口 AddOn 注册 QML 集合。窗口接口清单加载结束时刷新布局。设置保存后，显式通知布局或键位变更。 | 全局和每个窗口分别拥有通用上下文。视图适配器接收目标窗口的上下文，应用层控制全局入口及活动窗口路由。 [CoreInterface](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/core/CoreInterface.cpp) · [窗口接口](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/windows/ActionWindowInterfaceBase.cpp) · [配置更新](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/internal/settings/ActionConfiguration.cpp) |
| 项目条目选择器 | `ItemSelectorDialog` 在 Widgets 对话框内嵌 `QQuickWidget` 加载 `ItemSelectorMenuLayer.qml`。右键时先设置 DSPX 选择，再根据对象类型和场景选择编辑器的布局根，用 Quick `Popup.Window` 打开。 | 根据相同布局根从所属项目窗口上下文生成 `QMenu`。右键位置使用 Widgets 事件的全局位置，键盘菜单键使用焦点条目位置。保留选择更新和现有编辑场景，再移除选择器专用 Quick 菜单层。 [选择器实现](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/internal/itemselector/ItemSelectorDialog.cpp) · [选择器菜单层](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/qml/controls/ItemSelectorMenuLayer.qml) |
| 最近文件、脚本和其他动态菜单 | 最近文件及批处理菜单用 QML `Instantiator` 将各自的模型行变成 Quick 动作并手工插入。导入导出、项目窗口导航和工作区也有动态菜单。 | AddOn 将已有模型或领域对象映射为运行时菜单节点，沿用原打开、执行和重载方法。Quick 菜单、Widgets 菜单、QPA 和全局搜索观察同一批子节点。 [最近文件](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/qml/actions/RecentFileAddOnActions.qml) · [批处理](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/batchprocess/qml/actions/BatchProcessActions.qml) · [导入导出](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/importexportmanager/qml/actions/ProjectImportExportActions.qml) |
| 命令触发与搜索 | `FindActionsModel` 从窗口 Quick 登记表取 ID，实例化并缓存组件以识别 `QQuickAction` 或 `QQuickMenu` 和启用状态。选中菜单后，`execQuickPick(QQuickMenu *)` 才按当前层列出条目。`ActionHelper` 在按 ID 触发时另外实例化 Quick 动作。 | 直接查询、订阅和触发运行时条目。全局搜索索引嵌套叶子，仍可按菜单进入对应子列表。MIDI、脚本和窗口接口的按 ID 触发都使用同一路径。 [命令面板](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/internal/actions/FindActionsModel.cpp) · [ActionHelper](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/internal/actions/ActionHelper.cpp) |
| 菜单栏及定制组件 | 首页与项目窗口向 UIShell 的 Quick `MenuBar` 插入菜单。工作区面板、欢迎向导页、附加轨道、工具栏和状态栏部分条目依赖 QQmlComponent 及 `ActionInstantiator` 附加元数据。 | macOS 主菜单由 QPA 直接实现，Quick 继续实现独立菜单和其他视觉容器。定制组件由各自适配器按容器创建，标题、说明及属性由通用元数据接口提供。 [首页](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/libs/application/uishell/src/qml/HomeWindow.qml) · [项目窗口](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/libs/application/uishell/src/qml/ProjectWindow.qml) · [附加轨道](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/visualeditor/qml/AdditionalTrackNavigator.qml) |

## 项目结构与依赖

以下路径相对于 QActionKit 子模块。公共头沿用 `qak_add_library` 的同步安装路径，私有实现使用 `_p.h` 与私有包含路径。

```text
src/
  core/                          QAKCore / QActionKit::Core
    actionregistry.*             扩展、目录、布局与配置
    actioncontext.*              窗口级运行时登记、元数据解析和触发
    runtimeaction.*              命令对象
    runtimemenu.*                应用提供的动态子菜单
    actionmenumodel.*            布局的运行时投影
    actionpresentation.h         解析后的展示元数据
    actionicon.*                 图标源、状态变体与着色参数
  widgets/                       QAKWidgets / QActionKit::Widgets
    widgetactionbinder.*         QMenu、QMenuBar、QToolBar 与布局绑定
  quick/                         QAKQuick / QActionKit::Quick
    quickactioncollection.*      QML 运行时登记
    quickactionitem.*            QQmlComponent 登记
    quick*instantiator.*         Quick 菜单与普通对象的生成
    quickactiontypes_p.h         Core 类型的 QML 声明
  platform/                      QAKPlatform / QActionKit::Platform
    platformmenuadapter.*         以 QWindow 为入口的原生菜单绑定
  tools/aec/                     静态清单编译器
```

`QAKCore` 的公共依赖为 `Qt::Core` 和 `Qt::Gui`。现有 AEC、`ActionFamily`、`ActionRegistry`、目录模型与布局编辑模型仍属于 Core 一侧。Core 私有实现负责布局投影和共用的 URL、遮罩到 `QIcon` 转换。Widgets、Quick 和 Platform 各自链接 Core。Qt Widgets 类型只出现在 Widgets 接口，Qt QML 及 Qt Quick 类型由 Quick 适配器使用，QPA 头和 Cocoa 对应行为由 Platform 私有实现处理。DiffScope 的业务对象由现有插件和 AddOn 所有，例如最近文件由 `coreplugin` 提供，脚本由 `batchprocess` 提供。

在 QActionKit 根配置增加 `QACTIONKIT_BUILD_PLATFORM`，默认关闭，由 DiffScope 的 macOS 配置启用。使用现有 `qak_add_library` 导出 `QActionKit::Platform`，由该目标使用 Qt Gui 私有目标获取 QPA 头和链接依赖。安装包通过 `find_package(QActionKit COMPONENTS Platform)` 选择此后端，导出静态库时一并解析所需的 Qt 私有依赖。Quick 继续使用 `import QActionKit`，在 `QAKQuick` 内将 Core 的 QObject 类型注册给 QML。当前构建结构见 [目标安装逻辑](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/CMakeLists.txt) 和 [包配置模板](https://github.com/stdware/qactionkit/blob/d80b87f00d4f31ea0600d631b1bac6cdddc307ed/src/QActionKitConfig.cmake.in)。

## 运行时注册与公共 C++ 接口

`ActionContext` 承担运行时登记，同时保持与 `ActionRegistry` 的关联。应用 AddOn 或窗口拥有提供者和业务状态，注册项绑定 QObject 生命周期，允许显式注销。QML 可用对象属性绑定和触发信号，C++ 可用相同的运行时接口注册并连接业务方法。`QAKCore` 的公开接口依赖 Qt Core 和 Qt Gui。QQmlComponent 工厂、Widgets 工厂及 QPA 工厂由对应适配器提供类型化入口。

| 运行时条目 | 接口语义 |
| --- | --- |
| 命令 | 注册窗口内的稳定 ID、`enabled`、`visible`、`checkable`、`checked`、文本及图标覆盖，以及触发方法。命令可独立存在于上下文，通过 ID 调用或进入搜索。注册项也可以引用一条静态声明，使同一 ID 可出现在多个静态位置并参与配置。 |
| 动态子菜单 | 注册菜单的标题、图标、可见和启用状态，及有序、可观察的子节点列表。节点可引用已有命令，或包含提供者生成的命令、子菜单或分隔符。子节点以提供者稳定键标识，例如脚本 ID 加脚本命令 ID。模型增删和移动时保持键稳定，键的作用域为提供者。 |
| 后端组件 | 注册按后端和容器种类匹配的工厂或现有对象引用。通用层保留 ID、元数据、出现位置和后端标记，具体对象由匹配的适配器直接接收。 |

显式覆盖使用可区分「继承」与「空值」的属性。命令文本取运行时完整名称或静态 `text()`。菜单与工具栏依次取运行时短名称、运行时完整名称、静态 `shortText()`。图标依次取运行时覆盖、`ActionFamily` 的用户覆盖和当前主题图标。描述与类别采用相同的继承语义。无清单的命令或动态子项直接提供所需的文本和图标。快捷键由 `ActionRegistry::actionShortcuts()` 提供，动态菜单中的匿名叶子默认没有快捷键，可通过引用已登记命令使用其键位。语言、键位、主题或注册项变更后，使用同一套解析结果通知各消费者。

静态布局根、Group、插入锚点和用户改动继续由 `ActionRegistry` 管理。运行时登记提供实现及当前数据。已声明的 Action 布局引用可解析为命令或非触发型条目，`triggerable` 继续约束静态快捷键配置。动态菜单的种类由注册项决定，DiffScope 的 `componentType` 菜单分类可以移除。其动态子项无需 AEC 声明，也不参与布局编辑器的节点计算。没有运行时实现的命令引用不生成可点击的空命令。独立注册且未被静态布局引用的动作仍可被主动查询和调用。

运行时菜单投影按需解析布局根，展开 Group，并将每个出现位置关联到运行时对象。动作 ID 标识业务命令，出现位置的键区分菜单、工具栏和不同父项中的实例。子菜单和组件实例有各自的后端所有权。结构变更发送插入、移除、移动和重置信号，属性变更走属性通知。初期对静态布局整体改动允许重置受影响的根，普通启用、勾选、标签及图标变化及时更新既有对象。后端按容器能力过滤条目后整理首尾及重复分隔符，伸缩项由支持的普通容器接收。

以下签名为接口草案。代码片段省略导出宏、PImpl、属性声明和相同模式的访问函数。

| 公共类型 | 接口及使用方 |
| --- | --- |
| `RuntimeAction`，新增 | QObject 命令。`actionId`、`enabled`、`visible`、`checkable`、`checked` 和文本覆盖可写并带变更通知。C++ 使用 `setTextOverride()`、`resetTextOverride()` 等访问函数。`setIconOverride(ActionIcon)` 覆盖图标，`resetIconOverride()` 恢复继承。`menuRole` 使用 Qt Gui 的 `QAction::MenuRole` 枚举声明原生角色。`trigger(QObject *source = nullptr)` 返回是否提交激活，提交时发出 `triggered(QObject *source, bool requestedChecked)`。 |
| `RuntimeMenu`，新增 | QObject 动态子菜单。提供 `actionId`、标题和图标覆盖、`enabled`、`visible`。`entries()` 返回当前有序列表，`setEntries()` 一次发布一批修改并发出 `entriesChanged()`。支持叶子动作、通过 ID 引用的动作、递归子菜单和分隔符。 |
| `ActionContext`，重构 | 窗口或应用级命令登记。`registerAction()`、`registerMenu()` 及对应的注销函数管理当前登记。`action(id)`、`menu(id)` 查询 ID。`registeredActions()`、`registeredMenus()` 枚举可供命令面板消费的对象。`trigger(id, source)` 供脚本、MIDI 与窗口接口使用。`layoutModel(rootId)` 提供可共享的布局投影，`menuModel(id)` 可从任意已登记的动态菜单创建根模型。 |
| `ActionPresentation`，新增 | 值类型，承载解析后的 `text`、`shortText`、`description`、`category`、`icon`、`shortcuts` 和清单扩展属性。后端以此值刷新展示。`ActionContext::presentation(id)` 查询已命名项目，`presentation(action)` 也解析动态叶子的运行时覆盖。 |
| `ActionMenuModel`，新增 | 只读 `QAbstractListModel`。一实例表示一个运行时容器的直接子项。C++ 通过 `entryAt(row)` 获取条目，QML 可用 `kind`、`actionId`、`action`、`submenu`、`presentation`、`enabled`、`visible` 角色读取。 |
| `ActionIcon`，扩展 | 保留 URL 和状态变体接口，加入 `QIcon` 输入、遮罩及着色策略。两者都是普通值类型，按值交给运行时对象和展示元数据。 |

### 登记、所有权与触发

```cpp
class ActionContext : public QObject {
public:
    explicit ActionContext(ActionRegistry *registry, QObject *parent = nullptr);

    bool registerAction(RuntimeAction *action);
    bool registerMenu(RuntimeMenu *menu);
    void unregisterAction(RuntimeAction *action);
    void unregisterMenu(RuntimeMenu *menu);
    RuntimeAction *action(const QString &id) const;
    RuntimeMenu *menu(const QString &id) const;
    QList<RuntimeAction *> registeredActions() const;
    QList<RuntimeMenu *> registeredMenus() const;
    bool trigger(const QString &id, QObject *source = nullptr);

    ActionPresentation presentation(const QString &id) const;
    ActionPresentation presentation(const RuntimeAction *action) const;
    ActionMenuModel *layoutModel(const QString &rootId);
    ActionMenuModel *menuModel(const QString &id);
    void setIconTheme(const QString &theme);
    void setShortcutHost(QObject *window);

Q_SIGNALS:
    void registrationsChanged();
    void presentationChanged();
};
```

窗口负责创建 `ActionContext` 并通过现有 registry 的上下文登记接收配置刷新。登记、模型变更和触发均在 GUI 线程提交。命令和动态菜单由 AddOn 或 QML 集合持有，`ActionContext` 观察其销毁并按登记实例注销。已登记的命令或菜单的 `actionId` 在该次登记中保持固定。命令和菜单共用 ID 空间，重复登记返回 `false`，注销按对象身份生效。支持没有清单声明的直接调用命令。若有清单且 `isCommand()` 为假，相同 ID 用于菜单或组件登记。每个窗口显式选择自己的 `ActionContext`，全局上下文的命令由应用层按需登记或路由。

`RuntimeAction::trigger()` 校验目标仍有效且启用，再发出一次 `triggered`。`requestedChecked` 对可勾选项是当前勾选值的反值，由绑定的业务状态确认并传播。例如一组时间显示模式通过同一个模式属性计算各自的 `checked`。由命令自身持有勾选值时，处理函数可调用 `setChecked(requestedChecked)`。Widgets 与 Quick 代理可能在发出激活信号前切换自身状态。适配器忽略代理的勾选反馈，将激活路由至命令，并在调用后从命令重新同步代理。菜单分支和命令面板同时确认出现位置仍关联该登记实例，然后触发；关闭菜单期间排队的调用也使用此检查。

下面演示由项目窗口 AddOn 登记项目条目选择器命令。标题、说明和默认快捷键由对应静态声明解析。

```cpp
auto *action = new QAK::RuntimeAction(this);
action->setActionId(QStringLiteral("org.diffscope.core.edit.itemSelector"));
connect(action, &QAK::RuntimeAction::triggered, this, [this] {
    showItemSelector();
});
actionContext->registerAction(action);
```

### 动态菜单的数据接口

`RuntimeMenu::Entry` 是带局部稳定键的值记录。构造函数 `Entry::action(key, action)` 引用提供者持有的 `RuntimeAction`，`Entry::actionReference(key, id)` 引用当前上下文的登记，`Entry::submenu(key, menu)` 引用下一层动态菜单，`Entry::separator(key)` 提供排序中的分隔符。`setEntries(QList<Entry>)` 原子替换列表，校验同级键唯一和子菜单引用无环，返回是否接受。条目中的对象引用随 QObject 销毁失效并通知观察者。提供者拥有对象，可复用同一键与对象来变更显示顺序或标题。父菜单由 `ActionContext` 按 ID 登记，动态叶子通过父菜单路径和局部键访问。

```cpp
auto *menu = new QAK::RuntimeMenu(this);
menu->setActionId(QStringLiteral("org.diffscope.core.file.openRecentFile"));
actionContext->registerMenu(menu);

QList<QAK::RuntimeMenu::Entry> entries;
for (const auto &file : recentFiles) {
    auto *action = recentFileAction(file);
    entries.append(QAK::RuntimeMenu::Entry::action(file.stableKey, action));
}
entries.append(QAK::RuntimeMenu::Entry::separator(QStringLiteral("clearSeparator")));
entries.append(QAK::RuntimeMenu::Entry::action(QStringLiteral("clear"), clearRecentFilesAction));
menu->setEntries(entries);
```

示例中的 `recentFileAction(file)` 从 AddOn 的文件身份映射中取得或创建命令，设置文件名称、路径、菜单内短名称和打开回调。文件序号只用于当前菜单。最近文件模型发生增删或重排后重新发布 `entries`，并释放已移除的命令。批处理沿用同一接口，以脚本及脚本命令的标识发布条目。提供者按现有业务权限与窗口作用域计算动作的启用状态。

### 后端组件登记

后端提供类型化函数，内部通过 `ActionContext::registerPresentation(id, backendKey, payload, owner)` 登记 QObject 载荷。匹配适配器以 `presentationPayload(id, backendKey)` 获取该后端的载荷。组件描述由后端保管，Core 仅观察 `owner` 和载荷的生命周期。对同一个 ID 可登记多个后端的组件，也可以同时登记一个通用命令，匹配的组件在该后端优先呈现。组件可查询并绑定该命令，其内部对象的构造和交互由原工厂处理。

`QAKQuick` 的 `registerQuickComponent(context, id, component, owner)` 接收 `QQmlComponent *`。`QAKWidgets` 的 `WidgetActionBinder::registerWidgetFactory(context, id, owner, factory)` 接收 `std::function<QWidget *(QWidget *)>`，`registerActionObject(context, id, owner, action)` 接收现有 `QAction *`。工厂产物归出现位置的生成器或 Qt 容器所有，外部 `QAction` 仍由其原所有者管理。已有对象需符合目标 API 的复用规则，例如同一个 `QAction` 在同一容器中只能出现一次，需要多个实例时使用工厂。QPA 自定义载荷留在 Platform 适配层，由当前 Qt 版本的原生工厂接收。应用层的原生菜单入口以 `QWindow`、`QRect` 和通用模型为参数。

## 静态布局到运行时模型

`ActionContext::layoutModel(rootId)` 按需建立并缓存布局根模型，由上下文持有。同一项目的 Quick 和 Widgets 可以同时绑定同一个根模型。`menuModel(id)` 从登记的 `RuntimeMenu` 直接构造根模型，供完全由应用生成的独立弹出菜单使用。模型中每一行对应一个出现位置，保存 `kind`、位置键、可选的注册 ID、动作引用、解析后的展示元数据，以及子菜单的模型引用。Core 保存通用数据，后端按位置键保存实例。

```cpp
class ActionMenuModel : public QAbstractListModel {
public:
    enum class Kind { Command, Submenu, Separator, Stretch, Component };

    struct Entry {
        Kind kind;
        QString positionKey;
        QString actionId;
        QPointer<RuntimeAction> action;
        QPointer<ActionMenuModel> submenu;
        ActionPresentation presentation;
        bool enabled;
        bool visible;
    };

    ActionContext *context() const;
    ActionPresentation presentation() const;
    Entry entryAt(int row) const;
};
```

`presentation()` 返回容器自身的标题和图标等展示信息，变更时发出 `presentationChanged()`。`entryAt()` 使用当前有效的行号。观察者定位已有实例时使用 `positionKey`，并将其视为不透明值。子模型随承载该子菜单的行存在，绑定器在父模型的行移除期间解除对子模型的订阅。布局根模型曾经存在而后随扩展卸载时，当前观察者会收到模型清空的通知。

构建过程如下。

1. 从 `ActionRegistry::layouts().adjacencyMap()` 取得已合并插件插入及用户改动的布局快照。以 `rootId` 取其直接子项，元数据通过 `actionInfo(id)` 查询。无效根 ID 返回空的模型指针，已声明且暂时无项目的根返回行数为零的模型。
2. 保持当前顺序处理 `ActionLayoutEntry`。`Action` 引用按 ID 查找命令、动态菜单或组件登记，缺少有效登记时略过。静态 `Menu` 生成子模型并解析同 ID 下的布局。`Group` 在同一层展开其子项，并产生分组分隔候选。`Separator` 和 `Stretch` 分别生成对应行。动态菜单按 `RuntimeMenu::entries()` 生成子模型，并在其中解析 ID 引用或直接对象引用。
3. 为行计算位置键。静态位置由根、祖先菜单或 Group 的出现路径、条目 ID 和同级出现序号组成。动态位置由菜单的出现路径及提供者局部键组成，行号变化时保持位置键。分隔符和伸缩项也有各自的位置键。递归路径记录当前祖先，避免对子菜单实例化循环。一个命令引用可以出现在多个位置，仍指向同一个 `RuntimeAction`。
4. 应用运行时与 registry 的元数据优先级，计算条目的 `enabled` 和 `visible`。祖先子菜单禁用时，该位置的子命令也不可用。沿根发布行及子模型，保留分隔候选供后端按可见性和能力规范化。

由 `menuModel(id)` 请求模型时，依登记 ID 直接执行动态菜单的分支解析。从该菜单本身的 `entries()` 开始遍历，后续的行生成及更新使用同一路径。

例如 `org.diffscope.core.mainMenu` 的 File 菜单由静态 `Menu` 生成。其打开文件的 Group 展开后，`org.diffscope.core.file.openRecentFile` 这个 Action 引用解析为已登记的动态子菜单。菜单标题继承静态清单，子模型取最近文件提供者的当前列表。插件插入和布局编辑可以移动整个入口，提供者仍决定菜单内文件的排序。

动态结构的 `entriesChanged()`、命令的属性通知、对象注销和 registry 的 `updateContext(ActionElement)` 都进入 `ActionContext`。上下文按被引用的 ID 或菜单对象定位受影响的模型，重算相应的直接子项。属性变化发送 `dataChanged()`。后端载荷按 ID 增删或替换时，受影响的行也发出变更信号，绑定器重新选择具体对象或通用代理。动态行按位置键计算移除、插入及移动，对应 Qt 模型的行信号。模型在发出增减信号前完成当前批次的解析，并按 Qt 模型协议逐步应用变更。对于插件清单或用户布局的整体刷新，可在受影响根发布 `modelReset()`。文本、图标、键位和主题只重算展示数据，活动后端实例继续读取同一模型。

## 运行时模型到后端

各适配器在绑定时遍历 `ActionMenuModel`，并按出现位置保存已生成的对象。先根据目标能力和 `visible` 计算可见的行序列，再移除开头、末尾及连续的分隔符。适配器维护模型位置到目标插入位置的映射。收到行通知后按位置键插入、移除或移动实例。收到 `dataChanged()` 后，仅更新对应的代理及受可见性影响的分隔符。根模型重置时重建该容器。销毁或更换绑定时，先断开模型订阅，从容器移除受管实例，再按该端的所有权规则释放。调用方可在受管项之外维护容器自身的内容，绑定器以已插入对象定位其范围。

| 模型行 | Widgets | Quick | QPA |
| --- | --- | --- | --- |
| 命令 | `QAction` | Quick `Action`。普通 Item 容器可用其生成按钮或其他委托 | `QPlatformMenuItem` |
| 子菜单 | `QMenu`，以 `menuAction()` 安装到父容器 | `Menu`，用子模型填充，再插入父菜单或菜单栏 | `QPlatformMenu`。父容器为菜单时使用连接子菜单的 `QPlatformMenuItem` |
| 分隔符 | 菜单、工具栏各自的分隔项 | 可配置的 `separatorComponent` | `QPlatformMenuItem::setIsSeparator(true)` |
| 伸缩项 | 工具栏的扩展控件或布局的 stretch | `stretchComponent` | 原生菜单无对应项 |
| 定制组件 | `QWidgetAction`、现有 `QAction` 或由普通布局接收的 `QWidget` | 原始 QQmlComponent 生成的 `Action`、`Menu` 或 Item | 匹配原生适配器所声明的载荷 |

如同一 ID 有通用命令和匹配组件，工厂返回的对象直接安装到对应容器。该对象的业务行为由工厂或对通用命令的显式绑定提供。通用元数据可用于自定义组件的标题、说明和图标绑定。只有组件登记且目标端缺少对应工厂时，该位置省略。菜单栏筛选适合顶层呈现的子菜单或原生菜单组件。

### Widgets 公共接口与使用示例

新增 `<QAKWidgets/widgetactionbinder.h>`。`WidgetActionBinder` 是 QObject，一个实例绑定一个目标。提供 `bind(QMenu *, ActionMenuModel *)`、`bind(QMenuBar *, ActionMenuModel *)`、`bind(QToolBar *, ActionMenuModel *)`、`bind(QBoxLayout *, ActionMenuModel *)` 和 `unbind()`。向菜单和工具栏插入时，按后续受管项调用 `insertAction(before, action)` 或 `insertMenu(before, menu)`。普通 Widgets 布局以 `insertWidget()` 安装工厂结果，可用绑定 `QAction` 的工具按钮表现通用命令。分隔符和伸缩项由各容器处理。

代理自身的 `triggered` 连接到运行时激活入口，`changed` 和 `toggled` 不反写业务状态。嵌入式组件由 `QWidgetAction::createWidget(parent)` 按实际控件容器创建。子菜单按出现位置实例化，使相同布局出现在两个目标时各自拥有菜单与子项。

项目条目选择器将实际选中的对象映射到静态布局根。以下片段使用 Clip 的条目菜单作为示例。`globalPos` 来自 Widgets 上下文菜单事件，或由视图焦点条目的位置计算。

```cpp
auto *menu = new QMenu(this);
auto *binder = new QAK::WidgetActionBinder(menu);
auto *model = projectActionContext->layoutModel(
    QStringLiteral("org.diffscope.core.clipItemContextMenu"));
binder->bind(menu, model);
connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
menu->popup(globalPos);
```

对于普通 Widgets 布局，应用可把一个已有静态位置绑定到控件工厂。以下 `statusLayout` 是目标 Widgets 容器的 `QBoxLayout`，`statusText()` 由应用提供。

```cpp
QAK::WidgetActionBinder::registerWidgetFactory(
    actionContext, QStringLiteral("org.diffscope.core.statusText"), this,
    [this](QWidget *parent) { return new QLabel(statusText(), parent); });
binder->bind(statusLayout, actionContext->layoutModel(
    QStringLiteral("org.diffscope.core.mainStatusBar")));
```

### Quick 公共 QML 接口与使用示例

| QML 类型 | 草案接口 |
| --- | --- |
| `ActionContext`，C++ 提供的类型 | 作为窗口接口属性公开。可从 QML 调用 `action(id)`、`trigger(id, source)` 和 `menuModel(id)`，实例由窗口创建。 |
| `RuntimeAction`，新增 | 对应 Core 命令对象。公开 `actionId`、`enabled`、`visible`、`checkable`、`checked`、`menuRole` 和覆盖属性，有相应的变更通知。QML 的 `textOverride` 等覆盖属性用 `null` 恢复继承，空字符串表示显式空文本。`triggered(source, requestedChecked)` 提供激活。 |
| `RuntimeMenu`，新增 | 对应 Core 动态子菜单。提供标题和图标覆盖、`enabled`、`visible`、`actionId` 和只读 `count`。供 QML 调用的 `insertAction(index, key, action)`、`insertActionReference(index, key, actionId)`、`insertMenu(index, key, menu)`、`insertSeparator(index, key)` 和 `removeEntry(key)` 复用 C++ `setEntries()` 的改动与校验路径。 |
| `ActionCollection`，重构 | 具有 `context: ActionContext` 与默认 `data` 列表。完成创建后注册 `RuntimeAction`、`RuntimeMenu` 和 `ActionItem`。上下文变化时先从原作用域解除登记，再进入新作用域。C++ 创建 QML 集合时可通过 QQmlComponent 初始属性传入 `context`。 |
| `ActionItem`，组件登记 | `actionId` 和默认 `actionComponent: Component`。适用于工具栏控件、面板、向导页及其他 Quick 专有对象。 |
| `ActionInstantiator`，生成 | `context` 和 `actionId` 选择一个静态布局根，也可通过 `model: ActionMenuModel` 直接绑定动态菜单的投影。显式提供的 `model` 优先。`menuComponent`、`separatorComponent` 和 `stretchComponent` 配置模板。通过 `count`、`objectAt(index)`、`objectAdded(index, object)`、`objectRemoved(index, object)` 输出对象，供 `ObjectModel` 或其他容器挂载。附加属性公开 `id`、`text`、`description`、`toolTip`、`icon`、`shortcuts`、`attributes` 及关联的 `runtimeAction`。 |
| `MenuActionInstantiator`、`MenuBarActionInstantiator`，生成并绑定 | 共用上述模型选择与模板接口。`target` 分别接受 `Menu` 或 `MenuBar`，缺省使用兼容的父对象。 |

Quick 适配器将运行时行实例化为合适的 Qt Quick Controls 对象。语义动作的属性由绑定器同步，菜单和工具按钮通过普通 QML `Action` 接口消费代理。工厂载荷按 `QQmlComponent::creationContext()` 创建，关联的通用展示属性在 QML 绑定需要时即可读取。适配器为普通容器发出对象信号，接收容器决定视觉父项。对于菜单，适配器选择 `insertAction()`、`insertMenu()` 或 `insertItem()`。移动或手动释放自有对象时使用 `take*()`，永久删除交给相应的 `remove*()` 或适配器释放，具体选项取决于实例的所有权。C++ 类型转换集中在 `QAKQuick` 的生成代码。

下例演示用 QML 登记项替代前文的 C++ 项目条目选择器命令，并在同一上下文登记工具栏的数字时钟。布局中的命令可由其他后端消费，项目工具栏的 `ActionInstantiator` 在数字时钟位置实例化此处登记的 QML 组件。

```qml
ActionCollection {
    context: projectWindow.windowHandle.actionContext

    RuntimeAction {
        actionId: "org.diffscope.core.edit.itemSelector"
        onTriggered: Qt.callLater(() => itemSelectorAddOn.showItemSelector())
    }

    ActionItem {
        actionId: "org.diffscope.core.widget.digitalClock"
        actionComponent: Component {
            DigitalClock {
                text: timelineAddOn.musicTimeText
            }
        }
    }
}

ActionMenu {
    MenuActionInstantiator {
        actionId: "org.diffscope.core.clipItemContextMenu"
        context: projectWindow.windowHandle.actionContext
    }
}
```

### QPA 公共接口与使用示例

新增 `<QAKPlatform/platformmenuadapter.h>`。`PlatformMenuAdapter` 持有一次原生绑定。`bindMenuBar(QWindow *window, ActionMenuModel *model)` 安装菜单栏，`window == nullptr` 时安装应用级菜单栏。`bindPopup(ActionMenuModel *model)` 准备独立原生菜单。`popup(QWindow *window, const QRect &anchor)` 使用相对于父窗口的锚点，`dismiss()` 关闭弹出菜单，`unbind()` 解除绑定。绑定函数返回 `bool` 表示平台工厂是否可用且绑定成功。调用方根据返回值选择是否使用 Quick 或 Widgets 的菜单入口。

实现中从平台主题创建菜单栏或根菜单。从父容器的 `createMenu()`、`createSubMenu()` 和 `createMenuItem()` 生成各级对象。创建后设置文本、图标、启用状态、勾选状态和显式菜单角色，再用 `before` 对象定位插入。可见性及状态增量通过插入、移除和 `syncMenuItem()` 或 `syncMenu()` 同步。Cocoa 的 About、Preferences 和 Quit 角色由 DiffScope 登记命令时声明，普通条目默认使用 `NoRole`。本地 `activated()` 连接到运行时激活入口，执行前验证位置及登记。在原生事件栈之外分派可能销毁菜单或关闭窗口的业务调用。

以下示例在实际 `QWindow` 上安装项目菜单栏。首页以 `org.diffscope.core.homeMenu` 选择对应布局根。无窗口菜单使用应用级上下文和对应的布局根，由应用选择只在无窗口场景有效的命令。

```cpp
auto *adapter = new QAK::PlatformMenuAdapter(windowInterface);
auto *model = projectActionContext->layoutModel(
    QStringLiteral("org.diffscope.core.mainMenu"));
if (adapter->bindMenuBar(projectWindow, model)) {
    return;
}
useQuickMenuBar();
```

### 快捷键分派

`ActionContext::setShortcutHost()` 接收当前作用域的快捷键宿主。Quick 窗口提供 `QWindow *`，Widgets 窗口提供 `QWidget *`，各自通过 Qt 6 `QShortcut` 的相应焦点规则分派。一个命令在一个宿主内使用一组 `QShortcut::setKeys()`；键位和命令状态变化更新该对象。窗口附属的临时菜单复用该上下文和宿主。

Widgets 及 Quick 的呈现代理从 `ActionPresentation::shortcuts` 显示主快捷键。Widgets 的菜单可将本地化快捷键附加到菜单显示文本的制表位，`QAction` 代理的快捷键字段保持为空。Quick 的菜单委托通过附加属性读取快捷键，SVSCraft 的快捷键显示据此调整，`Action.shortcut` 代理属性专用于自身需要注册快捷键的独立透传组件。可见的原生菜单栏可在 Cocoa 认领原生支持的单组合键，并设置到相应 `QPlatformMenuItem`。同一宿主的 Qt 快捷键列表排除已认领的键，其余键位例如多组合键仍由 Qt 分派。认领信息随原生绑定、键位和出现位置更新。系统菜单角色的保留键及原生 `ShortcutOverride` 交互由 Platform 实现处理，源码入口为 `qcocoansmenu.mm` 与 `qnsview_menus.mm`。

## 图标适配

扩展 `ActionIcon` 以保留图标的输入形式，例如 URL 及尺寸提示、现成 `QIcon`、按 `enabled` 和 `checked` 区分的资源。颜色策略包括后端默认 `Automatic`、保留原色 `Original`、源图 alpha 着色和独立遮罩着色。独立遮罩按源图及目标尺寸对齐，遮罩内按透明度叠加着色，遮罩外保留源色。macOS QPA 将 `Automatic` 图标交给 AppKit 模板着色。菜单高亮属于 `QIcon::Mode` 的语义，与命令勾选的 `QIcon::State` 分别处理。 [QIcon](https://doc.qt.io/qt-6/qicon.html) · [QIconEngine](https://doc.qt.io/qt-6/qiconengine.html)

公开接口保留 URL 构造函数及 `addUrl(url, size, enabled, checked)`，新增 `ActionIcon(const QIcon &icon)`、`setIcon(icon, enabled, checked)`、`setTint(color)`、`setTintMask(maskUrl, color)`、`setOriginal()` 和 `clearTint()`。各着色设定替换当前颜色策略。`setOriginal()` 选择保留原色，`clearTint()` 恢复后端默认策略。对图标引擎专有的 URL，可以用 `setImageResolver()` 提供接收 URL、逻辑尺寸及 DPR 的图像解析函数。清单的 `currentColor` 省略时使用后端默认策略，指定透明色时使用原色，有效的非透明色用于源 alpha 着色。Quick 与 Widgets 通过各自的内部接口读取状态资源，公开 `ActionIcon` 接口不暴露 `QQuickIcon`。

```cpp
QAK::ActionIcon icon(QUrl(QStringLiteral("qrc:/icons/edit.svg")));
icon.addUrl(QUrl(QStringLiteral("qrc:/icons/edit-checked.svg")), {}, true, true);
icon.setTint(foregroundColor);
action->setIconOverride(icon);
```

这个 C++ 命令可直接交给 Quick 菜单，Quick 代理接收当前状态的 URL 与颜色。应用已有原生图标时可使用 `action->setIconOverride(QAK::ActionIcon(nativeIcon))`。QML 端的 `iconOverride` 可接收 C++ 提供的 `ActionIcon` 值，也可接收 `{ source, color }`。声明独立遮罩时增加 `mask` URL。该字面量由 QAKQuick 转成同一个值类型，并在登记时解析相对 URL。传入 `null` 恢复清单或主题图标。

| 来源及目标 | 路径 |
| --- | --- |
| URL → 非原生 Quick | 选定当前状态的 URL。后端默认、原色和源 alpha 着色都直接设置 `icon.source`。后端默认使用控件样式，原色显式设置透明的 `icon.color`，源 alpha 着色设置指定的颜色。控件自身显式设置的颜色优先于动作代理的颜色。Qt 6.11.2 的 `QQuickIconImage::pixmapChange()` 使用 `CompositionMode_SourceIn` 着色。 |
| `QIcon` → Widgets 或 QPA | 在目标接受 `QIcon` 且没有额外着色要求时直接传递原值，保留图标引擎、规格和主题名。macOS QPA 对 `Automatic` 图标直接接收已标记 mask 的图标，并为其余图标生成 alpha 模板。 |
| URL → Widgets 或 QPA | `file:` 和 `qrc:` 资源使用 Qt 可读的文件名或资源路径。转换层可通过 `QIconEngine` 按目标尺寸和 DPR 延迟生成显式着色结果或系统模板。macOS QPA 默认从源图 alpha 生成系统模板并设置 `QIcon::isMask()`，Qt Cocoa 据此设置 `NSImage` 的 template 标记。指定实际颜色时传已合成的图标。 |
| `QIcon` 或独立遮罩 → Quick | 在 `QAKQuick` 内使用引擎级 `QQuickImageProvider`，依请求尺寸及当前状态读取 `QIcon` 或进行遮罩合成，再以 `image://` URL 交给控件。预着色结果避免控件重复应用颜色。 |

QML 引擎专有 URL 直接交给原引擎。需跨端显示时，来源可同时提供 `QIcon` 或从该资源按尺寸生成 `QImage` 的解析器。常见的 `file:` 和 `qrc:` 不需要应用额外登记解析器。

URL 状态变体优先取精确状态，缺少变体时使用默认图标。默认图标按启用未勾选、禁用未勾选、启用已勾选、禁用已勾选的顺序取首个已声明的资源。此顺序对应现有清单的解析顺序，并使运行时登记顺序不影响默认值。Quick 收到状态变化后更新 URL 或转换后的图标引用。Qt 6.11.2 的 Fusion 菜单可请求 `QIcon::On`，macOS 的 Widgets 菜单样式有路径只传 `Mode`。为统一显式状态表的选择，Widgets 与 QPA 适配器依据动作状态选定资源，再交由目标绘制。原样交付的现成 `QIcon` 保留目标端自身的 `Mode` 与 `State` 行为。Cocoa 普通菜单图像路径按启用和勾选状态请求 `QIcon`。源码 `qfusionstyle.cpp`、`qmacstyle_mac.mm`、`qcocoamenuitem.mm`、`qcoregraphics.mm`。

仅对确实发生的转换使用缓存。缓存键包括资源或 `QIcon` 修订、尺寸、DPR、状态及着色参数。主题和颜色变更使对应条目失效。`QAKQuick` 的图像提供器按引擎注册，释放时清除条目引用。需要 GUI 线程的图标引擎在 GUI 线程取图，异步请求可读取已生成的 `QImage`。Qt Quick 自带的原生菜单图标转换在当前版本会丢失颜色语义。需要同等图标效果的原生菜单使用 QPA 适配器，Quick 中的 `Popup.Item` 和 `Popup.Window` 使用普通 Quick 图标路径。

## 命令面板与动态列表

命令面板查询当前窗口登记的命令，并递归收集处于启用且可见分支中的动态叶子。对多个布局出现位置的同一命令按运行时键去重。显示完整名称、类别、说明、快捷键和必要的菜单路径。搜索数据加入子菜单路径及提供者关键词，例如最近文件的名称和路径、脚本的名称和说明。保留显式的命令面板排除策略，并对配置为排除的动态菜单应用到其子树。SVSCraft 命令面板继续通过现有模型角色实现显示和过滤。 [现有模型](https://github.com/diffscope/diffscope-project/blob/b3883fc99ea11ed58c749ec3ade89e3723ba5230/src/plugins/coreplugin/internal/actions/FindActionsModel.cpp) · [SVSCraft 过滤实现](https://github.com/diffscope/svscraft/blob/f971e83e7c6db03d61966eee86003aaa2a73b262/src/quickimpl/CommandPaletteProxyModel.cpp)

提供者以可脱离菜单读取的模型记录发布条目。最近文件行以文件身份定位，菜单内的编号只属于短文本。脚本行以脚本与命令的稳定标识定位，重载后从当前运行时查找对象。命令面板打开期间观察结构及状态变化，确认选择时以稳定键触发。历史记录可以继续记录静态 ID。动态项只有在提供者明确给出可持久化的动作键时进入跨会话历史。

`FindActionsModel` 首先遍历 `ActionContext::registeredActions()`，再遍历 `registeredMenus()` 及每个 `RuntimeMenu::entries()`，对 ID 引用调用 `action(id)`。遍历使用活动菜单路径与完整命令文本。菜单导航行保存菜单引用，搜索行保存它所属登记或动态路径、当前命令的弱引用及展示信息。观察上下文的登记、清单元数据和键位变化，同时订阅当前动态菜单的 `entriesChanged()` 及已收录命令的状态变化。接受选择时复制目标键和弱引用，异步触发前确认菜单路径仍可用且仍指向同一命令实例。单击导航行时，用相同的遍历逻辑限定到该菜单子树。

## 实施顺序与交付条件

1. 在 QActionKit 内建立通用登记、属性解析和布局投影，保留 AEC、现有布局编辑及快捷键配置。迁移普通 Quick 动作与定制组件实例化，集中 Quick 私有类型依赖。
2. 将最近文件、批处理和其他动态菜单逐项迁移为 AddOn 提供的运行时子树。将 `triggerAction()` 和命令面板迁移到通用接口，移除依赖 Quick 实例的搜索和触发路径，并删除已无用途的 `componentType` 判断。
3. 将 Widgets 容器接到同一投影，通过项目条目选择器交付首个 Widgets 上下文菜单。补齐图标着色、独立遮罩、状态变体及原值传递路径。
4. 增加可选 QPA 适配器，连接 macOS 首页、项目窗口和无窗口菜单栏。明确原生菜单角色及快捷键归属，避免 Quick 菜单栏与 QPA 在同一窗口同时接管系统菜单。

完成条件是同一个注册命令能在所属项目的 Quick 与 Widgets 菜单中共享状态和行为，最近文件和脚本可从命令面板直接搜索及触发，Quick 专有组件仍可交付给普通组件容器，macOS 系统菜单由 QPA 直接生成。macOS 菜单合并、焦点切换、模态窗口和键盘分派的行为依据本机 Qt 源码推导，本文没有运行时验证结论。
