# The items (`gui/src/items`)

Notes for who works on the tree of the items, the layout, the input and what is built on them: how it is made and what
a change must not forget. The tasks (`Txx`, `Uxx`) are those of the plans in `docs/`.

## The files

Beside the files that the notes below name. A class is divided in files by what its members do (T92); what those files
share is in an internal header.

- `gridview.cpp`: GridView: rows of cells of the same size.
- `itemgeometry.cpp`: The geometry of an Item: its position and its size (given, assigned by a layout, implicit), its
  transforms, the points mapped between items.
- `itemviewdrag.cpp`: The rows of an ItemView dragged, to another place of the list or somewhere else, and what is
  dropped on them.
- `itemviewinput.cpp`: The input of an ItemView: the pointer and the keys, the current row, the selection.
- `itemviewlayout.cpp`: The places of the rows of an ItemView: measured or estimated, the anchor that keeps the view
  still, the scroll to an element.
- `listview.cpp`: ListView: rows of their own heights, the sections with their headers, the levels of a tree.
- `rowarrow.h`: U23b: before what a row of a tree holds: it points at it while the row is closed, down while it is
  open.
- `textedithistory.cpp`: The changes of the text of a TextEdit: their history, undo and redo, the clipboard.
- `texteditinput.cpp`: The input of a TextEdit: the caret and the selection, the pointer, the texts dragged, the keys,
  the composition of an input method.
- `texteditstyles.cpp`: The styles of parts of the text of a TextEdit (marks, the colors of a syntax) and the search
  in it.

## The items

- U07: `gui/src/items/` ([gui/docs/items.md](../items.md)): `Item` (shared, the tree holds its children;
  geometry with explicit or implicit size, z, visible/enabled/opacity with effective values,
  scale/rotation/`transformOrigin`, `clip` of the children only, as CSS; `mapTo*`/`mapFrom*`; for C++ items
  `paint(RenderList&)`, `update()`, `polish()`/`requestPolish()`/`setImplicitSize()`, `describe()`), `Rectangle`,
  `Text`, `Scene` (one per window, `VmThread::scene()`, root = contentItem; dirty items → `SceneDelta` of the frame:
  `Destroy`/`Root`/`Properties`/`Paint`/ `Children`), `treedump.h` (`dumpTree()`, the textual tree of DU14, format in
  [gui/docs/testing.md](../testing.md)); `gui/src/render/scenegraph.h` (`SceneDelta`, `SceneGraph`: the main
  thread's copy of the nodes in each `Window`, flattened with `RenderList::append()`); the snapshot carries
  `WindowContent::delta` (consumed; untaken frames merged by `FrameSnapshot::follow()`). `ApplicationOptions::fonts`;
  `SceneTests.Benchmark` with `IKIZAMA_GUI_BENCHMARK=1`.

## The layout

- U08: the layout ([gui/docs/layout.md](../layout.md)): two passes in `Scene::updateLayout()` (run by
  `update()`): `polish()` measures bottom up (lazy: reading an implicit size polishes), `arrange()` places top down in
  rounds by depth (`requestArrange()`; the base resolves the anchors of the children, `anchors.cpp`); a child tells
  its parent `Item::childChanged(child, ChildChange)` (not while the parent arranges); a size given by a layout or
  anchors is the **assigned** size (`assignWidth()`, hides the explicit one, cleared when the item leaves its parent;
  `hasDefiniteWidth()`); an implicit size never follows the size given. `layoutproperties.h` (`Anchors`/`AnchorLine`,
  `LayoutProperties`, `SizeConstraints`, `LayoutDirection` inherited, `Insertion` for DU15's `insertionAt()`),
  `positioners.h` (`Row`, `Column`, `Flow`), `layouts.h` (`RowLayout`/`ColumnLayout`/`GridLayout` on one grid engine,
  `layoutsolver.h`: `distribute()`; no FlexBox), `Scene::setOnWarning()` (anchor loops, a layout that does not
  settle); the tree writes anchors and layout properties after the type's (`describeAnchors()`);
  `LayoutInvalidationTests.Benchmark`.

## The input

- U09: the input ([gui/docs/input.md](../input.md)): `items/input.h` (the input of a window, `InputEvent`, plain
  data; the events of the items with `accepted`/`ignore()`; key codes = SDL's), `InputRouter` (one per scene,
  `Scene::input()`: hit test from the topmost through transforms, clips and `contains()`, only the items that take
  input; the grab, the filters of the ancestors `filterChildPointerEvent()`/`setKeepsGrab()`, hover, cursor, wheel,
  pinch, keys up from the focus item, the chain of Tab, `FocusPolicy`, focus scopes, visible focus; `pick()` for the
  tools), `window/sdlinput.h` (SDL → input; the mouse copies of touches and pens dropped), one way in for SDL and the
  tests (`events::Input`, `Application::postInput()`), commands `SetCursor`/`SetTextInput`; `MouseArea` (signals of
  `items/signal.h`, drag), `Flickable` (motions computed from their start at the frame time, elastic edges, wheel) and
  `ScrollBar`; `Item::requestAnimation()`/`animate()` run by `Scene::advance()`; `Scene::overlay()` (DU15, lazy, out
  of the tree, input and picking; `SceneDelta::Kind::Overlay`). Demo `ikizama-gui --demo input`.

## The text field

- U22: the text field ([gui/docs/textedit.md](../textedit.md)): `items/textedit.h` (`TextEdit`, a `Flickable`
  that draws its content itself: `drawsContent()`, `setContentExtent()`, `shiftContent()`; positions in bytes in C++,
  in characters in the scripts), `text/textdocument.h` (`TextDocument`: paragraphs in blocks with their totals, laid
  out when seen, the others estimated), `text/textsegments.h` (graphemes, words, `cleanText()`), `text/textmask.h`,
  `TextLayout::hitAt()`/`caretAt(position, upstream)`; the composition of the input method is in the layout of the
  paragraph of the caret, never in the document (`toDisplay()`/`fromDisplay()`, also for the dots of a password).
  `items/scenehost.h` (`SceneHost`, `Scene::host()`: clipboard, timers, conventions of the platform; the one of the
  tests by default, `VmThread::Host` in an application: the clipboard is asked to the main thread,
  `commands::RequestClipboard` → `events::ClipboardText`). Input: `CompositionInput` → `Item::textComposition()`,
  `textInputPurpose()`, `textInputArea()`, `InputRouter::restartTextInput()`.
- The module: `module/textedit.cpp`; `module/itemclass.h` (`ItemClass`, `addConstructor()`, `addHandler()`,
  `addTextStyle()`) is shared by the files that declare items.
- The controls in `gui/lib/textfield.ikui` (`TextField`, `TextArea`, `SelectableLabel`; `FieldBox`, `FieldText`
  inside).
- Tests: `textedittests.cpp`, `ui::test::compose()`/`clipboard()`/`setClipboard()`, `drive` `compose`/`clipboard`.

## The lists

- U23: the lists ([gui/docs/lists.md](../lists.md)): `items/itemview.h` (`ItemView`, a `Flickable` that makes
  only the rows in sight and gives them to other elements; `ListView`, `GridView`; `items/tableview.h`: `TableView`,
  `TableColumn`; `ViewRow`, the wrapper of a row with its background and its states), over an `ItemModel`
  (`items/itemmodel.h`: its changes as ranges, `ModelChange::order` for another order) and a `RowFactory`;
  `rowheights.h` (measured or estimated, in blocks), `indexranges.h` (the selection). **The rows are made in
  `populate()`** (`Item::requestPopulate()`, between two rounds of `Scene::updateLayout()`, never inside `arrange()`
  nor an update of the graph), measured once their bindings are updated; what the view moves by itself is under
  `m_movesItself`. The `Flickable` keeps its positions as doubles and `contentOrigin()` keeps the children near 0.
- Module: `module/models.{h,cpp}` (`ui::Model<T>`, `ListModel`, `FilteredModel`, `SortedModel`: `ModelData`, a
  `ScriptObject` and an `ItemModel`; a model made from another keeps indexes, its function runs in an effect of the
  graph), `module/views.{h,cpp}` (`ScriptRows`: the rows made by the function of a `for` or of `setRows()`, each with
  its element and index as `PropertyData`), `module/objectclass.h` (`ObjectClass`, shared with the animations). **A
  native that runs code of the script pins what it has just made** (`embed::Value`): a collection may start.
- In the compiler: a `for` whose parent extends `NativeComponents::view` (`ComponentExpr::Analysis::view`,
  `$view(view, elements, make, indexed)`): the parameters of its function are `Property<T>` whose names mean their
  value (`FunDeclarationStmt::hasFollowedParameters()`, `Symbol::followedType`, `followedElement()`,
  `VariableExpr::isHolder()`); E0266, U0014; `NativeComponents::model`. The controls `gui/lib/list.ikui`,
  `table.ikui`; a `ScrollBar` written in a `Flickable` goes over it (`Flickable::takeScrollBar()`).
- Tests: `viewtests.cpp`, `viewscripttests.cpp`, `gui/tests/apps/library.iki` (example `library.ikui`),
  `components/{run,errors}/views.ikui`. Bench scenarios `list`, `list-pages`, `table`.

## The trees

- U23b: the trees ([gui/docs/lists.md](../lists.md), "Trees"): `ui::TreeModel<T>` (`module/treemodel.cpp`,
  `TreeData`: a `ModelData` whose elements are the nodes shown, with `TreeLevels` of `items/itemmodel.h`,
  `ItemModel::levels()`): a `Node` per element met, its children from the function of the program (`load()`, an effect
  of the graph only for the nodes whose function read something, or the changes of a `ui::Model`); every operation
  runs in a `Busy` (the nodes that go are freed at its end: the program's code may change the tree), one change told
  per operation (`rebuild()`, `changeOfOrder()`), `ModelChange::folded` (a node closed: the current row goes to it),
  `m_leftOpen` (an element that comes back is open as it was). The levels are in `ListView` (`showLevels()`:
  `TreeView` and `TableView`, in its first column): `updateLevels()` between the rounds of the layout, `RowArrow` (a
  child of the row that is not a part of what it holds: `isArrow()`), Left and Right.
- Tests: `treescripttests.cpp` (random changes against a plain tree), `gui/tests/apps/project.iki` (example
  `project.ikui`). Bench scenario `tree`.
- In the compiler: the inference through a union of generic types (`list<T> | ui::Model<T>`, `Inference::match()`).

## Popups, dialogs and windows

- U24: the popups, the dialogs and the windows ([gui/docs/windows.md](../windows.md)): `items/popup.h`
  (`PopupBase`: `PopupItem`, `OverlayItem`): the item is written in the one it is about and never shown (`isSilent()`,
  invisible); its `PopupContent` has a parent only while it is open: the root of the scene (z over the others), or the
  root of a window of its own when it does not fit. `Scene::placePopups()` at the end of each `updateLayout()`
  (`PopupItem::place()`: it leaves the window when its size is still and does not fit); `keyScene()` (the keys go to
  the popup in its own window), `focusBounds()` (Tab stays inside), `isBlocked()` (under an overlay), `escape()`,
  `pressedAt()`; the tooltips are popups with a `hoverDelay` (`watchHover()`). `Scene::update()` = `prepare()` (code
  of the program may run, windows may open and close) + `write()` (nothing runs). The window of a popup:
  `SceneHost::openPopupWindow()` → `WindowOptions::kind`, `WindowState::isPopup()`/`area` (its size is the one of the
  VM thread; `VmThread::applicationWindow()`), on the main thread `Window::createPopup()`, a popup window of SDL never
  focusable, **transparent**: the GPU API of SDL refuses those, so it is drawn offscreen and copied by an
  `SDL_Renderer` (`Window::present()`); refused by the system (the `offscreen` driver) → `WindowClosed` → the popup
  goes back in the window. `events::WindowPlaced` (the screen around a window), `parent`/`modal`
  (`VmThread::blockedBy()`; children are closed, and destroyed, before their parent: SDL destroys them with it),
  `setOnWindowClosed()`. The references `@n` are one count for all the windows.
- Dialogs of the system: `window/dialogs.h`, `VmThread::showDialog()`/`answerDialog()` (headless: the driver answers,
  `ApplicationOptions::dialogsWait`, else cancelled), `commands::ShowDialog`.
- Module: `module/popups.cpp`, `module/dialogs.cpp` (`ui::FileDialog`, `ui::MessageDialog`: `ScriptObject`s among
  `NativeComponents::objects`), `ui::windowOf()`, U0015.
- Controls: `gui/lib/popups.ikui` (`ComboBox`, `ToolTip`; `Button.toolTip`), `dialogs.ikui` (`Dialog`, `MessageBox`,
  `Drawer`). A new loop over the windows of `VmThread` must say what it does with the popups (`isPopup()`,
  `SearchedWindow::popup`).
- Tests: `popuptests.cpp`, `gui/tests/apps/windows.iki`, `dialogs.drive`; `ui::test::answerDialog()`, `dialogs()`,
  `closeWindow()`, `drive` `answer-dialog`, `dialogs`, `close-window`.

## Actions, shortcuts and menus

- U25: actions, shortcuts and menus ([gui/docs/menus.md](../menus.md)): `items/shortcut.h` (`KeyChord`,
  `parseKeyChord()` for the tests, Ctrl as written, and `parseShortcut(text, mac)` for the actions, Ctrl = Command on
  macOS, Meta = Control; `StandardKey`/`standardShortcuts()`, `shortcutText()` (`⇧⌘S` on macOS), `matchesChord()` with
  the letters by their place (`latinKey()`), `parseMnemonic()` for `&File`); `items/action.h` (`Action`: text, icon,
  shortcut or standard key, `ShortcutContext` Window/Application/Item, enabled, checkable; an item holds the actions
  written in it, `Item::addAction()`, and a menu item the one it shows, `Item::usedAction()`): **a key goes to the
  item with the focus and its parents first**, and one that nothing took goes to `triggerShortcut()` (InputRouter),
  which walks the items shown and enabled of the window (the popups closed too; while a popup has the keys only what
  is in it; `SceneHost::applicationScenes()` for the others): Item context nearest first, then the window, then the
  application; two at a level are U0016, neither runs. Then `menuBarKey()` (Alt alone, F10, Alt+mnemonic) and the
  context menus: `Item::contextMenu(ContextMenuEvent&)` (a right press that nothing took, to the item under the
  pointer and its parents; the key Menu, Shift+F10 to the focus; `onContextMenu` through
  `ItemAttachment::contextMenu()`). `items/menu.h`: `MenuEntry` (`ui::MenuItem`, a `MouseArea`; a `MenuPopup` child is
  its submenu), `MenuSeparatorItem`, `MenuPopup` (`ui::Menu`, a `PopupItem`: the keys through
  `PopupBase::contentKeyPressed()`, `setCurrent()`, `closeAll()` closes the innermost first so that the focus goes
  back, the press that opened it held: `InputRouter::takeMouseGrab()`, `dragMoved()`/`dragReleased()`; opened by the
  keys under a still mouse it ignores the hover, `pointerStill()`), `MenuBar` (`ui::MenuBar`: its `MenuPopup`
  children, the titles `MenuBarEntry` (`ui::MenuBarItem`, `preventStealing`) anywhere inside it, keys mode, mnemonics
  shown) and the bar of the system: `Scene::menuBars()` refreshed in `Scene::prepare()` (`MenuBar::refreshSystem()`
  compares `SystemMenuEntry` data), `SceneHost::showMenuBar()` → on macOS `commands::SetMenuBar` →
  `platform/menubar.cpp` (NSMenu through the runtime of Objective-C, no `.mm`; the menus never run their key
  equivalents: `menuHasKeyEquivalent` says no, the keys come to the window) → `events::MenuChosen` →
  `MenuBar::entryOf()`. `ui::Text.mnemonic` (`MnemonicMode`, `Text::writtenText()`).
- Module: `module/actions.cpp` (`ui::Action` a `ScriptObject` among `NativeComponents::objects` and in
  `scriptObjectOf()`; `shortcut : string | ui::StandardKey`; `ui::shortcutText()`), `module/menus.cpp`; an action
  written in a tree is added to the item around it in `addChild()`. Controls `gui/lib/menus.ikui` (`Menu` with
  `#[container(entries)]`, `MenuItem` follows its `action`, `MenuBar`, the `EditMenu` of the fields made at the first
  `onContextMenu` of `FieldText`), `Button.action`.
- Selectors: a text alone that a control and its label both have is the control's.
- Tests: `menutests.cpp`, `gui/tests/apps/menus.iki`, `menus.drive`; `pressKey("Alt")` presses a modifier alone.

## Drag and drop and the clipboards

- U26: drag and drop and the clipboards ([gui/docs/dragdrop.md](../dragdrop.md)): `items/mimedata.h`
  (`MimeData`, data by MIME type, any name of the text is the text; `ui::MimeData`, a value),
  `SceneHost::setClipboardData()`/ `requestClipboardData()` and `clipboardState()` (the formats, followed by the
  bindings: `ui::clipboard()`; the main thread `SDL_SetClipboardData`, `SDL_EVENT_CLIPBOARD_UPDATE` →
  `events::ClipboardChanged`); `items/dragdrop.h` (`DragInfo`, `DragEvent`, `DropAction`; `Item::acceptsDrops()` and
  `dragEnter`/`dragMove`/`dragLeave`/`dragDrop`, given by `InputRouter::dragOver()`/`dragDrop()`), `items/droparea.h`
  (`ui::DropArea`); the drops of other applications are a `DropInput` of the window (`SDL_EVENT_DROP_*`), their data
  waits in the host (`offerDropData()`/`takeDropData()`); `items/drag.h` (`Drag`, written in an item with
  `Item::setDrag()`, `ui::Drag` a tree object; `DragSession`, one per host: started by a `MouseArea` past the
  threshold, follows the pointer of its window through the router, Escape, the modifiers; the windows by
  `SceneHost::screenPosition()`; the image a `DragImageItem` whose node shows another node, `NodeMirror` of
  `render/scenegraph.h`, also of the graph of another window through `SceneGraph::GraphLookup`; `openDragWindow()`);
  the typed data is the source (`e.source is Card`). `ItemView`: `reorderable`, `dropKeys` (format `formats::Row`),
  rows shifted by `ViewRow::m_shift`, `ItemModel::moveElement()`, signals `reordered`/`dropped`/`rowDragFinished`.
  `TextEdit` drags its selection and takes texts.
- To other applications on Linux only (`platform/dragout.h`: X11 XDND through the event hook of SDL, Wayland a data
  source on a queue and a thread of ours; libX11 and libwayland-client by `dlopen`; `commands::StartDrag` →
  `events::SystemDragFinished`; `DragSession::isSystem()`); Windows and macOS after the GUI 1.0.
- Tests: `dragdroptests.cpp`, `gui/tests/apps/dragdrop.iki` (example `dragdrop.ikui`), `ui::test::drop()`, `hover(...,
  modifiers:)`, `drive` `drop`, MCP `drop`.

## The accessibility

- U28: the accessibility ([gui/docs/accessibility.md](../accessibility.md)): `items/accessibility.h`
  (`AccessibleRole`, the states `accessible::*` as bits, `AccessibleAction`, `AccessibleInfo`; `accessibleInfo(item)`
  = `Item::accessible()` (the role of the kind: `Text` a label, `TextEdit` a textbox, the rows of the views, the
  menus, `PopupContent` its popup's) + what the program wrote
  (`accessibleRole`/`Name`/`Description`/`State`/`Value`/`Minimum`/`Maximum`, `ui::Role`) + the name from the texts
  inside (`takesNameFromContent()`); `buildAccessibleTree()`: the items with a role, the children of a button & co.
  are its parts (`hasPresentationalChildren()`), the focus on the node around the item (`accessibleNodeOf()`; a tab
  bar or a list gives it to the tab chosen, the current row); `dumpAccessibilityTree()`). **One source**: the textual
  tree of `drive`/MCP shows it by default (`tree --items` the item tree, which the tests and `--dump-tree` keep), the
  changes after a command are of its nodes (`treechanges.cpp`), the selectors match a role and an accessible name,
  `ui::test::accessibilityTree()`/ `snapshotAccessibility()`/`act()`, `drive` `act`; the checks `unnamed`, `contrast`
  (paints the items in order: `Scene::paintItem()`, the window's background in `SearchedWindow`), `taborder`. **A
  control says what it is**: its `accessibleRole` (`Control` is a `Button`), a name (its texts, else `accessibleName`:
  a field is named by the program). The actions of a screen reader are done as a user would:
  `VmThread::performAccessibleAction()` (a click, the key Up, a value through `Item::accessibleAction()`). The screen
  readers: AccessKit, a prebuilt static library downloaded by CMake (`gui/cmake/AccessKit.cmake`, option
  `IKIZAMA_GUI_ACCESSKIT`, imported target `ikizama::accesskit`, installed with the package), only in
  `platform/accessibility.cpp` (`AccessibilityBridge`, owned by each `Window`, made before it is shown; not headless
  nor with the test drivers, `IKIZAMA_GUI_ACCESSIBILITY=1` forces it); nothing is built while no reader is there: the
  activation → `VmThread::setAccessibilityActive()` → each frame sends the changed nodes
  (`WindowContent::accessibility`, `AccessibilityUpdate`, merged by `follow()`). `platform/preferences.h` (high
  contrast, text scale, Linux reduced motion: the settings portal through `platform/dbus.h`, the libdbus loader shared
  with `desktop.cpp`) → `AppearanceOptions::contrast`/ `systemHighContrast`/`textScale`/`systemTextScale`, the theme's
  `textScale`.
- Tests: `accessibilitytests.cpp`, `gui/tests/apps/accessibility.iki` (the tree of each page of the gallery as
  snapshots).
