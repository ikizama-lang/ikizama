# Errors of the GUI

The runtime errors of the library have their own codes, `U0001`–`U0999` (U14): the errors of the bindings, of the use of
the module `ui` outside of an application, and of the tests and the commands that drive an application. They are shown
as the errors of the language are, `error[U0001]: binding loop: ...`, and their codes are stable. The errors of the
language keep their codes ([the catalog of the language](../../ikizama/docs/errors.md)): a runtime error of a handler or
of the function of a binding is reported with its own (`E0500` for a division by zero), and a wrong argument to a
function of `ui` is `E0505`, as in the standard library.

Every code here is produced by at least one test (`GuiErrorCatalogTests`, `gui/tests/doctests.cpp`), and every code that
the library uses is here.

An error of a binding, of a handler or of a timer does not stop the application: it is reported (the log of
`ikizama-gui`; a failure of a test, which lists the errors of its handlers) and the application goes on.

| Codes         | What                                             |
|---------------|--------------------------------------------------|
| `U0001–U0005` | bindings and the module `ui`                     |
| `U0006–U0008` | the tests and the commands of `drive` (U12, U12b) |
| `U0017`       | the hot reload (U31)                             |
| `U0009–U0010` | the images and the icons (U05)                   |
| `U0011–U0015` | the animations, the states, the views, the dialogs (U15–U24) |
| `U0016`       | the actions and their shortcuts (U25)            |

## Bindings and the module

### U0001 — binding loop

The function of a binding reads, directly or through other bindings, the property it computes. The properties of the
loop are named in order (an item by its `name`, else its type and its reference in the textual tree); their bindings are
left as they are until the next change, so the values stay finite.

```ikizama
import ui;

const a = ui::Rectangle(name: "a");
const b = ui::Rectangle(name: "b");
a.properties.width.bind(() => b.width + 1.0);
b.properties.width.bind(() => a.width + 1.0);
```

```text
error[U0001]: binding loop: a.width -> b.width -> a.width
```

### U0002 — a binding that does not settle

A binding or a handler of changes is evaluated more than 100 times in one update: what it does changes what it reads
again and again (a handler of changes that writes the property it follows, with another value each time).

```text
error[U0002]: the binding of count does not settle: evaluated 100 times in one update (it changes what it reads)
```

### U0003 — the GUI is not there

A function of `ui` that needs the application of `ikizama-gui` was called by a program run another way: `ui::Window`,
`ui::after`, `ui::every`, `ui::run`, `ui::quit`. The functions of `ui::test` need the runner of the tests,
`ikizama-gui test`.

```text
error[U0003]: ui::Window needs an application of the GUI: run the script with ikizama-gui
```

### U0004 — `ui::run()` inside a handler

`ui::run()` runs the events of the application until it quits; a handler runs inside it already, and cannot run it again.

```text
error[U0004]: ui::run() is already running: a handler cannot run it again
```

### U0005 — a read-only property bound or written

A `ui::Property` of a read-only property of an item (`hovered`, `pressed`, `disabled`, ...) can be read and
followed (`onChanged()`), not written nor bound.

```text
error[U0005]: the property `hovered` of `ui::Item` is read-only: it cannot be bound
```

## Tests and commands

### U0006 — the application is not as expected

A function of `ui::test` or a command of `drive` found the application other than it expects: a selector that matches
no item, or more than one (with the closest candidates); an item covered by another, or disabled, where it should be
clicked; a wait that ran out of time; a textual tree different from its snapshot; problems of the layout
(`checkLayout()`).

```text
error[U0006]: no item matches the selector `"Sav"`: the closest are:
  @3 Text #save "Save" [16,16 32.4x16.94]
```

### U0007 — a test or a command that is not well formed

A selector that cannot be read, a command of `drive` that does not exist or lacks what it takes, a kind of problem of the
layout that is not one, a request of the MCP server without its program.

```text
error[U0007]: unknown command `frobnicate` (`help` lists them)
```

### U0008 — the application has ended

A command of `drive` or of the MCP server after the application ended (its last window closed, `ui::quit()`), or that
could not start; a handler of the application that called `os::exit()` during a test.

```text
error[U0008]: the application has ended
```

## Images

An image that cannot be shown is not an error of the program: the item stays empty, its `status` is `Error`, and the
reason goes to the log of the application (a warning, once per source).

### U0009 — an image that cannot be loaded

The file of a `ui::Image` or of a `ui::Icon` does not exist, cannot be read, or is not an image that the library reads
(PNG, JPEG, WebP, SVG, and the other formats of SDL3_image). A relative path is relative to the folder of the program
([images.md](images.md#where-the-files-are)).

```text
error[U0009]: cannot load the image: cannot read photos/cat.png: Couldn't open photos/cat.png: No such file or directory
```

### U0010 — no icon of that name

The source of a `ui::Icon` (or the `icon` of a `Button`) is a name, without a folder or an extension, that is not one of
the built-in icons ([images.md](images.md#icons)); the closest name is suggested.

```text
error[U0010]: no icon is named "serach": did you mean "search"?
```

### U0011 — no curve of that name

The curve of a `ui::Ease`, or of an animation (`curve: ...`), is not one of those of [animations.md](animations.md#curves):
the named curves, the keywords of CSS, or `cubic-bezier(x1, y1, x2, y2)` with the times between 0 and 1. The closest name
is suggested.

```text
error[U0011]: no curve is named "out-cubik": did you mean "out-cubic"?
```

### U0012 — a part of a group started by itself

An animation that is a part of a `ui::SequentialAnimation` or of a `ui::ParallelAnimation` runs when its group does: it
is not started, stopped or given `running` by itself; and the parts of a group are given while the group does not run,
each animation to one group ([animations.md](animations.md#groups)).

```text
error[U0012]: an animation that is a part of a group runs when its group does: start the group
```

### U0013 — no state of that name

The program chose a state (`card.state = "wide"`) that the item does not have: the names are those of its `states`
([states.md](states.md#the-current-state)); the empty text is none. The closest name is suggested. A name given before the
states exist is checked when the first state is entered.

```text
error[U0013]: no state is named "wdie": did you mean "wide"?
```

### U0014 — a view that has its rows already

A view shows the elements of one `for`. Two of them written side by side are the error `E0266` of the compiler; one that
comes with a condition while the view has another is this one. The elements of several lists go in one model, or each list
in a view of its own.

```text
error[U0014]: the view has rows already: one `for`, or one `setRows()`
```

### U0015 — a dialog of the system that cannot be shown

A `ui::FileDialog` or a `ui::MessageDialog` was asked and the system could not show it (on Linux: neither the portal of the
desktop nor `zenity` is there); it is then as one closed without choosing. In the tests, an answer that is not one of the
buttons of the message ([windows.md](windows.md#the-dialogs-of-the-system)).

```text
error[U0015]: the dialog cannot be shown: File dialog driver unsupported
```

## Actions

### U0016 — two actions for one shortcut

A key that nothing with the focus took is the shortcut of two actions or more at the same place: both in the window, or
both in the item with the focus ([menus.md](menus.md#shortcuts)). Neither runs. One action used by a menu item and a button
is one; two that do the same thing are one action used twice, and two that do different things need different keys (or a
`context: ui::ShortcutContext::Item`, which works only where the focus is).

```text
error[U0016]: the shortcut Ctrl+S is of 2 actions, "Save" and "Store": none of them runs
```

## The desktop

### U0018 — a notification that the system did not show

A `ui::Notification` was shown, and the system refused it: the server of the notifications of Linux did not answer (or is
not there), Windows refused the toast, macOS gave an error ([desktop.md](desktop.md#notifications)). The reason of the
system follows the message; the notification is then closed (`onClosed`). A system that has no notifications at all
(`ui::Notification::supported()` false) is not an error: the notification is closed at once.

```text
error[U0018]: the system did not show the notification "Export finished": The name org.freedesktop.Notifications was not
provided by any .service files
```

### U0019 — the folder of the application cannot be made

`ui::applicationFolder()` could not make the folder of the data of the application: the system refused it (a file where
a folder goes, no right to write there, a full disk), or the application has no name for the folder of the system (an
application in C++ that gives neither a folder nor a name, [desktop.md](desktop.md#the-folder-of-the-application)). The
reason follows the message.

```text
error[U0019]: the folder of the application cannot be made: cannot make the folder /home/me/notes/app: Not a directory
```

## The hot reload

### U0017 — the changes do not run

The command `reload` of `ikizama-gui drive` (or the tool of the MCP server) found that the program, with the changes of its
files, does not compile, or that its top level fails when it runs again ([tools.md](tools.md#hot-reload---watch)). The
application goes on as it was; the diagnostics follow the message.

```text
error[U0017]: the program does not run with the changes:
error[E0300]: mismatched types
 --> app.ikui:10:72
```
