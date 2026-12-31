# Windows, popups and dialogs

What opens besides the first window (U24): what floats over it (`ui::Popup`, `ui::Overlay`), other windows (`ui::Window`),
the dialogs of the system (`ui::FileDialog`, `ui::MessageDialog`). The controls made of them, `ComboBox`, `ToolTip`,
`Dialog`, `MessageBox` and `Drawer`, are in [controls.md](controls.md#dialogs-and-popups): an application needs what
follows to make its own.

- [Popups](#popups)
- [Overlays](#overlays)
- [The focus and the keys](#the-focus-and-the-keys)
- [Windows](#windows)
- [The dialogs of the system](#the-dialogs-of-the-system)
- [In the tests](#in-the-tests)
- [How it works](#how-it-works)
- [Limits](#limits)

## Popups

A `ui::Popup` is written **inside the item it is about**, where it takes no room. While it is `opened` its content is over
the window, next to that item:

```ikui
import ui;
import controls;

use controls::Button;
use controls::Label;
use controls::theme;

export component Main : controls::Window {
    width: 320.0;
    height: 200.0;
    property color : string = "none";

    ui::Column {
        x: 20.0;
        y: 20.0;
        spacing: 12.0;

        Button {
            id: chooser;
            text: "Color";
            onClicked { colors.opened = !colors.opened; }

            ui::Popup {
                id: colors;
                side: ui::PopupSide::After;

                controls::Frame {
                    color: theme.raised;
                    for (name in ["Teal", "Coral", "Plum"]) Button {
                        text: name;
                        flat: true;
                        onClicked { color = name; colors.close(); }
                    }
                }
            }
        }
        Label { id: told; text: $"Color: {color}"; }
    }
}

#[test]
fun choosesAColor() {
    ui::test::click("#chooser");
    assert(ui::test::exists("Popup#colors"));
    // The keyboard is in it.
    ui::test::pressKey("Tab");
    ui::test::pressKey("Return");
    assert(ui::test::text("#told") == "Color: Coral" && !ui::test::exists("Popup"));
    // A press outside closes it, as Escape does.
    ui::test::click("#chooser");
    ui::test::click("#chooser");
    ui::test::click("#chooser");
    ui::test::pressKey("Escape");
    assert(!ui::test::exists("Popup") && ui::test::has("#chooser", "focused"));
}
```

| | |
|---|---|
| `opened`, `open()`, `close()` | `opened` can be bound: when the user closes the popup the binding stays, and `onClosed` is where to change what it follows |
| `side`, `alignment`, `gap` | where it goes: `Below` its item by default, starting where the item starts, 4 units away. It goes on the other side when there is no room, and moves along the side to stay on the screen; `placedSide` tells where it went |
| `width`, `height`, `matchWidth` | it is as large as what is written in it needs (which then fills it), or as it is told; `matchWidth` makes it at least as wide as its item |
| `anchorItem` | another item to go next to, instead of the one it is written in |
| `openAt(x, y)` | next to a point of its item: a menu where the pointer is |
| `closeOnEscape`, `closeOnPressOutside` | both true. A press outside closes it and is also a press where it is; one on its item is only for the item, so that the button that opens it closes it |
| `takesFocus` | true: the keys go to what is in it. False, for a list driven from a field that keeps the keyboard |
| `hoverDelay` | milliseconds: it is a tooltip, which opens by itself when the pointer stays on its item or Tab reaches it, and takes no input |
| `placement` | `Automatic`: in the window when it fits there, else in one of its own, which goes out of its edges. `InWindow` never leaves it (it is cut), `OwnWindow` always does |
| `onOpened`, `onDismissed`, `onClosed` | it opened; the user closed it without choosing; it closed, whoever closed it |

A popup closes when its item is hidden, scrolled out of sight or removed, and when its window is not the active one any
more.

The two places look the same: the window of a popup has no frame, and is transparent where nothing is drawn, so that the
round corners and the shadow of what is in it are there too. The shadow needs room around the content: it is the one of the
rectangles written directly in the popup.

![A list that goes out of the window](../tests/apps/windows.snapshots/out_of_the_window.png)

## Overlays

A `ui::Overlay` covers the whole window: a veil, `scrimColor`, and over it what is written in it, placed with its anchors.
Nothing under it can be used, with the mouse nor with the keyboard, until it closes. A press where there is nothing is
outside.

`exitTime` keeps the content for some milliseconds after it closed, without input, so that an animation can take it away:

```ikui
import ui;
import controls;

use controls::Button;

export component Main : controls::Window {
    width: 320.0;
    height: 200.0;

    Button { id: opener; anchors.centerIn: parent; text: "Look closer"; onClicked { closer.open(); } }

    ui::Overlay {
        id: closer;
        exitTime: 200;

        ui::Rectangle {
            id: card;
            anchors.centerIn: parent;
            width: 160.0;
            height: 100.0;
            radius: 12.0;
            color: ui::color("coral");
            opacity: if (closer.opened) 1.0 else 0.0;
            behavior opacity: ui::Ease(150);
        }
    }
}

#[test]
fun fades() {
    ui::test::click("#opener");
    ui::test::settle();
    ui::test::pressKey("Escape");
    // Still there while it fades, but closed.
    assert(ui::test::exists("#card"));
    ui::test::settle();
    assert(!ui::test::exists("#card") && ui::test::has("#opener", "focused"));
}
```

## The focus and the keys

While a popup that `takesFocus` or an overlay is open:

- the focus goes to the first item in it in the chain of Tab (`onOpened` runs after, to give it to another), and back
  where it was when it closes;
- Tab goes around inside it;
- an Escape that nothing in it takes closes it: one at a time, the last opened first.

## Windows

`ui::Window(...)` opens a window at once; a component that extends `ui::Window` is one when it is made (`Settings()`).

| | |
|---|---|
| `parent` | the window it belongs to: it stays over it, starts in its middle (where the system lets a program place its windows) and closes with it |
| `modal` | while it is open its `parent` cannot be used; every other window, when it has none |
| `raise()` | in front of the others, with the keyboard |
| `onCloseRequested(e)` | the user asks to close it (its button, Alt+F4): `e.ignore()` keeps it open |
| `onClosed` | it closed: by the user, by the program (`close()`), or with its parent |
| `remember` | a name: the window keeps its place and size from one run to the next, and opens where it was (U29) |

`ui::windowOf(item)` is the window that shows an item: `settings.parent = ui::windowOf(this);`.

**Windows remembered** (U29). A window with a `remember` name opens with the size it had when it closed the last time, where
it was (when that is still on a screen; Wayland does not tell a program where its windows are, so there only the size), and
maximized when it was: `remember: "main";` in the window of the application is enough. They are kept in `windows.json` in
the [folder of the application](desktop.md#the-folder-of-the-application), written when the window closes or the
application quits. The name is read when the window is first shown; a `width` written after that resizes it as always.
Headless (and in the tests) the folder is new at each run: a window remembers only within it.

What is not saved is asked for before the window goes:

```ikui
import ui;
import controls;

use controls::DialogButton;

export component Main : controls::Window {
    width: 420.0;
    height: 200.0;
    property text : string = "";

    controls::TextField { id: field; x: 20.0; y: 20.0; text: text; onEdited(t) { text = t; } }

    onCloseRequested(event) {
        if (text != "") {
            event.ignore();
            save.open();
        }
    }

    controls::MessageBox {
        id: save;
        title: "Save the text?";
        text: "What you wrote is lost otherwise.";
        buttons: [DialogButton::Discard, DialogButton::Cancel, DialogButton::Save];
        onAnswered(button) {
            if (button != DialogButton::Cancel) {
                this.close();
            }
        }
    }
}

#[test]
fun asksBeforeClosing() {
    ui::test::focus("#field");
    ui::test::typeText("Hello");
    ui::test::closeWindow();
    ui::test::settle();
    assert(ui::test::quitCode() is none);
    ui::test::click("\"Cancel\"");
    ui::test::settle();
    ui::test::closeWindow();
    ui::test::settle();
    ui::test::click("\"Don't save\"");
    assert(ui::test::quitCode() == 0);
}
```

A `Dialog` is a panel in the window: the same on every system, and nothing to place. A modal window is for what has a life
of its own (it is moved, it is large), and has the frame that the system gives it: round corners on macOS and Windows 11,
those of the desktop on Linux.

## The dialogs of the system

`ui::FileDialog` chooses files with the dialog that every other application of the system has. It is written in a component
(it is not an item: it takes no place) or made by the program; `open()` shows it, the application goes on, a handler gets the
answer:

```ikui
import ui;
import controls;

export component Main : controls::Window {
    width: 320.0;
    height: 120.0;

    controls::Button { id: opener; x: 20.0; y: 20.0; text: "Open..."; onClicked { chooser.open(); } }
    controls::Label { id: chosen; x: 20.0; y: 70.0; }

    ui::FileDialog {
        id: chooser;
        title: "Open an image";
        filters: [("Images", ["png", "jpg", "webp"]), ("All files", ["*"])];
        onAccepted(paths) { chosen.text = paths[0]; }
    }
}

#[test]
fun opensAnImage() {
    ui::test::answerDialog(["/home/ada/cat.png"]);
    ui::test::click("#opener");
    ui::test::settle();
    assert(ui::test::text("#chosen") == "/home/ada/cat.png");
}
```

| | |
|---|---|
| `mode` | `ui::FileDialogMode`: `Open` (a file that exists), `OpenMultiple`, `Save` (a file to write; the system asks before one that exists), `Folder` |
| `title`, `filters`, `folder`, `fileName` | `fileName` is the one proposed by `Save`. The filters are names with extensions |
| `onAccepted(paths)`, `onRejected()` | the paths chosen (one, but with `OpenMultiple`); closed without choosing |

| `writable` | the files (or the folder) opened may be written too, not only read |

**What the user chooses is the program's** (U29). A program has no permission to read or write files by default
([the standard library](../../ikizama/docs/stdlib.md), `--allow-read`), but the files that the user chooses in the
dialog are given to it, alone: an `Open` lets it read the files (a `Folder` what is inside it), and write them too when
`writable` is set (an editor that saves what it opened); a `Save` lets it write the file, and read it again. Only the
answer of the system gives them: a path that the program makes itself grants nothing. The files dropped from another
application can be read in the same way ([dragdrop.md](dragdrop.md#drops)).

`ui::MessageDialog` is a message of the system, with a `level`, a `text` and its `buttons` (texts: Return presses the first,
Escape the last), for what must be said without a window of the application, or before it. `onAnswered(button)` gets the text
of the button, empty when it was closed. In the window, in the theme, there is `controls::MessageBox`.

A dialog that the system cannot show is the error [U0015](errors.md#u0015--a-dialog-of-the-system-that-cannot-be-shown), and is
then as one closed without choosing.

## In the tests

A popup in the window is in the tree of the window, under its root, with the name of its class (`Popup`, `ToolTip`,
`Dialog`). One in a window of its own is a tree of its own, `popup of window "Main" at 12,40`: the selectors find what is in
it as if it were in the window (`window "Main" >> ListItem "Three"` too), the references `@12` are of one item in all the
windows, and a screenshot of the window has its popups over it, larger than the window when they go out of it. The screen of
the tests is 1920×1080, with the window in its middle.

An item under an overlay is covered, and one in a window that waits for a modal one cannot be used: the message says which
window to close. `ui::test::closeWindow(title)` asks to close a window as its button does.

The dialogs of the system are not shown. `ui::test::dialogs()` tells those that wait, `ui::test::answerDialog(answers)`
answers: the paths, or the text of the button; `[]` closes it without choosing. The answer may come first, for the next
dialog. `ui::test::settle()` fails while a dialog waits for an answer that nobody will give. In `ikizama-gui drive`:
`dialogs`, `answer-dialog`, `close-window`. Headless without a driver (`--headless`) a dialog is cancelled at once, with a
warning.

## How it works

The item of a popup (`src/items/popup.h`) is never shown; its content, a `PopupContent`, has a parent only while it is open:
the root item of the scene, over its other children, or the root of the scene of another window. The scene places its popups
at the end of each layout (`Scene::placePopups()`), so that they follow their items; a popup is laid out in the window
first, and leaves it when its size is known and does not fit there (also later, if it grows).

The window of a popup is asked to the host of the scene (`SceneHost::openPopupWindow()`): the thread of the application makes
one of its windows, with `WindowOptions::kind`, whose size is decided on the VM thread. On the main thread it is a popup window
of SDL that never takes the keyboard: the keys arrive to the window around it, whose router gives them to the scene of the
popup (`Scene::keyScene()`). That is the same on every system and in the tests.

The GPU API of SDL (3.4) refuses the windows with transparent pixels. The window of a popup is drawn into an offscreen target,
as the headless windows are, and its pixels are copied into it by an `SDL_Renderer` (`Window::present()`), only when they
change: about a millisecond for a list. The part of the screen around each window comes to the VM thread with
`events::WindowPlaced`.

Where the system has no such windows (the first one is refused) the popups stay in the window of their items, cut.

## Limits

- On Wayland an application does not know where its windows are: a popup that does not fit in the window opens on the side
  asked, and the compositor moves it to keep it on the screen.
- The size and the position of a window are not remembered from one run to the next (`width` and `height` can be saved by the
  application).
- A `ui::Window` always has the frame of the system: one without a frame, with corners of its own, would need the same copy
  at every frame, and a frame to move and resize it.
- A `Dialog` higher than its window does not scroll by itself: put a `ScrollView` in it.
- A recording (`--record`) does not contain the answers given to the dialogs of the system.
