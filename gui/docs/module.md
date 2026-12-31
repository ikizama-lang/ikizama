# The module `ui`

How a program written in Ikizama makes windows and items (U10 of the plan, [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)):
the native module `ui`, its imperative API and the runner that starts the program. The properties, the bindings and the
signals (U14) are in [reactive.md](reactive.md); the declarative `.ikui` components come later (U17, U18) and are built
on the same classes. The code is in `src/module/`: `uimodule.h` (the module, its windows, timers and handlers),
`values.cpp` (colors, geometry, fonts, enums), `items.cpp` (the items, their views and events), `reactive.cpp`
(`ui::Property`, `ui::Signal`, `ui::Connection`) and `scriptlogic.h` (the logic of the application that runs a program).

## Running a program

```
ikizama-gui gui/examples/counter.iki [arguments...]
```

The runner ([tools.md](tools.md)) compiles the file with the standard library and `ui` (or loads its `.ikb`), then
`ScriptLogic` runs its top level on the VM thread (DU5). The top level opens the windows and makes the items; when it
ends, the events of the windows run the handlers until the last window closes or the program calls `ui::quit()`. A
program that ends with no window open quits at once (a tool with no interface).

A compile error, or a runtime error of the top level, is logged and the application quits with the exit code of the
tools (1 a compile error, 2 a runtime error, 3 an invalid `.ikb`, 4 a library missing; `os::exit(n)` with `n`). A
runtime error in a handler or a timer is logged and the application goes on: one broken button does not close the
window. The user's side of all this is the [guide](guide.md); the list of the module, written from its declarations, is
the [reference](reference.md). `DebugRunner` (`debugrunner.h`) is the same with the session of the debugger
(`ikizama-gui --dap`): the VM is the session's, and the events run inside the program function of the session
(`dap::Session::Options::afterTopLevel`), so that the handlers stop at the breakpoints.

## A first program

```ikizama
import ui;

var count = 0;
const window = ui::Window(title: "Counter", width: 320, height: 200);
const label = ui::Text("0", fontSize: 40);
const button = ui::Rectangle(color: ui::color("#4f46e5"), radius: 8, width: 120, height: 40);
const area = ui::MouseArea(cursor: ui::Cursor::PointingHand);
area.anchors.fillParent();
area.onClicked(fun (_event) {
    count += 1;
    label.text = $"{count}";
});
button.add(area);
const column = ui::Column(spacing: 12, alignment: ui::Alignment::Center, children: [label, button]);
column.anchors.centerInParent();
window.content.add(column);
```

The complete example, with hover and three buttons, is [examples/counter.iki](../examples/counter.iki).

## Items

Every item of the library is a class of `ui` (the classes of the host, T78a), with the hierarchy of the library:
`ui::Item` is the base; `Rectangle`, `Text`, `MouseArea`, `Flickable` and `ScrollBar` extend it, `TextEdit` ([textedit.md](textedit.md))
extends `Flickable`; `Row`, `Column` and
`Flow` extend the abstract `ui::Positioner`; `RowLayout`, `ColumnLayout` and `GridLayout` extend the abstract
`ui::Layout`. An item is one object: the script instance and the item of the library are the same thing, so
`window.content.children[0] === label` and a script that drops its last reference to an item still in a window does not
lose it (the window holds the tree).

- **Constructors** take every writable property of the class and of its bases as an optional named argument, and
  `children`: `ui::Text("Hello", fontSize: 20, color: ui::color("tomato"))`. The first parameter of `Text` is its
  text, so it can be given by position.
- **Properties** are fields: `label.text = "Hi"`, `box.width`. Reading a geometry lays the scene out first, so
  `b.x` after `b.anchors.left = a.right` is already the new position. Some are read only (`parent`, `disabled`,
  `children`, `hovered`, `focused`, `MouseArea.pressed`, ...).
- **Children**: `add(item)`, `insert(index, item)`, `remove(item)`, `removeFromParent()`, `children` (a copy, as a
  list), `parent`. The children of a `Flickable` go into its `contentItem`.
- **Anchors and layouts** are views: `item.anchors.left = other.right`, `item.anchors.leftMargin = 4`,
  `item.anchors.fill = other`, `item.anchors.fillParent(margins: 8)`, `item.anchors.centerInParent()`,
  `item.anchors.clear()`; `item.layout.fillWidth = true`, `item.layout.preferredWidth = 120`, ... for the item in a
  layout ([layout.md](layout.md)). The anchor lines are `item.left`, `item.horizontalCenter`, `item.right`, `item.top`,
  `item.verticalCenter`, `item.bottom`, `item.baseline`; one of the wrong axis is an error.
- **Geometry is `real`**: an int literal is a real there (`width: 100`), an `int` value is converted (`n.toReal()`)
  and an operand is written as a real (`box.width / 2.0`).

A class of the script can extend an item (T78c), a component written in Ikizama:

```ikizama
import ui;

class Badge : ui::Rectangle {
    var count : int = 0;
    fun init(start : int) {
        super.init(color: ui::color("gold"), width: 60, height: 24, radius: 12);
        this.count = start;
        const label = ui::Text($"{start}");
        label.anchors.centerInParent();
        this.add(label);
    }
}

const window = ui::Window(width: 100, height: 50);
window.content.add(Badge(41));
```

## Handlers and events

A handler is a function of the script given to a method `onX`: `area.onClicked(fun (event) { ... })`. Each call adds
one, and they run in the order they were given; a key has one handler per item (`onKeyPressed` again replaces it), since
it decides whether the key is taken. The handler and what it captures stay alive as long as the
item does, without making a cycle that the collector cannot free (T79: the item holds them as traced references, and the
item is reachable only from its window or from the script). The handlers run on the VM thread, between the frames.

| Item | Handlers |
|---|---|
| `Item` | `onKeyPressed`, `onKeyReleased` (`ui::KeyEvent`; while it has the focus) |
| `MouseArea` | `onPressed`, `onReleased`, `onClicked`, `onDoubleClicked`, `onPositionChanged` (`ui::PointerEvent`); `onEntered`, `onExited`, `onCanceled`, `onDragStarted`, `onDragFinished` (no argument); `onWheel` (`ui::WheelEvent`), `onPinch` (`ui::PinchEvent`) |
| `Flickable` | `onContentMoved`, `onContentResized`, `onMovingChanged` (no argument) |
| `TextEdit` | `onEdited`, `onAccepted` (no argument) |

A handler that does not use its event names it `_event`. A `ui::KeyEvent` has `key` (an `int`, compared with the
constants `ui::Key::Return`, `ui::Key::Left`, `ui::Key::F1`, ... or `ui::Key::of("a")`), `scancode`, `repeat`, the
modifiers and `ignore()` (the key goes on to the parent). A `ui::PointerEvent` has `x`, `y` (in the item), `sceneX`,
`sceneY`, `button`, `clicks` and the modifiers.

## Windows, the loop, timers

- `ui::Window(title: "...", width: 800, height: 600, resizable: true, color: ...)` opens a window (`minimumWidth`, `minimumHeight`: the user does not make it smaller); `content` is its
  root item (it fills the window), `title`, `width`, `height` and `color` can change, `open` tells whether it is still
  open, `close()` closes it. Closing the last window ends the application. U24: a window may belong to another (`parent`,
  `modal`), and the popups and the dialogs are in [windows.md](windows.md).
- `ui::run()` runs the events inside the top level, until `ui::quit()`: the code after it runs then (to save, to print
  a summary). It is optional: without it the events run after the top level.
- `ui::quit(exitCode: 0)` ends the application.
- `ui::after(ms, f)` runs `f` once after the milliseconds; `ui::every(ms, f)` every so many milliseconds. Both return a
  `ui::Timer` (`running`, `interval`, `stop()`). They run on the clock of the frames, before the frame of the tick that
  is due, so what they change is in that frame; a repeating timer keeps its cadence (it does not drift by a frame each
  time). Headless, the clock is virtual (1/60 s per iteration): two runs fire the same timers at the same frames.

In a test of the application ([testing.md](testing.md)) `ui::run()` returns at once and `ui::quit()` is only remembered;
`ui::test`, a class with only static functions (`src/module/testing.cpp`), drives the application through the engine of
`src/testing/`.

## Values

| Class | Made by | Members |
|---|---|---|
| `ui::Color` | `ui::rgb(r, g, b)` (0–255), `ui::rgb(0x3366ff)`, `ui::rgba(r, g, b, alpha)`, `ui::hsl(h, s, l, alpha: 1)`, `ui::oklch(l, c, h, alpha: 1)`, `ui::color("#3366ff")` (`#rgb`, `#rrggbb`, `#rrggbbaa`, the 148 names of CSS, `transparent`) | `red`, `green`, `blue`, `alpha` (0–1), `withAlpha(a)`; printed `#rrggbb` or `#rrggbbaa` |
| `ui::Point` | `ui::Point(x, y)` | `x`, `y` |
| `ui::Size` | `ui::Size(width, height)` | `width`, `height` |
| `ui::Rect` | `ui::Rect(x, y, width, height)` | `x`, `y`, `width`, `height`, `contains(point)` |
| `ui::Font` | `ui::Font(family: "", size: 14, weight: 400, italic: false)` | the same |
| `ui::Shadow` | `ui::Shadow(color: ..., x, y, blur, spread, inset)` | the same |

They are immutable, compared by value (`==`) and printable. The enums are `ui::Alignment`, `TextAlign`,
`VerticalAlign`, `TextWrap`, `TextElide`, `TransformOrigin`, `LayoutDirection`, `FlowDirection`, `Cursor`,
`FocusPolicy`, `FlickDirection`, `BoundsBehavior`, `DragAxis`, `MouseButton` and `Orientation`.

## For the tools

The declarations of the module (`writeNativeDeclarations()`, T80) carry, with the documentation of every class and
member, the **metadata of the properties** that the editor of U35 needs (DU15): the group (`Geometry`, `Appearance`,
`Text`, `Layout`, `Input`, ...), the default value, the range and the step of a number, a hint of the editor (`color`,
`font`, ...), and for each class the class of the children it takes (`ui::Item`). In C++ they are
`NativeClass::metadata()` and `NativeClass::children()` (`PropertyMetadata`, `native.h`).

## Limits for now

- Bindings and signals are in [reactive.md](reactive.md) ("From Ikizama", U14); their dependencies are found at run time
  until the `.ikui` files (U18).
- No gradients in the module yet (the renderer has them, U03); no images (U05) nor text input (U18).
- A wrong argument is `E0505`, as in the standard library; the other errors of the GUI have their codes in
  [errors.md](errors.md) (U14): `U0003` a function that needs an application, `U0004` `ui::run()` inside a handler,
  `U0006` a test that finds the application not as it expects.
