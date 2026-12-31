# The guide of the GUI

How to write a desktop application in Ikizama with the GUI library: windows, items, layouts, input, properties and
bindings, timers. This guide
grows with the library (its plan is [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)); everything the module `ui` has is
listed in the [reference](reference.md), the runner `ikizama-gui` in [tools.md](tools.md). The language itself is in the
[guide of Ikizama](../../ikizama/docs/guide.md).

An interface is written in **components**, `.ikui` files that describe a tree of items with their properties, bindings
and handlers ([Components](#components)), or in code, with the native module `ui` (an imperative API, in the style of
building a DOM by hand). The two are one library: a component is a class made of the same items and bindings, so the
rest of this guide, written in code, tells what the components are made of, and everything there can be written in a
component.

Every `ikizama` block of this guide is a complete program, run by the tests of the library.

## Running an application

An application is an Ikizama program that imports `ui`:

```
ikizama-gui hello.iki [arguments...]
```

`ikizama-gui` compiles the program with its modules, the standard library and `ui`, opens the windows the program asks
for, and runs until the last window is closed. A program compiled by `ikizamac` runs the same way (`ikizama-gui hello.ikb`).
The errors of the compiler and the runtime errors are printed as `ikizama-dev run` prints them; started without a terminal
(a double click), `ikizama-gui` shows them in a window. In VS Code, **Run File** and **Debug File** use `ikizama-gui` for the
files that import `ui` ([tools.md](tools.md)).

## Components

A component is a tree of items written as it looks, in a `.ikui` file ([ikui.md](ikui.md) has the whole syntax):

```ikui
import ui;

// A button of its own: a rounded rectangle with a caption, darker under the mouse; a screen reader is told that it is a
// button, and its caption (the accessibility, below).
component Button : ui::Rectangle {
    property caption : string;
    signal clicked();

    width: 88;
    height: 40;
    radius: 10;
    color: if (area.containsMouse) ui::color("#4338ca") else ui::color("#4f46e5");

    ui::Text { anchors.centerIn: parent; text: caption; color: ui::color("white"); fontSize: 18; }
    ui::MouseArea {
        id: area;
        anchors.fill: parent;
        hoverEnabled: true;
        accessibleRole: ui::Role::Button;
        accessibleName: caption;
        onClicked { clicked(); }
    }
}

export component Counter : ui::Window {
    property count : int = 0;

    title: $"Counter: {count}";
    width: 320;
    height: 200;

    ui::Column {
        anchors.centerIn: parent;
        spacing: 12;
        ui::Text {
            text: $"{count}";
            fontSize: 48;
            color: if (count < 0) ui::color("crimson") else ui::color("black");
        }
        ui::Row {
            spacing: 8;
            Button { caption: "-"; onClicked { count -= 1; } }
            Button { caption: "+"; onClicked { count += 1; } }
        }
    }
}
```

`ikizama-gui counter.ikui` runs it: the last component of the file is made and shown (a window, or an item in a window
of its size).

- **Properties.** `property count : int = 0;` is a value of the component that the others follow; a component has the
  properties of its base class too (`title`, `width`).
- **Values and bindings.** `width: 88;` gives a value; `text: $"{count}";` is a **binding**: the text is computed again
  when `count` changes, and only then. The compiler knows what a binding reads (here `count`, `area.containsMouse`),
  so nothing is looked for when it runs. A binding follows the properties; a variable (`var`) it reads is not followed
  (the warning W0012 says so).
- **Handlers.** `onClicked { ... }` runs when the signal `clicked` is emitted; `onClicked(event) { ... }` takes what the
  signal gives; `onCountChanged(n) { ... }` runs after a property changed; `onCompleted { ... }` once everything is made.
- **Signals.** `signal clicked();` is a signal of the component, `clicked()` emits it.
- **Names.** `id: area;` names an object for the others; `self` is the object being described, `parent` the one around
  it, `this` the component. The members of the component are seen by their names (`count`, `caption`).
- **Errors.** A property that does not exist, a value of the wrong type, a handler of no signal are errors of the
  compiler, with a suggestion: `widht: 10;` is ``the class `ui::Text` has no member `widht` `` and ``did you mean
  `width`?``.

A repeater makes an object for each element of a list, a condition the objects of a branch; they follow the list and
the condition, and keep the objects of the elements that stay:

```ikui
import ui;

export component Todo : ui::Window {
    property items : list<string> = ["Buy bread", "Call Ann"];
    property done : int = 0;

    title: "To do";
    width: 300;
    height: 240;

    ui::Column {
        anchors.fill: parent;
        anchors.margins: 12;
        spacing: 6;
        for (i, item in items) ui::Text { text: $"{i + 1}. {item}"; }
        if (items.length() == 0) ui::Text { text: "Nothing to do"; color: ui::color("gray"); }
        ui::MouseArea {
            width: 100;
            height: 24;
            ui::Text { text: "Done one"; }
            onClicked {
                if (items.length() > 0) {
                    items.removeAt(0);
                    done += 1;
                }
            }
        }
    }
}
```

A component is a class: a program imports the file and makes it (`counter::Counter()`), a class can extend it, a
component can extend another, and it can have methods (`fun reset() { count = 0; }`). The tests of a `.ikui` file are its
`#[test]` functions, run by `ikizama-gui test app.ikui` ([Tests](#tests)).

### The controls

Buttons, check boxes, sliders, tabs and the other widgets are in the library `controls`, with a theme that follows the system (light or
dark) and the accent and the density that the user chooses:

```ikui
import ui;
import controls;

use controls::theme;

export component Main : controls::Window {
    property saved : bool = false;

    title: "Controls";
    width: 300;
    height: 120;

    ui::Row {
        anchors.centerIn: parent;
        spacing: theme.spacing;

        controls::Button { text: "Save"; primary: true; onClicked { saved = true; } }
        controls::Label { text: if (saved) "Saved" else "Not saved"; }
    }
}
```

`theme.spacing`, `theme.surface`, `theme.text`, ... are for the components of the application too, so that they go with
the controls and change with them. `ui::appearance().scheme = ui::ColorScheme::Dark;` makes the whole application dark.
The controls, the values of the theme, a theme of your own and how to write a control: [controls.md](controls.md).

### Lists of any length

A repeater makes every object. A **view** makes only the rows in sight, of a list or of a `ui::ListModel`, which tells its
changes one by one; the rest of what a list does (the selection, the keyboard, sections, tables, trees) is in
[lists.md](lists.md).

```ikui
import controls;
import ui;

export component Main : controls::Window {
    const names : ui::ListModel<string> = ui::ListModel(range(0, 100000).map((i) => $"Person {i}"));

    width: 300;
    height: 260;

    controls::ListView {
        id: people;
        anchors.fill: parent;
        for (name in names) controls::ListItem {
            text: name;
            icon: "user";
            controls::ToolButton { icon: "x"; onClicked { names.remove(name); } }
        }
        onActivated(index) { names.set(index, names.get(index) + "!"); }
    }
}
```

## A window

```ikizama
import ui;

const window = ui::Window(title: "Hello", width: 320, height: 120);
const greeting = ui::Text("Hello, world", fontSize: 24);
greeting.anchors.centerInParent();
window.content.add(greeting);
```

`ui::Window(...)` opens a window; its `content` is the root item, which fills the window, and the items of the window
are its children. The top level of the program builds the interface; when it ends, the application goes on handling the
events of its windows. Sizes are in **logical units**, the same on every screen: on a screen at 200% a window of 320
units is 640 pixels wide, and the text is drawn at the resolution of the screen.

## Items

Everything in a window is an **item**. `ui::Item` is the base, an invisible container with a geometry and children;
`ui::Rectangle` draws a rounded rectangle with a border and shadows, `ui::Text` draws text. The constructors take every
property as an optional **named argument**, and the properties are **fields** that can be changed at any time:

```ikizama
import ui;

const window = ui::Window(title: "A card", width: 360, height: 200, color: ui::color("#f3f4f6"));
const card = ui::Rectangle(x: 24, y: 24, width: 240, height: 136, radius: 12,
                           color: ui::color("white"), borderWidth: 1, borderColor: ui::color("#e5e7eb"),
                           shadows: [ui::Shadow(color: ui::color("#0000001f"), y: 4, blur: 12)]);
const title = ui::Text("A card", x: 16, y: 16, fontSize: 18, fontWeight: 600);
const body = ui::Text("Items are made by their constructors and changed through their fields.",
                      x: 16, y: 48, width: 208, wrap: ui::TextWrap::Word, color: ui::color("#4b5563"));
card.add(title);
card.add(body);
window.content.add(card);

// Later: a property is a field.
card.rotation = -2.0;
title.text = "A card, tilted";
```

- **Geometry is `real`**: `x`, `y`, `width`, `height` are written `24.0`, not `24` (the language does not turn an `int`
  into a `real` by itself). An item without a size takes the size of its content (its *implicit* size): a `Text` its
  text, a `Row` its children.
- **Children** are drawn over their parent and clipped only when it asks (`clip: true`); `add(item)`,
  `insert(index, item)`, `remove(item)`, `removeFromParent()`, `children` and `parent` change and read the tree. An item
  belongs to one parent: adding it elsewhere moves it.
- **Transforms and visibility**: `opacity`, `scale`, `rotation` (around `transformOrigin`), `visible`, `z` (the order
  among siblings), `enabled` (a disabled item and its children take no input).
- An item and the object of the program are **one object**: `window.content.children[0] === card`. The window keeps its
  items alive; the handlers an item holds do too, without keeping it alive after it leaves the window.
- **Images, icons and shapes** (U05, [images.md](images.md)): `ui::Image` shows a file (PNG, JPEG, WebP, SVG) fitted by
  its `fillMode`, `ui::Icon` a built-in icon by name (`ui::Icon(source: "save")`) painted with a color, `ui::Path` a shape
  of SVG path data, and `ui::Layer` draws its children as one picture: group opacity, rounded corners, blur, shadow,
  colors, a mask. A relative path is relative to the file where it is written.

## Colors and values

```ikizama
import ui;
import io;

const accent = ui::rgb(0x4f46e5);
io::println(accent);                                    // #4f46e5
io::println(accent.withAlpha(0.5));                     // #4f46e580
io::println(ui::rgb(255, 99, 71) == ui::color("tomato")); // true
io::println(ui::hsl(210.0, 0.8, 0.5));                  // #1a80e6
io::println(ui::Rect(0.0, 0.0, 10.0, 10.0).contains(ui::Point(5.0, 5.0))); // true
```

Colors are made by `ui::color()` (CSS: `#rgb`, `#rrggbb`, `#rrggbbaa`, the names of CSS, `transparent`), `ui::rgb()`
(`ui::rgb(0x4f46e5)`, or the three channels from 0 to 255),
`ui::rgba()`, `ui::hsl()` and `ui::oklch()` (a perceptual space: the same lightness looks equally light in every hue). Colors,
`ui::Point`, `ui::Size`, `ui::Rect`, `ui::Font` and `ui::Shadow` are values: immutable, compared with `==`, printable. The
choices are enums of the module: `ui::TextWrap::Word`, `ui::Alignment::Center`, `ui::Cursor::PointingHand`, ...

This program opens no window: it ends when its top level ends, like a program of the console.

## Laying out

There are three ways to place items, and they mix:

- **Positioners** place their children one after the other without resizing them: `ui::Row`, `ui::Column` (with
  `spacing`, `padding`, `alignment` across) and `ui::Flow` (rows that wrap).
- **Anchors** tie the edges of an item to the edges of others: `item.anchors.left = other.right`,
  `item.anchors.fillParent(margins: 8)`, `item.anchors.centerInParent()`, with margins.
- **Layouts** share their space among their children and resize them: `ui::RowLayout`, `ui::ColumnLayout` and
  `ui::GridLayout`, told by the children how (`item.layout.fillWidth = true`, `item.layout.preferredWidth = 140.0`,
  minimum and maximum sizes, the cell of a grid).

```ikizama
import ui;

const window = ui::Window(title: "Layout", width: 520, height: 320);

const sidebar = ui::Rectangle(color: ui::color("#1f2937"));
sidebar.layout.preferredWidth = 150.0;
sidebar.layout.fillHeight = true;

const page = ui::Rectangle(color: ui::color("#f9fafb"));
page.layout.fillWidth = true;
page.layout.fillHeight = true;

const body = ui::RowLayout(spacing: 0, children: [sidebar, page]);
body.anchors.fillParent();
window.content.add(body);

// The menu: a column of texts, anchored in the sidebar.
const menu = ui::Column(spacing: 10, children: [
    ui::Text("Inbox", color: ui::color("white"), fontWeight: 600),
    ui::Text("Drafts", color: ui::color("#9ca3af")),
    ui::Text("Archive", color: ui::color("#9ca3af")),
]);
menu.anchors.fillParent(margins: 16);
sidebar.add(menu);

// The page: a title, and a grid of tiles that share the width.
const title = ui::Text("Resize the window", fontSize: 22, fontWeight: 600);
const tiles : list<ui::Item> = [];
for (index in range(0, 6)) {
    const tile = ui::Rectangle(color: ui::oklch(0.75, 0.1, (index * 60).toReal()), radius: 8);
    tile.layout.fillWidth = true;
    tile.layout.fillHeight = true;
    tiles.push(tile);
}
const grid = ui::GridLayout(columns: 3, rowSpacing: 8, columnSpacing: 8, children: tiles);
const column = ui::ColumnLayout(spacing: 16, children: [title, grid]);
grid.layout.fillWidth = true;
grid.layout.fillHeight = true;
column.anchors.fillParent(margins: 20);
page.add(column);
```

Laying out is done before each frame, and also when a program reads a geometry: after `b.anchors.left = a.right`,
`b.x` is already the new position. A `layoutDirection` of `ui::LayoutDirection::RightToLeft` mirrors the positioners,
the layouts and the anchors inside an item. The details, with the rules of the sizes, are in [layout.md](layout.md).

## Input

A `ui::MouseArea` takes the pointer over its rectangle and calls the **handlers** given to its methods `onX`. A handler
is a function of the program; each call adds one:

```ikizama
import ui;

const idle = ui::color("#4f46e5");
const hover = ui::color("#6366f1");
const pressed = ui::color("#3730a3");

const window = ui::Window(title: "A button", width: 320, height: 160);
const button = ui::Rectangle(color: idle, radius: 10, width: 160, height: 48);
const caption = ui::Text("Click me", color: ui::color("white"), fontSize: 18, fontWeight: 600);
caption.anchors.centerInParent();
button.add(caption);
button.anchors.centerInParent();
window.content.add(button);

var clicks = 0;
const area = ui::MouseArea(hoverEnabled: true, cursor: ui::Cursor::PointingHand);
area.anchors.fillParent();
area.onEntered(fun () { button.color = hover; });
area.onExited(fun () { button.color = idle; });
area.onPressed(fun (_event) { button.color = pressed; });
area.onReleased(fun (_event) { button.color = if (area.containsMouse) hover else idle; });
area.onClicked(fun (event) {
    clicks += 1;
    caption.text = $"Clicked {clicks}×";
    if (event.shift) {
        clicks = 0;
        caption.text = "Click me";
    }
});
button.add(area);
```

- The pointer events (`ui::PointerEvent`) have the position in the item (`x`, `y`) and in the window (`sceneX`,
  `sceneY`), the `button`, the number of `clicks` and the modifiers (`shift`, `control`, `alt`, `meta`). A handler that
  does not read its event names it `_event`.
- `hoverEnabled` follows the pointer without a press (`onEntered`, `onExited`, `containsMouse`); `area.drag.target = item`
  moves an item with the pointer; `wheelEnabled` and `pinchEnabled` give the wheel and the pinch of a trackpad.
- An item with a `focusPolicy` takes the **keyboard focus** (by a click, by Tab, or `forceActiveFocus()`) and its
  `onKeyPressed` handler gets the keys; `event.ignore()` lets a key go on to the parent.

```ikizama
import ui;

const window = ui::Window(title: "Keys", width: 360, height: 200);
const field = ui::Rectangle(width: 240, height: 44, radius: 6, borderWidth: 2,
                            borderColor: ui::color("#4f46e5"), focusPolicy: ui::FocusPolicy::Strong);
const shown = ui::Text("Press a key", x: 12, y: 12);
field.add(shown);
field.anchors.centerInParent();
window.content.add(field);

field.onKeyPressed(fun (event) {
    if (event.key == ui::Key::Escape) {
        shown.text = "Press a key";
    }
    else if (event.key == ui::Key::Left || event.key == ui::Key::Right) {
        field.x += if (event.key == ui::Key::Left) -10.0 else 10.0;
    }
    else {
        shown.text = $"key {event.key}{if (event.shift) " with shift" else ""}";
    }
});
field.forceActiveFocus();
```

A `ui::Flickable` scrolls a content larger than itself: dragged and flicked with inertia, by the wheel, with elastic
edges; a `ui::ScrollBar` follows it:

```ikizama
import ui;

const window = ui::Window(title: "A list", width: 300, height: 360);
const list = ui::Flickable();
list.anchors.fillParent();
const rows : list<ui::Item> = [];
for (index in range(0, 40)) {
    const row = ui::Rectangle(width: 300, height: 44,
                              color: if (index % 2 == 0) ui::color("white") else ui::color("#f3f4f6"));
    const label = ui::Text($"Row {index + 1}", x: 16, y: 13);
    row.add(label);
    rows.push(row);
}
list.add(ui::Column(children: rows));
window.content.add(list);

const bar = ui::ScrollBar(flickable: list, width: 8);
bar.anchors.right = window.content.right;
bar.anchors.top = window.content.top;
bar.anchors.bottom = window.content.bottom;
window.content.add(bar);
```

A text that the user writes is a `ui::TextEdit`, or better the controls `TextField` and `TextArea`, with a box around it
([controls.md](controls.md#fields)): the cursor, the selection, the clipboard, undo and the input methods are done. `text`
follows what is written, and `onEdited()` tells it:

```ikizama
import ui;

const window = ui::Window(title: "Hello", width: 320, height: 120);
const field = ui::TextEdit(multiline: false, placeholder: "Your name", width: 280, x: 20, y: 20);
const hello = ui::Text(x: 20, y: 60);
field.onEdited(fun () { hello.text = $"Hello, {field.text}"; });
window.content.add(field);
window.content.add(hello);
field.forceActiveFocus();
```

The rules of the input (hit testing, grabs, the order of Tab, the focus scopes) are in [input.md](input.md).

## Properties and bindings

A handler can write every item that shows a value, as above; with a few items more it is easy to forget one. A
**binding** says once how a property is computed, and the library keeps it up to date. The values of the program that
bindings follow are `ui::Property` values; the properties of an item are in `item.properties`:

```ikizama
import ui;

const window = ui::Window(title: "Counter", width: 320, height: 200);
const count = ui::Property(0);

const label = ui::Text(fontSize: 32);
label.properties.text.bind(() => $"Clicks: {count.get()}");
label.properties.color.bind(() => ui::color(if (count.get() > 3) "#dc2626" else "#111827"));

// As wide as the text above it, whatever it is.
const line = ui::Rectangle(height: 4, color: ui::color("#4f46e5"));
line.properties.width.bind(() => label.width);

const area = ui::MouseArea(width: 320, height: 200);
area.onClicked(fun (_event) { count.set(count.get() + 1); });
window.content.add(ui::Column(spacing: 4, children: [label, line]));
window.content.add(area);
```

A click writes `count` and nothing else. The functions of the two bindings on the label read it, so they run again; the
width of the label changes with its text, so the binding of the line runs too. What a function reads is found while it
runs: there is no list of dependencies to write, and every property of the items can be read (`label.width`,
`area.pressed`, `window.width`, ...). The ordinary variables and fields of the program are not followed: a value that
a binding must follow is a `ui::Property`.

- The function of a binding computes a value and does nothing else. It runs when the property is read after a change,
  and before the next frame anyway: once, however many changes there were.
- **A write breaks the binding**: after `label.text = "Done"` the text stays `Done`. `label.properties.text.bound`
  tells whether a property has a binding, `unbind()` removes it and keeps the value, `bind()` again replaces it. The
  tree with the properties (`--dump-tree=properties`) shows the bound ones: `bound=color,text`.
- A binding that needs its own result (`a` from `b`, `b` from `a`) is reported as a **binding loop**, with the names of
  the properties in it: giving a `name` to the items, and to the properties (`ui::Property(0, name: "count")`), makes
  them readable.

`onChanged()` runs a handler after a property changed, with the new value: for what a binding cannot compute, such as
saving it. The handlers of changes run when the handler that made the changes ends, once, with the last value.

```ikizama
import ui;
import io;

const window = ui::Window(title: "Volume", width: 300, height: 80);
const volume = ui::Property(0.5, name: "volume");

const track = ui::Rectangle(x: 20, y: 36, width: 260, height: 8, radius: 4, color: ui::color("#e5e7eb"));
const filled = ui::Rectangle(height: 8, radius: 4, color: ui::color("#4f46e5"));
filled.properties.width.bind(() => track.width * volume.get());
track.add(filled);
window.content.add(track);

const area = ui::MouseArea(width: 300, height: 80);
area.onPressed((event) => volume.set((event.x - track.x) / track.width));
window.content.add(area);

const saving = volume.onChanged((value) => io::println($"saving {value}"));
volume.set(0.8);
// The handler goes: the binding stays.
ui::after(1000, fun () { saving.disconnect(); });
```

### Components and signals

A component keeps its state in properties and tells what happens with a `ui::Signal`. The handlers connected to a
signal run, in order, when it is emitted, with its value; several values are a tuple (`ui::Signal<(int, string)>`, whose
handler reads `p.0` and `p.1`), and a signal without values is a `ui::Signal<none>` (`emit(none)`).

```ikizama
import ui;

class Stepper : ui::Row {
    public const value : ui::Property<int>;
    // The value asked for, also when it is the same.
    public const stepped : ui::Signal<int>;

    fun init(start : int) {
        this.value = ui::Property(start);
        this.stepped = ui::Signal<int>();
        super.init(spacing: 12);
        const label = ui::Text(fontSize: 24);
        const value = this.value;
        label.properties.text.bind(() => $"{value.get()}");
        this.add(this.button("-", -1));
        this.add(label);
        this.add(this.button("+", 1));
    }

    fun button(caption : string, step : int) : ui::Item {
        const area = ui::MouseArea(width: 32, height: 32, children: [ui::Text(caption, fontSize: 24)]);
        area.onClicked(fun (_event) {
            this.value.set(this.value.get() + step);
            this.stepped.emit(this.value.get());
        });
        return area;
    }
}

const window = ui::Window(title: "Dinner", width: 360, height: 120);
const guests = Stepper(2);
const chairs = ui::Text();
chairs.properties.text.bind(() => $"Chairs: {guests.value.get() + 1}");
const log = ui::Text(color: ui::color("#6b7280"));
guests.stepped.connect(fun (n) { log.text = $"{n} guests"; }, owner: log);
window.content.add(ui::Column(spacing: 8, children: [guests, chairs, log]));
```

`connect()` and `onChanged()` return a `ui::Connection`, whose `disconnect()` removes the handler; dropping it changes
nothing. A handler lives as long as its signal. With an `owner`, as above, it goes with the item instead: an item that
the application no longer uses is not kept alive, nor called, by the signal of another.

The rules in detail (when a binding runs, what an update costs) are in [reactive.md](reactive.md).

## Timers

`ui::after(milliseconds, f)` runs a function once, `ui::every(milliseconds, f)` again and again; both return a
`ui::Timer` that can be stopped:

```ikizama
import ui;

const window = ui::Window(title: "Stopwatch", width: 280, height: 140);
const time = ui::Text("0.0", fontSize: 40, fontWeight: 700);
time.anchors.centerInParent();
window.content.add(time);

var tenths = 0;
const ticking = ui::every(100, fun () {
    tenths += 1;
    time.text = $"{tenths / 10}.{tenths % 10}";
});
// Stops after a minute.
ui::after(60000, fun () { ticking.stop(); });
```

The timers run on the clock of the frames, between the events, never in the middle of a handler: what a timer changes
is in the next frame. A repeating timer keeps its cadence (it does not drift by the time its function takes).

## Animations

What moves is not stepped by a timer: a **behavior** animates every change of a property, an **animation** moves one
from a value to another, and both run in C++ on the clock of the frames ([animations.md](animations.md)).

```ikui
import ui;

export component Lamp : ui::Window {
    title: "Lamp";
    width: 240;
    height: 160;

    property on : bool = false;
    property busy : bool = true;

    ui::Rectangle {
        id: bulb;
        anchors.centerIn: parent;
        width: 64;
        height: 64;
        radius: 32;
        color: if (on) ui::color("#facc15") else ui::color("#475569");
        // Every change of the color fades in 200 ms; a change of the scale is a spring.
        behavior color: ui::Ease(200, "out-cubic");
        scale: if (area.pressed) 0.9 else 1.0;
        behavior scale: ui::Spring(300, 0.4);
    }
    // Turns while `busy` holds, on the render thread: nothing in the script reads the rotation.
    ui::NumberAnimation {
        target: bulb.rotation;
        from: 0;
        to: 360;
        duration: 2000;
        curve: "linear";
        loops: ui::Animation::forever;
        running: busy;
    }
    ui::MouseArea {
        id: area;
        anchors.fill: bulb;
        onClicked { on = !on; }
    }
}
```

A behavior is written `behavior property: motion;` with a motion `ui::Ease(milliseconds, curve)` or `ui::Spring(milliseconds,
bounce)`; an animation names the property it moves (`target: bulb.rotation;`, in a program `bulb.properties.rotation`).
`ui::NumberAnimation`, `ui::ColorAnimation` and `ui::SpringAnimation` move a property, `ui::SequentialAnimation` and
`ui::ParallelAnimation` run others, `ui::PauseAnimation` waits; each has `running`, `loops`, `start()`, `stop()`,
`onFinished`. The animations of the opacity and of the transform of an item that nothing reads run on the render thread
and go on while a handler takes long; `ui::appearance().reducedMotion` ends them all at once.

## States

When several properties change together, give the situation a name: a **state** has a condition and the values that some
properties have while it holds, and they get their own values and bindings back when it ends ([states.md](states.md)). A
**transition** says how they move from a state to another.

```ikui
import ui;

export component Drawer : ui::Window {
    title: "States";
    width: 320;
    height: 180;

    ui::Rectangle {
        id: panel;
        width: 80;
        height: 180;
        color: ui::color("#1e293b");
        ui::Text { id: menu; x: 90; y: 12; text: "Menu"; color: ui::color("white"); opacity: 0; }
        ui::MouseArea { anchors.fill: parent; onClicked { this.state = if (this.state == "open") "" else "open"; } }
    }
    ui::Text { id: hint; x: 96; y: 12; text: "Click the panel"; }

    states {
        open { panel.width: 200; menu.opacity: 1; menu.x: 16; hint.x: 216; hint.text: "Again"; }
    }
    transitions {
        * -> * {
            panel.width: ui::Spring(350, 0.2);
            menu.opacity: ui::Ease(150);
            menu.x: ui::Ease(250);
            hint.x: ui::Spring(350, 0.2);
        }
    }
}
```

This one is chosen by the program (`this.state = "open"`); `open when (condition) { ... }` follows a condition, and the
first state written whose condition holds is the current one.

## Windows and the event loop

The events run after the top level, while a window is open. `ui::run()` runs them inside the top level instead, until
`ui::quit()`; the code after it runs then, to save or to print a summary. `ui::quit(code)` ends the application with an
exit code; closing the last window ends it with 0.

```ikizama
import ui;
import io;

const main = ui::Window(title: "Main", width: 300, height: 120);
const tools = ui::Window(title: "Tools", width: 200, height: 120, color: ui::color("#eef2ff"));
main.content.add(ui::Text("Two windows", x: 16, y: 16));
tools.content.add(ui::Text("Closes in a second", x: 16, y: 16));
ui::after(1000, fun () { tools.close(); });
ui::after(1500, fun () { ui::quit(); });

ui::run();
io::println($"tools open: {tools.open}");
```

### Popups and dialogs

A `Dialog` or a `MessageBox` written in a component is not seen until `open()`: it is a panel over the window, which waits for
an answer. A `ComboBox` drops a list down, `toolTip` says what a button is for, and `ui::FileDialog` is the dialog of the
system for the files. A window may belong to another (`parent`) and keep the user in it (`modal`). Everything about them is in
[windows.md](windows.md).

```ikui
import ui;
import controls;

use controls::Button;
use controls::Label;

export component Main : controls::Window {
    width: 420;
    height: 220;
    property notes : int = 3;

    ui::Column {
        x: 20;
        y: 20;
        spacing: 12;
        Label { id: count; text: $"{notes} notes"; }
        Button { id: remove; text: "Delete one"; toolTip: "Delete the last note"; onClicked { sure.open(); } }
    }
    controls::MessageBox {
        id: sure;
        title: "Delete the note?";
        text: "It cannot be undone.";
        buttons: [controls::DialogButton::Cancel, controls::DialogButton::Yes];
        onAccepted { notes -= 1; }
    }
}

#[test]
fun deletesOne() {
    ui::test::click("#remove");
    ui::test::settle();
    ui::test::click("MessageBox >> Button \"Yes\"");
    ui::test::settle();
    assert(ui::test::text("#count") == "2 notes");
}
```

### Menus and shortcuts

A `ui::Action` is a command declared once, with its text, icon, shortcut and state: a `MenuItem` of a `Menu`, a `Button` and
its keys run it. A `MenuBar` holds the menus of a window (on macOS they go in the bar of the system), and `onContextMenu`
opens a menu where the user asks for it. Everything about them is in [menus.md](menus.md).

```ikui
import ui;
import controls;

export component Main : controls::Window {
    width: 320;
    height: 160;
    property count : int = 0;

    ui::Action { id: more; text: "&More"; shortcut: "Ctrl+M"; onTriggered { count += 1; } }

    ui::Column {
        controls::MenuBar {
            controls::Menu { title: "&Edit"; controls::MenuItem { action: more; } }
        }
        controls::Button { action: more; }
        controls::Label { text: $"{count}"; }
    }
}
```

## Drag and drop and the clipboard

A `ui::Drag` written in an item makes it draggable (its `ui::MouseArea` starts it), a `ui::DropArea` takes what is dropped
on it, also files and texts of other applications; the views of rows move their rows with `reorderable: true`, the text
fields drag their selection; `ui::clipboard()` holds data in several formats (`ui::MimeData`). Everything is in
[dragdrop.md](dragdrop.md).

## The tray, the notifications, the badge

A `ui::TrayIcon` puts an icon of the application in the tray of the system, with a menu (a `ui::Menu` written in it): the
application lives there while it is shown, also without windows. A `ui::Notification` is a message of the system out of the
windows, with buttons; `ui::setBadge(count)` puts a number on the icon of the application, and the `taskbarProgress` of a
window shows on its icon in the taskbar. Everything is in [desktop.md](desktop.md).

## Accessibility

An application is used with a screen reader (Narrator, VoiceOver, Orca) and with the keyboard alone. Each item says what it
is to a person who does not see it: a role, a name, its states and its value. The controls of the library say it already;
an item made into a control says it with `accessibleRole` and, when no text inside it says it, `accessibleName`:

```ikui
import ui;

export component Player : ui::Window {
    width: 200;
    height: 100;

    ui::MouseArea {
        id: play;
        width: 48;
        height: 48;
        focusPolicy: ui::FocusPolicy::Strong;
        accessibleRole: ui::Role::Button;
        accessibleName: "Play";

        ui::Icon { anchors.centerIn: parent; width: 24; height: 24; source: "play"; }
    }
}
```

The theme follows what the user asks of the system: more contrast, larger texts, less motion (`ui::appearance()`). The
**accessibility tree** of a window, what a screen reader is told, is the first view of `ikizama-gui drive`; the checks of the
layout find a control without a name, a text too light to read, Tab against the order of reading. Everything is in
[accessibility.md](accessibility.md).

## Items of your own

A class of the program can extend an item, and becomes a component: its constructor calls `super.init(...)` with the
properties of the base, then adds its children.

```ikizama
import ui;

class Badge : ui::Rectangle {
    var count : int = 0;
    var label : ui::Text;

    fun init(count : int, color : ui::Color) {
        this.label = ui::Text($"{count}", color: ui::color("white"), fontWeight: 700);
        super.init(color: color, width: 40, height: 24, radius: 12);
        this.count = count;
        this.label.anchors.centerInParent();
        this.add(this.label);
    }

    fun bump() {
        this.count += 1;
        this.label.text = $"{this.count}";
    }
}

const window = ui::Window(title: "Badges", width: 240, height: 100);
const mail = Badge(3, ui::color("#dc2626"));
const chat = Badge(12, ui::color("#2563eb"));
const row = ui::Row(spacing: 12, children: [mail, chat]);
row.anchors.centerInParent();
window.content.add(row);
ui::every(1000, fun () { mail.bump(); });
```

The instance is the item: `row.children[0] === mail`, `mail is Badge`, and `mail.parent` is the row.

An application written in C++ gives its own items to its interface, drawn in C++ or with SDL_GPU, and its models to the
views: [embedding.md](embedding.md).

## Errors and debugging

- A **compile error** stops the application before it opens a window, with the diagnostics of the compiler (exit code
  1). A **runtime error of the top level** ends it (exit code 2).
- A **runtime error in a handler, a timer or a binding** is printed with its stack trace and the application goes on: a
  broken button does not close the window, a property whose binding failed keeps its value. The errors of the library
  itself (`U0001`, a binding loop) are in [errors.md](errors.md).
- In VS Code, **Debug File** (F5) on a file that imports `ui` debugs it in `ikizama-gui --dap`: breakpoints stop in the
  top level and in the handlers alike (a click on a button stops at the line of its handler), with the variables, the
  steps and the evaluations of the debugger of the language.
- **`ikizama-gui --watch app.ikui`** applies every change of the files to the windows open while you write: a new value
  at once, a new body of a function in place, anything else by running the program again in the same windows with what
  the user did (the values typed and chosen, the scrolling, the focus). A compile error is shown over the windows until
  it is fixed ([tools.md](tools.md#hot-reload---watch)).
- **`ikizama-gui --profile app.cpuprofile app.ikui`** says why a window is not smooth: the frames that took longer than the
  screen gives them, and for each the handlers, the bindings and the elements that took the time, with their line. In VS Code
  **Ikizama: Profile File** draws them while you use the application ([tools.md](tools.md#the-profile-of-an-application)).
- **`ikizama-gui --preview card.ikui`** shows one component of a file, any of them (`--component Card`), and follows its
  changes the same way; in VS Code **Ikizama: Preview Component** opens it next to the editor and it follows the text as
  you type, the cursor framing its object in the window and Alt+click on an item going to its line. A component marked
  `#[ui::preview("Long titles")]` is an example of the others, with the values of its tree; `--design` runs nothing of
  the logic, a click selects ([tools.md](tools.md#the-preview---preview)): so the visual editor shows the
  component (below).

## The visual editor

In VS Code, **Ikizama: Open in the Visual Editor** (the button of the editor title of a `.ikui` file, or its menu in the
Explorer) edits the components of a file through the views of **Ikizama Designer**, in the activity bar, while the preview
in design mode shows the component in its window. The file stays the only source: every action of the editor is a small
change of its text, as you would write it, laid out by the formatter, with its comments; **Undo** takes it back, a change
written by hand is seen at once, and you can do both at the same time.

- **Structure** shows the objects of the file as a tree; the selection is the same in the tree, at the cursor of the text
  and in the preview (a click there selects an object, Esc the one around it). Its menu: cut, copy, paste (as `.ikui`
  text, into the object or after it), duplicate, wrap in a `ui::Column` or any other class, unwrap, give an `id`, delete;
  an object is dragged onto another to go into it. Delete, Ctrl+D, Ctrl+C, Ctrl+X, Ctrl+V, Ctrl+Z and F2 work there.
- **Palette** lists the classes that can be objects: those of `ui`, the components of the file and of what it imports,
  and those of the libraries it could import (`controls`), by category. One is inserted into the object selected (or
  after it, when the object takes no children) with its **+** button, or dragged onto an object of the Structure. The
  `import` it needs is written with it.
- **Properties** shows those of the object selected, by group, with an editor for each kind: a number with its range, a
  checkbox, a text, the values of an enum, a color with its picker and the colors of the theme of the controls
  (`controls::theme.accent`), a file. A value that is an expression is shown as code, with a button to it in the text.
  The handlers are listed: **Add** writes `onClicked { }` with the cursor in it.
- The title of the Structure has **Undo**, **Redo**, the appearance of the preview (light, dark, density, contrast) and
  the size of its window (a phone, a laptop, any).

What the editor can write and how is in [designer.md](designer.md).

## Without looking at it

An application runs without a window of the system, in virtual time (60 frames a second, the same on every run), for
the tests and for whoever checks it from a terminal:

```
ikizama-gui --headless --frames 30 --dump-tree app.iki        # the textual tree of each window at the end
ikizama-gui --headless --frames 30 --screenshot app.png app.iki
```

The tree has one line per item, with its type, name, text, rectangle in the window and states (`hovered`, `focused`,
`pressed`, `elided`, ...); its format is in [testing.md](testing.md). `ikizama-gui drive` shows first the accessibility tree,
one line per control, text and group ([accessibility.md](accessibility.md)). Giving items a `name` (`ui::Text("0", name:
"count")`) makes them easy to find there.

## Tests

The tests of an application are `#[test]` functions that use it as a person does: `ui::test` finds the items, clicks,
types, lets the time pass. `ikizama-gui test app.iki` runs them, without a window and in virtual time.

```ikizama
import ui;

const window = ui::Window(title: "Greeting", width: 300, height: 120);
const message = ui::Text("", name: "message");
const button = ui::MouseArea(name: "greet", width: 80, height: 30, children: [ui::Text("Greet")]);
button.onClicked(fun (_event) {
    message.text = "One moment...";
    ui::after(500, fun () { message.text = "Hello!"; });
});
window.content.add(ui::Column(children: [button, message]));

#[test]
fun greets() {
    ui::test::click("#greet");
    assert(ui::test::text("#message") == "One moment...");
    ui::test::waitFor("\"Hello!\"");
}

#[test]
fun look() {
    ui::test::snapshotTree("look", "#greet");
}
```

An item is named by a selector: a name (`#greet`), a text (`"Hello!"`), a class and a text (`Button "Save"`), where it is
(`#card >> "Open"`). A test that fails tells which items are there and leaves the tree and a screenshot of the window.
Everything is in [testing.md](testing.md).

## Examples

[examples/](../examples/) has applications written as components. Run them with `ikizama-gui gui/examples/<name>.ikui`;
each has its tests in `gui/tests/apps/` (with the same name) and a session of `ikizama-gui drive` that goes through it
in `gui/tests/e2e/`.

**The showcase**, `kakeibo/kakeibo.ikui`: the ledger of a household, with charts, a search language, a table of 100,000
entries, undo, drag and drop, files, budgets and settings. Its core is plain Ikizama, also used by a report on the
terminal; [its README](../examples/kakeibo/README.md) says what each file shows.

**Four applications** (U29), the measure of what the library can do:

- `counter.ikui`: the least, a button of its own used three times (`counter.iki` is the same counter written in code).
- `todo.ikui`: the things to do: a model of tasks with a filter, checked, renamed and removed, kept in a file of the
  [folder of the application](desktop.md#the-folder-of-the-application); its window opens where it was.
- `converter.ikui`: two fields that follow each other through a conversion of units, a text that is not a number told
  under its field, the units chosen in combo boxes.
- `editor/editor.ikui`: an editor of text: open and save with the dialogs of the system (the files chosen are the
  program's to read and write, [windows.md](windows.md#the-dialogs-of-the-system)), a file dropped on it, the menus and
  their shortcuts, undo, a search that marks what it finds and replaces it, the colors of the syntax of Ikizama
  (`editor/syntax.iki`, [textedit.md](textedit.md#styles)), what is not saved asked for before it is lost.

**The others**: `gallery.ikui` (every control, a page for each family, with the scheme, the accent, the density, the
contrast and the direction to change; pages for drag and drop and for the desktop), `stopwatch.ikui` (timers, the
keyboard, a list of laps that scrolls), `palette.ikui` (a grid of colors made by a repeater, keyboard navigation),
`theme.ikui` (the theme of the controls in every appearance), `library.ikui` (a list with sections, a grid and a table over
5,000 books found while one types), `project.ikui` (the tree of the files of a project, in a list and in a table),
`coffee.ikui` (a form made of the controls), `dragdrop.ikui` (rows dragged between lists, files dropped, the clipboard),
`reminder.ikui` (a tray icon, a notification, the badge and the progress in the taskbar), `motion.ikui` (animations),
`states.ikui` (states and transitions). `embedding/` is an application in C++ whose interface is a `.ikui` file
([embedding.md](embedding.md)).
