# Accessibility

An application of Ikizama can be used by a person who does not see it, with a screen reader (Narrator on Windows,
VoiceOver on macOS, Orca on Linux), and by one who does not use a mouse, with the keyboard alone (DU10). The controls of
the library already do what this page asks; it is written for whoever makes a control or a part of a page out of items.

Each item says what it is to a person who does not see it: a **role** (button, check box, list), a **name** ("Save"), a
**description**, a **value**, its **states** (checked, expanded, disabled) and the **actions** it takes. Those of the items
that are something make the **accessibility tree** of a window. It is one source for three readers:

- the screen readers, through [AccessKit](https://github.com/AccessKit/accesskit) (UI Automation on Windows,
  NSAccessibility on macOS, AT-SPI on Linux x64; on Linux ARM64 there is no AccessKit library yet, and a screen reader sees
  nothing of the windows);
- the textual tree of `ikizama-gui drive` and of the MCP server, the first view of whoever drives an application
  ([testing.md](testing.md#driving-an-application)), and `ui::test::accessibilityTree()` in the tests;
- the selectors: `button "Save"` finds what a screen reader calls a button named Save.

## The accessibility tree

```text
@1 window "Coffee" [0,0 460x640]
  @3 heading "Your coffee" [20,20 112x24.2]
  @6 textbox #edit "The name to call" [30.5,67.73 399x16.94]
  @8 group "Cup" [20,108.2 420x171.36]
    @12 radio "Small" [36,151.56 61.89x32]
    @17 radio "Medium" [113.89,151.56 79.31x32] checked
    @29 spinbutton #cupsBox "Cups" [202,191.56 96x32] value=1 range=1..8
    @45 slider #strengthSlider "Strength" [202,231.56 222x32] value=5 range=0..10
  @51 group "Extras" [20,295.56 420x171.36]
    @54 checkbox #milkBox "Milk (€0.40)" [36,338.92 106.98x32]
    @60 checkbox #oatBox "Oat, not cow (€0.30)" [52,378.92 162.99x32] disabled
  @71 separator [20,482.92 420x1]
  @75 heading #price "€2.40" [20,514.44 47.56x19.36]
  @80 button #orderButton "Order" [373.83,500.86 66.17x32]
```

One line per node, indented by its depth: its reference `@n` (the one of the item, as in the tree of the items), its
**role** in the words of ARIA, its `#name` (the `id`), its **name** in quotes, its rectangle in the window, its **states**,
then `value=...`, `range=0..10`, the place in a tree (`level=2`, `3/12` the third of twelve), the size of a list or a table
(`rows=8 columns=3`), the `shortcut=Ctrl+S` of an item of a menu, the `placeholder=` of an empty field and the
`description=`. With `--actions` (or `AccessibleTreeOptions::actions`) the actions of each node follow.

The tree has the items **that are something**: an item without a role (a rectangle, a layout, the ring of the focus), an
empty text and an image without a name are left out, and their children belong to the node around them. The children of a
button, a check box, a tab, a slider, an item of a menu, a text box are its parts: their texts are its name, not nodes of
their own (as in ARIA, "children presentational"). The hidden items are not in it; those scrolled away are, `offscreen`.

The **states**, as the tree writes them: `focused` (the node of the keyboard focus: a control made of items has it when an
item inside it has it; a bar of tabs gives it to the tab chosen, a list to its current row), `disabled`, `checked`,
`partial` (the third state of a check box), `pressed` (a button that stays down), `selected`, `expanded`, `collapsed`,
`haspopup`, `busy`, `invalid`, `required`, `readonly`, `modal`, `multiline`, `password`, `multiselectable`, `ascending`,
`descending`, `offscreen`; the other words of `accessibleState` (`state=open`) follow, for the tests.

## What the items say

| Item | Role | Name, value, states |
|---|---|---|
| `ui::Text` | `label` | its text; none when it is empty |
| `ui::TextEdit` | `textbox` | its text is the value (dots for a password), `multiline`, `readonly`, `password`, its placeholder; it takes `set-value` and `replace-selection` |
| `ui::Image`, `ui::Icon` | `image` | only with an `accessibleName`: else a decoration |
| `ui::ListView`, `ui::GridView` / their rows | `list` / `listitem` | the count of the rows; a row: `selected`, its place (`3/12`) |
| `ui::TreeView` / its rows | `tree` / `treeitem` | `level=`, `expanded` or `collapsed`, the place among its siblings |
| `ui::TableView` / its rows | `table` / `row` | the rows and the columns |
| `ui::MenuBar`, `ui::MenuBarItem`, `ui::Menu`, `ui::MenuItem`, `ui::MenuSeparator` | `menubar`, `menuitem`, `menu`, `menuitem` (`menuitemcheckbox` when checkable), `separator` | the text without the mark of the mnemonic, `checked`, `shortcut=`, the submenu (`haspopup`, `expanded`) |
| `ui::Overlay` / `ui::Popup` | `dialog` (`modal`) / `group` | told by the content shown while it is open |
| a window | `window` | its title |
| the others | none | unless the program gives one |

The controls ([controls.md](controls.md)): `Button` and `ToolButton` are `button` (`checked` when on), `CheckBox`
`checkbox`, `RadioButton` `radio`, `Switch` `switch`, `Slider` `slider` (and each thumb of a `RangeSlider`, in a `group`),
`SpinBox` `spinbutton`, `ProgressBar` and `BusyIndicator` `progressbar` (`busy`), `ComboBox` `combobox` (`expanded`,
`haspopup`), `TextField` and `TextArea` a `textbox`, `SelectableLabel` a `label`, `TabBar` `tablist` with its `tab`s
(`selected`), `GroupBox` a `group` named by its title, `ToolBar` `toolbar`, `Separator` `separator`, the border of a
`SplitView` `splitter`, the title of a column `columnheader` (`ascending`), a `Label` with the style of a title `heading`,
`Dialog` `dialog` named by its title, `MessageBox` `alertdialog` described by its text, `ToolTip` `tooltip`.

## Properties of the items

What the program says wins over what the item says of its kind:

| Property | |
|---|---|
| `accessibleRole : ui::Role` | what it is (`ui::Role::Button`); `Automatic` the role of its kind, `None` nothing (what is inside it belongs to the item around it) |
| `accessibleName : string` | what a screen reader calls it; empty: for a role that takes it from its content (a button, a check box, a tab, an item of a list, a heading), the texts inside it |
| `accessibleDescription : string` | what it says after the name: what it does, more than the name says (the tooltip of a button with a text) |
| `accessibleState : string` | its states, words separated by spaces (`"checked"`, `"expanded"`, `"busy invalid"`) |
| `accessibleValue : string` | its value as a text (`"40"`, `"70%"`); a slider, a spin box, a progress bar take a number from its start |
| `accessibleMinimum`, `accessibleMaximum : real` | the range of the value, when the maximum is above the minimum; a value that ends with `%` is from 0 to 100 |

The roles of `ui::Role`: `Automatic`, `None`, `Window`, `Group`, `Pane`, `Button`, `CheckBox`, `RadioButton`, `Switch`,
`Slider`, `SpinButton`, `ProgressBar`, `ComboBox`, `TextInput`, `Label`, `Heading`, `Image`, `Link`, `List`, `ListItem`,
`Tree`, `TreeItem`, `Table`, `Row`, `Cell`, `ColumnHeader`, `TabList`, `Tab`, `TabPanel`, `Menu`, `MenuBar`, `MenuItem`,
`MenuItemCheckBox`, `MenuItemRadio`, `Separator`, `ToolBar`, `Dialog`, `AlertDialog`, `ToolTip`, `ScrollBar`, `Splitter`,
`Status`, `Alert`, `RadioGroup`. The tree writes them in lower case (`checkbox`, `menuitem`, `radio` for `RadioButton`,
`textbox` for `TextInput`, `spinbutton`, `progressbar`), as the selectors take them.

```ikizama
import ui;

const window = ui::Window(title: "Player", width: 240.0, height: 120.0);
// An icon alone: the program says what it is and what it does.
const play = ui::MouseArea(name: "play", width: 48.0, height: 48.0, focusPolicy: ui::FocusPolicy::Strong,
                           children: [ui::Icon(source: "play", width: 24.0, height: 24.0)]);
play.accessibleRole = ui::Role::Button;
play.accessibleName = "Play";
window.content.add(play);

#[test]
fun aScreenReaderIsToldAndActs() {
    assert(ui::test::accessibilityTree().contains("button #play \"Play\""));
    var played = false;
    play.onClicked(fun (_event) { played = true; });
    ui::test::act("button \"Play\"", "click");
    assert(played);
}
```

## Writing a control

1. **A role.** The item that takes the input says what the control is: `accessibleRole` on it (in the controls of the
   library, `Control` is a `Button` and each control gives its own). The items inside it that draw it say nothing: a
   rectangle and a ring have no role, a text inside a button is its name.
2. **A name**: from the texts inside it, else `accessibleName` (a button with an icon alone: its tooltip; a field: what it is
   for, given by the program that uses it: `TextField { accessibleName: "Email"; }`). A label next to a field does not name
   it: a screen reader that comes to the field says only "text box", so the program gives the field its name.
3. **Its states and its value** follow what it shows, as bindings: `accessibleState: if (checked) "checked" else "";`,
   `accessibleValue: $"{value}";` with `accessibleMinimum`/`accessibleMaximum`.
4. **The keyboard**: in the chain of Tab (`focusPolicy`, Strong for a control, Click for a choice of a group the arrows go
   through), Space and Return click a button, the arrows move a value or the choice (Up and Right increase it, Home and End
   go to the ends), Escape closes what opened. The order of Tab is the order of the items: write them as the page is read,
   or give `tabNext`.
5. **The focus is seen**: a `FocusRing { visible: this.visibleFocus; }` (only when the focus came from the keyboard).
6. **The colors of the theme**: the texts readable on what is under them (4.5:1, 3:1 for a large text: the theme makes its
   texts so, `readableOn(color, background, text)` makes one so), a border in high contrast (`theme.highContrast`), the
   sizes of the theme (they follow the scale of the texts).
7. **A test**: `ui::test::checkLayout()` finds a control without a name, a text too light, Tab against the order of
   reading; `ui::test::snapshotAccessibility()` keeps what a screen reader is told.

## The actions of a screen reader

A screen reader asks a node to do something; the window does it **as a user would**, through the same input
(`VmThread::performAccessibleAction()`), so a control needs nothing more than its mouse and its keys:

| Action | Done as |
|---|---|
| `click` | the click of the `ui::MouseArea` (`click()`), else a press and a release at its center |
| `focus` | the focus of the keyboard on it |
| `increment`, `decrement` | the key Up, Down with the focus on it |
| `expand`, `collapse` | a row of a tree: the key Right, Left; a combo box, an item with a submenu: a click, Escape |
| `set-value`, `replace-selection` | of a text box: its text, or the selection replaced, as typed (the history of the changes keeps it) |
| `scroll-into-view` | the views around it scroll to it |
| `scroll-up`, `scroll-down`, `scroll-left`, `scroll-right` | a `ui::Flickable`: a page |
| `show-context-menu` | the key Menu with the focus on it |

The tests do the same with `ui::test::act(target, "click")` (`"set-value"` with the value as the third argument), and
`ikizama-gui drive` with `act <selector> <action> [--text "value"]`. The selector may name an item that is not a node (a
`TextField`): its node is the first inside it, or the one around it.

## What the user asks of the system

The theme and the animations follow three settings of the system, read at the start (`platform/preferences.h`):

| | `ui::appearance()` | Windows | macOS | Linux (the settings portal) | `--appearance` |
|---|---|---|---|---|---|
| more contrast | `highContrast` | high contrast | Increase contrast | `org.freedesktop.appearance contrast`, or GNOME's `high-contrast` | `high-contrast`, `normal-contrast`, `system-contrast` |
| larger texts | `textScale` | Text size | (none: 1) | GNOME's `text-scaling-factor` | `text-scale=1.5`, `system-text-scale` |
| less motion | `reducedMotion` ([animations.md](animations.md)) | animations off | Reduce motion | GNOME's `enable-animations` | `reduced-motion`, `full-motion`, `system-motion` |

A program (or the user, from a page of settings) writes them: `appearance.highContrast = true` chooses it whatever the
system says, `appearance.textScale = 0` goes back to the system's scale. The theme ([controls.md](controls.md)) multiplies
the sizes of its texts, the height of its controls and the size of its marks by `textScale`, and makes its colors stronger
with `highContrast`. Headless (the tests, `drive`) the system is not read: the runs are the same everywhere.

## The checks

`ui::test::checkLayout()` and `check` of `drive` ([testing.md](testing.md#checking-the-layout)) find, besides the layout:

| Kind | |
|---|---|
| `unnamed` | a control (a button, a field, a check box, a slider, a tab, an item of a menu, ...) without a name: a screen reader says only its role |
| `contrast` | a text whose color, on what is drawn under it (the rectangles, the selection of a row, the window), has a contrast below 4.5:1, or 3:1 for a large text (24 units, or 18.66 bold): WCAG 1.4.3. The disabled controls are left out, as WCAG does; so is a text over an image or a gradient, and one whose colors are moving (an animation) |
| `taborder` | Tab goes to an item that is above the one before it in the same column, or before it on the same line (`mirrored`: after it): against the order of reading |

## The screen readers

The bridge to the systems is AccessKit ([gui/cmake/AccessKit.cmake](../cmake/AccessKit.cmake)): CMake downloads its
release (version and hash pinned) and links its static library, without Rust; the option `IKIZAMA_GUI_ACCESSKIT` (on by
default) is off where the release has no library (Linux on ARM): there the tree is made and tested, no screen reader sees
it. It is the only code that knows AccessKit (`platform/accessibility.cpp`):

- each window of the system has its bridge, made before the window is shown; the windows of the tests (the video drivers
  `offscreen` and `dummy`) and headless have none (`IKIZAMA_GUI_ACCESSIBILITY=1` gives them one, `=0` takes it away from
  all);
- **nothing is done while no screen reader is there**: when one comes, AccessKit asks the main thread, which asks the VM
  thread for the tree; from then on each frame sends the nodes that changed (`WindowContent::accessibility`), and the
  bridge keeps a copy to answer a reader that comes again;
- the actions come back to the VM thread (`VmThread::postCall()`), from the thread of AccessKit on Linux;
- the coordinates are those of the window, in its units (the root has the scale of the display).

**Checked**: on Linux through AT-SPI, the interface Orca reads (with its Python bindings, `gi.repository.Atspi`): the
roles, names, states, values and ranges of the gallery and of the examples, the actions `click` and `focus` done by the
client (a check box checked, the focus moved). With a window of the system under X11 or Wayland the same happens; to try
it without one, `IKIZAMA_GUI_ACCESSIBILITY=1 SDL_VIDEO_DRIVER=offscreen ikizama-gui app.iki` and turn the accessibility of the
session on (`busctl --user set-property org.a11y.Bus /org/a11y/bus org.a11y.Status IsEnabled b true`, false again after).
Narrator and VoiceOver are not checked yet (the CI builds the bridges of Windows and macOS).

**Not yet**: the text of a field is its value, without the characters, the caret and the selection that a screen reader
moves through (AccessKit's text runs); the live regions (a status that a reader says by itself when it changes); a label
that names the field next to it (`labelledBy`); the system's settings are read at the start, not followed while the
application runs; a value set by a screen reader is taken only by the text boxes (not by a slider).
