# Actions, shortcuts and menus

The commands of an application (U25), declared once and used everywhere: a `ui::Action` has a text, an icon, a shortcut and
its states; the menus, the buttons and the keys run it. How the menus look is the library of the controls (`Menu`,
`MenuItem`, `MenuSeparator`, `MenuBar`: [controls.md](controls.md#menus)); what follows is what they are made of.

- [Actions](#actions)
- [Shortcuts](#shortcuts)
- [Menus](#menus)
- [The bar of the menus](#the-bar-of-the-menus)
- [Context menus](#context-menus)
- [In the tests](#in-the-tests)
- [How it works](#how-it-works)
- [Limits](#limits)

## Actions

A `ui::Action` written in a component is an object of its tree, like an animation: it takes no room, and the item it is
written in is where it works. A `MenuItem` or a `Button` given the action shows its text, its icon and its state, and runs it:

```ikui
import ui;
import controls;

use controls::Button;
use controls::Label;
use controls::Menu;
use controls::MenuBar;
use controls::MenuItem;
use controls::MenuSeparator;

export component Main : controls::Window {
    width: 420.0;
    height: 220.0;
    property saved : int = 0;
    property dirty : bool = true;

    ui::Action {
        id: save;
        text: "&Save";
        icon: "save";
        shortcut: ui::StandardKey::Save;
        enabled: dirty;
        onTriggered {
            saved += 1;
            dirty = false;
        }
    }
    ui::Action { id: wrap; text: "&Wrap lines"; checkable: true; checked: true; }

    ui::ColumnLayout {
        anchors.fill: parent;
        spacing: 0.0;

        MenuBar {
            Menu {
                title: "&File";
                MenuItem { action: save; }
                MenuSeparator { }
                MenuItem { text: "&Quit"; onTriggered { ui::quit(); } }
            }
            Menu {
                title: "&View";
                MenuItem { action: wrap; }
            }
        }
        ui::Row {
            layout.margins: 16.0;
            spacing: 12.0;

            Button { id: saver; action: save; }
            Button { text: "Change"; onClicked { dirty = true; } }
            Label { id: told; text: $"Saved {saved} times"; }
        }
        ui::Item { layout.fillHeight: true; }
    }
}

#[test]
fun savesFromEverywhere() {
    ui::test::pressKey("Ctrl+S");
    assert(ui::test::text("#told") == "Saved 1 times");
    // Disabled: its button, its item and its shortcut.
    assert(ui::test::has("#saver", "disabled"));
    ui::test::pressKey("Ctrl+S");
    ui::test::click("\"Change\"");
    ui::test::click("MenuBarItem \"File\"");
    ui::test::click("MenuItem \"Save\"");
    assert(ui::test::text("#told") == "Saved 2 times");
    // Alt and the mnemonics, from the keys alone.
    ui::test::pressKey("Alt+V");
    ui::test::pressKey("Return");
    ui::test::click("MenuBarItem \"View\"");
    assert(!ui::test::has("MenuItem \"Wrap lines\"", "checked"));
}
```

| | |
|---|---|
| `text` | with the mark of its mnemonic: `"&Save"` underlines S in a menu, where Alt+S (or S, in the menu open) runs it; `&&` is an `&`. `displayText` is the text without it |
| `icon` | a built-in icon (`"save"`, [images.md](images.md#icons)) or an SVG |
| `shortcut` | its keys: a text, `"Ctrl+Shift+S"`, or a `ui::StandardKey`; `shortcutText` is how a menu shows them on this platform |
| `context` | where the shortcut works (`ui::ShortcutContext`): its window (`Window`, the default), every window (`Application`), only while the focus is in the item it is written in (`Item`) |
| `enabled` | false disables its shortcut and what shows it |
| `checkable`, `checked` | a checkable action is turned on and off each time it runs (`onToggled(on)`, then `onTriggered`) |
| `toolTip` | what a button that shows only its icon says; by default its text and its shortcut, `Save (Ctrl+S)` |
| `trigger()`, `onTriggered` | runs it as its shortcut does; false when it is disabled |

`ui::Action(...)` makes one in a program, with its properties as named arguments and `onTriggered`; `item.addAction(action)`
gives it an item to work in.

## Shortcuts

A shortcut is a text that names the modifiers and a key: `"Ctrl+S"`, `"Ctrl+Shift+Z"`, `"F5"`, `"Alt+Left"`, `"Delete"`.
**Ctrl is the key of the commands of the platform**: Control on Windows and Linux, Command on macOS, where `Meta` is then the
Control key (as Qt writes them). The menus show them as their system does: `Ctrl+Shift+S`, and `⇧⌘S` on macOS.

The standard keys (`ui::StandardKey`) are the commands that every application has, with the keys of each platform: `New`,
`Open`, `Save`, `SaveAs`, `Close`, `Quit`, `Undo`, `Redo` (Ctrl+Y and Ctrl+Shift+Z; ⇧⌘Z), `Cut`, `Copy`, `Paste` (also
Shift+Delete, Ctrl+Insert, Shift+Insert outside macOS), `Delete`, `SelectAll`, `Find`, `FindNext` (F3), `FindPrevious`,
`Replace`, `Print`, `Refresh` (F5), `ZoomIn`, `ZoomOut`, `Preferences` (Ctrl+,), `Help` (F1), `FullScreen` (F11; ⌃⌘F),
`Bold`, `Italic`, `Underline`, `Back` and `Forward` (Alt+Left and Alt+Right; ⌘[ and ⌘]). `ui::shortcutText(key)` is the text
of the first one.

A key goes first to the item with the focus and to its parents: a field takes Ctrl+C itself, a list the arrows. A key that
none of them takes goes to the actions, in this order:

1. those of the item with the focus and of its parents whose `context` is `Item`, the nearest first;
2. those of the window: of the items shown and enabled, also in a menu closed (its actions are those of the item it is written
   in). While a popup has the keys (a menu, a dialog) only those in it work;
3. those of the other windows whose `context` is `Application`.

Two actions that take the same key at the same level are the error [U0016](errors.md#u0016--two-actions-for-one-shortcut),
and neither runs: one action used in several places is one. The letters are those of their place on the keyboard: on a
Russian keyboard Ctrl+S is the key where S is.

## Menus

![A menu of the bar with a submenu](../tests/apps/menus.snapshots/menu_light.png)

A `ui::Menu` is a popup ([windows.md](windows.md#popups)) whose `ui::MenuItem`s are its items, and whose `ui::MenuSeparator`s
are lines between them. A menu written in a `MenuItem` is its submenu, which opens beside it.

The keys: Up and Down go from an item to the next one that can be used, Home and End to the first and the last; Right opens
a submenu, Left closes it; Return and Space run the item; a letter runs the item whose mnemonic it is (the first letter, for
the texts without one), or goes from one to the next when several have it; Escape closes the menu (one level). An item run
closes its menu and those around it first: the focus is back where it was when the action runs.

The pointer: the item under it is the current one, and opens its submenu. A press that opens a menu (its title in the bar, a
context menu) can stay held: the item where it is released runs.

| | |
|---|---|
| `ui::MenuItem` | `text`, `icon`, `shortcut` (shown), `checkable`, `checked`, `action`, `onTriggered`, `onToggled(on)`; `highlighted`, `submenu`, `showsMnemonics` for the controls |
| `ui::Menu` | `title` (in a bar), `showsMnemonics` (it was opened by the keys), `openAt(x, y)`, `openFromKeyboard()` |

`controls::MenuItem` follows its `action`: its text, icon, shortcut, state and whether it can be used.

## The bar of the menus

The menus written in a `MenuBar` open from their titles (`ui::MenuBarItem`): a press opens one and another closes it; while
one is open, the pointer over another title opens that one. The keys: Alt and the mnemonic of a title (`"&File"`: Alt+F);
F10, or Alt pressed and released alone, put the keys on the bar, where Left and Right go from a title to the next and Down,
Return or Space open it; Escape and Alt leave it. In an open menu, Left and Right go to the next menu of the bar.

On **macOS** the menus are in the bar of the system, after the menu of the application, while their window is the key one,
and the bar of the window is not shown (`ui::MenuBar.system`). The system shows the items, their states and their shortcuts;
it never runs a shortcut itself: the keys go to the window, and the actions take them as everywhere else, so a field keeps
its Command+C. There are no mnemonics on macOS.

On Windows and Linux the bar is drawn by the library, in the theme.

## Context menus

A press of the right button that no item takes, the key Menu and Shift+F10 ask for the menu of what is under the pointer, or
of the item with the focus: `onContextMenu(e)` of the item, then of its parents until one takes it. A menu written in the
item opens there:

```ikui
import ui;
import controls;

use controls::Label;
use controls::Menu;
use controls::MenuItem;

export component Main : controls::Window {
    width: 320.0;
    height: 200.0;
    property chosen : string = "none";

    ui::Rectangle {
        id: card;
        x: 20.0;
        y: 20.0;
        width: 200.0;
        height: 100.0;
        radius: 8.0;
        color: ui::color("lavender");
        focusPolicy: ui::FocusPolicy::Strong;

        onContextMenu(event) { colors.openAt(event.x, event.y); }

        Menu {
            id: colors;
            MenuItem { text: "&Teal"; onTriggered { chosen = "teal"; } }
            MenuItem { text: "&Coral"; onTriggered { chosen = "coral"; } }
        }
    }
    Label { id: told; x: 20.0; y: 140.0; text: $"Color: {chosen}"; }
}

#[test]
fun choosesFromItsMenu() {
    ui::test::click("#card", button: ui::MouseButton::Right);
    ui::test::click("MenuItem \"Coral\"");
    assert(ui::test::text("#told") == "Color: coral");
    // From the keys: the menu opens on its first item.
    ui::test::focus("#card");
    ui::test::pressKey("Menu");
    ui::test::pressKey("Down");
    ui::test::pressKey("Return");
    assert(ui::test::text("#told") == "Color: coral");
    ui::test::pressKey("Shift+F10");
    ui::test::pressKey("T");
    assert(ui::test::text("#told") == "Color: teal");
}
```

![A context menu](../tests/apps/menus.snapshots/context_light.png)

`e.keyboard` tells that it came from the keys (the point is then the middle of the item); `e.ignore()` lets the parent have
it. The fields of text have their own: undo, redo, cut, copy, paste, delete and select all.

The menu opens when the right button is pressed, on every system (Windows opens its own when it is released).

## In the tests

The tree shows a menu open as any popup, with its items: `MenuItem "Save" shortcut=Ctrl+S`, with the states `checked`,
`current` (under the pointer, or reached by the keys) and, for one with a submenu, `expanded` or `collapsed`; a title of the
bar is `MenuBarItem "File"`. A text alone (`"Save"`) is the control's, not the one of the label inside it.

`ui::test::pressKey("Ctrl+S")` presses the keys as they are written (Ctrl is Control there: the profile of the tests has the
keys of Windows and Linux everywhere). `drive` and the MCP server do the same with `key Ctrl+S`, `click "File"`.

## How it works

The actions are in `src/items/action.h`: an item holds the actions written in it (`Item::addAction()`), and a menu item the one
it shows (`Item::usedAction()`). The router of the window (`InputRouter`) gives a key that nothing with the focus took to
`triggerShortcut()`, which walks the items of the window shown and enabled, and the contents of the popups closed, for the
actions that take it. The menus are in `src/items/menu.h`: `MenuEntry` (`ui::MenuItem`, a `MouseArea`), `MenuPopup`
(`ui::Menu`, a `PopupItem`: its content has the keys), `MenuBar` and `MenuBarEntry`; the controls draw them.

The bar of the system: at each frame a `MenuBar` compares what its menus are (`SystemMenuEntry`, plain data) with what it
told, and tells the host of its scene when it changed (`SceneHost::showMenuBar()`); on macOS the thread of the application
sends it to the main thread, where `platform/menubar.cpp` builds the `NSMenu`s through the runtime of Objective-C. An item
chosen there comes back as an event, and runs as if it were clicked. The menus of the system never run their shortcuts (their
delegate says they have none), so that the keys go to the window.

## Limits

- A submenu opens at once under the pointer, and closes when the pointer goes over another item on its way to it.
- A menu higher than the screen does not scroll.
- The icons of the items are not shown in the bar of macOS.
- On macOS (not verified on a Mac): the menus of a window without a bar are those of the window that had the keys before.
