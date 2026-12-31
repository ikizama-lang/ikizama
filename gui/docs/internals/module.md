# The module `ui` (`gui/src/module`, `gui/src/reactive`)

Notes for who works on what the programs see of the library: how it is made and what a change must not forget. The
tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `events.cpp`: The events given to the handlers of the items of the module ui.
- `inputitems.cpp`: The items of the module ui that take the input of the user: ui::MouseArea, ui::Flickable,
  ui::ScrollBar.
- `itemviews.h`: The views of the grouped properties of the items, as values of the module ui.
- `layoutitems.cpp`: The items of the module ui that place their children: the positioners, the layouts,
  ui::StackLayout.
- `shapes.cpp`: The rectangles and the texts of the module ui: ui::Rectangle, ui::Text.
- `windowdata.h`: The data of a ui::Window.
- `windows.cpp`: ui::Window: the windows of a program, their properties as targets of the bindings.

## The module

- U10: `gui/src/module/` ([gui/docs/module.md](../module.md)): the native module `ui` (`UiModule`: the items as
  host classes with the library's hierarchy, built by `ItemClass` in `items.cpp` (one declaration per property: type,
  getter/setter, `Meta`, documentation; the constructors take every writable property by name and `children`); values,
  enums and `ui::Key` in `values.cpp`; `support.h`); an item and its script instance are one object through an
  `ItemAttachment` of the item (`ScriptItem`: the instance and the handlers as `Traced`, traced by the trace function
  of `ui::Item`; the window traces its root); `ui::Window`, `ui::run()` (`VmThread::runEventLoop()`, nested,
  optional), `ui::quit()`, timers `ui::after`/`every` (`VmThread::startTimer()`: frame clock, fired before the frame
  of their tick, a timer started by a firing one counts from its due time; command `WakeAt` for the windows of the
  system); `ScriptLogic` (`scriptlogic.h`) runs a program: `ikizama-gui program.iki [args]`; a handler's runtime error
  is reported and the application goes on.
- Tests `moduletests.cpp` (scripts headless, `RecordingLogic` dumps the tree each frame); example
  `gui/examples/counter.iki` (reference `module/counter.png`).
- U18: `module/components.{h,cpp}`, the hidden functions of the components (`$bind` with given dependencies, `$add`,
  `$repeat`/`$select` as `DynamicChildren`, structural effects `ReactiveGraph::structure()` run before the bindings,
  `Delegate` undoes what an element made; `onCompleted` through `UiModule::addCompleted()`/`complete()`); the
  properties of the views (`anchors.margins`) are `ViewProperty` with keys of their own, a window is an `Observable`
  (`title`, `width`, ... bindable; `VmThread::setTitle/setSize/setResizable`, `commands::UpdateWindow`; a window is
  told to the main thread only when the thread waits, `tellWindows()`); the place of an item in its components
  `ItemAttachment::sources()` (`source=` in the tree, `source` in `drive`/MCP).

## The reactive core

- U13: the reactive core, `gui/src/reactive/` ([gui/docs/reactive.md](../reactive.md)): `ReactiveGraph`
  (push-pull: a write only marks, `updateBindings()`/`flush()` or a read through the graph evaluates, each binding
  once and after what it reads; dependencies recorded by `graph.read()` at each evaluation, or given,
  `graph.dependency()`, for U18; loops and bindings that do not settle are `ReactiveError`s to `setOnError()`; nodes,
  bindings and links in pools, a stable write allocates nothing), `Property<T>`, `Effect`, `batch()`; an item is an
  `Observable`: its properties are `ObservableProperty` descriptors (`ItemProperties`, `RectangleProperties`,
  `TextProperties`), and a setter calls `propertyWritten()` (a write by the program breaks a binding, as QML) and
  `propertyChanged()` (every change of the value its getter returns); a new bindable item property needs both.
  `Scene::setGraph()`: the bindings are updated in each round of `updateLayout()`; `VmThread::graph()` (one per VM
  thread, gone at the end of that thread) flushes before each frame (`settleGraph()`).

## The reactive core from the programs

- U14: the same from Ikizama, `gui/src/module/reactive.cpp` ([gui/docs/reactive.md](../reactive.md), "From
  Ikizama"): `ui::Property<T>` (a value of the script, or a property of an item from the view `item.properties`, one
  class per item class made by `ItemClass`), `ui::Signal<T>`, `ui::Connection`; dependencies found at run time. **A
  property of the module is declared with its `PropertyKey`** (`ItemClass::property(name, key, type, ...)`, read
  through the graph by `readProperty()`; `nullptr`: a constant or a view, whose getters call `track()`), and the C++
  item must tell the graph of every change of it (`assignProperty()` in the setter; `reportState()` of
  `MouseArea`/`Flickable` for what follows the input, before the signals). The functions of the bindings and of the
  handlers are traced through their object (`module/reactions.h`), never roots; every call into the script
  (`UiModule::call()`, `callConstant()`) is a batch. The errors of the GUI have codes `U0xxx`, catalog
  [gui/docs/errors.md](../errors.md): a new one goes there with a test (`GuiErrorCatalogTests`).
- Tests `bindingtests.cpp` (scripts run by `scriptrun.h`), `BindingTests.Benchmark`.

## The animations

- U15: the animations ([gui/docs/animations.md](../animations.md)): `reactive/easing.h` (curves by name, CSS's
  `cubic-bezier`, springs by duration and bounce, closed form), `reactive/animation.h` (`Animation` with loops and
  start/stop/pause/resume/complete/abandon, `PropertyAnimation` through an `AnimationTarget`, `PauseAnimation`,
  `SequentialAnimation`/`ParallelAnimation`, `Behavior`, `Animator`: the clock of a VM thread, `VmThread::animator()`,
  advanced at the start of each frame, `schedule()` (frames, wake), `later()`, `endFrame()` arms the behaviors; writes
  in `ReactiveGraph::keepingBindings()`, `hasObservers()`). **The render thread** runs an eased animation of the
  opacity, x, y, scale or rotation of an item that nothing observes: `Item::setChannelAnimation()` →
  `NodeProperties::animation` (`NodeAnimation`, `ChannelAnimation`, `TransformParts`), `SceneGraph::render(list,
  time)`, `Window::animating()` draws by itself; the VM wakes at the end (`scheduleWake()`); the item keeps its start
  value, `Item::shownValue()` gives the drawn one to the input, the tree and the reads (`readProperty()`). Animations
  wait in hidden windows (`events::WindowVisibility`) and for items in no window, also through their owner item
  (`Animation::setOwner()`); off with `Appearance::reducedMotion()` (`MotionPreference`, `platform/motion.h`).
- Module: `module/animations.cpp` (`ui::Motion`/`Ease`/`Spring`, `ui::Animation` and its classes as `ScriptObject`s
  with `ObjectProperty`s, bindable in trees through `targetOf()`/`dependencyOn()`/`connectChanges()`;
  `ui::behavior()`, `$behavior`; behaviors kept in `Reactions::behaviors`, every write path of a property asks
  `behaviorWrite()` first; running animations held by `UiModule::holdAnimation()` unless made in a tree; errors U0011,
  U0012).
- Tests: `animationtests.cpp` (virtual time), `animationscripttests.cpp`,
  `WindowedTests.RenderThreadAnimatesWhileTheVmThreadIsBlocked`, `gui/tests/apps/motion.iki` (images at fixed times:
  `ui::test::snapshot(name, wait: false)`; `snapshot` lets the animations that end finish, `settle()` ignores those
  that loop forever). Bench scenarios `animations`, `animations-vm`.

## The states

- U16: the states ([gui/docs/states.md](../states.md)): `module/states.h` (`StateGroup` in `Reactions::states`
  of an item or of a window: the first state whose `when` holds, else the one of `state`; its effect enters it,
  without a transition the first time, at the next flush of the graph (`choose()` and `setStates()` at once). The
  values are layers over the property, `PropertyOverride` in `Reactions::overrides` **of the object that has the
  property**: the base is its binding, suspended (`ReactiveGraph::suspend()`/`resume()`: a binding's function must
  test `detached()`, not `retired`, before it writes), or its value, or a size of the content (`Item::resetWidth()`,
  `resetImplicitWidth()`). A transition is a `BehaviorSlot` of `Reactions::transitions` (`beginTransition()` in
  `module/animations.cpp`): it takes the writes of the property (`behaviorWrite()`, before its own behavior) made in
  its frame and while it moves; `animatedEnd()` is where a property on its way goes (the base of a state entered
  then). The states of a delegate leave when it goes (`Delegate::states`)).
- In the compiler: `StatesMember`/`TransitionsMember` (`component.h`), the steps `States`, `Change`, `Transitions`,
  `Animate` of `ComponentExpr` (hidden functions `$states`, `$change`, `$transitions`, `$animate`; an object of the
  component named first in a path is resolved by `Builder::stateValues()`), `stepProperty()` shared by the values, the
  behaviors and the states; E0263–E0265, U0013; in the model `TreeMember::Kind::States`/`Transitions` with a block per
  state, `TreePosition::inState`/`stateName`. From a program `ui::State`, `ui::Transition`, `ui::change()`,
  `ui::animate()`, `item.states`. The textual tree shows `state=open`, the selector is `Card:state=open`.
- Tests: `statetests.cpp`, `gui/tests/apps/states.iki`, `tests/programs/components/*/states.ikui`, the LSP session
  `components_states`.

## The tray, the notifications, the badge

- U27: the tray, the notifications, the badge ([gui/docs/desktop.md](../desktop.md)): `window/desktop.h` (plain
  data: `TrayData` with the menu as `SystemMenuEntry`s whose ids are the tray's,
  `NotificationRequest`/`NotificationAnswer`, `TaskbarProgress`;
  `describeTray()`/`findTrayEntry()`/`describeNotification()` for the tests); the VM thread keeps them
  (`VmThread::setTray()`/`removeTray()`/`trays()`, `showNotification()`/`notifications()`/`answerNotification()`,
  `setBadge()`, `setProgress()` → `WindowState::progress`) and sends them only out of headless (`commands::SetTray`,
  `ShowNotification`, `CloseNotification`, `SetBadge`, `UpdateWindow::progress`; answers `events::TrayChosen`,
  `NotificationAnswered`); **an application with a tray icon does not quit with its last window** (`closeWindow()`,
  `ScriptLogic`).
- Main thread: SDL's tray (`Application::setTray()`), SDL's taskbar progress, `platform/desktop.h` (`DesktopServices`:
  Linux libdbus by `dlopen` on a thread of its own, notifications and the Unity badge; Windows `desktopwindows.cpp`,
  C++/WinRT toasts with an AUMID registered under HKCU, overlay icons; macOS UserNotifications only in a bundle, the
  dock tile), its answers drained by `iterate()`. The name of the application is SDL's metadata (the runner sets the
  program's). Module `module/desktop.cpp`: `ui::TrayIcon` (a tree object; a `ui::Menu` written in it is its menu,
  `addTrayMenu()`; the menu read by an effect of the graph), `ui::Notification` (`show()` reads its properties through
  the graph first; exactly one of `onClicked`/`onAction`/`onClosed`, U0018), `ui::setBadge()`;
  `ui::Window.taskbarProgress`/`taskbarProgressState` (`ui::ProgressState`; not `progress`: a name that the windows of
  the programs use as an `id`).
- Tests: `ui::test::tray()`/`chooseInTray()`/`notifications()`/
  `clickNotification()`/`dismissNotification()`/`badge()`, `drive` `tray`, `tray-choose`, `notifications`,
  `notification-click`, `notification-dismiss` (and MCP), `windows` with `progress=`; `desktoptests.cpp`,
  `gui/tests/apps/reminder.iki` (example `reminder.ikui`).

## The applications of reference

- U29: the gallery and the applications of reference ([gui/docs/guide.md](../guide.md), "Examples"):
  `gui/examples/` `todo.ikui`, `converter.ikui`, `editor/editor.ikui` (+ `syntax.iki`), the gallery's pages "Drag and
  drop" (it imports `dragdrop.ikui`) and "Desktop"; tests `gui/tests/apps/{todo,converter,editor,files}.iki`, sessions
  `gui/tests/e2e/{todo,converter,editor,gallery_desktop}.drive`. **What the user gives is the program's**: the answer
  of a `ui::FileDialog` (`writable` for the files opened) and a drop of another application grant the files to the VM
  (`VmThread::grantAccess()`, `SceneHost::grantAccess()`; never a path of the program, nor the data of a drag of the
  application). `window/datafolder.h` (`DataFolder`, `ApplicationOptions::data`): `ui::applicationFolder()` (made when
  first asked, granted; the system's `Ikizama/<name>`, `--data-folder`, temporary headless and in the tests; U0019),
  `ui::Window.remember` (`windows.json`: the main thread tells `events::WindowPlacement`, the VM thread writes on
  close and at the end and gives the size back before the window is told). Styles of the text: `ui::SpanStyle`,
  `TextEdit::mark()`/`unmark()` (`TextParagraph::marks`, carried by `TextDocument::replace()`), `ui::Syntax`
  (`text/syntax.h`, `SyntaxHighlighter`: a lexer of data, a line at a time from the state of the one before;
  `TextEdit::highlightUpTo()`), `TextEdit::find()`; walk paragraphs with `TextDocument::forEachParagraph()`, not
  `paragraph(i)` in a loop (it looks for the block each time). `FontCollection`: a family named and not registered is
  looked for among the fonts of the system, `monospace` is `platform::monospaceFamilies()`. **A change that an object
  makes itself to a property that may have a waiting binding calls `Observable::settleProperty()` first**
  (`TextEdit::edit()`, undo, redo; as `$input`): evaluated after it, the binding would undo it. The runners of `test`,
  `drive` and `--dap` ask `UiModule::closeRequested()` before closing a window, as `ScriptLogic`. The chain of Tab
  skips what is `inputTransparent`.
- In the compiler: the names never narrowed are per module (`Compiler::m_moduleUnstableNames`, found by the analysis
  through the scopes around it). The showcase `gui/examples/kakeibo/` (a household ledger; its `README.md` maps the
  features to the files): a core in plain Ikizama (`core/`, its own `#[test]`s) shared by the application and by the
  report on the terminal `report.iki`; tests `gui/tests/apps/kakeibo.iki`, e2e `gui_e2e_example_kakeibo*`.

## Applications in C++

- U30: applications in C++ with their interface in Ikizama ([gui/docs/embedding.md](../embedding.md)): the
  public header `gui/include/ikizama/gui.h` includes the headers of the implementation (installed as they are in
  `include/ikizama/gui`, no stability promise before the 1.0); `gui/src/embedding/`: `App` (`app.h`: `AppOptions` = a
  program + `ApplicationOptions`, `Natives` + a `ScriptLogic` + `GuiLibraryLoader`; `run()` through
  `SDL_EnterAppMainCallbacks`, or `start()`/`iterate()`/`handleEvent()`/`shutdown()` from the application's own
  callbacks; `post()` → `Application::postCall()`, queued before the start), `ItemType<T>` (`itemtype.h`: a class of
  C++ items in a module of the application over `module::ItemClass`, base `ItemBase`
  (`Classes::itemClass`/`rectangleClass`/...), its `typeName()` registered in `Classes::itemClasses`; `signal()`
  converts bools, numbers, strings), `HostModel` (`hostmodel.h`: a `ModelData` whose elements the application makes on
  demand, kept as `TracedValue`s until a change). `module/natives.h`: `Natives` (registry with the standard library +
  `UiModule`), shared by `ScriptOptions::natives`. A C++ item tells the graph with `assignProperty()`; a value of the
  user only `propertyChanged()` (keeps the binding). SDL_GPU: `render/gpusurface.h` (`GpuSurface`,
  `ImageContent::Kind::Surface`, a `GpuPainter` called by `Renderer::paintSurfaces()` before the steps with a texture
  of the size on the screen, `PreparedFrame::surfaces`, released after 60 frames unused), `items/gpuitem.h`.
  Installation: `gui/cmake/Install.cmake` (export set `ikizamaGuiTargets`: `ikizama::gui` = controls + `gui-library`),
  the language installs `driver`, `dap`, `testing` too; `ikizamaConfig.cmake` finds the dependencies of the component
  `gui`; `ikizama_gui_natives()` (`gui/cmake/IkizamaGuiNatives.cmake`: the function takes a `gui::Natives&`, the file
  has `ui` too). Example `gui/examples/embedding` (`gui-embedding-example`), e2e `gui_e2e_example_embedding*` and
  `gui_e2e_embedding_package` (`gui/tests/e2e/package.cmake`: install, configure against the package with the vcpkg
  toolchain of the build, build, run).
- Tests `embeddingtests.cpp`.
