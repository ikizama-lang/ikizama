# The desktop: the tray, the notifications, the badge, the folder of the application

An application also shows itself outside its windows (U27): an **icon in the tray** of the system with its menu, the
**notifications** of the system, a **badge** with a number on its icon in the taskbar or the dock, and the **progress**
of a long task on the icon of a window. Each is shown by the system, in its own style; the program only describes it.
And it has a **folder of its own** for its data (U29).

```ikui
import ui;
import controls;

export component Main : controls::Window {
    property done : int = 0;

    title: "Exports";
    width: 320.0;
    height: 120.0;

    ui::TrayIcon {
        icon: "bell";
        toolTip: "Exports";

        controls::Menu {
            controls::MenuItem { text: "&Export"; onTriggered { finished(); } }
            controls::MenuSeparator { }
            controls::MenuItem { text: "&Quit"; onTriggered { ui::quit(0); } }
        }
    }
    ui::Notification {
        id: told;
        title: "Export finished";
        body: "The file is ready.";
        actions: ["Open"];

        onAction(_button) { ui::setBadge(0); }
        onClicked { ui::setBadge(0); }
    }

    controls::Button { id: exportButton; x: 20.0; y: 20.0; text: "Export"; onClicked { finished(); } }

    fun finished() {
        done += 1;
        ui::setBadge(done);
        told.show();
    }
}
```

## The tray

A `ui::TrayIcon` is an icon in the tray of the system: the area of notification of the taskbar on Windows, the right of
the bar of the menus on macOS, the tray of the panel on Linux (the StatusNotifierItem of KDE, GNOME with the extension
AppIndicator). Its `icon` is an image file relative to the program (PNG, SVG, ...) or the name of a built-in icon
([images.md](images.md#icons)), painted with its `color` (by default white when the system is dark, else black); its
`toolTip` is shown when the pointer rests on it.

A `ui::Menu` written in a tray icon is its **menu** (or `menu: someMenu`): its `MenuItem`s, `MenuSeparator`s and
submenus are shown by the system, which opens it at a click on the icon (there is no other click: the systems do not
agree on one). Their texts, checks and states follow the program: a binding of a `MenuItem` changes the menu shown. An
item chosen there runs as if it were clicked in a window: its `onTriggered`, its action, or its `onToggled` when it is
checkable. The shortcuts are not shown: a menu of the tray has none.

While a tray icon is shown the application does not quit when its last window closes: it lives in the tray, and a
`MenuItem` of its menu can open a window again or `ui::quit()`. `visible: false` (or `remove()`) takes it out of the
tray; the last one to go, without windows, ends the application. A tray icon written in a component lives with the item
around it; one made by a program (`const tray = ui::TrayIcon(...)`) while the program holds it. `shown` tells whether
the system shows it.

## Notifications

A `ui::Notification` is a message of the system out of the windows, kept in its list: a `title`, a `body`, an `icon` (a
PNG file; by default the icon of the application), and `actions`, its buttons. `show()` shows it (again: the one shown
before goes) and the application goes on. Exactly one handler runs for each `show()`:

| | |
|---|---|
| `onClicked()` | the user clicked the notification |
| `onAction(button)` | the user clicked one of its buttons: its text |
| `onClosed()` | it went without a click: dismissed, expired, or never shown |

`close()` takes it back, without a handler. A notification the system refused is the error
[U0018](errors.md#u0018--a-notification-that-the-system-did-not-show), then closed.

`ui::Notification::supported()` tells whether the system can show them for the application:

- **Linux**: the server of the notifications of the desktop (D-Bus, `org.freedesktop.Notifications`), through the
  session bus: GNOME, KDE, and the others with a server. Without a session bus it is false.
- **Windows** (10 and later): the notifications of the system (toasts). The first notification registers the application
  under its name (`HKEY_CURRENT_USER\Software\Classes\AppUserModelId`, the name shown above its notifications), without
  a shortcut; a click on one works while the application runs.
- **macOS**: only for an application in a bundle (`ikizama-gui bundle`, a `.app` with its identifier): a program run by
  `ikizama-gui` has no identity for the notifications, and `supported()` is false. The first notification asks the user
  whether the application may show them.

Elsewhere a notification shown is closed at once (`onClosed`). The name of the application is the one of the program
(`timer.iki`: `timer`); an application in C++ gives its own with `SDL_SetAppMetadata()` ([embedding.md](embedding.md)).

## The badge and the progress

`ui::setBadge(count)` puts a number on the icon of the application: in the dock of macOS, as a small disc over the icon
of each window in the taskbar of Windows, in the docks of Linux that follow the launcher API of Unity (KDE, Dash to
Dock); 0 takes it away.

The `taskbarProgress` of a `ui::Window`, from 0 to 1, is a bar on its icon in the taskbar (the dock on macOS): giving it
shows it. `taskbarProgressState` (`ui::ProgressState`) says how: `None` takes it away, `Indeterminate`, `Normal`,
`Paused`, `Error` (in the colors of the system; the docks of macOS and Linux show the bar only). Both can be bound:
`taskbarProgress: done.toReal() / total.toReal();`.

## The folder of the application

`ui::applicationFolder()` is the folder where the application keeps its data: its settings, its documents, what it
remembers. The program reads and writes in it without `--allow-read` or `--allow-write`: it is its own (nothing else is).
It is made the first time it is asked, never before:

| Where | The folder |
|---|---|
| Linux | `~/.local/share/Ikizama/<name>` (`$XDG_DATA_HOME`) |
| Windows | `%APPDATA%\Ikizama\<name>` |
| macOS | `~/Library/Application Support/Ikizama/<name>` |
| `--data-folder <dir>` | that one |
| headless, the tests, `drive` | a new temporary folder, empty, removed at the end |

The name is the one of the program (`notes` for `notes.ikui`), as for the tray and the notifications; the programs run by
`ikizama-gui` are kept together under `Ikizama`. An application in C++ chooses its own (`ApplicationOptions::data`,
[embedding.md](embedding.md)). The windows with a `remember` name keep their places there
([windows.md](windows.md#windows)). A folder that cannot be made is the error
[U0019](errors.md#u0019--the-folder-of-the-application-cannot-be-made).

```ikizama
import ui;
import fs;
import path;

const notes = path::join(ui::applicationFolder(), "notes.txt");

if (!fs::exists(notes)) {
    fs::writeFile(notes, "The first note")?;
}

const text = fs::readFile(notes)?;
const window = ui::Window(title: "Notes", width: 320.0, height: 120.0);
window.remember = "main";
window.content.add(ui::Text(x: 20.0, y: 20.0, text: text));
ui::quit();
```

## In the tests

Nothing is shown in the tests (DU14): the application keeps what it shows, and the test reads it and answers for the
user.

```ikui
import ui;
import controls;

export component Main : controls::Window {
    property done : int = 0;

    width: 200.0;
    height: 100.0;

    ui::TrayIcon {
        toolTip: "Counter";

        controls::Menu {
            controls::MenuItem { text: "&Add"; onTriggered { add(); } }
        }
    }
    ui::Notification {
        id: told;
        title: "Added";
        body: $"{done} so far";
        actions: ["Undo"];

        onAction(_button) { ui::setBadge(0); }
    }

    fun add() {
        done += 1;
        ui::setBadge(done);
        told.show();
    }
}

// The test runs with the last component of the file made.
#[test]
fun addsFromTheTray() {
    assert(ui::test::tray() == ["tray \"Counter\"", "  Add"]);
    ui::test::chooseInTray("Add");
    assert(ui::test::badge() == 1);
    assert(ui::test::notifications() == ["\"Added\" \"1 so far\" [Undo]"]);
    ui::test::clickNotification("Added", action: "Undo");
    assert(ui::test::badge() == 0 && ui::test::notifications().length() == 0);
}
```

- `ui::test::tray()`: a line per tray icon, `tray "<tool tip>" (<icon>)`, then its entries indented by their depth: `
  [x] Sound` (checkable), `  ---`, `  More >` and its submenu under it, `  (disabled) Stop`.
- `ui::test::chooseInTray(entry, toolTip: "")`: chooses an entry by its text, or by its path (`"More > Settings"`), in
  the tray icon with the tool tip (by default the only one).
- `ui::test::notifications()`: those shown and not answered yet, `"<title>" "<body>" [<buttons>]`;
  `ui::test::clickNotification(title, action: "")` clicks the oldest with the title, or one of its buttons;
  `ui::test::dismissNotification(title)` dismisses it.
- `ui::test::badge()`: the number of the badge. The progress is the window's own (`window.taskbarProgress`).

In `ikizama-gui drive` and the MCP server: `tray` (with the badge), `tray-choose "<entry>" [--tray "<tool tip>"]`,
`notifications`, `notification-click "<title>" [--action "<button>"]`, `notification-dismiss "<title>"`; `windows` tells
the progress of each window (`progress=40%`). The example [`reminder.ikui`](../examples/reminder.ikui) has all of them,
and its test is `gui/tests/apps/reminder.iki`.

## How it works

The VM thread describes what is shown as plain data (`src/window/desktop.h`: `TrayData` with the menu as
`SystemMenuEntry`s, `NotificationRequest`), keeps it (`VmThread::trays()`, `notifications()`, `badge()`, the `progress`
of each `WindowState`) and, out of the tests, sends it to the main thread (`commands::SetTray`, `ShowNotification`,
`CloseNotification`, `SetBadge`, the `progress` of `UpdateWindow`). The menu of a tray icon is read by an effect of the
reactive graph (`src/module/desktop.cpp`): it runs again when something it read changes (the entries, their texts and
states).

On the main thread the tray is the one of SDL (`SDL_CreateTray`: on Linux through libayatana-appindicator, loaded by SDL
when it is installed), the progress SDL's too (`SDL_SetWindowProgressState`). The notifications and the badge are in
`src/platform/desktop.h`: D-Bus on Linux (libdbus loaded at run time, a thread of its own reads the answers of the
server), WinRT on Windows (`desktopwindows.cpp`, C++/WinRT of the Windows SDK; the badge an overlay icon of
`ITaskbarList3`), UserNotifications and the tile of the dock on macOS (through the runtime of Objective-C). The answers
of the system come back as `events::TrayChosen` and `events::NotificationAnswered`.
