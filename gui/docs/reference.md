# The module `ui`

<!-- Written from the declarations of the module by moduleReference() (gui/src/module/reference.h): do not edit, run the tests with IKIZAMA_BLESS=1 (ReferenceTests). -->

The widgets of Ikizama (U10): items, layouts, input, windows and timers; U14: properties, bindings and signals.

The guide of the library is [guide.md](guide.md); this file lists everything the module has. Types are written as in the signatures of Ikizama; a property is a field of the instance (`item.width = 100.0`), read-only when it says so; `= …` marks a parameter that can be left out.

- [Functions](#functions)
- [Items](#items): [Item](#uiitem), [Positioner](#uipositioner), [Column](#uicolumn), [Layout](#uilayout), [ColumnLayout](#uicolumnlayout), [DropArea](#uidroparea), [Flickable](#uiflickable), [Flow](#uiflow), [GridLayout](#uigridlayout), [ItemView](#uiitemview), [GridView](#uigridview), [Icon](#uiicon), [Image](#uiimage), [Layer](#uilayer), [ListView](#uilistview), [PopupBase](#uipopupbase), [Popup](#uipopup), [Menu](#uimenu), [MenuBar](#uimenubar), [MouseArea](#uimousearea), [MenuBarItem](#uimenubaritem), [MenuItem](#uimenuitem), [MenuSeparator](#uimenuseparator), [Overlay](#uioverlay), [Path](#uipath), [Rectangle](#uirectangle), [Row](#uirow), [RowLayout](#uirowlayout), [ScrollBar](#uiscrollbar), [StackLayout](#uistacklayout), [TableView](#uitableview), [Text](#uitext), [TextEdit](#uitextedit), [TreeView](#uitreeview)
- [Properties and signals](#properties-and-signals): [Property](#uiproperty), [Connection](#uiconnection), [Signal](#uisignal), [ItemProperties](#uiitemproperties), [LayoutItemProperties](#uilayoutitemproperties), [ColumnLayoutProperties](#uicolumnlayoutproperties), [PositionerProperties](#uipositionerproperties), [ColumnProperties](#uicolumnproperties), [DropAreaProperties](#uidropareaproperties), [FlickableProperties](#uiflickableproperties), [FlowProperties](#uiflowproperties), [GridLayoutProperties](#uigridlayoutproperties), [ItemViewProperties](#uiitemviewproperties), [GridViewProperties](#uigridviewproperties), [IconProperties](#uiiconproperties), [ImageProperties](#uiimageproperties), [LayerProperties](#uilayerproperties), [ListViewProperties](#uilistviewproperties), [MouseAreaProperties](#uimouseareaproperties), [MenuBarItemProperties](#uimenubaritemproperties), [MenuBarProperties](#uimenubarproperties), [MenuItemProperties](#uimenuitemproperties), [PopupBaseProperties](#uipopupbaseproperties), [PopupProperties](#uipopupproperties), [MenuProperties](#uimenuproperties), [MenuSeparatorProperties](#uimenuseparatorproperties), [OverlayProperties](#uioverlayproperties), [PathProperties](#uipathproperties), [RectangleProperties](#uirectangleproperties), [RowLayoutProperties](#uirowlayoutproperties), [RowProperties](#uirowproperties), [ScrollBarProperties](#uiscrollbarproperties), [StackLayoutProperties](#uistacklayoutproperties), [TableViewProperties](#uitableviewproperties), [TextEditProperties](#uitexteditproperties), [TextProperties](#uitextproperties), [TreeViewProperties](#uitreeviewproperties)
- [Events](#events): [CloseEvent](#uicloseevent), [ContextMenuEvent](#uicontextmenuevent), [DragEvent](#uidragevent), [KeyEvent](#uikeyevent), [PinchEvent](#uipinchevent), [PointerEvent](#uipointerevent), [WheelEvent](#uiwheelevent)
- [Other classes](#other-classes): [Action](#uiaction), [AnchorLine](#uianchorline), [Anchors](#uianchors), [Animate](#uianimate), [Animation](#uianimation), [Appearance](#uiappearance), [Change](#uichange), [Clipboard](#uiclipboard), [Color](#uicolor), [PropertyAnimation](#uipropertyanimation), [ColorAnimation](#uicoloranimation), [Drag](#uidrag), [Motion](#uimotion), [Ease](#uiease), [FileDialog](#uifiledialog), [Model](#uimodel), [FilteredModel](#uifilteredmodel), [Font](#uifont), [Key](#uikey), [LayoutProperties](#uilayoutproperties), [ListModel](#uilistmodel), [MessageDialog](#uimessagedialog), [MimeData](#uimimedata), [Notification](#uinotification), [NumberAnimation](#uinumberanimation), [ParallelAnimation](#uiparallelanimation), [PauseAnimation](#uipauseanimation), [Point](#uipoint), [Rect](#uirect), [SequentialAnimation](#uisequentialanimation), [Shadow](#uishadow), [Size](#uisize), [SortedModel](#uisortedmodel), [SpanStyle](#uispanstyle), [Spring](#uispring), [SpringAnimation](#uispringanimation), [State](#uistate), [Syntax](#uisyntax), [TableColumn](#uitablecolumn), [Timer](#uitimer), [Transition](#uitransition), [TrayIcon](#uitrayicon), [TreeModel](#uitreemodel), [Window](#uiwindow), [test](#uitest)
- [Enums](#enums)

## Functions

#### `ui::after(milliseconds: int, function: () -> none) -> ui::Timer`

Runs the function once, after the milliseconds; returns its `ui::Timer`.

#### `ui::animate: <'T>(ui::Property<'T>, ui::Motion | none) -> ui::Animate`

How a `ui::Transition` moves a property: `ui::animate(card.properties.scale, ui::Ease(80))`.

#### `ui::appearance() -> ui::Appearance`

How the application looks, the same object for the whole application: light or dark, the accent color, the density. `ui::appearance().scheme = ui::ColorScheme::Dark;`

#### `ui::applicationFolder() -> string`

The folder of the data of the application (made when first asked), which the program reads and writes without `--allow-read` or `--allow-write`: the one of the system for the name of the application (`~/.local/share/Ikizama/<name>` on Linux, `%APPDATA%\Ikizama\<name>` on Windows, `~/Library/Application Support/Ikizama/<name>` on macOS, the name being the one of the program), the one of `--data-folder`, or a new temporary folder headless and in the tests.

#### `ui::behavior: <'T>(ui::Property<'T>, ui::Motion | none) -> none`

Animates every change of a property (a `real`, an `int` or a `ui::Color`) from now on: `ui::behavior(card.properties.opacity, ui::Ease(150))`; none stops. A change is animated from the value the property has, once its item is shown in a window; a change while one runs goes on from where it is (a spring keeps its velocity).

#### `ui::change: <'T>(ui::Property<'T>, 'T) -> ui::Change`

What a `ui::State` changes: `ui::change(card.properties.opacity, 0.5)`, or a binding while the state holds: `ui::change(card.properties.width, () => window.width)`.

#### `ui::change: <'T>(ui::Property<'T>, () -> 'T) -> ui::Change`

What a `ui::State` changes: `ui::change(card.properties.opacity, 0.5)`, or a binding while the state holds: `ui::change(card.properties.width, () => window.width)`.

#### `ui::clipboard(primary: bool = …) -> ui::Clipboard`

The clipboard of the system (`primary`: the primary selection of X11 and Wayland, the text selected last). `ui::clipboard().setText("Hello")`, `ui::clipboard().readText((text) => ...)`.

#### `ui::color(text: string) -> ui::Color`

A color as CSS writes it: `#rgb`, `#rrggbb`, `#rrggbbaa`, a name (`tomato`), `transparent`.

#### `ui::every(milliseconds: int, function: () -> none) -> ui::Timer`

Runs the function every so many milliseconds, until its `ui::Timer` is stopped.

#### `ui::hsl(hue: real, saturation: real, lightness: real, alpha: real = …) -> ui::Color`

A color from its hue (degrees), saturation and lightness (0–1), as CSS's `hsl()`.

#### `ui::icons() -> list<string>`

The names of the built-in icons, sorted (the source of a `ui::Icon`, the `icon` of a `Button`): a subset of Lucide.

#### `ui::oklch(lightness: real, chroma: real, hue: real, alpha: real = …) -> ui::Color`

A color in OKLCh: perceived lightness (0–1), chroma (0 to about 0.4) and hue (degrees), as CSS's `oklch()`; the colors out of sRGB are clipped.

#### `ui::quit(exitCode: int = …)`

Quits the application with the exit code, after the current handler.

#### `ui::rgb(int) -> ui::Color`

An opaque color from its channels, 0 to 255 (`ui::rgb(51, 102, 255)`), or from one integer RRGGBB (`ui::rgb(0x3366ff)`).

#### `ui::rgb(red: int, green: int, blue: int) -> ui::Color`

An opaque color from its channels, 0 to 255 (`ui::rgb(51, 102, 255)`), or from one integer RRGGBB (`ui::rgb(0x3366ff)`).

#### `ui::rgba(red: int, green: int, blue: int, alpha: real) -> ui::Color`

A color from its channels (0–255) and its opacity (0–1).

#### `ui::run()`

Runs the application: the handlers and the timers run until it quits (its last window closed, `ui::quit()`), then `ui::run()` returns. Optional: after the top level the application runs anyway while a window is open.

#### `ui::setBadge(int)`

The number on the icon of the application in the taskbar or the dock (unread messages, tasks); 0 takes it away. Linux: the docks that follow the Unity launcher API (KDE, Dash to Dock).

#### `ui::shortcutText(key: ui::StandardKey) -> string`

How a menu shows the first keys of a standard command on this platform: `"Ctrl+C"`, `"⌘C"`.

#### `ui::windowOf(item: ui::Item) -> ui::Window | none`

The window that shows the item (of a popup, the one it belongs to); none when it is in none.

## Items

### ui::Item

The base of the items: an invisible container with a geometry, children, anchors, visibility, opacity and transforms. Its properties are fields (`item.width = 100.0`); every writable one is also a named argument of the constructors (`ui::Item(width: 100.0, children: [...])`).

Its children are `ui::Item`.

**Constructor** `ui::Item(…)`: An empty item. Named arguments, all optional: `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `accessibleDescription` | `string` | What a screen reader says after its name: what it does, more than its name says. (default "", group Accessibility) |
| `accessibleMaximum` | `real` | The largest value of a slider or a progress bar, for a screen reader; not above `accessibleMinimum`: no range. (default 0.0, group Accessibility) |
| `accessibleMinimum` | `real` | The smallest value of a slider or a progress bar, for a screen reader (with `accessibleMaximum` above it). (default 0.0, group Accessibility) |
| `accessibleName` | `string` | What a screen reader calls it (`"Close"` for a button with an icon alone); empty: the texts inside it. (default "", group Accessibility) |
| `accessibleRole` | `ui::Role` | What it is for a screen reader (`ui::Role::Button`): `Automatic`, the role of its kind; `None`, nothing. (default `ui::Role::Automatic`, group Accessibility) |
| `accessibleState` | `string` | The states of a control made of items, words separated by spaces (`checked`, `expanded`): the textual tree shows them, the selectors find them (`CheckBox:checked`). (default "", group Accessibility) |
| `accessibleValue` | `string` | The value of a control as a text (`40`, `70%`): the textual tree shows it as `value=40`, a screen reader reads it. (default "", group Accessibility) |
| `anchors` | `ui::Anchors` | Its anchors: `item.anchors.left = other.right`, `item.anchors.fillParent()`. (read-only, group Layout) |
| `baseline` | `ui::AnchorLine` | A line of the item for the anchors of another. (read-only) |
| `bottom` | `ui::AnchorLine` | A line of the item for the anchors of another. (read-only) |
| `children` | `list<ui::Item>` | Its children, in their order (a copy: `add()` and `remove()` change them). (read-only) |
| `clip` | `bool` | Its children are drawn only inside it (its own drawing is not clipped). (default false, group Appearance) |
| `cursor` | `ui::Cursor` | The mouse cursor over the item. (default `ui::Cursor::Inherit`, group Input) |
| `disabled` | `bool` | It takes no input: it is not `enabled`, or one of the items around it is not. (read-only) |
| `enabled` | `bool` | Disabled items and their children take no input. (default true, group Input) |
| `focusPolicy` | `ui::FocusPolicy` | How the item takes the keyboard focus. (default `ui::FocusPolicy::None`, group Input) |
| `focusScope` | `bool` | Remembers which of its descendants had the focus. (default false, group Input) |
| `focused` | `bool` | It has the keyboard focus. (read-only) |
| `geometry` | `ui::Rect` | x, y, width and height. (read-only) |
| `height` | `real` | The height set (or given by its layout or anchors), else the implicit height of its content. (from 0.0 to …, group Geometry) |
| `horizontalCenter` | `ui::AnchorLine` | A line of the item for the anchors of another. (read-only) |
| `hovered` | `bool` | A pointer is over it (for an item that follows the hover). (read-only) |
| `implicitHeight` | `real` | The natural height of its content, the height of an item that has no other. Written, it is the one the program gives. (from 0.0 to …, group Geometry) |
| `implicitWidth` | `real` | The natural width of its content, the width of an item that has no other. Written, it is the one the program gives: a control gives the width of its label and its padding. (from 0.0 to …, group Geometry) |
| `inputTransparent` | `bool` | The pointer goes through it and its children, and Tab passes them. (default false, group Input) |
| `layout` | `ui::LayoutProperties` | Its properties in a layout: `item.layout.fillWidth = true`. (read-only, group Layout) |
| `layoutDirection` | `ui::LayoutDirection` | Right to left mirrors the layouts inside it. (default `ui::LayoutDirection::Inherit`, group Layout) |
| `left` | `ui::AnchorLine` | A line of the item for the anchors of another. (read-only) |
| `mirrored` | `bool` | Its content goes right to left (`layoutDirection`, its own or of the items around it): a position computed by hand looks at it. (read-only) |
| `name` | `string` | Its name in the textual tree of the tools and their selectors. (group Item) |
| `opacity` | `real` | 0–1, multiplied with the parent's. (default 1.0, from 0.0 to 1.0, step 0.05, group Appearance) |
| `parent` | `ui::Item \| none` | Its parent, none when it has none. (read-only) |
| `properties` | `ui::ItemProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `right` | `ui::AnchorLine` | A line of the item for the anchors of another. (read-only) |
| `rotation` | `real` | Degrees, clockwise, around its transform origin. (default 0.0, from -360.0 to 360.0, step 1.0, group Appearance) |
| `scale` | `real` | Around its transform origin. (default 1.0, from 0.0 to …, step 0.1, group Appearance) |
| `shown` | `bool` | It is in a window, and neither it nor an item around it is hidden: what moves by itself with a timer stops when it is not. (read-only) |
| `state` | `string` | The name of its current state (`states`), empty for none. Written, the state that it has while no condition of the others holds: `card.state = "wide"`, `card.state = ""` for none. (default "", group State) |
| `states` | `list<ui::State>` | Its states: the first one whose condition holds is the current one, else the one of `state`; the values it gives are there while it is (docs/states.md). |
| `top` | `ui::AnchorLine` | A line of the item for the anchors of another. (read-only) |
| `transformOrigin` | `ui::TransformOrigin` | The point that stays in place when the item is scaled or rotated. (default `ui::TransformOrigin::Center`, group Appearance) |
| `transitions` | `list<ui::Transition>` | How its properties go from a state to another: the most precise one is taken (both names, the state it goes to, the one it comes from, `*`). |
| `verticalCenter` | `ui::AnchorLine` | A line of the item for the anchors of another. (read-only) |
| `visible` | `bool` | Hidden items and their children are not drawn and take no input. (default true, group Appearance) |
| `visibleFocus` | `bool` | It has the keyboard focus, taken with the keyboard: a control shows where the focus is (a click does not ask for it). (read-only) |
| `width` | `real` | The width set (or given by its layout or anchors), else the implicit width of its content. (from 0.0 to …, group Geometry) |
| `x` | `real` | In the units of its parent. (default 0.0, group Geometry) |
| `y` | `real` | In the units of its parent. (default 0.0, group Geometry) |
| `z` | `real` | The order among its siblings: higher is drawn over. (default 0.0, group Geometry) |

Methods:

- `add(child: ui::Item)`: Adds the child at the end (drawn over the others); it leaves its old parent.
- `addAction(action: ui::Action)`: U25: the shortcut of the action works while the item is shown and enabled (an action written in a tree is the item's around it).
- `forceActiveFocus()`: Takes the keyboard focus, whatever its focus policy.
- `insert(index: int, child: ui::Item)`: Adds the child at the index of the children.
- `mapFromItem(item: ui::Item | none, point: ui::Point) -> ui::Point`: A point of another item (none: the window) in the units of this one.
- `mapToItem(item: ui::Item | none, point: ui::Point) -> ui::Point`: A point of the item in the units of another (none: the window).
- `onContextMenu(handler: (ui::ContextMenuEvent) -> none)`: U25: the user asks for the menu of the item (the right button, the key Menu, Shift+F10): `menu.openAt(e.x, e.y)` with a `ui::Menu` written in the item; `e.ignore()` lets the parent have it.
- `onKeyPressed(handler: (ui::KeyEvent) -> none)`: The keys pressed while the item has the focus (`focusPolicy`, `forceActiveFocus()`); the handler calls `e.ignore()` to let one go to the parent.
- `onKeyReleased(handler: (ui::KeyEvent) -> none)`: The keys released while the item has the focus.
- `remove(child: ui::Item) -> bool`: Removes the child (false when it is not one); it lives on while held.
- `removeFromParent()`: Removes the item from its parent.
- `resetHeight()`: Back to the implicit height.
- `resetWidth()`: Back to the implicit width.
- `reveal()`: Brings the item into view: the `Flickable`s around it scroll to it, animated (the innermost first).

### ui::Positioner

The base of `ui::Row`, `ui::Column` and `ui::Flow`: they place their children one after the other, never resizing them.

Extends `ui::Item`.

| Property | Type | Description |
|---|---|---|
| `padding` | `real` | The space between its edges and its children, on the four sides. (default 0.0, from 0.0 to …, group Layout) |
| `paddingBottom` | `real` | (default 0.0, from 0.0 to …, group Layout) |
| `paddingLeft` | `real` | (default 0.0, from 0.0 to …, group Layout) |
| `paddingRight` | `real` | (default 0.0, from 0.0 to …, group Layout) |
| `paddingTop` | `real` | (default 0.0, from 0.0 to …, group Layout) |
| `properties` | `ui::PositionerProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `spacing` | `real` | The space between two children. (default 0.0, group Layout) |

### ui::Column

Places its children in a column, top to bottom.

Extends `ui::Positioner`.

**Constructor** `ui::Column(…)`: Places its children in a column, top to bottom. Named arguments, all optional: `alignment`, `spacing`, `padding`, `paddingLeft`, `paddingTop`, `paddingRight`, `paddingBottom`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::Alignment` | Where the children go across. (default `ui::Alignment::Auto`, group Layout) |
| `properties` | `ui::ColumnProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

### ui::Layout

The base of `ui::RowLayout`, `ui::ColumnLayout` and `ui::GridLayout`: they size and place their children by their `layout` properties.

Extends `ui::Item`.

| Property | Type | Description |
|---|---|---|
| `padding` | `real` | The space between its edges and its children, on the four sides. (default 0.0, from 0.0 to …, group Layout) |
| `paddingBottom` | `real` | (default 0.0, from 0.0 to …, group Layout) |
| `paddingLeft` | `real` | (default 0.0, from 0.0 to …, group Layout) |
| `paddingRight` | `real` | (default 0.0, from 0.0 to …, group Layout) |
| `paddingTop` | `real` | (default 0.0, from 0.0 to …, group Layout) |
| `properties` | `ui::LayoutItemProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

### ui::ColumnLayout

Sizes and places its children in a column: those that fill share the space left.

Extends `ui::Layout`.

**Constructor** `ui::ColumnLayout(…)`: Sizes and places its children in a column: those that fill share the space left. Named arguments, all optional: `spacing`, `padding`, `paddingLeft`, `paddingTop`, `paddingRight`, `paddingBottom`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `properties` | `ui::ColumnLayoutProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `spacing` | `real` | The space between two children. (default 0.0, group Layout) |

### ui::DropArea

An invisible area that takes drags: those of the application (`ui::Drag`) and the files and texts of other applications, when they have one of its `keys`; it takes no other input.

Extends `ui::Item`.

**Constructor** `ui::DropArea(…)`: A drop area. Named arguments, all optional: `keys`, `acceptedActions`, `active`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `acceptedActions` | `list<ui::DropAction>` | The actions it takes (all by default). (group Drop) |
| `active` | `bool` | It takes the drags (true by default). (default true, group Drop) |
| `containsDrag` | `bool` | A drag that it takes is over it. (read-only, group State) |
| `dragAction` | `ui::DropAction` | The action that a drop there would do (`None`: refused there). (read-only, group State) |
| `dragX` | `real` | Where the drag is over it. (read-only, group State) |
| `dragY` | `real` | (read-only, group State) |
| `keys` | `list<string>` | The formats it takes (`["text/uri-list"]` for files, `["text/plain"]` for a text, a format of the program); empty: any drag. (group Drop) |
| `properties` | `ui::DropAreaProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

Methods:

- `onDropped(handler: (ui::DragEvent) -> none)`: The drag was released over it: the data is in `e.data`; `e.ignore()` says that nothing was done.
- `onEntered(handler: (ui::DragEvent) -> none)`: A drag that it takes entered (`e.ignore()` refuses it, `e.accept(ui::DropAction::Copy)` chooses).
- `onExited(handler: () -> none)`: The drag left it, or was cancelled.
- `onMoved(handler: (ui::DragEvent) -> none)`: The drag moved over it (`e.ignore()` refuses the drop there).

### ui::Flickable

A view on a content larger than itself, scrolled by dragging (with inertia and elastic edges), by the wheel and by the program. Its children go into `contentItem`; it clips them.

Extends `ui::Item`.

**Constructor** `ui::Flickable(…)`: A flickable. Named arguments, all optional: `contentWidth`, `contentHeight`, `contentX`, `contentY`, `direction`, `boundsBehavior`, `interactive`, `maximumFlickVelocity`, `wheelStep`, `scrollPadding`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `boundsBehavior` | `ui::BoundsBehavior` | Whether the content goes past its edges. (default `ui::BoundsBehavior::DragAndOvershootBounds`, group Input) |
| `contentHeight` | `real` | The height of the content: set, else the extent of its children. (from 0.0 to …, group Geometry) |
| `contentItem` | `ui::Item` | The parent of the content (`add()` puts the children there). (read-only) |
| `contentWidth` | `real` | The width of the content: set, else the extent of its children. (from 0.0 to …, group Geometry) |
| `contentX` | `real` | Where the view is in the content (set: moves it at once). (default 0.0, group Geometry) |
| `contentY` | `real` | Where the view is in the content (set: moves it at once). (default 0.0, group Geometry) |
| `direction` | `ui::FlickDirection` | The axes along which it scrolls. (default `ui::FlickDirection::Auto`, group Input) |
| `dragging` | `bool` | (read-only) |
| `flicking` | `bool` | A motion runs (a flick, a spring back, an animated scroll). (read-only) |
| `interactive` | `bool` | Dragged and flicked by the pointer (the wheel and the program scroll anyway). (default true, group Input) |
| `maximumFlickVelocity` | `real` | Logical units per second. (from 0.0 to …, group Input) |
| `moving` | `bool` | Dragged or flicking. (read-only) |
| `properties` | `ui::FlickableProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `scrollPadding` | `real` | The room at the edges of the view that something over it covers (the arrows of a tab bar): what is brought into view is placed inside it. (default 0.0, from 0.0 to …, group Input) |
| `wheelStep` | `real` | How far a step of the wheel scrolls. (from 0.0 to …, group Input) |

Methods:

- `flick(velocityX: real, velocityY: real)`: Starts a flick at the velocity (logical units per second).
- `onContentMoved(handler: () -> none)`: contentX or contentY changed.
- `onContentResized(handler: () -> none)`: The size of the content or of the view changed.
- `onMovingChanged(handler: () -> none)`: `moving` changed.
- `resetContentSize()`: The size of the content follows its children again.
- `scrollBy(dx: real, dy: real)`: Scrolls by the distance from where the view is going (a scroll that runs goes on from its end), as `scrollTo()`.
- `scrollTo(x: real, y: real)`: Scrolls to the position (inside the bounds), animated; at once when the user asks for less motion (`ui::appearance().reducedMotion`).
- `stop()`: Stops the motions where they are.

### ui::Flow

Places its children in rows that wrap at its width (or columns at its height).

Extends `ui::Positioner`.

**Constructor** `ui::Flow(…)`: A flow. Named arguments, all optional: `flow`, `spacing`, `padding`, `paddingLeft`, `paddingTop`, `paddingRight`, `paddingBottom`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `flow` | `ui::FlowDirection` | Rows that wrap at its width, or columns that wrap at its height. (default `ui::FlowDirection::LeftToRight`, group Layout) |
| `properties` | `ui::FlowProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

### ui::GridLayout

Sizes and places its children in a grid of cells (`item.layout.row`, `column`, spans).

Extends `ui::Layout`.

**Constructor** `ui::GridLayout(…)`: A grid layout. Named arguments, all optional: `columns`, `rows`, `flow`, `rowSpacing`, `columnSpacing`, `padding`, `paddingLeft`, `paddingTop`, `paddingRight`, `paddingBottom`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `columnSpacing` | `real` | (default 0.0, group Layout) |
| `columns` | `int` | The columns of a grid filled by rows (0: as many as the children). (default 0, from 0.0 to …, group Layout) |
| `flow` | `ui::FlowDirection` | How the children without a cell fill the grid. (default `ui::FlowDirection::LeftToRight`, group Layout) |
| `properties` | `ui::GridLayoutProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `rowSpacing` | `real` | (default 0.0, group Layout) |
| `rows` | `int` | The rows of a grid filled by columns (0: as many as the children). (default 0, from 0.0 to …, group Layout) |

### ui::ItemView

What the views of rows share: a `ui::Flickable` that shows the elements of a model or of a list of any length, and makes only the rows in sight. In a component the rows are its `for`; what is written before and after it scrolls with them.

Extends `ui::Flickable`.

| Property | Type | Description |
|---|---|---|
| `activateOnClick` | `bool` | A click activates a row (a list of links, a menu), not only a double click. (default false, group Selection) |
| `alternateColor` | `ui::Color` | The background of every other row (none by default). (group Appearance) |
| `cacheMargin` | `real` | How far out of sight the rows are made. (default 80.0, from 0.0 to …, step 10.0, group Behavior) |
| `changeMotion` | `ui::Ease \| none` | How the rows go to their places when the model changes, and come and go; none: at once. (default null, group Behavior) |
| `count` | `int` | How many rows it has. (read-only) |
| `currentIndex` | `int` | The row that the keyboard is on, -1 for none: the one selected when one is at a time. Written, it comes into sight; what the user chooses keeps its binding. (default -1, group Selection) |
| `draggedIndex` | `int` | The row being dragged, -1 for none. (read-only, group State) |
| `dropIndex` | `int` | Where a drop would go now (before the row at the index; `count`: after the last), -1 when nothing is dragged over it. (read-only, group State) |
| `dropKeys` | `list<string>` | The formats of the drags it takes between its rows (`onDropped`): files (`text/uri-list`), a format of the program, the rows of other views (`application/x-ikizama-row`); empty: none. (group Behavior) |
| `focusColor` | `ui::Color` | The outline of the current row while the keyboard is on the view. (group Appearance) |
| `followEnd` | `bool` | At its end it stays there when rows are added, until the user scrolls up (a log, a chat). (default false, group Behavior) |
| `gutter` | `real` | The room beside the rows, at their end, for a scroll bar written in the view. (default 0.0, from 0.0 to …, step 1.0, group Layout) |
| `header` | `ui::Item \| none` | One of the objects written in the view, which stays at its top, over the rows (the header of a table). (default null, group Layout) |
| `hoverColor` | `ui::Color` | The background of the row under the pointer (none by default). (group Appearance) |
| `properties` | `ui::ItemViewProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `reorderable` | `bool` | The user drags the rows to other places with the mouse: a copy of the row follows the pointer, the others make room; at the release a `ui::ListModel` moves the element, then `onReordered`. A row dragged out of the view goes to what takes the format `application/x-ikizama-row` (`onDragFinished` tells what it did). (default false, group Behavior) |
| `reuseItems` | `bool` | A row that goes out of sight is given to the element that comes in: scrolling makes nothing. What a row keeps for itself (a property that does not follow the element) goes with it: keep it in the element, or turn this off and every row is made again. (default true, group Behavior) |
| `rowRadius` | `real` | The corners of those backgrounds. (default 0.0, from 0.0 to …, step 1.0, group Appearance) |
| `selectedIndexes` | `list<int>` | The rows selected, in order. They follow their elements when the model changes. (read-only) |
| `selectionColor` | `ui::Color` | The background of the rows selected. (group Appearance) |
| `selectionMode` | `ui::SelectionMode` | Which rows the user can select: one (the current one), many, none. (default `ui::SelectionMode::Single`, group Selection) |
| `spacing` | `real` | Between a row and the next one. (default 0.0, from 0.0 to …, step 1.0, group Layout) |

Methods:

- `clearSelection()`: No row is selected any more.
- `deselect(index: int)`: The row is not selected any more.
- `indexAt(x: real, y: real) -> int`: The row at a point of the view, -1 for none.
- `isSelected(index: int) -> bool`: The row is selected; a binding that calls it follows the selection.
- `onActivated(handler: (int) -> none)`: A row was chosen: a double click on it (a click with `activateOnClick`), or Return; the handler takes its index.
- `onDragFinished(handler: (int, ui::DropAction) -> none)`: A row dragged out of the view was dropped elsewhere with the action (`Move`: remove its element here), or refused (`None`).
- `onDropped(handler: (ui::DragEvent, int) -> none)`: A drag of one of its `dropKeys` was released between its rows: before the row at the index (`count`: after the last). The row of another view is `e.source` (`if (e.source is BookRow) { ... }`).
- `onReordered(handler: (int, int) -> none)`: The user moved a row (`reorderable`): from its index to the one it has now. A `ui::ListModel` has moved the element already; another model is changed here.
- `scrollToIndex(index: int, position: ui::RowPosition | none = …, animated: bool = …)`: Brings a row into sight, with the least movement or where it is said (`ui::RowPosition`), animated or at once.
- `select(index: int)`: Selects the row too (the only one, when one is at a time).
- `selectAll()`: Selects every row, when many can be.
- `selectRange(first: int, last: int)`: Selects the rows from the first to the last too.
- `setRows: <'T>(ui::Model<'T>, (ui::Property<'T>, ui::Property<int>) -> ui::Item) -> none`: The rows, from a program without components: the elements of the model, each shown by the item that the function makes from two `ui::Property`, the element and its index. The item is given to other elements: it follows them with bindings (`text.properties.text.bind(() => element.value.title)`). In a component it is a `for` in the view.

### ui::GridView

Cells of one size, in lines as wide as the view (photos, icons).

Extends `ui::ItemView`.

**Constructor** `ui::GridView(…)`: A grid. Named arguments, all optional: `cellWidth`, `cellHeight`, `fillWidth`, `currentIndex`, `selectionMode`, `activateOnClick`, `reuseItems`, `cacheMargin`, `spacing`, `gutter`, `followEnd`, `reorderable`, `dropKeys`, `changeMotion`, `selectionColor`, `hoverColor`, `alternateColor`, `focusColor`, `header`, `rowRadius`, `contentWidth`, `contentHeight`, `contentX`, `contentY`, `direction`, `boundsBehavior`, `interactive`, `maximumFlickVelocity`, `wheelStep`, `scrollPadding`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `cellHeight` | `real` | (default 120.0, from 1.0 to …, step 1.0, group Layout) |
| `cellWidth` | `real` | (default 120.0, from 1.0 to …, step 1.0, group Layout) |
| `fillWidth` | `bool` | The cells are wider than `cellWidth` to fill the lines. (default false, group Layout) |
| `properties` | `ui::GridViewProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

### ui::Icon

A monochrome icon painted with `color`, fitted into the item; 24 × 24 by default (the built-in icons are drawn on a grid of 24).

Extends `ui::Item`.

**Constructor** `ui::Icon(…)`: An icon. Named arguments, all optional: `source`, `asynchronous`, `color`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `asynchronous` | `bool` | Decoded on a thread of its own while the window goes on (the default); false: before the source is set. Headless (the tests) the images are always ready at once. (default true, group Image) |
| `color` | `ui::Color` | The color it is painted with (black by default). (group Image) |
| `properties` | `ui::IconProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `source` | `string` | A built-in icon by its name (`"save"`, `"search"`: the icons of Lucide, docs/images.md), or the file of an SVG drawn in one color. (default "", group Image) |
| `status` | `ui::ImageStatus` | `Loading` while the file is decoded, `Ready`, or `Error` (the reason is in the log of the application, U0009). (read-only) |

### ui::Image

An image from a file, fitted into the item by `fillMode`; its implicit size is the size of the image (pixels, or the units of an SVG).

Extends `ui::Item`.

**Constructor** `ui::Image(…)`: An image. Named arguments, all optional: `source`, `asynchronous`, `fillMode`, `smooth`, `color`, `radius`, `slice`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `asynchronous` | `bool` | Decoded on a thread of its own while the window goes on (the default); false: before the source is set. Headless (the tests) the images are always ready at once. (default true, group Image) |
| `color` | `ui::Color` | Multiplies its pixels: white (the default) shows them as they are; its alpha is an opacity. (group Image) |
| `fillMode` | `ui::FillMode` | How the image fills the item (`Stretch`). (default `ui::FillMode::Stretch`, group Image) |
| `properties` | `ui::ImageProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `radius` | `real` | The radius of its corners, antialiased (a round avatar: half its size). (default 0.0, from 0.0 to …, group Image) |
| `slice` | `real` | `NinePatch`: the size of the corners of the image (its pixels), drawn at their size; the edges and the middle stretch. (default 0.0, from 0.0 to …, group Image) |
| `smooth` | `bool` | Filtered when scaled; false: the nearest pixel (pixel art). (default true, group Image) |
| `source` | `string` | The file of the image: PNG, JPEG, WebP or SVG (sharp at every scale). A relative path is relative to the file where it is written. (default "", group Image) |
| `status` | `ui::ImageStatus` | `Loading` while the file is decoded, `Ready`, or `Error` (the reason is in the log of the application, U0009). (read-only) |

### ui::Layer

Its children drawn as one picture, the size of the item (what is outside is cut): its opacity is a group's (the children do not show through each other), with rounded corners, a blur, a shadow, colors and a mask.

Extends `ui::Item`.

**Constructor** `ui::Layer(…)`: A layer. Named arguments, all optional: `radius`, `blur`, `shadow`, `saturation`, `contrast`, `brightness`, `mask`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `blur` | `real` | A Gaussian blur of what is in it (its standard deviation, as CSS's `blur()`). (default 0.0, from 0.0 to …, group Effects) |
| `brightness` | `real` | A factor of the colors: 1 as they are, 0 black. (default 1.0, from 0.0 to …, group Effects) |
| `contrast` | `real` | 1 as they are, 0 all middle gray, above 1 stronger. (default 1.0, from 0.0 to …, group Effects) |
| `mask` | `ui::Item \| none` | One of its children whose alpha masks the layer: drawn only as the mask (a gradient fades the layer, a shape cuts it), visible or not. (group Effects) |
| `properties` | `ui::LayerProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `radius` | `real` | The radius of its corners: what is in it is cut there, antialiased. (default 0.0, from 0.0 to …, group Effects) |
| `saturation` | `real` | The intensity of the colors: 1 as they are, 0 gray. (default 1.0, from 0.0 to …, group Effects) |
| `shadow` | `ui::Shadow \| none` | A shadow of what is in it (the shape of its pixels, not of the item), under it: the color, offset and blur of the `ui::Shadow`. (group Effects) |

### ui::ListView

Rows one under the other, each as high as what it holds and as wide as the view.

Extends `ui::ItemView`.

**Constructor** `ui::ListView(…)`: A list. Named arguments, all optional: `estimatedRowHeight`, `section`, `sectionHeader`, `currentIndex`, `selectionMode`, `activateOnClick`, `reuseItems`, `cacheMargin`, `spacing`, `gutter`, `followEnd`, `reorderable`, `dropKeys`, `changeMotion`, `selectionColor`, `hoverColor`, `alternateColor`, `focusColor`, `header`, `rowRadius`, `contentWidth`, `contentHeight`, `contentX`, `contentY`, `direction`, `boundsBehavior`, `interactive`, `maximumFlickVelocity`, `wheelStep`, `scrollPadding`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `estimatedRowHeight` | `real` | The height that the rows are taken for before the first ones are measured (then their average). (default 24.0, from 1.0 to …, step 1.0, group Behavior) |
| `properties` | `ui::ListViewProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `section` | `((int) -> string) \| none` | The section of the row at an index (`(index) => contacts.get(index).initial`): the rows of a section are together in the model, its title goes above them and stays at the top while they are there; an empty text: none. (default null, group Behavior) |
| `sectionHeader` | `((string) -> ui::Item) \| none` | Makes the title of a section, as wide as the view; none: its name. (default null, group Appearance) |

### ui::PopupBase

The base of `ui::Popup` and `ui::Overlay`: an item that takes no room where it is written and shows its content over the others while it is `opened`.

Extends `ui::Item`.

| Property | Type | Description |
|---|---|---|
| `closeOnEscape` | `bool` | Escape closes it, when nothing in it takes the key. (default true, group Input) |
| `closeOnPressOutside` | `bool` | A press outside of it closes it. (default true, group Input) |
| `content` | `ui::Item` | The parent of what it shows (`add()` puts the children there), in a window only while it is open. (read-only) |
| `opened` | `bool` | It is shown. The user closes it too (Escape, a press outside): a binding given to it stays, and `onClosed` tells. (default false, group State) |
| `properties` | `ui::PopupBaseProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `takesFocus` | `bool` | The keys go to what is in it while it is open: its first item in the chain of Tab has the focus, which goes back where it was when it closes. (default true, group Input) |

Methods:

- `close()`: Closes it (`opened = false`).
- `onClosed(handler: () -> none)`: It closed, whoever closed it.
- `onDismissed(handler: () -> none)`: The user closed it without choosing (Escape, a press outside), before `onClosed`.
- `onOpened(handler: () -> none)`: It opened: what is in it is in its place and has the focus.
- `open()`: Shows it (`opened = true`).

### ui::Popup

What opens next to an item, over the others: a list, a menu, a tooltip. What is written in it fills it, and it is as large as that needs, or as its `width` and `height`; it goes out of the window when it does not fit (`placement`).

Extends `ui::PopupBase`.

**Constructor** `ui::Popup(…)`: A popup, closed. Named arguments, all optional: `anchorItem`, `side`, `alignment`, `gap`, `matchWidth`, `placement`, `hoverDelay`, `opened`, `takesFocus`, `closeOnEscape`, `closeOnPressOutside`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::Alignment` | Along that side: with the start, the center or the end of its item. (default `ui::Alignment::Start`, group Layout) |
| `anchorItem` | `ui::Item \| none` | The item it opens next to; none (the default): its parent. (group Layout) |
| `gap` | `real` | The space between its item and it. (default 4.0, group Layout) |
| `hoverDelay` | `int \| none` | It is a tooltip: it opens when the pointer stays on its item, or Tab reaches it, for these milliseconds, and closes when it leaves, at a press or a key; it takes no input. None (the default): it is not one. (group Input) |
| `matchWidth` | `bool` | It is at least as wide as its item (a drop-down list). (default false, group Layout) |
| `placedSide` | `ui::PopupSide` | The side where it went the last time. (read-only) |
| `placement` | `ui::PopupPlace` | In the window of its item, or in one of its own. (default `ui::PopupPlace::Automatic`, group Layout) |
| `properties` | `ui::PopupProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `side` | `ui::PopupSide` | The side of its item where it goes, when there is room. (default `ui::PopupSide::Below`, group Layout) |

Methods:

- `openAt(x: real, y: real)`: Shows it next to a point of its item (in the units of the item), as a menu where the pointer is.

### ui::Menu

A popup of `ui::MenuItem`s (and `ui::MenuSeparator`s), driven by the keys (Up, Down, Home, End, Right and Left for the submenus, Return, the mnemonics) and the pointer (a press, a move and a release over an item runs it). A menu written in a `ui::MenuItem` is its submenu; one written in a `ui::MenuBar` is a menu of the bar; one written in another item opens with `openAt()`, a context menu (`onContextMenu`). `controls::Menu` draws one.

Extends `ui::Popup`.

**Constructor** `ui::Menu(…)`: A menu, closed. Named arguments, all optional: `title`, `anchorItem`, `side`, `alignment`, `gap`, `matchWidth`, `placement`, `hoverDelay`, `opened`, `takesFocus`, `closeOnEscape`, `closeOnPressOutside`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `properties` | `ui::MenuProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `showsMnemonics` | `bool` | It was opened by the keys: its items underline their mnemonics (never on macOS). (read-only) |
| `title` | `string` | Its title in a `ui::MenuBar`, with the mark of its mnemonic (`"&File"`: Alt+F). (default "", group Text) |

Methods:

- `openFromKeyboard()`: Opens it as the keys do: its first item is the current one.

### ui::MenuBar

The menus of a window: each `ui::Menu` written in it opens from its title (a `ui::MenuBarItem`): a press, the pointer over another title while one is open, Alt and a mnemonic, F10 or Alt alone and the arrows. On macOS its menus go in the bar of the system, which shows their items and their shortcuts (the keys still come to the window).

Extends `ui::Item`.

**Constructor** `ui::MenuBar(…)`: A bar of menus. Named arguments, all optional: `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `menus` | `list<ui::Menu>` | The `ui::Menu`s written in it, in order: `controls::MenuBar` gives each a `ui::MenuBarItem`. (read-only) |
| `properties` | `ui::MenuBarProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `showsMnemonics` | `bool` | The titles underline their mnemonics: Alt is held, or the keys are on the bar (F10, Alt alone). (read-only) |
| `system` | `bool` | Its menus are in the bar of the system (macOS, out of the tests): the bar of the window shows nothing. (read-only) |

### ui::MouseArea

An invisible area that takes the presses of the mouse (or of a finger or a pen): clicks, double clicks, hover, wheel, pinch, a cursor, and drags an item.

Extends `ui::Item`.

**Constructor** `ui::MouseArea(…)`: A mouse area. Named arguments, all optional: `hoverEnabled`, `wheelEnabled`, `pinchEnabled`, `preventStealing`, `acceptedButtons`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `acceptedButtons` | `list<ui::MouseButton>` | The buttons whose presses it takes (`[ui::MouseButton::Left]` by default). (group Input) |
| `containsMouse` | `bool` | The pointer is over it (with the hover on, or while pressed). (read-only) |
| `drag` | `ui::Drag` | What it drags: `area.drag.target = card`. (read-only, group Input) |
| `dragging` | `bool` | It drags its target. (read-only) |
| `hoverEnabled` | `bool` | Follows the pointer over it without a press (`onEntered`, `containsMouse`). (default false, group Input) |
| `mouseX` | `real` | Where the pointer was last. (read-only) |
| `mouseY` | `real` | Where the pointer was last. (read-only) |
| `pinchEnabled` | `bool` | Takes the pinch of a trackpad (`onPinch`). (default false, group Input) |
| `pressed` | `bool` | A button is held. (read-only) |
| `preventStealing` | `bool` | A `ui::Flickable` around it never takes its presses. (default false, group Input) |
| `properties` | `ui::MouseAreaProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `wheelEnabled` | `bool` | Takes the wheel (`onWheel`). (default false, group Input) |

Methods:

- `click()`: Clicks it from the program, at its center (its `onClicked` runs), as a control does for the key Space; nothing when it is disabled.
- `onCanceled(handler: () -> none)`: The press was taken away (a `ui::Flickable` started to scroll): no click.
- `onClicked(handler: (ui::PointerEvent) -> none)`: A press and a release in the area without a drag (`fun (_e) { ... }` when the event is not used).
- `onDoubleClicked(handler: (ui::PointerEvent) -> none)`: The second click of a double click (after its `onClicked`).
- `onDragFinished(handler: () -> none)`
- `onDragStarted(handler: () -> none)`
- `onEntered(handler: () -> none)`: The pointer entered.
- `onExited(handler: () -> none)`: The pointer left.
- `onPinch(handler: (ui::PinchEvent) -> none)`: A pinch of a trackpad over the area (with `pinchEnabled`).
- `onPositionChanged(handler: (ui::PointerEvent) -> none)`: The pointer moved while pressed, or over the area with the hover on.
- `onPressed(handler: (ui::PointerEvent) -> none)`: A button of `acceptedButtons` pressed in the area.
- `onReleased(handler: (ui::PointerEvent) -> none)`: The release.
- `onWheel(handler: (ui::WheelEvent) -> none)`: The wheel turned over the area (with `wheelEnabled`).

### ui::MenuBarItem

The title of a menu of a `ui::MenuBar`, which opens it.

Extends `ui::MouseArea`.

**Constructor** `ui::MenuBarItem(…)`: A title of a menu. Named arguments, all optional: `menu`, `hoverEnabled`, `wheelEnabled`, `pinchEnabled`, `preventStealing`, `acceptedButtons`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `highlighted` | `bool` | Its menu is open, or the keys are on it. (read-only) |
| `menu` | `ui::Menu \| none` | The menu it opens, one of its `ui::MenuBar`. (group Menu) |
| `properties` | `ui::MenuBarItemProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `showsMnemonics` | `bool` | Its bar underlines the mnemonics. (read-only) |

### ui::MenuItem

An item of a `ui::Menu`: a text with its mnemonic, a shortcut shown, an action that it runs. A click, Return or its mnemonic runs it; a `ui::Menu` written in it is its submenu.

Extends `ui::MouseArea`.

**Constructor** `ui::MenuItem(…)`: An item of a menu. Named arguments, all optional: `text`, `icon`, `shortcut`, `checkable`, `checked`, `action`, `hoverEnabled`, `wheelEnabled`, `pinchEnabled`, `preventStealing`, `acceptedButtons`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `action` | `ui::Action \| none` | What it runs, and whose shortcut it shows (its shortcut works while the item is in a window, also in a menu closed); none: it is one itself (`onTriggered`). (group Action) |
| `checkable` | `bool` | Each time it runs it is turned on or off. (default false, group State) |
| `checked` | `bool` | It is on. The user turns it on and off: a binding given to it stays. (default false, group State) |
| `highlighted` | `bool` | It is the current item of its menu: under the pointer, or reached by the keys. (read-only) |
| `icon` | `string` | An icon before the text (a built-in one or the file of an SVG); empty: none. (default "", group Text) |
| `properties` | `ui::MenuItemProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `shortcut` | `string` | The shortcut shown at its end (`"Ctrl+S"`): the one of its action in `controls::MenuItem`. Shown only: the keys are those of the action. (default "", group Text) |
| `showsMnemonics` | `bool` | Its menu was opened by the keys: the mnemonic is underlined. (read-only) |
| `submenu` | `ui::Menu \| none` | The `ui::Menu` written in it, which it opens; none. (read-only) |
| `text` | `string` | What it says, with the mark of its mnemonic (`"&Save"`); `controls::MenuItem` gives the one of its action. (default "", group Text) |

Methods:

- `onToggled(handler: (bool) -> none)`: The user turned it on or off (one without an action).
- `onTriggered(handler: () -> none)`: It ran (after its action).
- `trigger() -> bool`: Runs it as a click does: opens its submenu, or closes the menus and runs its action (or is turned on or off); false when it is disabled.

### ui::MenuSeparator

A line between the groups of items of a menu: the keys go over it.

Extends `ui::Item`.

**Constructor** `ui::MenuSeparator(…)`: A separator. Named arguments, all optional: `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `properties` | `ui::MenuSeparatorProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

### ui::Overlay

Covers the window while it is open: nothing under it can be used. What is written in it is placed in the window with its anchors; a press where there is nothing is outside. The base of the dialogs and of the drawers.

Extends `ui::PopupBase`.

**Constructor** `ui::Overlay(…)`: An overlay, closed. Named arguments, all optional: `scrimColor`, `exitTime`, `opened`, `takesFocus`, `closeOnEscape`, `closeOnPressOutside`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `exitTime` | `int` | How long its content stays, without input, once it is closed, in milliseconds: the time of the animation that takes it away (none when the user asks for less motion). (default 0, from 0.0 to …, group Appearance) |
| `properties` | `ui::OverlayProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `scrimColor` | `ui::Color` | Drawn over the window, under its content (a black that lets the window through). (group Appearance) |

### ui::Path

A shape drawn from SVG path data, filled and stroked; its implicit size reaches what it draws. The pointer is on it only inside its fill or on its line.

Extends `ui::Item`.

**Constructor** `ui::Path(…)`: A path. Named arguments, all optional: `data`, `fill`, `fillRule`, `stroke`, `strokeWidth`, `joinStyle`, `capStyle`, `miterLimit`, `dashes`, `dashOffset`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `capStyle` | `ui::CapStyle` | How the line ends. (default `ui::CapStyle::Butt`, group Path) |
| `dashOffset` | `real` | Where the dashes start along the line (animated: marching ants). (default 0.0, group Path) |
| `dashes` | `list<real>` | The lengths of the dashes and of the gaps of the line, alternated (`[6.0, 4.0]`); empty: a solid line. (group Path) |
| `data` | `string` | The shape as SVG path data, in the units of the item: `M x y` moves, `L` `H` `V` draw lines, `C` `S` `Q` `T` curves, `A` arcs, `Z` closes (lowercase: relative). (default "", group Path) |
| `fill` | `ui::Color` | The color of its inside (transparent by default: not filled). (group Path) |
| `fillRule` | `ui::FillRule` | Which parts of a shape that crosses itself are inside it. (default `ui::FillRule::NonZero`, group Path) |
| `joinStyle` | `ui::JoinStyle` | How the segments of the line meet. (default `ui::JoinStyle::Miter`, group Path) |
| `miterLimit` | `real` | How far a sharp join may go (in widths of the line) before it is cut. (default 4.0, from 1.0 to …, group Path) |
| `properties` | `ui::PathProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `stroke` | `ui::Color` | The color of its line (black by default; transparent: none). (group Path) |
| `strokeWidth` | `real` | The width of its line, across the path (0: none). (default 1.0, from 0.0 to …, group Path) |

### ui::Rectangle

A rectangle with rounded corners, a fill, a border and shadows.

Extends `ui::Item`.

**Constructor** `ui::Rectangle(…)`: A rectangle (white, without border). Named arguments, all optional: `color`, `radius`, `borderWidth`, `borderColor`, `shadows`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `borderColor` | `ui::Color` | The color of the border (black by default). (group Appearance) |
| `borderWidth` | `real` | The width of the border, inside the rectangle. (default 0.0, from 0.0 to …, group Appearance) |
| `color` | `ui::Color` | The fill (white by default). (group Appearance) |
| `properties` | `ui::RectangleProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `radius` | `real` | The radius of the corners. (default 0.0, from 0.0 to …, group Appearance) |
| `shadows` | `list<ui::Shadow>` | Its shadows (`ui::Shadow`), as CSS's box-shadow: the outer ones under it, the inset ones over its fill. (group Appearance) |

### ui::Row

Places its children in a row, left to right.

Extends `ui::Positioner`.

**Constructor** `ui::Row(…)`: Places its children in a row, left to right. Named arguments, all optional: `alignment`, `spacing`, `padding`, `paddingLeft`, `paddingTop`, `paddingRight`, `paddingBottom`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::Alignment` | Where the children go across. (default `ui::Alignment::Auto`, group Layout) |
| `properties` | `ui::RowProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

### ui::RowLayout

Sizes and places its children in a row: those that fill share the space left.

Extends `ui::Layout`.

**Constructor** `ui::RowLayout(…)`: Sizes and places its children in a row: those that fill share the space left. Named arguments, all optional: `spacing`, `padding`, `paddingLeft`, `paddingTop`, `paddingRight`, `paddingBottom`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `properties` | `ui::RowLayoutProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `spacing` | `real` | The space between two children. (default 0.0, group Layout) |

### ui::ScrollBar

A scroll bar that follows a `ui::Flickable`: its thumb can be dragged, a click on its track scrolls a page; visible only while the flickable can scroll.

Extends `ui::Item`.

**Constructor** `ui::ScrollBar(…)`: A scroll bar. Named arguments, all optional: `flickable`, `orientation`, `color`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `color` | `ui::Color` | The color of the thumb (black by default), drawn fainter at rest; the track under the pointer is fainter still. (group Appearance) |
| `dragging` | `bool` | (read-only) |
| `flickable` | `ui::Flickable \| none` | The `ui::Flickable` it follows and scrolls. (group Input) |
| `orientation` | `ui::Orientation` | (default `ui::Orientation::Vertical`, group Appearance) |
| `properties` | `ui::ScrollBarProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

### ui::StackLayout

Its children on top of each other, each filling it, and only one shown: the pages of a `TabBar`. It sets their `visible` itself; its implicit size is the one of the largest.

Extends `ui::Item`.

**Constructor** `ui::StackLayout(…)`: A stack of pages. Named arguments, all optional: `currentIndex`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `currentIndex` | `int` | The child shown, from 0; -1: none. (default 0, from -1.0 to …, group Layout) |
| `properties` | `ui::StackLayoutProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

### ui::TableView

A list whose rows are cells in columns (`ui::TableColumn`): the first object of the `for` is the cell of the first column, and so on. Over a `ui::TreeModel` the first column has the arrows of a `ui::TreeView`. `controls::TableView` has a header too.

Extends `ui::ListView`.

**Constructor** `ui::TableView(…)`: A table. Named arguments, all optional: `columns`, `cellPadding`, `rowPadding`, `sortColumn`, `sortDescending`, `indentation`, `arrowColor`, `estimatedRowHeight`, `section`, `sectionHeader`, `currentIndex`, `selectionMode`, `activateOnClick`, `reuseItems`, `cacheMargin`, `spacing`, `gutter`, `followEnd`, `reorderable`, `dropKeys`, `changeMotion`, `selectionColor`, `hoverColor`, `alternateColor`, `focusColor`, `header`, `rowRadius`, `contentWidth`, `contentHeight`, `contentX`, `contentY`, `direction`, `boundsBehavior`, `interactive`, `maximumFlickVelocity`, `wheelStep`, `scrollPadding`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `arrowColor` | `ui::Color` | The arrow that opens and closes a row of a tree. (group Appearance) |
| `cellPadding` | `real` | The room at the sides of a cell. (default 8.0, from 0.0 to …, step 1.0, group Layout) |
| `columns` | `list<ui::TableColumn>` | Its columns, in order: those written in it in a component. |
| `indentation` | `real` | How far the rows inside another one are from it, when the model is a `ui::TreeModel`. (default 16.0, from 0.0 to …, step 1.0, group Layout) |
| `properties` | `ui::TableViewProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `rowPadding` | `real` | The room above and below the cells. (default 4.0, from 0.0 to …, step 1.0, group Layout) |
| `sortColumn` | `int` | The column that the rows are sorted by, as the header shows, -1 for none: `onSorted` sorts them. (default -1, group Behavior) |
| `sortDescending` | `bool` | The greatest first. (default false, group Behavior) |

Methods:

- `onSorted(handler: (int, bool) -> none)`: The rows have to be sorted by another column, or the other way around: the handler takes the column and whether the greatest come first, and sorts the model (`files.sortBy((f) => f.name, descending)`).
- `toggleSort(column: int)`: What a click on the title of a column does: the rows are sorted by it, or the other way around.

### ui::Text

A text in one style. Without a width it takes its natural width and does not wrap; with one (set, or given by a layout) it wraps when `wrap` is `Word`, is aligned and elided.

Extends `ui::Item`.

**Constructor** `ui::Text(…)`: A text. Named arguments, all optional: `text`, `mnemonic`, `color`, `font`, `fontFamily`, `fontSize`, `fontWeight`, `italic`, `alignment`, `verticalAlignment`, `wrap`, `elide`, `maxLines`, `lineHeight`, `letterSpacing`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::TextAlign` | How the lines are aligned in its width. (default `ui::TextAlign::Start`, group Text) |
| `color` | `ui::Color` | Black by default. (group Text) |
| `elide` | `ui::TextElide` | Where a text that does not fit is cut, with an ellipsis. (default `ui::TextElide::None`, group Text) |
| `elided` | `bool` | Part of the text is not shown. (read-only) |
| `font` | `ui::Font` | Its family, size, weight and style at once. (group Text) |
| `fontFamily` | `string` | The family (empty: the default one, Inter). (default "", group Text) |
| `fontSize` | `real` | In logical units. (default 14.0, from 1.0 to …, step 1.0, group Text) |
| `fontWeight` | `int` | 100 (thin) to 900 (black); 400 is regular, 700 bold. (default 400, from 100.0 to 900.0, step 100.0, group Text) |
| `italic` | `bool` | (default false, group Text) |
| `letterSpacing` | `real` | Added after every character. (default 0.0, step 0.5, group Text) |
| `lineHeight` | `real \| none` | The height of a line as a multiple of the size; none: the font's own. (default null, from 0.5 to 3.0, step 0.1, group Text) |
| `maxLines` | `int` | The most lines shown (0: no limit). (default 0, from 0.0 to …, group Text) |
| `mnemonic` | `ui::Mnemonic` | U25: the text marks the key of a menu with `&` (`"&File"`): the mark is not shown; `Shown` underlines the character marked. (default `ui::Mnemonic::None`, group Text) |
| `properties` | `ui::TextProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `text` | `string` | The text (UTF-8; a line feed starts a paragraph). (default "", group Text) |
| `verticalAlignment` | `ui::VerticalAlign` | Where the lines go when the item is taller than them. (default `ui::VerticalAlign::Top`, group Text) |
| `wrap` | `ui::TextWrap` | `Word` wraps the lines at the width of the item (when it has one). (default `ui::TextWrap::None`, group Text) |

### ui::TextEdit

A text that the user writes, on more lines or on one: the cursor, the selection, the clipboard, the history of the changes, the input methods. It is a `ui::Flickable` on its text (a `ui::ScrollBar` follows it) and draws nothing around it: `controls::TextField` and `controls::TextArea` do.

Extends `ui::Flickable`.

**Constructor** `ui::TextEdit(…)`: A text to edit. Named arguments, all optional: `text`, `color`, `font`, `fontFamily`, `fontSize`, `fontWeight`, `italic`, `alignment`, `verticalAlignment`, `wrap`, `lineHeight`, `letterSpacing`, `multiline`, `readOnly`, `password`, `maximumLength`, `mask`, `purpose`, `tabInserts`, `placeholder`, `placeholderColor`, `selectionColor`, `cursorColor`, `cursorWidth`, `cursorPosition`, `syntax`, `contentWidth`, `contentHeight`, `contentX`, `contentY`, `direction`, `boundsBehavior`, `interactive`, `maximumFlickVelocity`, `wheelStep`, `scrollPadding`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::TextAlign` | How the lines are aligned in its width. (default `ui::TextAlign::Start`, group Text) |
| `canRedo` | `bool` | There is an undone change to make again. (read-only) |
| `canUndo` | `bool` | There is a change to undo. (read-only) |
| `color` | `ui::Color` | Black by default. (group Text) |
| `composing` | `bool` | An input method is composing a text at the cursor (shown, not in `text` yet). (read-only) |
| `cursorColor` | `ui::Color \| none` | none: the color of the text. (default null, group Appearance) |
| `cursorColumn` | `int` | The characters before the cursor in its line. (read-only) |
| `cursorLine` | `int` | The line of the cursor, from 0. (read-only) |
| `cursorPosition` | `int` | The characters before the cursor; writing it selects nothing. |
| `cursorWidth` | `real` | (default 1.0, from 0.0 to 8.0, step 0.5, group Appearance) |
| `font` | `ui::Font` | Its family, size, weight and style at once. (group Text) |
| `fontFamily` | `string` | The family (empty: the default one, Inter). (default "", group Text) |
| `fontSize` | `real` | In logical units. (default 14.0, from 1.0 to …, step 1.0, group Text) |
| `fontWeight` | `int` | 100 (thin) to 900 (black); 400 is regular, 700 bold. (default 400, from 100.0 to 900.0, step 100.0, group Text) |
| `italic` | `bool` | (default false, group Text) |
| `length` | `int` | The characters of the text. (read-only) |
| `letterSpacing` | `real` | Added after every character. (default 0.0, step 0.5, group Text) |
| `lineCount` | `int` | The lines of the text, between its line feeds (one that wraps is one line). (read-only) |
| `lineHeight` | `real \| none` | The height of a line as a multiple of the size; none: the font's own. (default null, from 0.5 to 3.0, step 0.1, group Text) |
| `mask` | `string` | The shape of what the user writes on one line, as `##/##/####`: `#` is a digit, `A` a letter, `N` one or the other, `*` any character, after a `\` the sign itself; the other signs are written by themselves. Empty: any text. (default "", group Input) |
| `maskFilled` | `bool` | Every place of the mask has its character (true without a mask). (read-only) |
| `maximumLength` | `int` | The most characters the user can write (0: no limit). (default 0, from 0.0 to …, group Input) |
| `multiline` | `bool` | Return starts a new line; otherwise the text is one line that scrolls sideways, and Return is `onAccepted`. (default true, group Text) |
| `password` | `bool` | A dot for each character, which cannot be copied. (default false, group Input) |
| `placeholder` | `string` | Shown while the text is empty: what is written there. (default "", group Text) |
| `placeholderColor` | `ui::Color` | (group Text) |
| `properties` | `ui::TextEditProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |
| `purpose` | `ui::TextPurpose` | What is written in it. (default `ui::TextPurpose::Text`, group Input) |
| `readOnly` | `bool` | The user selects and copies its text, and cannot change it. (default false, group Input) |
| `selectedText` | `string` | Empty for a password. (read-only) |
| `selectionColor` | `ui::Color` | Behind the selected text. (group Appearance) |
| `selectionEnd` | `int` | After the last character selected. (read-only) |
| `selectionStart` | `int` | The first character selected; the same as `selectionEnd` when nothing is (`select()`). (read-only) |
| `syntax` | `ui::Syntax \| none` | The colors of the syntax of the text, under its marks; none: one color. (default null, group Appearance) |
| `tabInserts` | `bool` | Tab writes a tab instead of moving the focus (an editor of code); Shift+Tab still moves it. (default false, group Input) |
| `text` | `string` | The text, changed by the user too (without what an input method is composing). Writing it forgets the history of the changes; the same text changes nothing. (default "", group Text) |
| `verticalAlignment` | `ui::VerticalAlign` | Where the lines go when the item is taller than them. (default `ui::VerticalAlign::Top`, group Text) |
| `wrap` | `ui::TextWrap` | `Word` wraps the lines at the width of the item (when it has one). (default `ui::TextWrap::Word`, group Text) |

Methods:

- `copy()`: Copies the selected text to the clipboard (not of a password).
- `cut()`: Copies the selected text to the clipboard and deletes it.
- `find(text: string, from: int = …, backwards: bool = …, matchCase: bool = …) -> int`: Where the text is next, from `from` on (or before it, `backwards`), going on from the other end: the characters before it, -1 when it is nowhere. Without `matchCase` the letters are compared without their case.
- `insertText(text: string)`: Writes the text in the place of the selection, as the user pasting it: it is undone with `undo()`.
- `mark(start: int, end: int, style: ui::SpanStyle)`: Gives the characters from `start` to `end` the style, over the marks there before: they move with the text, a character deleted loses its marks, one written among them has none.
- `onAccepted(handler: () -> none)`: Return on one line (on more lines, Ctrl+Return).
- `onEdited(handler: () -> none)`: The user changed the text: typed, deleted, pasted, undone (not a change of the program).
- `paste()`: Writes the text of the clipboard in the place of the selection.
- `positionAt(x: real, y: real) -> int`: The characters before the point of the item (`select()`, `cursorPosition`).
- `rectAt(position: int) -> ui::Rect`: Where the cursor is drawn at the position, in the units of the item.
- `redo()`: Makes the last change undone again.
- `removeText(start: int, end: int)`: Deletes the characters from `start` to `end`, as the user does.
- `select(start: int, end: int)`: Selects the characters from `start` to `end`, where the cursor goes.
- `selectAll()`: Selects the whole text.
- `undo()`: Undoes the last change of the user.
- `unmark(start: int = …, end: int = …)`: Removes the marks of the characters from `start` to `end` (-1: to the end).

### ui::TreeView

The rows of a `ui::TreeModel`, indented by their depth, with an arrow before those that have others inside: a click on it opens and closes them, and so do Right and Left, which then go to the first one inside and to the one around.

Extends `ui::ListView`.

**Constructor** `ui::TreeView(…)`: A tree. Named arguments, all optional: `indentation`, `arrowColor`, `estimatedRowHeight`, `section`, `sectionHeader`, `currentIndex`, `selectionMode`, `activateOnClick`, `reuseItems`, `cacheMargin`, `spacing`, `gutter`, `followEnd`, `reorderable`, `dropKeys`, `changeMotion`, `selectionColor`, `hoverColor`, `alternateColor`, `focusColor`, `header`, `rowRadius`, `contentWidth`, `contentHeight`, `contentX`, `contentY`, `direction`, `boundsBehavior`, `interactive`, `maximumFlickVelocity`, `wheelStep`, `scrollPadding`, `name`, `x`, `y`, `width`, `height`, `z`, `visible`, `opacity`, `scale`, `rotation`, `transformOrigin`, `clip`, `enabled`, `cursor`, `focusPolicy`, `focusScope`, `inputTransparent`, `layoutDirection`, `implicitWidth`, `implicitHeight`, `accessibleState`, `accessibleValue`, `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleMinimum`, `accessibleMaximum`, `state`, `children`.

| Property | Type | Description |
|---|---|---|
| `arrowColor` | `ui::Color` | The arrow that opens and closes a row of a tree. (group Appearance) |
| `indentation` | `real` | How far the rows inside another one are from it, when the model is a `ui::TreeModel`. (default 16.0, from 0.0 to …, step 1.0, group Layout) |
| `properties` | `ui::TreeViewProperties` | Its properties as `ui::Property` values, to bind them and follow their changes: `item.properties.width.bind(() => other.width / 2.0)`. (read-only) |

## Properties and signals

### ui::Property

A value that bindings and handlers follow: `ui::Property(0)`, or a property of an item (`label.properties.width`). Reading it in the function of a binding makes the binding depend on it; writing it updates what depends on it (before the next frame, or when read).

**Constructor** `ui::Property(value: 'T, …)`: A property of the script with its value and, for the messages, a name. Named arguments, all optional: `name`.

| Property | Type | Description |
|---|---|---|
| `bound` | `bool` | It has a binding (a write by the program breaks it). (read-only) |
| `name` | `string` | Its name in the messages (a binding loop): the one given, or the property of the item. (read-only) |
| `value` | `'T` | The value: `p.value` is `p.get()`, `p.value = v` is `p.set(v)`. |

Methods:

- `bind(function: () -> 'T)`: From now on the value is the result of the function, evaluated again when a property it read changes (its dependencies are found at each evaluation). Replaces the binding it had.
- `get() -> 'T`: The value, up to date (a binding waiting is evaluated first).
- `onChanged(handler: ('T) -> none) -> ui::Connection`: Calls the handler with the new value after each change (when the handler or the frame that made it ends); returns its `ui::Connection`. The handler goes with the property.
- `set(value: 'T)`: Writes the value; its binding, if any, breaks (as in QML).
- `unbind()`: The binding goes; the value stays.

### ui::Connection

A handler connected to a `ui::Signal` or to the changes of a `ui::Property`: `disconnect()` removes it. Dropping the connection keeps the handler.

| Property | Type | Description |
|---|---|---|
| `connected` | `bool` | The handler is still connected: not disconnected, and its signal or property still lives. (read-only) |

Methods:

- `disconnect()`: The handler will not run again (nothing when it is already gone).

### ui::Signal

A signal of the script: `connect()` a handler, `emit()` a value to call them in order. Several values are a tuple (`ui::Signal<(int, string)>`, the handler `(p) => ... p.0 ... p.1`); none for a signal without values (`ui::Signal<none>`, `emit(none)`).

**Constructor** `ui::Signal()`

| Property | Type | Description |
|---|---|---|
| `connections` | `int` | The handlers connected. (read-only) |

Methods:

- `connect(handler: ('T) -> none, owner: ui::Item | none = …) -> ui::Connection`: Calls the handler at each `emit()`; returns its `ui::Connection`. With an owner item the handler goes with the item (it is held by the item, not by the signal).
- `disconnectAll()`: No handler is connected any more.
- `emit(value: 'T)`: Calls the handlers, in the order they were connected, with the value; a runtime error of one is reported and the others run.

### ui::ItemProperties

The properties of a `ui::Item` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

| Property | Type | Description |
|---|---|---|
| `accessibleDescription` | `ui::Property<string>` | What a screen reader says after its name: what it does, more than its name says. (read-only) |
| `accessibleMaximum` | `ui::Property<real>` | The largest value of a slider or a progress bar, for a screen reader; not above `accessibleMinimum`: no range. (read-only) |
| `accessibleMinimum` | `ui::Property<real>` | The smallest value of a slider or a progress bar, for a screen reader (with `accessibleMaximum` above it). (read-only) |
| `accessibleName` | `ui::Property<string>` | What a screen reader calls it (`"Close"` for a button with an icon alone); empty: the texts inside it. (read-only) |
| `accessibleRole` | `ui::Property<ui::Role>` | What it is for a screen reader (`ui::Role::Button`): `Automatic`, the role of its kind; `None`, nothing. (read-only) |
| `accessibleState` | `ui::Property<string>` | The states of a control made of items, words separated by spaces (`checked`, `expanded`): the textual tree shows them, the selectors find them (`CheckBox:checked`). (read-only) |
| `accessibleValue` | `ui::Property<string>` | The value of a control as a text (`40`, `70%`): the textual tree shows it as `value=40`, a screen reader reads it. (read-only) |
| `children` | `ui::Property<list<ui::Item>>` | Its children, in their order (a copy: `add()` and `remove()` change them). (read-only) |
| `clip` | `ui::Property<bool>` | Its children are drawn only inside it (its own drawing is not clipped). (read-only) |
| `cursor` | `ui::Property<ui::Cursor>` | The mouse cursor over the item. (read-only) |
| `disabled` | `ui::Property<bool>` | It takes no input: it is not `enabled`, or one of the items around it is not. (read-only) |
| `enabled` | `ui::Property<bool>` | Disabled items and their children take no input. (read-only) |
| `focusPolicy` | `ui::Property<ui::FocusPolicy>` | How the item takes the keyboard focus. (read-only) |
| `focusScope` | `ui::Property<bool>` | Remembers which of its descendants had the focus. (read-only) |
| `focused` | `ui::Property<bool>` | It has the keyboard focus. (read-only) |
| `height` | `ui::Property<real>` | The height set (or given by its layout or anchors), else the implicit height of its content. (read-only) |
| `hovered` | `ui::Property<bool>` | A pointer is over it (for an item that follows the hover). (read-only) |
| `implicitHeight` | `ui::Property<real>` | The natural height of its content, the height of an item that has no other. Written, it is the one the program gives. (read-only) |
| `implicitWidth` | `ui::Property<real>` | The natural width of its content, the width of an item that has no other. Written, it is the one the program gives: a control gives the width of its label and its padding. (read-only) |
| `inputTransparent` | `ui::Property<bool>` | The pointer goes through it and its children, and Tab passes them. (read-only) |
| `layoutDirection` | `ui::Property<ui::LayoutDirection>` | Right to left mirrors the layouts inside it. (read-only) |
| `mirrored` | `ui::Property<bool>` | Its content goes right to left (`layoutDirection`, its own or of the items around it): a position computed by hand looks at it. (read-only) |
| `name` | `ui::Property<string>` | Its name in the textual tree of the tools and their selectors. (read-only) |
| `opacity` | `ui::Property<real>` | 0–1, multiplied with the parent's. (read-only) |
| `parent` | `ui::Property<ui::Item \| none>` | Its parent, none when it has none. (read-only) |
| `rotation` | `ui::Property<real>` | Degrees, clockwise, around its transform origin. (read-only) |
| `scale` | `ui::Property<real>` | Around its transform origin. (read-only) |
| `shown` | `ui::Property<bool>` | It is in a window, and neither it nor an item around it is hidden: what moves by itself with a timer stops when it is not. (read-only) |
| `state` | `ui::Property<string>` | The name of its current state (`states`), empty for none. Written, the state that it has while no condition of the others holds: `card.state = "wide"`, `card.state = ""` for none. (read-only) |
| `transformOrigin` | `ui::Property<ui::TransformOrigin>` | The point that stays in place when the item is scaled or rotated. (read-only) |
| `visible` | `ui::Property<bool>` | Hidden items and their children are not drawn and take no input. (read-only) |
| `visibleFocus` | `ui::Property<bool>` | It has the keyboard focus, taken with the keyboard: a control shows where the focus is (a click does not ask for it). (read-only) |
| `width` | `ui::Property<real>` | The width set (or given by its layout or anchors), else the implicit width of its content. (read-only) |
| `x` | `ui::Property<real>` | In the units of its parent. (read-only) |
| `y` | `ui::Property<real>` | In the units of its parent. (read-only) |
| `z` | `ui::Property<real>` | The order among its siblings: higher is drawn over. (read-only) |

### ui::LayoutItemProperties

The properties of a `ui::Layout` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `padding` | `ui::Property<real>` | The space between its edges and its children, on the four sides. (read-only) |
| `paddingBottom` | `ui::Property<real>` | (read-only) |
| `paddingLeft` | `ui::Property<real>` | (read-only) |
| `paddingRight` | `ui::Property<real>` | (read-only) |
| `paddingTop` | `ui::Property<real>` | (read-only) |

### ui::ColumnLayoutProperties

The properties of a `ui::ColumnLayout` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::LayoutItemProperties`.

| Property | Type | Description |
|---|---|---|
| `spacing` | `ui::Property<real>` | The space between two children. (read-only) |

### ui::PositionerProperties

The properties of a `ui::Positioner` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `padding` | `ui::Property<real>` | The space between its edges and its children, on the four sides. (read-only) |
| `paddingBottom` | `ui::Property<real>` | (read-only) |
| `paddingLeft` | `ui::Property<real>` | (read-only) |
| `paddingRight` | `ui::Property<real>` | (read-only) |
| `paddingTop` | `ui::Property<real>` | (read-only) |
| `spacing` | `ui::Property<real>` | The space between two children. (read-only) |

### ui::ColumnProperties

The properties of a `ui::Column` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::PositionerProperties`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::Property<ui::Alignment>` | Where the children go across. (read-only) |

### ui::DropAreaProperties

The properties of a `ui::DropArea` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `acceptedActions` | `ui::Property<list<ui::DropAction>>` | The actions it takes (all by default). (read-only) |
| `active` | `ui::Property<bool>` | It takes the drags (true by default). (read-only) |
| `containsDrag` | `ui::Property<bool>` | A drag that it takes is over it. (read-only) |
| `dragAction` | `ui::Property<ui::DropAction>` | The action that a drop there would do (`None`: refused there). (read-only) |
| `dragX` | `ui::Property<real>` | Where the drag is over it. (read-only) |
| `dragY` | `ui::Property<real>` | (read-only) |
| `keys` | `ui::Property<list<string>>` | The formats it takes (`["text/uri-list"]` for files, `["text/plain"]` for a text, a format of the program); empty: any drag. (read-only) |

### ui::FlickableProperties

The properties of a `ui::Flickable` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `boundsBehavior` | `ui::Property<ui::BoundsBehavior>` | Whether the content goes past its edges. (read-only) |
| `contentHeight` | `ui::Property<real>` | The height of the content: set, else the extent of its children. (read-only) |
| `contentWidth` | `ui::Property<real>` | The width of the content: set, else the extent of its children. (read-only) |
| `contentX` | `ui::Property<real>` | Where the view is in the content (set: moves it at once). (read-only) |
| `contentY` | `ui::Property<real>` | Where the view is in the content (set: moves it at once). (read-only) |
| `direction` | `ui::Property<ui::FlickDirection>` | The axes along which it scrolls. (read-only) |
| `dragging` | `ui::Property<bool>` | (read-only) |
| `flicking` | `ui::Property<bool>` | A motion runs (a flick, a spring back, an animated scroll). (read-only) |
| `interactive` | `ui::Property<bool>` | Dragged and flicked by the pointer (the wheel and the program scroll anyway). (read-only) |
| `maximumFlickVelocity` | `ui::Property<real>` | Logical units per second. (read-only) |
| `moving` | `ui::Property<bool>` | Dragged or flicking. (read-only) |
| `scrollPadding` | `ui::Property<real>` | The room at the edges of the view that something over it covers (the arrows of a tab bar): what is brought into view is placed inside it. (read-only) |
| `wheelStep` | `ui::Property<real>` | How far a step of the wheel scrolls. (read-only) |

### ui::FlowProperties

The properties of a `ui::Flow` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::PositionerProperties`.

| Property | Type | Description |
|---|---|---|
| `flow` | `ui::Property<ui::FlowDirection>` | Rows that wrap at its width, or columns that wrap at its height. (read-only) |

### ui::GridLayoutProperties

The properties of a `ui::GridLayout` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::LayoutItemProperties`.

| Property | Type | Description |
|---|---|---|
| `columnSpacing` | `ui::Property<real>` | (read-only) |
| `columns` | `ui::Property<int>` | The columns of a grid filled by rows (0: as many as the children). (read-only) |
| `flow` | `ui::Property<ui::FlowDirection>` | How the children without a cell fill the grid. (read-only) |
| `rowSpacing` | `ui::Property<real>` | (read-only) |
| `rows` | `ui::Property<int>` | The rows of a grid filled by columns (0: as many as the children). (read-only) |

### ui::ItemViewProperties

The properties of a `ui::ItemView` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::FlickableProperties`.

| Property | Type | Description |
|---|---|---|
| `activateOnClick` | `ui::Property<bool>` | A click activates a row (a list of links, a menu), not only a double click. (read-only) |
| `alternateColor` | `ui::Property<ui::Color>` | The background of every other row (none by default). (read-only) |
| `cacheMargin` | `ui::Property<real>` | How far out of sight the rows are made. (read-only) |
| `changeMotion` | `ui::Property<ui::Ease \| none>` | How the rows go to their places when the model changes, and come and go; none: at once. (read-only) |
| `count` | `ui::Property<int>` | How many rows it has. (read-only) |
| `currentIndex` | `ui::Property<int>` | The row that the keyboard is on, -1 for none: the one selected when one is at a time. Written, it comes into sight; what the user chooses keeps its binding. (read-only) |
| `draggedIndex` | `ui::Property<int>` | The row being dragged, -1 for none. (read-only) |
| `dropIndex` | `ui::Property<int>` | Where a drop would go now (before the row at the index; `count`: after the last), -1 when nothing is dragged over it. (read-only) |
| `dropKeys` | `ui::Property<list<string>>` | The formats of the drags it takes between its rows (`onDropped`): files (`text/uri-list`), a format of the program, the rows of other views (`application/x-ikizama-row`); empty: none. (read-only) |
| `focusColor` | `ui::Property<ui::Color>` | The outline of the current row while the keyboard is on the view. (read-only) |
| `followEnd` | `ui::Property<bool>` | At its end it stays there when rows are added, until the user scrolls up (a log, a chat). (read-only) |
| `gutter` | `ui::Property<real>` | The room beside the rows, at their end, for a scroll bar written in the view. (read-only) |
| `header` | `ui::Property<ui::Item \| none>` | One of the objects written in the view, which stays at its top, over the rows (the header of a table). (read-only) |
| `hoverColor` | `ui::Property<ui::Color>` | The background of the row under the pointer (none by default). (read-only) |
| `reorderable` | `ui::Property<bool>` | The user drags the rows to other places with the mouse: a copy of the row follows the pointer, the others make room; at the release a `ui::ListModel` moves the element, then `onReordered`. A row dragged out of the view goes to what takes the format `application/x-ikizama-row` (`onDragFinished` tells what it did). (read-only) |
| `reuseItems` | `ui::Property<bool>` | A row that goes out of sight is given to the element that comes in: scrolling makes nothing. What a row keeps for itself (a property that does not follow the element) goes with it: keep it in the element, or turn this off and every row is made again. (read-only) |
| `rowRadius` | `ui::Property<real>` | The corners of those backgrounds. (read-only) |
| `selectedIndexes` | `ui::Property<list<int>>` | The rows selected, in order. They follow their elements when the model changes. (read-only) |
| `selectionColor` | `ui::Property<ui::Color>` | The background of the rows selected. (read-only) |
| `selectionMode` | `ui::Property<ui::SelectionMode>` | Which rows the user can select: one (the current one), many, none. (read-only) |
| `spacing` | `ui::Property<real>` | Between a row and the next one. (read-only) |

### ui::GridViewProperties

The properties of a `ui::GridView` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemViewProperties`.

| Property | Type | Description |
|---|---|---|
| `cellHeight` | `ui::Property<real>` | (read-only) |
| `cellWidth` | `ui::Property<real>` | (read-only) |
| `fillWidth` | `ui::Property<bool>` | The cells are wider than `cellWidth` to fill the lines. (read-only) |

### ui::IconProperties

The properties of a `ui::Icon` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `asynchronous` | `ui::Property<bool>` | Decoded on a thread of its own while the window goes on (the default); false: before the source is set. Headless (the tests) the images are always ready at once. (read-only) |
| `color` | `ui::Property<ui::Color>` | The color it is painted with (black by default). (read-only) |
| `source` | `ui::Property<string>` | A built-in icon by its name (`"save"`, `"search"`: the icons of Lucide, docs/images.md), or the file of an SVG drawn in one color. (read-only) |
| `status` | `ui::Property<ui::ImageStatus>` | `Loading` while the file is decoded, `Ready`, or `Error` (the reason is in the log of the application, U0009). (read-only) |

### ui::ImageProperties

The properties of a `ui::Image` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `asynchronous` | `ui::Property<bool>` | Decoded on a thread of its own while the window goes on (the default); false: before the source is set. Headless (the tests) the images are always ready at once. (read-only) |
| `color` | `ui::Property<ui::Color>` | Multiplies its pixels: white (the default) shows them as they are; its alpha is an opacity. (read-only) |
| `fillMode` | `ui::Property<ui::FillMode>` | How the image fills the item (`Stretch`). (read-only) |
| `radius` | `ui::Property<real>` | The radius of its corners, antialiased (a round avatar: half its size). (read-only) |
| `slice` | `ui::Property<real>` | `NinePatch`: the size of the corners of the image (its pixels), drawn at their size; the edges and the middle stretch. (read-only) |
| `smooth` | `ui::Property<bool>` | Filtered when scaled; false: the nearest pixel (pixel art). (read-only) |
| `source` | `ui::Property<string>` | The file of the image: PNG, JPEG, WebP or SVG (sharp at every scale). A relative path is relative to the file where it is written. (read-only) |
| `status` | `ui::Property<ui::ImageStatus>` | `Loading` while the file is decoded, `Ready`, or `Error` (the reason is in the log of the application, U0009). (read-only) |

### ui::LayerProperties

The properties of a `ui::Layer` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `blur` | `ui::Property<real>` | A Gaussian blur of what is in it (its standard deviation, as CSS's `blur()`). (read-only) |
| `brightness` | `ui::Property<real>` | A factor of the colors: 1 as they are, 0 black. (read-only) |
| `contrast` | `ui::Property<real>` | 1 as they are, 0 all middle gray, above 1 stronger. (read-only) |
| `mask` | `ui::Property<ui::Item \| none>` | One of its children whose alpha masks the layer: drawn only as the mask (a gradient fades the layer, a shape cuts it), visible or not. (read-only) |
| `radius` | `ui::Property<real>` | The radius of its corners: what is in it is cut there, antialiased. (read-only) |
| `saturation` | `ui::Property<real>` | The intensity of the colors: 1 as they are, 0 gray. (read-only) |
| `shadow` | `ui::Property<ui::Shadow \| none>` | A shadow of what is in it (the shape of its pixels, not of the item), under it: the color, offset and blur of the `ui::Shadow`. (read-only) |

### ui::ListViewProperties

The properties of a `ui::ListView` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemViewProperties`.

| Property | Type | Description |
|---|---|---|
| `estimatedRowHeight` | `ui::Property<real>` | The height that the rows are taken for before the first ones are measured (then their average). (read-only) |
| `section` | `ui::Property<((int) -> string) \| none>` | The section of the row at an index (`(index) => contacts.get(index).initial`): the rows of a section are together in the model, its title goes above them and stays at the top while they are there; an empty text: none. (read-only) |
| `sectionHeader` | `ui::Property<((string) -> ui::Item) \| none>` | Makes the title of a section, as wide as the view; none: its name. (read-only) |

### ui::MouseAreaProperties

The properties of a `ui::MouseArea` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `acceptedButtons` | `ui::Property<list<ui::MouseButton>>` | The buttons whose presses it takes (`[ui::MouseButton::Left]` by default). (read-only) |
| `containsMouse` | `ui::Property<bool>` | The pointer is over it (with the hover on, or while pressed). (read-only) |
| `dragging` | `ui::Property<bool>` | It drags its target. (read-only) |
| `hoverEnabled` | `ui::Property<bool>` | Follows the pointer over it without a press (`onEntered`, `containsMouse`). (read-only) |
| `mouseX` | `ui::Property<real>` | Where the pointer was last. (read-only) |
| `mouseY` | `ui::Property<real>` | Where the pointer was last. (read-only) |
| `pinchEnabled` | `ui::Property<bool>` | Takes the pinch of a trackpad (`onPinch`). (read-only) |
| `pressed` | `ui::Property<bool>` | A button is held. (read-only) |
| `preventStealing` | `ui::Property<bool>` | A `ui::Flickable` around it never takes its presses. (read-only) |
| `wheelEnabled` | `ui::Property<bool>` | Takes the wheel (`onWheel`). (read-only) |

### ui::MenuBarItemProperties

The properties of a `ui::MenuBarItem` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::MouseAreaProperties`.

| Property | Type | Description |
|---|---|---|
| `highlighted` | `ui::Property<bool>` | Its menu is open, or the keys are on it. (read-only) |
| `menu` | `ui::Property<ui::Menu \| none>` | The menu it opens, one of its `ui::MenuBar`. (read-only) |
| `showsMnemonics` | `ui::Property<bool>` | Its bar underlines the mnemonics. (read-only) |

### ui::MenuBarProperties

The properties of a `ui::MenuBar` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `menus` | `ui::Property<list<ui::Menu>>` | The `ui::Menu`s written in it, in order: `controls::MenuBar` gives each a `ui::MenuBarItem`. (read-only) |
| `showsMnemonics` | `ui::Property<bool>` | The titles underline their mnemonics: Alt is held, or the keys are on the bar (F10, Alt alone). (read-only) |
| `system` | `ui::Property<bool>` | Its menus are in the bar of the system (macOS, out of the tests): the bar of the window shows nothing. (read-only) |

### ui::MenuItemProperties

The properties of a `ui::MenuItem` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::MouseAreaProperties`.

| Property | Type | Description |
|---|---|---|
| `action` | `ui::Property<ui::Action \| none>` | What it runs, and whose shortcut it shows (its shortcut works while the item is in a window, also in a menu closed); none: it is one itself (`onTriggered`). (read-only) |
| `checkable` | `ui::Property<bool>` | Each time it runs it is turned on or off. (read-only) |
| `checked` | `ui::Property<bool>` | It is on. The user turns it on and off: a binding given to it stays. (read-only) |
| `highlighted` | `ui::Property<bool>` | It is the current item of its menu: under the pointer, or reached by the keys. (read-only) |
| `icon` | `ui::Property<string>` | An icon before the text (a built-in one or the file of an SVG); empty: none. (read-only) |
| `shortcut` | `ui::Property<string>` | The shortcut shown at its end (`"Ctrl+S"`): the one of its action in `controls::MenuItem`. Shown only: the keys are those of the action. (read-only) |
| `showsMnemonics` | `ui::Property<bool>` | Its menu was opened by the keys: the mnemonic is underlined. (read-only) |
| `submenu` | `ui::Property<ui::Menu \| none>` | The `ui::Menu` written in it, which it opens; none. (read-only) |
| `text` | `ui::Property<string>` | What it says, with the mark of its mnemonic (`"&Save"`); `controls::MenuItem` gives the one of its action. (read-only) |

### ui::PopupBaseProperties

The properties of a `ui::PopupBase` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `closeOnEscape` | `ui::Property<bool>` | Escape closes it, when nothing in it takes the key. (read-only) |
| `closeOnPressOutside` | `ui::Property<bool>` | A press outside of it closes it. (read-only) |
| `opened` | `ui::Property<bool>` | It is shown. The user closes it too (Escape, a press outside): a binding given to it stays, and `onClosed` tells. (read-only) |
| `takesFocus` | `ui::Property<bool>` | The keys go to what is in it while it is open: its first item in the chain of Tab has the focus, which goes back where it was when it closes. (read-only) |

### ui::PopupProperties

The properties of a `ui::Popup` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::PopupBaseProperties`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::Property<ui::Alignment>` | Along that side: with the start, the center or the end of its item. (read-only) |
| `anchorItem` | `ui::Property<ui::Item \| none>` | The item it opens next to; none (the default): its parent. (read-only) |
| `gap` | `ui::Property<real>` | The space between its item and it. (read-only) |
| `hoverDelay` | `ui::Property<int \| none>` | It is a tooltip: it opens when the pointer stays on its item, or Tab reaches it, for these milliseconds, and closes when it leaves, at a press or a key; it takes no input. None (the default): it is not one. (read-only) |
| `matchWidth` | `ui::Property<bool>` | It is at least as wide as its item (a drop-down list). (read-only) |
| `placedSide` | `ui::Property<ui::PopupSide>` | The side where it went the last time. (read-only) |
| `placement` | `ui::Property<ui::PopupPlace>` | In the window of its item, or in one of its own. (read-only) |
| `side` | `ui::Property<ui::PopupSide>` | The side of its item where it goes, when there is room. (read-only) |

### ui::MenuProperties

The properties of a `ui::Menu` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::PopupProperties`.

| Property | Type | Description |
|---|---|---|
| `showsMnemonics` | `ui::Property<bool>` | It was opened by the keys: its items underline their mnemonics (never on macOS). (read-only) |
| `title` | `ui::Property<string>` | Its title in a `ui::MenuBar`, with the mark of its mnemonic (`"&File"`: Alt+F). (read-only) |

### ui::MenuSeparatorProperties

The properties of a `ui::MenuSeparator` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

### ui::OverlayProperties

The properties of a `ui::Overlay` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::PopupBaseProperties`.

| Property | Type | Description |
|---|---|---|
| `exitTime` | `ui::Property<int>` | How long its content stays, without input, once it is closed, in milliseconds: the time of the animation that takes it away (none when the user asks for less motion). (read-only) |
| `scrimColor` | `ui::Property<ui::Color>` | Drawn over the window, under its content (a black that lets the window through). (read-only) |

### ui::PathProperties

The properties of a `ui::Path` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `capStyle` | `ui::Property<ui::CapStyle>` | How the line ends. (read-only) |
| `dashOffset` | `ui::Property<real>` | Where the dashes start along the line (animated: marching ants). (read-only) |
| `dashes` | `ui::Property<list<real>>` | The lengths of the dashes and of the gaps of the line, alternated (`[6.0, 4.0]`); empty: a solid line. (read-only) |
| `data` | `ui::Property<string>` | The shape as SVG path data, in the units of the item: `M x y` moves, `L` `H` `V` draw lines, `C` `S` `Q` `T` curves, `A` arcs, `Z` closes (lowercase: relative). (read-only) |
| `fill` | `ui::Property<ui::Color>` | The color of its inside (transparent by default: not filled). (read-only) |
| `fillRule` | `ui::Property<ui::FillRule>` | Which parts of a shape that crosses itself are inside it. (read-only) |
| `joinStyle` | `ui::Property<ui::JoinStyle>` | How the segments of the line meet. (read-only) |
| `miterLimit` | `ui::Property<real>` | How far a sharp join may go (in widths of the line) before it is cut. (read-only) |
| `stroke` | `ui::Property<ui::Color>` | The color of its line (black by default; transparent: none). (read-only) |
| `strokeWidth` | `ui::Property<real>` | The width of its line, across the path (0: none). (read-only) |

### ui::RectangleProperties

The properties of a `ui::Rectangle` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `borderColor` | `ui::Property<ui::Color>` | The color of the border (black by default). (read-only) |
| `borderWidth` | `ui::Property<real>` | The width of the border, inside the rectangle. (read-only) |
| `color` | `ui::Property<ui::Color>` | The fill (white by default). (read-only) |
| `radius` | `ui::Property<real>` | The radius of the corners. (read-only) |
| `shadows` | `ui::Property<list<ui::Shadow>>` | Its shadows (`ui::Shadow`), as CSS's box-shadow: the outer ones under it, the inset ones over its fill. (read-only) |

### ui::RowLayoutProperties

The properties of a `ui::RowLayout` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::LayoutItemProperties`.

| Property | Type | Description |
|---|---|---|
| `spacing` | `ui::Property<real>` | The space between two children. (read-only) |

### ui::RowProperties

The properties of a `ui::Row` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::PositionerProperties`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::Property<ui::Alignment>` | Where the children go across. (read-only) |

### ui::ScrollBarProperties

The properties of a `ui::ScrollBar` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `color` | `ui::Property<ui::Color>` | The color of the thumb (black by default), drawn fainter at rest; the track under the pointer is fainter still. (read-only) |
| `dragging` | `ui::Property<bool>` | (read-only) |
| `flickable` | `ui::Property<ui::Flickable \| none>` | The `ui::Flickable` it follows and scrolls. (read-only) |
| `orientation` | `ui::Property<ui::Orientation>` | (read-only) |

### ui::StackLayoutProperties

The properties of a `ui::StackLayout` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `currentIndex` | `ui::Property<int>` | The child shown, from 0; -1: none. (read-only) |

### ui::TableViewProperties

The properties of a `ui::TableView` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ListViewProperties`.

| Property | Type | Description |
|---|---|---|
| `arrowColor` | `ui::Property<ui::Color>` | The arrow that opens and closes a row of a tree. (read-only) |
| `cellPadding` | `ui::Property<real>` | The room at the sides of a cell. (read-only) |
| `columns` | `ui::Property<list<ui::TableColumn>>` | Its columns, in order: those written in it in a component. (read-only) |
| `indentation` | `ui::Property<real>` | How far the rows inside another one are from it, when the model is a `ui::TreeModel`. (read-only) |
| `rowPadding` | `ui::Property<real>` | The room above and below the cells. (read-only) |
| `sortColumn` | `ui::Property<int>` | The column that the rows are sorted by, as the header shows, -1 for none: `onSorted` sorts them. (read-only) |
| `sortDescending` | `ui::Property<bool>` | The greatest first. (read-only) |

### ui::TextEditProperties

The properties of a `ui::TextEdit` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::FlickableProperties`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::Property<ui::TextAlign>` | How the lines are aligned in its width. (read-only) |
| `canRedo` | `ui::Property<bool>` | There is an undone change to make again. (read-only) |
| `canUndo` | `ui::Property<bool>` | There is a change to undo. (read-only) |
| `color` | `ui::Property<ui::Color>` | Black by default. (read-only) |
| `composing` | `ui::Property<bool>` | An input method is composing a text at the cursor (shown, not in `text` yet). (read-only) |
| `cursorColor` | `ui::Property<ui::Color \| none>` | none: the color of the text. (read-only) |
| `cursorColumn` | `ui::Property<int>` | The characters before the cursor in its line. (read-only) |
| `cursorLine` | `ui::Property<int>` | The line of the cursor, from 0. (read-only) |
| `cursorPosition` | `ui::Property<int>` | The characters before the cursor; writing it selects nothing. (read-only) |
| `cursorWidth` | `ui::Property<real>` | (read-only) |
| `font` | `ui::Property<ui::Font>` | Its family, size, weight and style at once. (read-only) |
| `fontFamily` | `ui::Property<string>` | The family (empty: the default one, Inter). (read-only) |
| `fontSize` | `ui::Property<real>` | In logical units. (read-only) |
| `fontWeight` | `ui::Property<int>` | 100 (thin) to 900 (black); 400 is regular, 700 bold. (read-only) |
| `italic` | `ui::Property<bool>` | (read-only) |
| `length` | `ui::Property<int>` | The characters of the text. (read-only) |
| `letterSpacing` | `ui::Property<real>` | Added after every character. (read-only) |
| `lineCount` | `ui::Property<int>` | The lines of the text, between its line feeds (one that wraps is one line). (read-only) |
| `lineHeight` | `ui::Property<real \| none>` | The height of a line as a multiple of the size; none: the font's own. (read-only) |
| `mask` | `ui::Property<string>` | The shape of what the user writes on one line, as `##/##/####`: `#` is a digit, `A` a letter, `N` one or the other, `*` any character, after a `\` the sign itself; the other signs are written by themselves. Empty: any text. (read-only) |
| `maskFilled` | `ui::Property<bool>` | Every place of the mask has its character (true without a mask). (read-only) |
| `maximumLength` | `ui::Property<int>` | The most characters the user can write (0: no limit). (read-only) |
| `multiline` | `ui::Property<bool>` | Return starts a new line; otherwise the text is one line that scrolls sideways, and Return is `onAccepted`. (read-only) |
| `password` | `ui::Property<bool>` | A dot for each character, which cannot be copied. (read-only) |
| `placeholder` | `ui::Property<string>` | Shown while the text is empty: what is written there. (read-only) |
| `placeholderColor` | `ui::Property<ui::Color>` | (read-only) |
| `purpose` | `ui::Property<ui::TextPurpose>` | What is written in it. (read-only) |
| `readOnly` | `ui::Property<bool>` | The user selects and copies its text, and cannot change it. (read-only) |
| `selectedText` | `ui::Property<string>` | Empty for a password. (read-only) |
| `selectionColor` | `ui::Property<ui::Color>` | Behind the selected text. (read-only) |
| `selectionEnd` | `ui::Property<int>` | After the last character selected. (read-only) |
| `selectionStart` | `ui::Property<int>` | The first character selected; the same as `selectionEnd` when nothing is (`select()`). (read-only) |
| `syntax` | `ui::Property<ui::Syntax \| none>` | The colors of the syntax of the text, under its marks; none: one color. (read-only) |
| `tabInserts` | `ui::Property<bool>` | Tab writes a tab instead of moving the focus (an editor of code); Shift+Tab still moves it. (read-only) |
| `text` | `ui::Property<string>` | The text, changed by the user too (without what an input method is composing). Writing it forgets the history of the changes; the same text changes nothing. (read-only) |
| `verticalAlignment` | `ui::Property<ui::VerticalAlign>` | Where the lines go when the item is taller than them. (read-only) |
| `wrap` | `ui::Property<ui::TextWrap>` | `Word` wraps the lines at the width of the item (when it has one). (read-only) |

### ui::TextProperties

The properties of a `ui::Text` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ItemProperties`.

| Property | Type | Description |
|---|---|---|
| `alignment` | `ui::Property<ui::TextAlign>` | How the lines are aligned in its width. (read-only) |
| `color` | `ui::Property<ui::Color>` | Black by default. (read-only) |
| `elide` | `ui::Property<ui::TextElide>` | Where a text that does not fit is cut, with an ellipsis. (read-only) |
| `elided` | `ui::Property<bool>` | Part of the text is not shown. (read-only) |
| `font` | `ui::Property<ui::Font>` | Its family, size, weight and style at once. (read-only) |
| `fontFamily` | `ui::Property<string>` | The family (empty: the default one, Inter). (read-only) |
| `fontSize` | `ui::Property<real>` | In logical units. (read-only) |
| `fontWeight` | `ui::Property<int>` | 100 (thin) to 900 (black); 400 is regular, 700 bold. (read-only) |
| `italic` | `ui::Property<bool>` | (read-only) |
| `letterSpacing` | `ui::Property<real>` | Added after every character. (read-only) |
| `lineHeight` | `ui::Property<real \| none>` | The height of a line as a multiple of the size; none: the font's own. (read-only) |
| `maxLines` | `ui::Property<int>` | The most lines shown (0: no limit). (read-only) |
| `mnemonic` | `ui::Property<ui::Mnemonic>` | U25: the text marks the key of a menu with `&` (`"&File"`): the mark is not shown; `Shown` underlines the character marked. (read-only) |
| `text` | `ui::Property<string>` | The text (UTF-8; a line feed starts a paragraph). (read-only) |
| `verticalAlignment` | `ui::Property<ui::VerticalAlign>` | Where the lines go when the item is taller than them. (read-only) |
| `wrap` | `ui::Property<ui::TextWrap>` | `Word` wraps the lines at the width of the item (when it has one). (read-only) |

### ui::TreeViewProperties

The properties of a `ui::TreeView` as `ui::Property` values (`item.properties`), to bind them and follow their changes.

Extends `ui::ListViewProperties`.

| Property | Type | Description |
|---|---|---|
| `arrowColor` | `ui::Property<ui::Color>` | The arrow that opens and closes a row of a tree. (read-only) |
| `indentation` | `ui::Property<real>` | How far the rows inside another one are from it, when the model is a `ui::TreeModel`. (read-only) |

## Events

### ui::CloseEvent

The user asks to close a window (`onCloseRequested`).

Methods:

- `ignore()`: The window stays open.

### ui::ContextMenuEvent

The user asks for the menu of an item: a press of the right button that nothing took, the key Menu or Shift+F10.

| Property | Type | Description |
|---|---|---|
| `alt` | `bool` | Alt (Option on macOS) was held. (read-only) |
| `control` | `bool` | Control was held. (read-only) |
| `keyboard` | `bool` | Asked with the keys (the key Menu, Shift+F10): at the item with the focus, in its middle. (read-only) |
| `meta` | `bool` | The Windows key (Command on macOS) was held. (read-only) |
| `sceneX` | `real` | Where, in the window. (read-only) |
| `sceneY` | `real` | Where, in the window. (read-only) |
| `shift` | `bool` | Shift was held. (read-only) |
| `x` | `real` | Where, in the units of the item. (read-only) |
| `y` | `real` | Where, in the units of the item. (read-only) |

Methods:

- `ignore()`: Lets the request go to the parent of the item.

### ui::DragEvent

A drag over a `ui::DropArea`: where, what it carries, the action; its drop.

| Property | Type | Description |
|---|---|---|
| `action` | `ui::DropAction` | The action that the drop would do (`accept()` chooses another one). (read-only) |
| `data` | `ui::MimeData` | The data it carries; from another application only at the drop (empty before: the system does not tell). (read-only) |
| `external` | `bool` | It comes from another application (files, texts). (read-only) |
| `formats` | `list<string>` | The formats of the data, the best first; from another application none before the drop. (read-only) |
| `proposedAction` | `ui::DropAction` | The action the user asks: `Move`, `Copy` with Ctrl (Option on macOS), `Link` with Ctrl+Shift. (read-only) |
| `sceneX` | `real` | In the window. (read-only) |
| `sceneY` | `real` | (read-only) |
| `source` | `ui::Item \| none` | The item it started from (its `ui::Drag` is in it): `if (e.source is Card) { ... }`; none from another application. (read-only) |
| `supportedActions` | `list<ui::DropAction>` | The actions that the source allows. (read-only) |
| `x` | `real` | Where the pointer is, in the item. (read-only) |
| `y` | `real` | (read-only) |

Methods:

- `accept(action: ui::DropAction | none = …)`: Takes it, with the action (one that the source allows; none: the one chosen already). After `onDropped`: the action done, which the source is told.
- `has(format: string) -> bool`: The data has the format, or may have it (from another application before the drop: a text or files).
- `ignore()`: Refuses it: the drag goes to what is under the area; after `onDropped`, nothing was done.

### ui::KeyEvent

A key pressed or released while the item has the keyboard focus.

| Property | Type | Description |
|---|---|---|
| `accepted` | `bool` | The handler takes the key (true unless it called `ignore()`). (read-only) |
| `alt` | `bool` | Alt (Option on macOS) was held. (read-only) |
| `control` | `bool` | Control was held. (read-only) |
| `key` | `int` | The key, in the layout of the keyboard: a constant of `ui::Key`, or `ui::Key::of("a")`. (read-only) |
| `meta` | `bool` | The Windows key (Command on macOS) was held. (read-only) |
| `repeat` | `bool` | Repeated by the system while the key is held. (read-only) |
| `scancode` | `int` | The physical key, whatever the layout. (read-only) |
| `shift` | `bool` | Shift was held. (read-only) |

Methods:

- `ignore()`: Lets the key go to the parent of the item.

### ui::PinchEvent

A pinch of a trackpad: `scale` above 1 zooms in.

| Property | Type | Description |
|---|---|---|
| `scale` | `real` | The change since the last. (read-only) |
| `x` | `real` | In the item. (read-only) |
| `y` | `real` | In the item. (read-only) |

### ui::PointerEvent

A press, a release, a click or a move of a pointer (mouse, finger, pen).

| Property | Type | Description |
|---|---|---|
| `alt` | `bool` | Alt (Option on macOS) was held. (read-only) |
| `button` | `ui::MouseButton` | The button pressed or released (`None` for a move). (read-only) |
| `clicks` | `int` | The presses in a row: 2 for the second press of a double click. (read-only) |
| `control` | `bool` | Control was held. (read-only) |
| `meta` | `bool` | The Windows key (Command on macOS) was held. (read-only) |
| `sceneX` | `real` | In the window. (read-only) |
| `sceneY` | `real` | In the window. (read-only) |
| `shift` | `bool` | Shift was held. (read-only) |
| `x` | `real` | In the item. (read-only) |
| `y` | `real` | In the item. (read-only) |

### ui::WheelEvent

A turn of the wheel of the mouse, or a scroll on a trackpad.

| Property | Type | Description |
|---|---|---|
| `alt` | `bool` | Alt (Option on macOS) was held. (read-only) |
| `control` | `bool` | Control was held. (read-only) |
| `deltaX` | `real` | Steps of the wheel to the right. (read-only) |
| `deltaY` | `real` | Steps of the wheel away from the user (up). (read-only) |
| `meta` | `bool` | The Windows key (Command on macOS) was held. (read-only) |
| `precise` | `bool` | A trackpad or a smooth wheel (fractional steps). (read-only) |
| `shift` | `bool` | Shift was held. (read-only) |
| `x` | `real` | In the item. (read-only) |
| `y` | `real` | In the item. (read-only) |

## Other classes

### ui::Action

A command of the application, declared once with its text, icon, shortcut and states, and used by the menus (`controls::MenuItem { action: save; }`), the buttons (`Button { action: save; }`) and the keys. Its shortcut works where the action is written, when nothing with the focus takes the key: two actions with the same key at the same place are the error U0016, and neither runs.

**Constructor** `ui::Action(…)`: An action; in a tree, its shortcut works while the item around it is shown. Named arguments, all optional: `text`, `icon`, `shortcut`, `context`, `enabled`, `checkable`, `checked`, `toolTip`, `onTriggered`.

| Property | Type | Description |
|---|---|---|
| `checkable` | `bool` | Each time it runs it is turned on or off (`checked`, `onToggled`). |
| `checked` | `bool` | It is on (a checkable one). |
| `context` | `ui::ShortcutContext` | Where its shortcut works: in its window (the default). |
| `displayText` | `string` | Its text without the mark of the mnemonic (`"Save"`): for a tooltip. (read-only) |
| `enabled` | `bool` | It can run: false disables its shortcut, the menu items and the buttons that show it. |
| `icon` | `string` | A built-in icon (`"save"`) or the file of an SVG, for the buttons and the menus that show one. |
| `shortcut` | `ui::StandardKey \| string \| none` | Its keys: a text (`"Ctrl+Shift+S"`, `"F5"`; Ctrl is Command on macOS, Meta is then Control) or one of `ui::StandardKey` (`ui::StandardKey::Save`); none (the default) for none. |
| `shortcutText` | `string` | How a menu shows its shortcut on this platform: `"Ctrl+S"`, `"⌘S"`; empty for none. (read-only) |
| `text` | `string` | What it is called in a menu or on a button, with the mark of its mnemonic: `"&Save"` (Alt+S in a menu). |
| `toolTip` | `string` | What it does, for the tooltip of a button that shows it; empty: its text. |

Methods:

- `onToggled(handler: (bool) -> none)`: A checkable one was turned on or off by running it, before `onTriggered`.
- `onTriggered(handler: () -> none)`: It ran: its shortcut, a menu item, a button, `trigger()`.
- `trigger() -> bool`: Runs it as its shortcut does: a checkable one changes, then `onTriggered`; false when it is disabled.

### ui::AnchorLine

An edge or a center of an item (`item.left`, `item.verticalCenter`) for the anchors of another: `label.anchors.left = icon.right`.

### ui::Anchors

The anchors of an item (`item.anchors`): its edges and centers follow lines of its parent or of a sibling (`item.anchors.left = other.right`), with margins. Ignored in a positioner or a layout, which places its children itself.

| Property | Type | Description |
|---|---|---|
| `baseline` | `ui::AnchorLine \| none` |  |
| `baselineOffset` | `real` |  |
| `bottom` | `ui::AnchorLine \| none` |  |
| `bottomMargin` | `real \| none` |  |
| `centerIn` | `ui::Item \| none` | The two centers on those of the item. |
| `fill` | `ui::Item \| none` | The four edges on those of the item (none: no anchor). |
| `horizontalCenter` | `ui::AnchorLine \| none` |  |
| `horizontalCenterOffset` | `real` |  |
| `left` | `ui::AnchorLine \| none` |  |
| `leftMargin` | `real \| none` |  |
| `margins` | `real` | The margin of each edge whose own is not set. |
| `right` | `ui::AnchorLine \| none` |  |
| `rightMargin` | `real \| none` |  |
| `top` | `ui::AnchorLine \| none` |  |
| `topMargin` | `real \| none` |  |
| `verticalCenter` | `ui::AnchorLine \| none` |  |
| `verticalCenterOffset` | `real` |  |

Methods:

- `centerInParent()`: The two centers on those of the parent.
- `clear()`: No anchor.
- `fillParent(margins: real = …)`: The four edges on those of the parent, whichever it is, with the margins.

### ui::Animate

The motion of a property in a transition (`ui::animate()`).

### ui::Animation

What moves properties over time, on the thread of the frames (docs/animations.md): the animations of a property (`ui::NumberAnimation`, `ui::ColorAnimation`, `ui::SpringAnimation`), `ui::PauseAnimation` and the groups. Its time is the time of the frames (virtual in the tests).

| Property | Type | Description |
|---|---|---|
| `currentLoop` | `int` | The loop it runs, from 0. (read-only) |
| `loops` | `int` | How many times it runs, one after the other (1 by default); `ui::Animation::forever` until it is stopped. |
| `paused` | `bool` | It runs but waits where it is (`pause()`, `resume()`). |
| `running` | `bool` | It runs (paused too); true starts it at the next frame (once the tree it is written in is complete), false stops it: `running: busy;` runs it while `busy` holds. |

Methods:

- `complete()`: To its end at once: its properties get the values of the end, `onFinished` runs.
- `onFinished(handler: () -> none)`: Runs when it reaches its end (by itself, or `complete()`), not when it is stopped.
- `onStarted(handler: () -> none)`: Runs when it starts.
- `onStopped(handler: () -> none)`: Runs when it stops: stopped, or at its end (after `onFinished`).
- `pause()`: It waits where it is, until `resume()`.
- `restart()`: Stops it, then runs it from its start.
- `resume()`: It goes on from where it waited.
- `start()`: Runs it from its start, at the next frame (nothing while it runs).
- `stop()`: Stops it where it is.

Constants: `Animation::forever` (``).

### ui::Appearance

How the application looks, as its user and the system want it; given by `ui::appearance()`. The theme of the controls follows it, a binding that reads it too.

| Property | Type | Description |
|---|---|---|
| `accent` | `ui::Color \| none` | The accent color chosen, none for the one of the theme. |
| `dark` | `bool` | The application is dark: its `scheme` is, or the system is and the application follows it. (read-only) |
| `density` | `ui::Density` | How large the controls are (`Normal` by default). |
| `highContrast` | `bool` | Stronger borders and texts: as the system asks (U28: its setting of more contrast), until the program or the user writes it. |
| `motion` | `ui::MotionPreference` | The motion chosen (`System` by default). |
| `reducedMotion` | `bool` | The animations end at once (their properties take the values of their end, `onFinished` runs; one that loops forever stays at its start) and the behaviors write at once: the `motion` chosen is `Reduced`, or it is `System` and the system asks for less motion. (read-only) |
| `scheme` | `ui::ColorScheme` | The color scheme chosen (`System` by default). |
| `textScale` | `real` | How much larger the texts are than the theme makes them: the scale of the system (its setting of larger texts), until the program or the user writes it; 0 goes back to the system's. The theme multiplies its sizes by it. |

### ui::Change

A value that a state gives to a property (`ui::change()`).

### ui::Clipboard

A clipboard of the system: `ui::clipboard()`, or `ui::clipboard(primary: true)` for the text selected last that the middle button pastes (X11, Wayland). What it holds is followed by the bindings; it is written at once and read in a later event, as the system answers. In the tests and headless it is in memory.

| Property | Type | Description |
|---|---|---|
| `formats` | `list<string>` | The formats it holds, the best first, as the system tells (also when another application changes it). (read-only) |
| `hasText` | `bool` | It holds a text (a button that pastes is enabled by it). (read-only) |

Methods:

- `clear()`: It holds nothing.
- `has(format: string) -> bool`: It holds the format (any name of the text finds the text).
- `read(function: (ui::MimeData) -> none, formats: list<string> | none = …)`: Calls the function with the data of the formats asked for that it holds (none asked: all of them): at once when it is in memory (the tests, headless), else when the system answers, in a later event.
- `readText(function: (string) -> none)`: Calls the function with the text it holds (empty when none), as `read()`.
- `setData(data: ui::MimeData)`: It holds the data, in all its formats (the primary selection only the text).
- `setText(text: string)`: It holds the text, and nothing else (an empty text: nothing).

### ui::Color

A color: red, green, blue and alpha from 0 to 1 (sRGB, not premultiplied). Made by `ui::rgb()`, `ui::rgba()`, `ui::hsl()`, `ui::oklch()` or `ui::color()`; compared by value, printed as `#rrggbb`.

Implements `printable`, `equatable`.

| Property | Type | Description |
|---|---|---|
| `alpha` | `real` | The opacity, 0–1. (read-only) |
| `blue` | `real` | The blue channel, 0–1 (sRGB). (read-only) |
| `green` | `real` | The green channel, 0–1 (sRGB). (read-only) |
| `red` | `real` | The red channel, 0–1 (sRGB). (read-only) |

Methods:

- `contrast(other: ui::Color) -> real`: The contrast with the other color, from 1 (the same) to 21 (black and white), as WCAG measures it: a text needs 4.5 with what is behind it, a large text or a border 3. The opacities are not counted.
- `mix(other: ui::Color, amount: real) -> ui::Color`: A color between this one and the other, the amount (0–1) of the other: as even as it looks (OKLab), with no grey in the middle.
- `withAlpha(alpha: real) -> ui::Color`: The same color with another opacity (0–1).

### ui::PropertyAnimation

An animation of a property along a curve, in a time.

Extends `ui::Animation`.

| Property | Type | Description |
|---|---|---|
| `curve` | `string` | The name of its curve (`out-cubic` by default; the curves of `ui::Ease`). |
| `duration` | `int` | In milliseconds (250 by default). |

### ui::ColorAnimation

Moves a `ui::Color` property along a curve, mixed in OKLab; `to` is black by default.

Extends `ui::PropertyAnimation`.

**Constructor** `ui::ColorAnimation(…)`: Its values by name: `ui::ColorAnimation(target: card.properties.color, to: ui::color("teal"))`. Named arguments, all optional: `target`, `from`, `to`, `duration`, `curve`, `loops`, `paused`, `running`.

| Property | Type | Description |
|---|---|---|
| `from` | `ui::Color \| none` | Where it starts; none (the default): the value the property has when it starts. |
| `target` | `ui::Property<ui::Color> \| none` | The property it moves: `card.properties.color`. |
| `to` | `ui::Color` | Where it ends. |

### ui::Drag

The drag of an item of the program, written in it: `ui::Drag { data: ui::MimeData(text: title); onFinished(action) { ... } }`. A `ui::MouseArea` in the item starts it when its press moves past the threshold; a copy of the item follows the pointer, also into the other windows of the application, and the `ui::DropArea` under it receives the drop. Escape cancels it.

**Constructor** `ui::Drag(…)`: A drag; in a tree, of the item around it. Named arguments, all optional: `data`, `supportedActions`, `proposedAction`, `image`, `imageShown`, `hotSpot`, `enabled`.

| Property | Type | Description |
|---|---|---|
| `active` | `bool` | It is being dragged. (read-only) |
| `axis` | `ui::DragAxis` |  |
| `data` | `ui::MimeData` | What it carries: `ui::MimeData(text: title)`, with a format of the program for the drops of the application (`.withText("application/x-card", id)`). |
| `enabled` | `bool` | A `ui::MouseArea` in the item (or the item itself) starts it when its press moves; false: only `start()`. |
| `hotSpot` | `ui::Point \| none` | Where the pointer holds the image, in its units; none (the default): where the item was pressed. |
| `image` | `ui::Item \| none` | What follows the pointer: an item made for it (not in a tree), or one of a tree, copied; none (the default): a copy of the item it is written in. |
| `imageShown` | `bool` | An image follows the pointer (true by default); false: only the cursor (or the item itself, moved by the `drag.target` of its `ui::MouseArea`). |
| `maximumX` | `real` |  |
| `maximumY` | `real` |  |
| `minimumX` | `real` |  |
| `minimumY` | `real` |  |
| `proposedAction` | `ui::DropAction` | What it asks when no key is held (`Move` by default): Ctrl asks `Copy`, Shift `Move`, both `Link` (on macOS Option and Option+Command). |
| `supportedActions` | `list<ui::DropAction>` | What the item that takes it may do (`Copy` and `Move` by default). |
| `target` | `ui::Item \| none` |  |
| `threshold` | `real` |  |

Methods:

- `attachTo(item: ui::Item)`: The item it drags (in a tree: the one it is written in); its `ui::MouseArea` starts it.
- `cancel()`: Ends it without a drop, as Escape does.
- `onFinished(handler: (ui::DropAction) -> none)`: It ended with the action done by the item that took the drop: after `Move` the source removes what was moved; `None`: refused or cancelled.
- `onStarted(handler: () -> none)`: It started.
- `start() -> bool`: Starts it from where the mouse is, while one of its buttons is held over the window (from a handler of a press); false when it cannot.

### ui::Motion

How a change of a property goes from its value to the new one: `ui::Ease(150, "out-cubic")` along a curve, `ui::Spring(400, 0.2)` as a spring. Given to `behavior` and to `ui::behavior()`.

| Property | Type | Description |
|---|---|---|
| `duration` | `int` | How long it takes, in milliseconds (about, for a spring). (read-only) |

### ui::Ease

A change along a curve, in a time: `ui::Ease(200, "in-out-sine")`. The curves are `linear`, `in-quad`, `out-quad`, `in-out-quad`, and the same with `cubic`, `quart`, `sine`, `expo` and `back`, `out-elastic`, `out-bounce`, CSS's `ease`, `ease-in`, `ease-out`, `ease-in-out`, and `cubic-bezier(x1, y1, x2, y2)`.

Extends `ui::Motion`.

**Constructor** `ui::Ease(…)`: A duration in milliseconds (250 by default) and a curve (`out-cubic` by default). Named arguments, all optional: `duration`, `curve`.

| Property | Type | Description |
|---|---|---|
| `curve` | `string` | The name of its curve. (read-only) |

### ui::FileDialog

The dialog of the system to choose files or a folder. In the tests it is not shown: `ui::test::answerDialog()` answers it. The program may read the files chosen (and what is in a folder) without `--allow-read`, and write the one of `Save` (or the ones opened, when `writable`) without `--allow-write`: the user gave them.

**Constructor** `ui::FileDialog(…)`: A dialog of files, not shown yet: `open()` shows it. Named arguments, all optional: `title`, `mode`, `folder`, `fileName`, `writable`, `filters`.

| Property | Type | Description |
|---|---|---|
| `fileName` | `string` | The name proposed for a file to write. |
| `filters` | `list<(string, list<string>)>` | The kinds of files to choose among, each a name and its extensions: `[("Images", ["png", "jpg"]), ("All files", ["*"])]`. Empty: any file. |
| `folder` | `string` | Where it starts (empty: where the system decides, usually where it was the last time). |
| `mode` | `ui::FileDialogMode` | What it chooses: a file to open by default. |
| `opened` | `bool` | It is shown, and waits for the user. (read-only) |
| `title` | `string` | The title of its window (some systems show none). |
| `writable` | `bool` | The files (or the folder) opened may be written too, not only read: an editor that saves the file it opened. A file to write (`Save`) always may. |

Methods:

- `onAccepted(handler: (list<string>) -> none)`: The user chose: the paths of the files (one, but with `OpenMultiple`), or of the folder.
- `onRejected(handler: () -> none)`: The user closed it without choosing.
- `open()`: Shows it (nothing while it is shown); the application goes on, a handler gets the answer.

### ui::Model

What a view (`ui::ListView`, ...) shows: elements by their index, which tell their changes one by one. `ui::ListModel` has its own; `filtered()` and `sorted()` make others from a model, without copying it.

| Property | Type | Description |
|---|---|---|
| `count` | `int` | How many elements it has. (read-only) |
| `items` | `list<'T>` | Its elements, in a list of their own: a `for` of the language goes over it. (read-only) |

Methods:

- `filtered(filter: ('T) -> bool) -> ui::FilteredModel<'T>`: The elements that the function keeps, in the same order. It follows the model, and the properties that the function reads (`tasks.filtered((t) => t.title.contains(search))`).
- `get(index: int) -> 'T`: The element at the index, from 0 (the runtime error E0509 out of range).
- `indexOf(value: 'T) -> int`: The index of the first element that is the value (the same object, or an equal text or number), -1 when none is.
- `sorted: <'K:ordered>(('T) -> 'K, bool) -> ui::SortedModel<'T>`: The elements in the order of their keys (of the same key: in the order of the model, so a model sorted twice is sorted by the second key, then by the first). It follows the model and what the function reads.

### ui::FilteredModel

The elements of another model that a function keeps (`model.filtered(keep)`).

Extends `ui::Model<'T>`.

| Property | Type | Description |
|---|---|---|
| `filter` | `('T) -> bool` | The function that says which elements it has. |

### ui::Font

A font of a text: its family, size, weight and style.

Implements `printable`, `equatable`.

**Constructor** `ui::Font(…)` Named arguments, all optional: `family`, `size`, `weight`, `italic`.

| Property | Type | Description |
|---|---|---|
| `family` | `string` | The family (empty: the default one, Inter). (read-only) |
| `italic` | `bool` | (read-only) |
| `size` | `real` | In logical units. (read-only) |
| `weight` | `int` | 100 (thin) to 900 (black); 400 is regular, 700 bold. (read-only) |

Methods:


### ui::Key

The codes of the keys (`ui::KeyEvent::key`): constants for the keys without a character, `ui::Key::of("a")` for the others.

Static functions:

- `ui::Key::of(character: string) -> int`

Constants: `Key::Backspace`, `Key::Delete`, `Key::Down`, `Key::End`, `Key::Escape`, `Key::F1`, `Key::F10`, `Key::F11`, `Key::F12`, `Key::F2`, `Key::F3`, `Key::F4`, `Key::F5`, `Key::F6`, `Key::F7`, `Key::F8`, `Key::F9`, `Key::Home`, `Key::Insert`, `Key::KeypadEnter`, `Key::Left`, `Key::Menu`, `Key::PageDown`, `Key::PageUp`, `Key::Return`, `Key::Right`, `Key::Space`, `Key::Tab`, `Key::Up` (``).

### ui::LayoutProperties

The properties of an item as the child of a `ui::RowLayout`, `ui::ColumnLayout` or `ui::GridLayout` (`item.layout`): fill, sizes, stretch, cell and span, alignment and margins. The sizes left as none take the item's own.

| Property | Type | Description |
|---|---|---|
| `bottomMargin` | `real \| none` |  |
| `column` | `int` |  |
| `columnSpan` | `int` |  |
| `fillHeight` | `bool` |  |
| `fillWidth` | `bool` |  |
| `horizontalAlignment` | `ui::Alignment` |  |
| `horizontalStretch` | `real` |  |
| `leftMargin` | `real \| none` |  |
| `margins` | `real` |  |
| `maximumHeight` | `real \| none` |  |
| `maximumWidth` | `real \| none` |  |
| `minimumHeight` | `real \| none` |  |
| `minimumWidth` | `real \| none` |  |
| `preferredHeight` | `real \| none` |  |
| `preferredWidth` | `real \| none` |  |
| `rightMargin` | `real \| none` |  |
| `row` | `int` |  |
| `rowSpan` | `int` |  |
| `topMargin` | `real \| none` |  |
| `verticalAlignment` | `ui::Alignment` |  |
| `verticalStretch` | `real` |  |

### ui::ListModel

The elements that a view shows, changed by the program: a row for each `append()`, `insert()`, `removeAt()`, ... (a `list<T>` in a `for` works too: compared again at each change).

Extends `ui::Model<'T>`.

**Constructor** `ui::ListModel(…)`: A model with the elements of the list (none: empty, `ui::ListModel<Task>()`). Named arguments, all optional: `items`.

Methods:

- `append(value: 'T)`: Adds an element at the end.
- `appendAll(values: list<'T>)`: Adds the elements at the end.
- `clear()`: Removes every element.
- `insert(index: int, value: 'T)`: Adds an element at the index (its count: at the end).
- `insertAll(index: int, values: list<'T>)`: Adds the elements at the index.
- `move(from: int, to: int)`: Moves an element to another index (the one it has once moved).
- `remove(value: 'T) -> bool`: Removes the first element that is the value; false when none is.
- `removeAll(indexes: list<int>)`: Removes the elements at the indexes (`view.selectedIndexes`).
- `removeAt(index: int)`: Removes the element at the index.
- `removeWhere(remove: ('T) -> bool) -> int`: Removes the elements that the function says; returns how many.
- `replace(values: list<'T>)`: Other elements: those that are in both keep their rows, and go to their new places.
- `set(index: int, value: 'T)`: Another element at the index: its row stays, with what it shows changed.
- `touch(index: int)`: The element at the index changed inside (a field of an object, which no binding follows): what shows it is computed again.

### ui::MessageDialog

A message in a window of the system, for what goes wrong before (or without) the windows of the application; `controls::MessageBox` is the one in the window, in the theme. In the tests `ui::test::answerDialog()` answers it.

**Constructor** `ui::MessageDialog(…)`: A message, not shown yet: `open()` shows it. Named arguments, all optional: `title`, `text`, `level`, `buttons`.

| Property | Type | Description |
|---|---|---|
| `buttons` | `list<string>` | Its buttons (`["OK"]` by default): Return presses the first, Escape the last. |
| `level` | `ui::MessageLevel` | How serious it is: its icon. |
| `opened` | `bool` | It is shown, and waits for the user. (read-only) |
| `text` | `string` | What it says. |
| `title` | `string` | The title of its window (some systems show none). |

Methods:

- `onAnswered(handler: (string) -> none)`: The user pressed a button: its text, empty when the message was closed without one.
- `open()`: Shows it (nothing while it is shown); the application goes on, a handler gets the answer.

### ui::MimeData

Data in several formats, named by their MIME types, the best first: what a clipboard holds, what a drag carries. A value: `with()` gives another one. `ui::MimeData(text: "Hello", html: "<b>Hello</b>")`, `.withText("application/x-card", json::stringify(card.toJson()))`.

Implements `printable`, `equatable`.

**Constructor** `ui::MimeData(…)`: The text, the HTML, the paths of files and other links (both in `text/uri-list`), a PNG image; the formats left out are not there. Named arguments, all optional: `text`, `html`, `files`, `uris`, `image`.

| Property | Type | Description |
|---|---|---|
| `empty` | `bool` | It has no format. (read-only) |
| `files` | `list<string>` | The paths of the files (the `file://` links of `text/uri-list`). (read-only) |
| `formats` | `list<string>` | The formats, the best first (the text is `text/plain;charset=utf-8`). (read-only) |
| `html` | `string \| none` | The HTML (`text/html`), none when there is none. (read-only) |
| `image` | `bytes \| none` | The image, the bytes of a PNG file (`image/png`), none when there is none. (read-only) |
| `text` | `string \| none` | The text (`text/plain`), none when there is none. (read-only) |
| `uris` | `list<string>` | The links of `text/uri-list`, as they are written (`file:///home/me/a%20b.txt`, `https://...`). (read-only) |

Methods:

- `get(format: string) -> bytes | none`: The bytes of the format, none when there are none.
- `getText(format: string) -> string | none`: The bytes of the format as a text (UTF-8), none when there are none.
- `has(format: string) -> bool`: It has the format (any name of the text finds the text).
- `with(format: string, data: bytes) -> ui::MimeData`: The same data with the bytes for the format (replaced, or added after the others).
- `withText(format: string, text: string) -> ui::MimeData`: The same data with the text for the format, in UTF-8.
- `without(format: string) -> ui::MimeData`: The same data without the format.

### ui::Notification

A notification of the system: a title, a text, buttons, shown by the system out of the windows and kept in its list. Exactly one handler runs for each `show()`: `onClicked`, `onAction` or `onClosed`. In the tests nothing is shown: `ui::test::notifications()` lists them, `ui::test::clickNotification()` answers.

**Constructor** `ui::Notification(…)`: A notification, not shown yet: `show()` shows it. Named arguments, all optional: `title`, `body`, `icon`, `actions`.

| Property | Type | Description |
|---|---|---|
| `actions` | `list<string>` | Its buttons (`["Open", "Later"]`), where the system shows them: a click on one calls `onAction`. |
| `body` | `string` | What it says, under the title. |
| `icon` | `string` | An image file (PNG) shown with it, relative to the program; empty: the icon of the application. |
| `shown` | `bool` | Shown and not answered yet. (read-only) |
| `title` | `string` | Its first line, in bold. |

Methods:

- `close()`: Takes it back from the screen and the list of the system; no handler runs.
- `onAction(handler: (string) -> none)`: The user clicked one of its buttons: its text.
- `onClicked(handler: () -> none)`: The user clicked it (not one of its buttons).
- `onClosed(handler: () -> none)`: It went without a click: dismissed by the user, expired, or not shown at all (U0018, or a system without notifications).
- `show()`: Shows it (again: the one shown before goes); the application goes on, a handler gets what the user does with it.

Static functions:

- `ui::Notification::supported() -> bool`: The system can show notifications for the application: Linux with a session bus, Windows, macOS inside an application bundle (`ikizama-gui bundle`); always in the tests. Elsewhere a notification shown is closed at once.

### ui::NumberAnimation

Moves a `real` property from a value to another along a curve.

Extends `ui::PropertyAnimation`.

**Constructor** `ui::NumberAnimation(…)`: Its values by name: `ui::NumberAnimation(target: card.properties.x, to: 200.0, duration: 300)`. Named arguments, all optional: `target`, `from`, `to`, `duration`, `curve`, `loops`, `paused`, `running`.

| Property | Type | Description |
|---|---|---|
| `from` | `real \| none` | Where it starts; none (the default): the value the property has when it starts. |
| `target` | `ui::Property<real> \| none` | The property it moves: `card.properties.opacity` (in a component, `target: card.opacity;`). |
| `to` | `real` | Where it ends. |

### ui::ParallelAnimation

Runs its parts together; it ends with the last.

Extends `ui::Animation`. Its children are `ui::Animation`.

**Constructor** `ui::ParallelAnimation(…)`: Its parts: `ui::SequentialAnimation([fadeOut, ui::PauseAnimation(duration: 200), fadeIn])`. Named arguments, all optional: `loops`, `paused`, `running`, `animations`.

| Property | Type | Description |
|---|---|---|
| `animations` | `list<ui::Animation>` | Its parts, in their order. (read-only) |

Methods:

- `add(animation: ui::Animation)`: Adds a part at the end, while the group does not run.

### ui::PauseAnimation

Waits: in a `ui::SequentialAnimation`, between two others.

Extends `ui::Animation`.

**Constructor** `ui::PauseAnimation(…)`: Its duration: `ui::PauseAnimation(duration: 500)`. Named arguments, all optional: `duration`, `loops`, `paused`, `running`.

| Property | Type | Description |
|---|---|---|
| `duration` | `int` | In milliseconds (250 by default). |

### ui::Point

A point, in logical units.

Implements `printable`, `equatable`.

**Constructor** `ui::Point(x: real, y: real)`

| Property | Type | Description |
|---|---|---|
| `x` | `real` | (read-only) |
| `y` | `real` | (read-only) |

Methods:


### ui::Rect

A rectangle: its top left corner and its size, in logical units.

Implements `printable`, `equatable`.

**Constructor** `ui::Rect(x: real, y: real, width: real, height: real)`

| Property | Type | Description |
|---|---|---|
| `height` | `real` | (read-only) |
| `width` | `real` | (read-only) |
| `x` | `real` | (read-only) |
| `y` | `real` | (read-only) |

Methods:

- `contains(point: ui::Point) -> bool`

### ui::SequentialAnimation

Runs its parts one after the other: each starts from where its property is then.

Extends `ui::Animation`. Its children are `ui::Animation`.

**Constructor** `ui::SequentialAnimation(…)`: Its parts: `ui::SequentialAnimation([fadeOut, ui::PauseAnimation(duration: 200), fadeIn])`. Named arguments, all optional: `loops`, `paused`, `running`, `animations`.

| Property | Type | Description |
|---|---|---|
| `animations` | `list<ui::Animation>` | Its parts, in their order. (read-only) |

Methods:

- `add(animation: ui::Animation)`: Adds a part at the end, while the group does not run.

### ui::Shadow

A shadow of a `ui::Rectangle`, as CSS's box-shadow: its color (black at 25% by default), offset, blur and spread; `inset` draws it inside.

Implements `printable`, `equatable`.

**Constructor** `ui::Shadow(…)` Named arguments, all optional: `color`, `x`, `y`, `blur`, `spread`, `inset`.

Methods:


### ui::Size

A size, in logical units.

Implements `printable`, `equatable`.

**Constructor** `ui::Size(width: real, height: real)`

| Property | Type | Description |
|---|---|---|
| `height` | `real` | (read-only) |
| `width` | `real` | (read-only) |

Methods:


### ui::SortedModel

The elements of another model in the order of a key (`model.sorted(key)`).

Extends `ui::Model<'T>`.

| Property | Type | Description |
|---|---|---|
| `descending` | `bool` | The greatest keys first (elements of the same key stay in the order of the source). |

Methods:

- `sortBy: <'K:ordered>(('T) -> 'K, bool) -> none`: Another key, and whether the greatest come first (the column of a table chosen).

### ui::SpanStyle

How a piece of a text being edited looks (`ui::TextEdit.mark()`, the colors of a `ui::Syntax`): what it leaves out is the style of the text. A value.

Implements `printable`, `equatable`.

**Constructor** `ui::SpanStyle(…)` Named arguments, all optional: `color`, `background`, `weight`, `italic`, `underline`, `strikethrough`.

| Property | Type | Description |
|---|---|---|
| `background` | `ui::Color \| none` | Drawn behind the piece, under the selection; none: nothing. (read-only) |
| `color` | `ui::Color \| none` | The color of the text; none: the one of the text around it. (read-only) |
| `italic` | `bool \| none` | (read-only) |
| `strikethrough` | `bool` | (read-only) |
| `underline` | `bool` | (read-only) |
| `weight` | `int \| none` | The weight of the font (400 normal, 700 bold); none: the one of the text. (read-only) |

Methods:


### ui::Spring

A change as a spring, which keeps its velocity when the value changes again on the way: `ui::Spring(400, 0.3)`. Its time depends on the change: about its duration.

Extends `ui::Motion`.

**Constructor** `ui::Spring(…)`: About how long it takes, in milliseconds (400 by default), and its bounce (0 by default). Named arguments, all optional: `duration`, `bounce`.

| Property | Type | Description |
|---|---|---|
| `bounce` | `real` | How much it bounces: 0 not at all, up to 1; below 0 it is slower than without bouncing. (read-only) |

### ui::SpringAnimation

Moves a `real` property as a spring: it ends when the spring comes to rest.

Extends `ui::Animation`.

**Constructor** `ui::SpringAnimation(…)`: Its values by name: `ui::SpringAnimation(target: card.properties.y, to: 0.0, bounce: 0.3)`. Named arguments, all optional: `target`, `from`, `to`, `duration`, `bounce`, `loops`, `paused`, `running`.

| Property | Type | Description |
|---|---|---|
| `bounce` | `real` | How much it bounces (0 by default: not at all; up to 1). |
| `duration` | `int` | About how long it takes, in milliseconds (400 by default). |
| `from` | `real \| none` | Where it starts; none (the default): the value the property has when it starts. |
| `target` | `ui::Property<real> \| none` | The property it moves. |
| `to` | `real` | Where it ends. |

### ui::State

A state of an item: values that some properties have while it holds, given to `states` (docs/states.md). Leaving it, the properties have their own values and bindings again.

**Constructor** `ui::State(name: string, changes: list<ui::Change>, …)`: Its name, what it changes, and its condition: `ui::State("pressed", [ui::change(card.properties.scale, 0.97)], when: () => area.pressed)`. Without a condition only the program chooses it (`card.state = "wide"`). Named arguments, all optional: `when`.

| Property | Type | Description |
|---|---|---|
| `name` | `string` | Its name, for `state` and for the transitions. (read-only) |

### ui::Syntax

The colors of the syntax of a language in a `ui::TextEdit` (its `syntax`): its words, comments, strings and numbers, found a line at a time (a comment or a string of more lines goes on to the next), and the style of each kind. A value.

**Constructor** `ui::Syntax(…)`: The words of each kind (compared as written); the comment to the end of a line (`"//"`) and the one of more lines (`("/*", "*/")`, `nestedComments` when one opens inside another); the delimiters of the strings (`["\""]` by default; `\` escapes a character), of those of more lines (`["\"\"\""]`) and what may be written just before them (`["r", "$"]`); `numbers`, the names that start with a capital letter as types, the names before `(` as functions, the start of an attribute up to its `]` (`"#["`); the style of each kind. Named arguments, all optional: `keywords`, `types`, `constants`, `lineComment`, `blockComment`, `nestedComments`, `strings`, `multilineStrings`, `stringPrefixes`, `numbers`, `capitalizedTypes`, `functions`, `attributeStart`, `styles`.

### ui::TableColumn

A column of a `ui::TableView`: its title, its width and how its cells are. In a component it is an object written in the table.

**Constructor** `ui::TableColumn(…)`: A column. Named arguments, all optional: `title`, `width`, `minimumWidth`, `stretch`, `alignment`, `visible`, `resizable`, `sortable`.

| Property | Type | Description |
|---|---|---|
| `actualWidth` | `real` | The width that the table gave it. (read-only) |
| `alignment` | `ui::Alignment` | Where the cells narrower than the column are; `Auto`: they are as wide as it. |
| `minimumWidth` | `real` | It is never narrower (32 by default). |
| `resizable` | `bool` | The user can change its width in the header (true by default). |
| `sortable` | `bool` | A click on its title sorts the rows by it (`onSorted`; false by default). |
| `stretch` | `real` | Its part of the width that the other columns leave, shared with those that stretch too (0: its `width`). |
| `title` | `string` | Shown by the header of the table. |
| `visible` | `bool` | The table shows it (true by default). |
| `width` | `real` | Its width (120 by default), when it has no `stretch`. |
| `x` | `real` | Where the table put it, in its content. (read-only) |

Methods:

- `resize(width: real)`: The user gives it a width: it does not stretch any more; the bindings of its properties stay.

### ui::Timer

A timer of `ui::after()` or `ui::every()`: its function runs on the thread of the script, at the first frame after its time (virtual time headless).

| Property | Type | Description |
|---|---|---|
| `interval` | `int` | In milliseconds. (read-only) |
| `running` | `bool` | Not fired yet (`ui::after()`) or not stopped (`ui::every()`). (read-only) |

Methods:

- `stop()`: The function will not run (again).

### ui::Transition

How properties go from a state to another, given to `transitions`; a property it does not name changes at once (or as its behavior says).

**Constructor** `ui::Transition(from: string, to: string, motions: list<ui::Animate>)`: The names of the states (`*` for any) and the motions: `ui::Transition("*", "pressed", [ui::animate(card.properties.scale, ui::Ease(80))])`.

| Property | Type | Description |
|---|---|---|
| `from` | `string` | The state it comes from, `*` for any (and for none). (read-only) |
| `to` | `string` | The state it goes to, `*` for any (and for none). (read-only) |

### ui::TrayIcon

An icon of the application in the tray of the system (the area of notification of the taskbar, the right of the bar of the menus of macOS), with a menu: the application can live there without windows (it does not quit when its last window closes while a tray icon is shown). Alive while the program holds it, or the item around it in a component. A click on it opens its menu (the system decides; there is no other click). In the tests nothing is shown: `ui::test::tray()` describes it, `ui::test::chooseInTray()` chooses in its menu.

Its children are `ui::Menu`.

**Constructor** `ui::TrayIcon(…)`: Shows an icon in the tray of the system. Named arguments, all optional: `icon`, `color`, `toolTip`, `visible`, `menu`.

| Property | Type | Description |
|---|---|---|
| `color` | `ui::Color \| none` | The color of a built-in icon; none: white when the system is dark, else black. |
| `icon` | `string` | An image file (PNG, SVG, ...) relative to the program, or the name of a built-in icon (`ui::icons()`); empty: the system's own. |
| `menu` | `ui::Menu \| none` | What a click on it opens: its entries (`ui::MenuItem`, `ui::MenuSeparator`, submenus), shown by the system. A `Menu` written in a tray icon is its menu. |
| `shown` | `bool` | The system shows it (headless and in the tests: kept by the application, `ui::test::tray()`). (read-only) |
| `toolTip` | `string` | The text shown when the pointer rests on it (where the system shows one): the name of the application. |
| `visible` | `bool` | It is in the tray (true by default). |

Methods:

- `remove()`: Takes it out of the tray (as `visible = false`).

### ui::TreeModel

The elements of a tree that are shown, for a `ui::TreeView` or a `ui::TableView`: the ones at the top, and under each open one those inside it. Its indexes are those of the rows. What was open in a closed one is open again with it.

Extends `ui::Model<'T>`.

**Constructor** `ui::TreeModel(roots: list<'T> | ui::Model<'T>, children: ('T) -> list<'T> | ui::Model<'T>, …)`: A tree with the elements at the top and the function that gives those inside one, a list or a model (`ui::TreeModel(folders, (folder) => folder.files)`). It is called when an element is opened and for each one in sight, to know whether it has an arrow; with `hasChildren`, which says that, only when it is opened. A model is followed, and so are the properties that the functions read. Named arguments, all optional: `hasChildren`.

| Property | Type | Description |
|---|---|---|
| `roots` | `list<'T> \| ui::Model<'T>` | The elements at the top. Others may be given: those that are in both stay as they are, open or closed. |

Methods:

- `collapse(index: int)`: Closes the element.
- `collapseAll()`: Closes every element: the rows are the ones at the top.
- `depth(index: int) -> int`: How many elements the one at the index is in, 0 at the top.
- `expand(index: int)`: Opens the element; nothing when there is nothing inside it.
- `expandAll(levels: int | none = …)`: Opens every element, or those of the first levels (`expandAll(1)`: the ones at the top). The function is called for all of them: give the levels for a tree that has no end.
- `hasChildren(index: int) -> bool`: There are elements inside it.
- `isExpanded(index: int) -> bool`: The element is open: the ones inside it are the next rows. False for an index of no element, as the other questions: a row that goes may still ask.
- `parentIndex(index: int) -> int`: The index of the element it is in, -1 at the top.
- `refresh()`: Asks again what is inside every element known, after changes that nothing told: those that are still there stay as they are.
- `reveal(value: 'T, through: (('T) -> bool) | none = …) -> int`: Opens what the element is in and returns its index, -1 when the tree does not have it (`view.currentIndex = tree.reveal(file)`). It looks inside every element, or only in those that `through` says (`(folder) => path.startsWith(folder.path)`).
- `toggle(index: int)`: Opens the element, or closes it when it is open.
- `touch(index: int)`: The element changed inside (a field, which no binding follows): what shows it is computed again, and what is inside it is asked again.

### ui::Window

A window of the application, open from its creation until it is closed (by `close()` or by the user). Its items are the children of `content`; the application quits when its last window closes.

**Constructor** `ui::Window(…)`: Opens a window of the size (logical units). Named arguments, all optional: `title`, `width`, `height`, `resizable`, `color`, `minimumWidth`, `minimumHeight`, `parent`, `modal`.

| Property | Type | Description |
|---|---|---|
| `color` | `ui::Color` | The background (white by default). |
| `content` | `ui::Item` | The item that fills the window: the items of the window are its children. (read-only) |
| `height` | `real` | In logical units (0 once closed). Set: asked to the system, which may give another size. |
| `minimumHeight` | `real` | The user does not make it smaller than this (logical units); 0: as the system allows. |
| `minimumWidth` | `real` | The user does not make it smaller than this (logical units); 0: as the system allows. |
| `modal` | `bool` | While it is open its `parent` (every other window, without one) cannot be used. |
| `open` | `bool` | Not closed yet. (read-only) |
| `parent` | `ui::Window \| none` | The window it belongs to: it stays over it, and closes with it; none: a window on its own. |
| `remember` | `string` | A name under which the window keeps its place and size from one run of the application to the next (in the folder of `ui::applicationFolder()`): it opens where it was when it closed. Read when the window is shown first; empty: it opens with its `width` and `height` where the system puts it. |
| `resizable` | `bool` | The user can change its size. |
| `state` | `string` | The name of its current state (`states`), empty for none; as the `state` of an item. |
| `states` | `list<ui::State>` | Its states: the first one whose condition holds is the current one, else the one of `state`; the values it gives are there while it is (docs/states.md). |
| `taskbarProgress` | `real` | The progress of a long task, from 0 to 1, shown on its icon in the taskbar (or the dock); setting it shows it (`taskbarProgressState` becomes `Normal` when it was `None`). |
| `taskbarProgressState` | `ui::ProgressState` | What its icon in the taskbar shows of the progress: `None` (the default) takes it away. |
| `title` | `string` | The text of its title bar. |
| `transitions` | `list<ui::Transition>` | How its properties go from a state to another: the most precise one is taken (both names, the state it goes to, the one it comes from, `*`). |
| `width` | `real` | In logical units (0 once closed). Set: asked to the system, which may give another size. |

Methods:

- `close()`: Closes the window.
- `onCloseRequested(handler: (ui::CloseEvent) -> none)`: The user asks to close it (its button): `e.ignore()` keeps it open, to ask what to do with what is not saved; `close()` closes it without asking.
- `onClosed(handler: () -> none)`: It closed: by the user, by the program or with the window it belongs to.
- `raise()`: Brings it in front of the others, with the keyboard (where the system lets it).

### ui::test

The tests of the applications: finds the items of the windows, uses them as a person does and compares what they show. Only in the `#[test]` functions run by `ikizama-gui test`. A `target` is an item, or a selector that matches exactly one (`button "Save"`, `#total`, `#card >> Text`).

Static functions:

- `ui::test::accessibilityTree(target: string | ui::Item | none = …) -> string`: The accessibility tree of the windows, or of the item (docs/accessibility.md): what a screen reader is told, a node per line with its role, its name and its states.
- `ui::test::act(target: string | ui::Item, action: string, value: string = …)`: What a screen reader asks of the node of the item (docs/accessibility.md), done as it does it: `"click"`, `"focus"`, `"increment"`, `"decrement"`, `"expand"`, `"collapse"`, `"set-value"` with the value, `"replace-selection"`, `"scroll-into-view"`, `"show-context-menu"`.
- `ui::test::advance(milliseconds: int)`: Lets the time pass (virtual: at once), frame by frame, with the animations and the timers in it.
- `ui::test::answerDialog(answers: list<string>)`: What the user chooses in the dialog of the system that is open (`ui::FileDialog`, `ui::MessageDialog`), or in the next one: the paths of the files, or the text of the button; `[]`: closed without choosing. In a test these dialogs are not shown.
- `ui::test::badge() -> int`: The number on the icon of the application (`ui::setBadge()`), 0 for none.
- `ui::test::checkLayout(target: string | ui::Item | none = …, ignore: string = …)`: Checks the layout of the windows, or of the item and what is inside it, and fails with the problems found: a text cut or elided, items that take the mouse overlapping, covered, out of the window, smaller than 24x24 or out of the chain of Tab, an item without a size that shows something (docs/testing.md, "Checking the layout"). `ignore` leaves kinds out: `"elided, tab"`.
- `ui::test::chooseInTray(entry: string, toolTip: string = …)`: What the user chooses in the menu of a tray icon (the one with the tool tip; by default the only one): an entry by its text, or by its path (`"More > Settings"`).
- `ui::test::click(target: string | ui::Item, button: ui::MouseButton | none = …, modifiers: string = …, at: ui::Point | none = …)`: Moves the mouse to the item, presses and releases the button (the left one): in the center of what is visible of the item, or `at` a point of it. It fails when the item is hidden, disabled, out of the window or covered by another one. `modifiers` are keys held, as in `"Ctrl+Shift"`.
- `ui::test::clickNotification(title: string, action: string = …)`: The user clicks the notification with the title (the oldest of them), or one of its buttons.
- `ui::test::clipboard() -> string`: The text of the clipboard: the one of the tests, in memory, empty when a test starts.
- `ui::test::closeWindow(title: string = …)`: Asks to close the window with the title (the first one by default), as its button does.
- `ui::test::compose(text: string)`: Shows the text that an input method composes (a Japanese reading, not converted yet) in the item with the focus; `typeText()` gives its result, an empty text takes it away.
- `ui::test::dialogs() -> list<string>`: The dialogs of the system that wait for an answer, as `open file "Open" (Images: png jpg)` or `message "Error" "The disk is full" [Retry, Cancel]`.
- `ui::test::dismissNotification(title: string)`: The user dismisses the notification with the title (or it expires): `onClosed`.
- `ui::test::doubleClick(target: string | ui::Item, button: ui::MouseButton | none = …, modifiers: string = …, at: ui::Point | none = …)`: A double click, as `click()`.
- `ui::test::drag(target: string | ui::Item, dx: real, dy: real, at: ui::Point | none = …)`: Drags the item with the left button: the mouse moves by the distance (right and down), and the item follows from where the drag starts, 9 units away. The mouse stops before the release: a `ui::Flickable` scrolls but does not go on.
- `ui::test::dragTo(target: string | ui::Item, to: string | ui::Item)`: Drags the item with the left button from its center to the center of the item `to`.
- `ui::test::drop(target: string | ui::Item, data: ui::MimeData, at: ui::Point | none = …) -> ui::DropAction`: Drags data of another application (`ui::MimeData(files: ["notes.txt"])`, a text) from the top of the window onto the item (at the point `at`, in its units, else its center) and releases it there; the action done by what took it (`ui::DropAction::None`: refused).
- `ui::test::exists(selector: string) -> bool`: Whether the selector matches an item (a hidden one only with `:hidden`).
- `ui::test::find(selector: string) -> ui::Item`: The item that the selector matches; none or several fail the test, with the candidates.
- `ui::test::findAll(selector: string) -> list<ui::Item>`: The items that the selector matches, in the order of the tree; empty when there is none.
- `ui::test::focus(target: string | ui::Item)`: Gives the keyboard focus to the item.
- `ui::test::has(target: string | ui::Item, state: string) -> bool`: Whether the item is in the state (one of `states()`).
- `ui::test::hover(target: string | ui::Item, at: ui::Point | none = …, modifiers: string = …)`: Moves the mouse over the item (while a button is held: drags there); U26: with the `modifiers` held, as in `"Ctrl"` (a drag that copies), until the next move.
- `ui::test::notifications() -> list<string>`: The notifications shown and not answered yet, as `"Done" "The export finished" [Open, Later]`.
- `ui::test::press(target: string | ui::Item, button: ui::MouseButton | none = …, modifiers: string = …, at: ui::Point | none = …)`: Moves the mouse to the item and presses the button, held until `release()`: to look at the item while it is pressed.
- `ui::test::pressKey(key: string)`: Presses and releases a key, for the item with the focus: a character or the name of a constant of `ui::Key`, after the modifiers: `"a"`, `"Return"`, `"Ctrl+Shift+S"`, `"Shift+Tab"`.
- `ui::test::quitCode() -> int | none`: The exit code of the application if it has quit: the one given to `ui::quit()`, 0 when its last window was closed; none while it runs. In a test an application that quits goes on.
- `ui::test::release()`: Releases the button that `press()` holds, where the mouse is.
- `ui::test::resize(width: real, height: real)`: Gives the first window a new size (logical units), as the user does.
- `ui::test::scroll(target: string | ui::Item, dx: real, dy: real)`: Turns the wheel over the item: its content scrolls by the distance, towards the right and the bottom.
- `ui::test::setClipboard(text: string)`: Puts a text in the clipboard of the tests, for `pressKey("Ctrl+V")`.
- `ui::test::settle(timeout: int = …)`: Lets the application run until nothing is left to do: the changes drawn, the animations ended, the functions of `ui::after()` called. The timers of `ui::every()` are not waited for. It fails after `timeout` milliseconds (virtual), saying what goes on.
- `ui::test::snapshot(name: string, target: string | ui::Item | none = …, wait: bool = …)`: Compares the pixels of the first window, or of the item, with the image saved next to the test (`<file>.snapshots/<name>.png`), with a tolerance for the drivers; `ikizama-gui test --bless` writes it. Without a GPU device nothing is compared. U15: the animations that end are let finish first (the image of their end); `wait: false` takes the image of now, the animations where they are (an image at a fixed time).
- `ui::test::snapshotAccessibility(name: string, target: string | ui::Item | none = …)`: Compares the accessibility tree of the windows, or of the item, with the one saved next to the test (`<file>.snapshots/<name>.txt`): what a screen reader is told stays as it was.
- `ui::test::snapshotTree(name: string, target: string | ui::Item | none = …)`: Compares the textual tree of the windows, or of the item, with the one saved next to the test (`<file>.snapshots/<name>.txt`); `ikizama-gui test --bless` writes it.
- `ui::test::states(target: string | ui::Item) -> list<string>`: The states of the item, as the textual tree writes them: `visible`, `hidden` or `offscreen`; `enabled` or `disabled`; `focused`, `hovered`, `pressed`, `elided`, ...
- `ui::test::text(target: string | ui::Item) -> string`: The text of the item, or those of the items inside it separated by spaces (the caption of a button).
- `ui::test::tray() -> list<string>`: The tray icons of the application and their menus, a line each: `tray "Timer" (timer.png)`, then its entries indented by their depth, as `  [x] Sound`, `  ---`, `  More >`, `  (disabled) Stop`.
- `ui::test::tree(target: string | ui::Item | none = …) -> string`: The textual tree of the windows, or of the item: to print it while a test is written.
- `ui::test::typeText(text: string)`: Types the text at the keyboard, into the item with the focus.
- `ui::test::waitFor(selector: string, state: string = …, timeout: int = …)`: Lets the time pass until the selector matches exactly one item, in the state (one of `states()`), or with `"gone"` until it matches none.
- `ui::test::waitUntil(condition: () -> bool, timeout: int = …)`: Lets the time pass until the function returns true (called after each frame).

## Enums

### ui::Alignment

Where an item goes in the space a positioner or a layout gives it: `Start` is the left (the right when mirrored) or the top; `Auto` the default of the container.

Values: `Auto`, `Start`, `Center`, `End`.

### ui::BoundsBehavior

Whether the content of a `ui::Flickable` goes past its edges, and springs back.

Values: `StopAtBounds`, `DragOverBounds`, `OvershootBounds`, `DragAndOvershootBounds`.

### ui::CapStyle

How a stroke ends: flat at its end, rounded, or square beyond it.

Values: `Butt`, `Round`, `Square`.

### ui::ColorScheme

The colors of the application: light, dark, or as the system asks.

Values: `System`, `Light`, `Dark`.

### ui::Cursor

The shape of the mouse cursor over an item (`Inherit`: its parent's).

Values: `Inherit`, `Arrow`, `IBeam`, `Wait`, `Crosshair`, `Progress`, `PointingHand`, `OpenHand`, `ClosedHand`, `Move`, `NotAllowed`, `ResizeHorizontal`, `ResizeVertical`, `ResizeDiagonal`, `ResizeAntiDiagonal`.

### ui::Density

How large the controls are and how close together (`Touch`: for the fingers).

Values: `Compact`, `Normal`, `Touch`.

### ui::DragAxis

The axes along which a `ui::MouseArea` drags its target.

Values: `X`, `Y`, `XY`.

### ui::DropAction

What a drop does with the data: copies it, moves it (the source removes it), links to it; `None`: nothing (refused, cancelled).

Values: `None`, `Copy`, `Move`, `Link`.

### ui::FileDialogMode

What a `ui::FileDialog` chooses: a file or several that exist, a file to write, a folder.

Values: `Open`, `OpenMultiple`, `Save`, `Folder`.

### ui::FillMode

How an image fills its item: `Stretch` to its size, `Fit` as large as it fits with its proportions, `Fill` covering it (cut), `Center` at its own size, `Tile` repeated, `NinePatch` with its corners at their size (`slice`).

Values: `Stretch`, `Fit`, `Fill`, `Center`, `Tile`, `NinePatch`.

### ui::FillRule

Which parts of a path that crosses itself are inside it (SVG's fill-rule).

Values: `NonZero`, `EvenOdd`.

### ui::FlickDirection

The axes along which a `ui::Flickable` scrolls (`Auto`: where its content is larger).

Values: `Auto`, `Horizontal`, `Vertical`, `Both`.

### ui::FlowDirection

How a `ui::Flow` or a `ui::GridLayout` fills its lines.

Values: `LeftToRight`, `TopToBottom`.

### ui::FocusPolicy

How an item takes the keyboard focus: only from the program, also by Tab, also by a click, or both.

Values: `None`, `Tab`, `Click`, `Strong`.

### ui::ImageStatus

Where the image of a `ui::Image` or a `ui::Icon` is: none, loading, ready, or an error.

Values: `Null`, `Loading`, `Ready`, `Error`.

### ui::JoinStyle

How the segments of a stroke meet: sharp, rounded or cut.

Values: `Miter`, `Round`, `Bevel`.

### ui::LayoutDirection

The direction of the rows of the layouts: right to left mirrors them (and the horizontal anchors).

Values: `Inherit`, `LeftToRight`, `RightToLeft`.

### ui::MessageLevel

How serious a message is: its icon.

Values: `Info`, `Warning`, `Error`.

### ui::Mnemonic

A text that marks the key of a menu with `&` (`"&File"`: Alt+F; `&&` is an `&`): `Hidden` leaves out the mark, `Shown` underlines the character marked too (while Alt is held, or a menu is opened by the keys).

Values: `None`, `Hidden`, `Shown`.

### ui::MotionPreference

How much the application moves: its animations as they are (`Full`), ended at once (`Reduced`), or as the system asks.

Values: `System`, `Full`, `Reduced`.

### ui::MouseButton

A button of the mouse (the tip of a pen and a finger are `Left`).

Values: `None`, `Left`, `Right`, `Middle`, `Back`, `Forward`.

### ui::Orientation

The direction of a `ui::ScrollBar`.

Values: `Horizontal`, `Vertical`.

### ui::PopupPlace

`Automatic`: a `ui::Popup` is in the window when it fits there, else in a window of its own, which goes out of the edges of the first.

Values: `Automatic`, `InWindow`, `OwnWindow`.

### ui::PopupSide

Where a `ui::Popup` opens around its item; `Before` is the left, the right when mirrored. It goes on the other side when there is no room.

Values: `Below`, `Above`, `Before`, `After`.

### ui::ProgressState

What the icon of a window in the taskbar shows of its `taskbarProgress`: nothing, a bar that moves without an end, the bar, the bar paused, the bar of an error (the colors are the system's; the docks of macOS and Linux show the bar only).

Values: `None`, `Indeterminate`, `Normal`, `Paused`, `Error`.

### ui::Role

What an item is for a person who does not see it, as the screen readers tell it (docs/accessibility.md): `Automatic` is the one of its kind (a `ui::Text` is a `Label`, a `ui::TextEdit` a `TextInput`, an item `None`), `None` nothing (what is inside it belongs to the item around it).

Values: `Automatic`, `None`, `Window`, `Group`, `Pane`, `Button`, `CheckBox`, `RadioButton`, `Switch`, `Slider`, `SpinButton`, `ProgressBar`, `ComboBox`, `TextInput`, `Label`, `Heading`, `Image`, `Link`, `List`, `ListItem`, `Tree`, `TreeItem`, `Table`, `Row`, `Cell`, `ColumnHeader`, `TabList`, `Tab`, `TabPanel`, `Menu`, `MenuBar`, `MenuItem`, `MenuItemCheckBox`, `MenuItemRadio`, `Separator`, `ToolBar`, `Dialog`, `AlertDialog`, `ToolTip`, `ScrollBar`, `Splitter`, `Status`, `Alert`, `RadioGroup`.

### ui::RowPosition

Where a view brings a row (`scrollToIndex()`); `Visible`: with the least movement.

Values: `Visible`, `Start`, `Center`, `End`.

### ui::SelectionMode

Which rows of a view can be selected: with `Multiple`, Ctrl (Command on macOS) and a click adds a row, Shift extends the selection from the last one.

Values: `None`, `Single`, `Multiple`.

### ui::ShortcutContext

Where the shortcut of a `ui::Action` works: while its window is the active one (`Window`), while any window of the application is (`Application`), while the focus is in the item it is written in (`Item`: those go first).

Values: `Window`, `Application`, `Item`.

### ui::StandardKey

The commands that every application has, with the keys of each platform: `Copy` is Ctrl+C (and Ctrl+Insert) on Windows and Linux, ⌘C on macOS; `Redo` is Ctrl+Y and Ctrl+Shift+Z, ⇧⌘Z on macOS.

Values: `New`, `Open`, `Save`, `SaveAs`, `Close`, `Quit`, `Undo`, `Redo`, `Cut`, `Copy`, `Paste`, `Delete`, `SelectAll`, `Find`, `FindNext`, `FindPrevious`, `Replace`, `Print`, `Refresh`, `ZoomIn`, `ZoomOut`, `Preferences`, `Help`, `FullScreen`, `Bold`, `Italic`, `Underline`, `Back`, `Forward`.

### ui::SyntaxKind

What a piece of the code is, for its color (`ui::Syntax`).

Values: `Keyword`, `Type`, `Constant`, `Number`, `String`, `Comment`, `Function`, `Attribute`.

### ui::TextAlign

How the lines of a text are aligned in its width (`Start`: the side its paragraph starts).

Values: `Start`, `End`, `Left`, `Right`, `Center`, `Justify`.

### ui::TextElide

Where a text that does not fit is cut, with an ellipsis.

Values: `None`, `End`, `Start`, `Middle`.

### ui::TextPurpose

What is written in a `ui::TextEdit`: an input method and a keyboard on the screen follow it.

Values: `Text`, `Number`.

### ui::TextWrap

Whether a text wraps at the width of its item.

Values: `None`, `Word`.

### ui::TransformOrigin

The point of an item that stays in place when it is scaled or rotated.

Values: `TopLeft`, `Top`, `TopRight`, `Left`, `Center`, `Right`, `BottomLeft`, `Bottom`, `BottomRight`.

### ui::VerticalAlign

Where the lines of a text go when the item is taller than them.

Values: `Top`, `Center`, `Bottom`.

