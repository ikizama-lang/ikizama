# The controls and their theme

The library `controls` (U20 of the plan, [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)): the widgets of an application,
written in Ikizama as components on top of the module `ui`, and the theme they follow. Its sources are in
[gui/lib/](../lib/): buttons, choices, values, fields, containers, texts ([The controls](#the-controls), U21), `Window`, and
`Control`, the base of those of an application.

```ikui
import ui;
import controls;

use controls::Button;
use controls::Label;
use controls::theme;

export component Greeting : controls::Window {
    property greeted : int = 0;

    title: "Greeting";
    width: 320.0;
    height: 140.0;

    ui::Column {
        anchors.centerIn: parent;
        spacing: theme.spacing;

        Label { text: if (greeted == 0) "Nobody yet" else $"Greeted {greeted} times"; }
        ui::Row {
            spacing: theme.spacing;
            Button { text: "Greet"; primary: true; onClicked { greeted += 1; } }
            Button { text: "Forget"; enabled: greeted > 0; onClicked { greeted = 0; } }
        }
    }
}
```

`import controls;` needs no option: the library is inside `ikizama-gui`. The other tools (`ikizamac`, the language
server) find its file, `controls.ikl`, in `lib/ikizama` of the installation; elsewhere `ikizama-gui --write-libraries
<dir>` writes it for their `--lib-path` (the extension of VS Code does it by itself). A `controls.ikl` next to the
program or in a `--lib-path` comes before the one inside `ikizama-gui`.

## How the application looks

`ui::appearance()` is what the user and the system ask, one object for the whole application:

| | |
|---|---|
| `scheme` | `ui::ColorScheme::System` (the default), `Light` or `Dark` |
| `dark` | whether the application is dark: its scheme, or the one of the system, also when the system changes it while the application runs (read-only) |
| `accent` | the accent color chosen, `none` for the one of the theme |
| `density` | `ui::Density::Compact`, `Normal` or `Touch` |
| `highContrast` | stronger borders and texts: U28, as the system asks (its setting of more contrast) until it is written |
| `textScale` | U28: how much larger the texts are, the one of the system (its setting of larger texts) until it is written; 0 goes back to it |
| `motion`, `reducedMotion` | U15: the animations ([animations.md](animations.md)) |

The theme follows it, and with it every control: writing one of these properties changes the whole application at once.
Nothing is made again, the items keep their state. The page of settings of an application writes them; what the user
chose is for the application to save.

From outside, without changing the program: `ikizama-gui --appearance "dark compact #e11d48" app.ikui` starts it so, the
command `appearance dark` of `ikizama-gui drive` changes it while it runs ([testing.md](testing.md)). The tests start
from a light system, the normal density and no accent chosen, on every machine.

## The theme

`controls::theme` is the theme in use. A control, and a component of an application, reads its values by what they are
for, never a color of its own: `color: theme.surface;`.

**Colors**

| | |
|---|---|
| `background` | behind everything, the window |
| `surface`, `raised` | what lies on it (a card, a list), what floats over the rest (a menu, a dialog) |
| `control`, `controlHover`, `controlPressed` | the fill of a control, under the mouse, while it is held |
| `border`, `borderStrong` | a line between two parts; the edge that tells where a control is (a contrast of 3) |
| `text`, `textMuted`, `textDisabled` | the texts: the main one, what matters less, what cannot be used |
| `accent`, `accentHover`, `accentPressed`, `textOnAccent` | the main button, what is on, and the text on them |
| `accentText` | the accent as a text (a link) |
| `selection` | the background of what is selected among the others |
| `error`, `warning`, `success` | the state of a value, a message |
| `focus`, `shadow` | the ring of the focus of the keyboard, the shadow of what floats |

Every text has a contrast of at least 4.5 with the background and the surfaces, whatever the accent: `textOnAccent`
is the darker or the lighter one, `accentText` goes toward the text as far as it needs. An application can do the same
with its colors: `controls::textOn(color)`, `controls::readableOn(color, background, text)`, and the methods
`mix()` and `contrast()` of `ui::Color`.

**Texts**: `fontFamily`, the sizes `captionSize`, `fontSize`, `subtitleSize`, `titleSize`, `headingSize`, the weights
`fontWeight`, `labelWeight`, `titleWeight`. A `controls::Label` picks them with its `style`:
`Label { text: "Settings"; style: controls::TextStyle::Title; }` (U28: the styles of the titles are headings for a
screen reader). U28: `textScale`, the one of the appearance, multiplies the sizes of the texts, `controlHeight` and
`indicatorSize`: the controls grow with their texts. The texts are readable on what they are drawn on: `accentText` on
the background and on the surfaces, `textMuted` also on the selection (4.5:1, [accessibility.md](accessibility.md)).

**Sizes**, which follow the density: `spacingSmall`, `spacing`, `spacingLarge`, `pagePadding`, `controlHeight`,
`controlPadding`, `indicatorSize`. **Shape**: `radiusSmall`, `radius`, `radiusLarge`, `borderWidth`, `focusWidth`,
`focusGap`. **Motion** (U15, [animations.md](animations.md)): `durationShort`, `duration`, `durationLong`
(milliseconds), `curve`: the hover and the press of the buttons and of the boxes fade in `durationShort`, the knob of a
`Switch` slides in `duration`, all along `curve`.

### A theme of your own

A theme is a component that extends `controls::Theme` and gives the values it changes. The others follow them: with
another `accent`, its hover and the text on it are computed from it.

```ikui
import ui;
import controls;

component Paper : controls::Theme {
    background: ui::color(if (this.dark) "#1d1a16" else "#f7f1e3");
    surface: ui::color(if (this.dark) "#28241e" else "#fffaf0");
    accent: ui::color("#a8480f");
    radius: 2.0;
}

export component Main : controls::Window {
    width: 300.0;
    height: 120.0;

    controls::Button {
        anchors.centerIn: parent;
        text: "Paper";
        onClicked { controls::theme.source = Paper(); }
    }
    onCompleted { controls::theme.source = Paper(); }
}
```

`theme` is always the same object, which copies the values of its `source`: the controls read `theme`, so a new source
reaches them all as a change of the values. A theme reads `this.dark`, `this.highContrast` and `this.density` to follow
the appearance, and one that gives its own `accent` ignores the one chosen by the user, unless it reads
`ui::appearance().accent`.

The values of a theme have their group, and their range, for the panels of the tools (`#[ui::metadata("Colors")]`, in
the catalog written by `ikizama-dev components`): a tool proposes the colors and the sizes of the theme by name.

## The controls

Every control follows the theme, has its states (disabled, held, under the pointer), is used with the mouse and with the
keyboard, shows the ring of the focus when the keyboard gives it, and goes right to left with `layoutDirection`. The
gallery shows them all, with the appearance to change next to them: `ikizama-gui gui/examples/gallery.ikui`. A form made
of them, with its tests, is `gui/examples/coffee.ikui`.

### The values that the user changes

What the user chose is a property of the control (`checked`, `value`, `currentIndex`), and a signal says that the user
changed it (`onToggled`, `onMoved`, ...): a change made by the program does not call it. A page that keeps the value
itself binds the property and writes its own in the handler:

```ikui
import ui;
import controls;

use controls::CheckBox;
use controls::Label;
use controls::Slider;

export component Main : controls::Window {
    property wrap : bool = true;
    property zoom : real = 1.0;

    width: 320.0;
    height: 200.0;

    ui::Column {
        anchors.centerIn: parent;
        spacing: controls::theme.spacing;

        CheckBox { id: box; text: "Wrap the lines"; checked: wrap; onToggled(on) { wrap = on; } }
        Slider { id: slider; minimum: 0.5; maximum: 2.0; step: 0.25; value: zoom; onMoved(v) { zoom = v; } }
        Label { id: summary; text: $"{if (wrap) "Wrapped" else "Not wrapped"}, {zoom:.2}x"; }
        controls::Button { text: "Reset"; onClicked { wrap = true; zoom = 1.0; } }
    }
}

#[test]
fun followsBoth() {
    ui::test::click("#box");
    ui::test::focus("#slider");
    ui::test::pressKey("Right");
    assert(ui::test::text("#summary") == "Not wrapped, 1.25x");
    // The bindings are still there after what the user did: the controls follow the page.
    ui::test::click("Button \"Reset\"");
    assert(ui::test::has("#box", "checked") && ui::test::has("#slider", "value=1"));
}
```

The click does not break the binding `checked: wrap`, as any other write would: these properties are declared `#[input]`
([ikui.md](ikui.md#the-values-that-the-user-changes)). A control used on its own needs no binding: `CheckBox { id: box; }`,
then `box.checked`.

### Buttons

![The buttons](../tests/apps/controls.snapshots/buttons_light.png)

| | |
|---|---|
| `Button` | `text`, `onClicked`. `icon`: an icon before the text, a built-in one by name (`"save"`) or an SVG ([images.md](images.md#icons)); with `text: ""` the icon alone. `primary`: the main action of the page, at most one. `flat`: without a fill, for the less important ones. `highlighted`: drawn as held down. `padding` |
| `ToolButton` | a flat button as small as its text, for a `ToolBar`. `checkable`: each click turns `checked` on and off, `onToggled(checked)` |

Keys: Space and Return click.

### Choices

![The choices](../tests/apps/controls.snapshots/choices_light.png)

| | |
|---|---|
| `CheckBox` | on or off: `text`, `checked`, `onToggled(checked)`. `partial`: neither, it stands for several choices; a click makes it on |
| `RadioButton` | one of several: `text`, `checked`, `onToggled(checked)`, also called (with false) for the one that the choice leaves. The others are those in the same parent, or all the ones inside its `group`: `RadioButton { group: page; }`. `choose()` from the program |
| `Switch` | on or off at once, for a setting: `text`, `checked`, `onToggled(checked)` |
| `ComboBox` | one of several texts, in a list that drops down: `options`, `current` (-1: none), `placeholder`, `onActivated(index)`; `editable` lets the user write another: `text`, `onEdited(text)`; see [below](#dialogs-and-popups) |

Keys: Space turns them on and off. In a group of radio buttons Tab enters at the one chosen, and the arrows choose the
next and the previous one.

```ikui
import ui;
import controls;

enum Side { Left, Center, Right }

component Position : controls::GroupBox {
    property side : Side = Side::Center;

    title: "Position";
    for (s in [Side::Left, Side::Center, Side::Right]) controls::RadioButton {
        text: s.name();
        checked: side == s;
        onToggled(on) { if (on) { side = s; } }
    }
}

export component Main : controls::Window {
    width: 240.0;
    height: 220.0;

    Position { id: position; anchors.centerIn: parent; }
}
```

### Values

![The values](../tests/apps/controls.snapshots/values_light.png)

| | |
|---|---|
| `Slider` | a number between `minimum` and `maximum` (0 and 1): `value`, `onMoved(value)`. `step`: the values it takes, 0 for any. `orientation` |
| `RangeSlider` | two numbers, the ends of a range: `first`, `second`, `onMoved(first, second)`; `minimum`, `maximum`, `step` |
| `SpinBox` | a whole number, typed or by steps: `minimum`, `maximum` (0 and 100), `value`, `step`, `onModified(value)`. `wrap`: after the last comes the first. `prefix` and `suffix` around the number |
| `ProgressBar` | how much is done: `minimum`, `maximum`, `value`. `indeterminate`: nobody knows (a part runs along it, moved by a native animation while it is seen) |
| `BusyIndicator` | something goes on: `running` (its ring turns on the render thread: it goes on while the program is busy) |

Keys: the arrows change the value by a step, PageUp and PageDown by ten, Home and End go to the bounds. The number typed in
a spin box becomes its value with Return, with a step or when the focus leaves it: inside the bounds, and what is not a
number goes away. The buttons of a
spin box go on by themselves while they are held, and the wheel changes it while it has the focus. What moves by itself
stops while it is not shown.

### Fields

![The fields](../tests/apps/controls.snapshots/fields_light.png)

| | |
|---|---|
| `TextField` | a text on one line: `text`, `onEdited(text)`, `onAccepted` (Return). `placeholder`, `readOnly`, `password`, `maximumLength`, `mask`, `purpose`, `validator`. `clearButton`: a button that empties it while it has a text; `revealButton`: a password with a button that shows it |
| `TextArea` | a text on more lines, with its bars: `text`, `onEdited(text)`. `placeholder`, `readOnly`, `maximumLength`; `rows`: how high it is by itself; `wrap: false` and `tabInserts`: for code, `fontFamily` and `fontSize`, and `syntax` for its colors ([textedit.md](textedit.md#styles)) |
| `SelectableLabel` | a label whose text can be selected and copied |

`editor()` gives the `ui::TextEdit` of a field: its cursor, its selection, its history (`field.editor().undo()`). The keys, the
masks, the input methods are in [textedit.md](textedit.md).

A **validator** tells what is wrong with a text, none when nothing is. `valid` and `problem` follow the text as it is
written; `error`, which turns the edge red and is for the page to show, waits until the user leaves the field or
presses Return: a text just begun is not an error. From then on it follows the corrections, and once the text is right, or
empty, it waits again. `check()` shows it at once, for the button that sends the form:

```ikui
import ui;
import controls;

use controls::Label;
use controls::TextField;
use controls::theme;

fun addressProblem(address : string) : string? {
    return if (address.contains("@")) none else "An address has an @";
}

export component SignUp : controls::Window {
    property address : string = "";
    property day : string = "";
    property sent : bool = false;

    width: 320.0;
    height: 240.0;

    ui::ColumnLayout {
        anchors.fill: parent;
        anchors.margins: theme.pagePadding;
        spacing: theme.spacing;

        TextField {
            id: email;
            layout.fillWidth: true;
            placeholder: "Email";
            validator: addressProblem;
            onEdited(t) { address = t; }
        }
        Label { id: wrong; text: email.error; color: theme.error; style: controls::TextStyle::Caption; }
        TextField {
            id: birthday;
            placeholder: "Birthday, dd/mm/yyyy";
            mask: "##/##/####";
            onEdited(t) { day = t; }
        }
        controls::Button {
            id: send;
            text: "Sign up";
            primary: true;
            onClicked { sent = email.check() && birthday.check(); }
        }
        ui::Item { layout.fillHeight: true; }
    }
}

#[test]
fun signsUp() {
    ui::test::click("#send");
    assert(ui::test::text("#wrong") == "An address has an @");
    ui::test::click("#email");
    ui::test::typeText("ada@example.org");
    ui::test::pressKey("Tab");
    ui::test::typeText("10121815");
    assert(ui::test::text("#birthday") == "10/12/1815" && ui::test::text("#wrong") == "");
    ui::test::click("#send");
    assert(ui::test::has("#email", "enabled") && !ui::test::has("#email", "invalid"));
}
```

### Containers

![The containers](../tests/apps/controls.snapshots/containers_light.png)

The objects written inside a container go into its `content`.

| | |
|---|---|
| `Pane` | a surface with its content in a column: `padding`, `spacing` (and those of a rectangle) |
| `Frame` | a pane with an edge |
| `GroupBox` | a frame with a `title` |
| `ScrollView` | a content larger than the view, in a column, with its bars: `padding`, `spacing`; `horizontal` scrolls sideways too. The wheel, the bars, a drag, the arrows, PageUp, PageDown, Home and End move it; an item that takes the focus from the keyboard is brought into view |
| `SplitView` | panes whose borders the user drags, or moves with the arrows: `orientation`, `minimumPane`. A pane starts with its `layout.preferredWidth`, never gets smaller than its `layout.minimumWidth`, and the last one takes the rest |
| `ToolBar` | the actions of a window in a row: `spacing` |
| `TabBar` | the names of the pages: `tabs`, `currentIndex`, `onActivated(index)`. The arrows, Home and End choose one. Tabs that need more room than the bar has scroll |
| `Separator` | a line between two parts: `orientation` |

A `TabBar` with a `ui::StackLayout`, which shows one of its children at a time:

```ikui
import ui;
import controls;

use controls::Label;

export component Main : controls::Window {
    width: 360.0;
    height: 200.0;

    ui::ColumnLayout {
        anchors.fill: parent;
        anchors.margins: controls::theme.pagePadding;

        controls::TabBar { id: pages; tabs: ["General", "About"]; }
        ui::StackLayout {
            currentIndex: pages.currentIndex;
            controls::ScrollView {
                for (i in range(1, 21)) Label { text: $"Setting {i}"; }
            }
            Label { text: "Made with Ikizama"; }
        }
    }
}

#[test]
fun pages() {
    ui::test::click("Tab \"About\"");
    assert(ui::test::exists("\"Made with Ikizama\""));
    ui::test::pressKey("Left");
    assert(ui::test::has("\"Setting 1\"", "visible"));
}
```

When its tabs need more room than it has (a narrow window, the `Touch` density), the bar scrolls them: the wheel (turned
sideways), the trackpad, a drag, and the arrows over its edges, which show only on the side where tabs are hidden and scroll
a page of them. An arrow covers the tabs under it with the `background` of the bar (the background of the theme: give the
color of what the bar is on) and fades into them; the tab cut there stays as a hint. The chosen tab is always brought into view (a click on a tab cut by
the edge, the keys, the focus that Tab brings to the bar); the arrows are not in the chain of Tab, and their click gives the
focus to the bar. Right to left the tabs start at the right, and the arrows and the wheel follow. With
`ui::appearance().reducedMotion` the scrolls go there at once. In the tests, the tabs out of view are `offscreen` and
a click on one brings it into view first, as a user would ([testing.md](testing.md)).

![A bar whose tabs scroll](../tests/apps/tabs.snapshots/scrolled_light.png)

### Lists

![The lists](../tests/apps/controls.snapshots/lists_light.png)

| | |
|---|---|
| `ListView` | the rows of a `for`, of a list or of a model of any length: only those in sight are made. `selectionMode`, `currentIndex`, `section`, `onActivated(index)` |
| `GridView` | the same in cells of one size: `cellWidth`, `cellHeight`, `fillWidth` |
| `TableView` | rows of cells in columns (`ui::TableColumn { title: "Name"; stretch: 1.0; sortable: true; }`) under a header that sorts them (`onSorted(column, descending)`) and changes their widths |
| `TreeView` | the rows of a `ui::TreeModel`, indented, with an arrow that opens them; a `TableView` over one has the arrows in its first column |
| `ListItem` | what a row usually shows: `text`, a smaller `detail` under it, an `icon`; the objects written in it go at the end of the row |
| `SectionTitle` | the title of a section, as the views make it: `text` |

They are the views of the module `ui` in the colors of the theme, with a scroll bar: everything about the models, the rows
and the selection is in [lists.md](lists.md).

### Texts

![The texts](../tests/apps/controls.snapshots/texts_light.png)

`Label` is a `ui::Text` in the colors and the sizes of the theme: `text`, `style` (`TextStyle::Body`, `Caption`,
`Subtitle`, `Title`, `Heading`).

The same pages in the dark scheme are next to these images ([tests/apps/controls.snapshots/](../tests/apps/controls.snapshots/)):
they are the references of the tests of the controls.


### Dialogs and popups

![A dialog](../tests/apps/windows.snapshots/dialog_light.png)

| | |
|---|---|
| `Dialog` | a panel in the middle of the window, which waits for it: `title`, `buttons`, `open()`, `onAccepted`, `onRejected`, `onAnswered(button)`. What is written in it goes between the title and the buttons. `acceptable` false: its main button cannot be pressed |
| `MessageBox` | a dialog that says something: `text`, `level` (`ui::MessageLevel`: its icon) |
| `Drawer` | a panel that slides in from an `edge` of the window (`DrawerEdge::Start`, `End`, `Top`, `Bottom`), `size` wide |
| `ComboBox` | a list that drops down (it is among the [choices](#choices)) |
| `ToolTip` | a text about the item it is written in, after the pointer stays on it: `text`. The buttons have `toolTip` for it |

The buttons of a dialog are `DialogButton`s, in their order; the last that accepts (`Ok`, `Yes`, `Save`, `Retry`) is the main
one, which Return presses. `Cancel`, `No` and `Close` reject, as Escape does; `Discard` ("Don't save") is only answered.
`captions` gives them other texts, for another language: `captions: (button) => if (button == DialogButton::Ok) "Va bene" else "Annulla";`.

Keys of a `ComboBox`: closed, the arrows, Home, End and the first letter of an option change it at once; Space, Return,
Alt+Down and F4 open the list, where the same keys move the row, Return and Space choose it, Escape leaves it as it was. An
editable one opens it with Alt+Down, F4 or its arrow, on the option that starts with what is written.

![A combo box](../tests/apps/windows.snapshots/combobox_light.png)

They are made of `ui::Popup` and `ui::Overlay`: how a popup finds its place, also out of the window, and how to make one of your
own is in [windows.md](windows.md).

### Menus

![A menu opened with the keys: the mnemonics are underlined](../tests/apps/menus.snapshots/mnemonics_light.png)

| | |
|---|---|
| `MenuBar` | the menus of a window, at its top: the `Menu`s written in it, each with its `title` (`"&File"`). On macOS they are in the bar of the system and this one is not shown |
| `Menu` | a popup of `MenuItem`s and `MenuSeparator`s: in a `MenuBar`, in a `MenuItem` (its submenu), or in an item, opened with `openAt(x, y)` from `onContextMenu` |
| `MenuItem` | `action`: what it runs, whose text, icon, shortcut and state it shows; or `text` (`"&Save"`), `shortcut` (shown), `checkable`, `checked` and `onTriggered` of its own |
| `MenuSeparator` | a line between the groups of items |

A `Button` and a `ToolButton` take an `action` too: its text (`text: ""` for the icon alone, whose tooltip is then the text and
the shortcut of the action), its icon, whether it can be pressed and, for a `ToolButton`, its state. The fields of text have a
menu of their own (the right button, the key Menu). Keys, mnemonics and the bar of macOS: [menus.md](menus.md).

## Writing a control

A control is a component. The rules that keep the controls alike, also for those of an application:

1. **Base.** What is used with a click extends `controls::Control`: a `ui::MouseArea` that follows the mouse, is in the
   chain of Tab, is clicked by Space and Return, and shows the ring of the focus when the keyboard gives it. What only
   shows something extends an item (`Label` is a `ui::Text`).
2. **States**, all read from the item itself, in this order: `this.disabled` (also when an item around it is not
   `enabled`), `this.pressed`, `this.containsMouse`, the focus (`this.visibleFocus`: done by `Control`; elsewhere a
   `FocusRing` shows it). A state of its own is a property (`checked`), and can be written by the program as by the user:
   the one that the user changes is declared `#[input]`. The textual tree and the selectors see it when the control says
   it: `accessibleState: if (checked) "checked" else "";`, `accessibleValue: $"{value}";`.
   U28: what it is for a screen reader too: its `accessibleRole` (`Control` is a `Button`), a name (the texts inside it,
   else `accessibleName`), its states and value; the rules are in [accessibility.md](accessibility.md#writing-a-control).
3. **Size.** A control gives its `implicitWidth` and its `implicitHeight` (from its content and `theme.controlPadding`,
   `theme.controlHeight`), never its `width`: who uses it, or its layout, may give another one, and its content follows
   `this.width`. `Control` gives the `layout.minimumHeight` too: a layout without room does not flatten it.
4. **Values from the theme**, by their meaning. In high contrast a fill may not be seen: there is a border
   (`theme.highContrast`).
5. **Signals** for what the user did (`onClicked`, `toggled`), not for what the program writes; the changes of a property
   already have `on<Property>Changed`.
6. **Direction.** Its content is placed by layouts and anchors, so that it mirrors right to left; a position computed by
   hand looks at `this.mirrored`, and so do the arrows of the keyboard.
7. **Defaults that show something**: a control just made has a text, a size. The properties are documented by the comment
   before them and have their group (`#[ui::metadata("Text")]`), the component its place in the palette of the visual
   editor (`#[ui::palette("Choices", icon = "switch")]`).
8. **Content.** A component that holds what others write in it says where: `#[container(content)]`
   ([ikui.md](ikui.md#containers)).
9. **Motion.** With the animations of U15 ([animations.md](animations.md)), not with timers: `behavior color:
   ui::Ease(theme.durationShort, theme.curve);` for a change of state, an animation with `running: ... && this.shown` for
   what moves by itself (it waits while its item is in no window, and goes with it). What only turns or fades (the opacity
   and the transform of an item that nothing reads) runs on the render thread.
10. **Tests**: mouse and keyboard, in an application ([testing.md](testing.md)); `ui::test::checkLayout()` finds nothing;
   the images light and dark.

```ikui
import ui;
import controls;

use controls::theme;

// On or off, with its text: a control written by an application.
component Toggle : controls::Control {
    #[ui::metadata("Text")]
    property text : string = "Option";
    #[input]
    #[ui::metadata("State")]
    property checked : bool = false;
    signal toggled(checked : bool);

    implicitWidth: track.width + theme.spacing + caption.implicitWidth;
    radius: theme.radiusSmall;
    onClicked { checked = !checked; toggled(checked); }

    ui::Rectangle {
        id: track;
        anchors.left: parent.left;
        anchors.verticalCenter: parent.verticalCenter;
        width: 1.8 * theme.indicatorSize;
        height: theme.indicatorSize;
        radius: self.height / 2.0;
        color: if (this.disabled) theme.control else if (checked) theme.accent else theme.controlPressed;
        borderWidth: if (theme.highContrast) theme.borderWidth else 0.0;
        borderColor: theme.borderStrong;

        ui::Rectangle {
            width: parent.height - 6.0;
            height: self.width;
            radius: self.width / 2.0;
            x: if (checked != this.mirrored) parent.width - self.width - 3.0 else 3.0;
            y: 3.0;
            color: if (checked) theme.textOnAccent else theme.surface;
        }
    }
    controls::Label {
        id: caption;
        anchors.left: track.right;
        anchors.leftMargin: theme.spacing;
        anchors.verticalCenter: parent.verticalCenter;
        text: text;
    }
}

export component Main : controls::Window {
    width: 260.0;
    height: 120.0;

    Toggle {
        anchors.centerIn: parent;
        text: "Dark";
        onToggled(on) { ui::appearance().scheme = if (on) ui::ColorScheme::Dark else ui::ColorScheme::Light; }
    }
}

#[test]
fun toggles() {
    ui::test::click("Toggle");
    assert(theme.dark);
    ui::test::pressKey("Space");
    assert(!theme.dark);
    ui::test::checkLayout();
}
```

## The library in the build

`gui/lib/CMakeLists.txt` lists the files of the library, the theme first: they are one module
([ikizama/docs/libraries.md](../../ikizama/docs/libraries.md), "Several files"), so a control sees the others without
imports, and a name that is not exported stays inside the library. The build compiles them with the declarations of the
module `ui` into `controls.ikl` (warnings are errors), installs it, and embeds it in the target `ikizama::gui`: a change
of a control needs only the build. A new control is a new file in that list.

Costs, measured on the user's machine (Release, GCC, `ControlsLibraryTests.Benchmark`): headless, an
application with an empty `controls::Window` starts in about 3 ms, one with 1000 buttons in 67 ms; their change to dark
takes 17 ms.
