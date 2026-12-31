# Drag and drop and the clipboard

How an application exchanges data with itself and with the other applications (U26): the data in several formats
(`ui::MimeData`), the clipboards of the system (`ui::clipboard()`), the items that take drops (`ui::DropArea`, the views of
rows, the text fields), the drags of the program (`ui::Drag`), the rows of a view moved by the user, and the drags that
go on to other applications. The example [dragdrop.ikui](../examples/dragdrop.ikui) uses all of it.

- [The data](#the-data)
- [The clipboard](#the-clipboard)
- [Drops](#drops)
- [Drags of the application](#drags-of-the-application)
- [The rows of a view](#the-rows-of-a-view)
- [Text fields](#text-fields)
- [To other applications](#to-other-applications)
- [In the tests](#in-the-tests)
- [How it works](#how-it-works)
- [Limits](#limits)

## The data

A `ui::MimeData` holds data in several formats, named by their MIME types, the best first: a receiver takes the first
one it understands. It is a value: `with()` gives another one.

| Format | Written | Read |
|---|---|---|
| a text, `text/plain;charset=utf-8` | `ui::MimeData(text: "Hello")` | `data.text` (none when there is none) |
| HTML, `text/html` | `html: "<b>Hello</b>"` | `data.html` |
| files, `text/uri-list` | `files: ["/home/me/notes.txt"]` (as `file://` links) | `data.files`, the paths as the system writes them (`C:\Users\me\notes.txt` on Windows) |
| links, `text/uri-list` | `uris: ["https://ikizama.dev"]` | `data.uris`, as written |
| an image, `image/png` | `image: bytes` (a PNG file) | `data.image` |
| a format of the program | `.with("application/x-card", bytes)`, `.withText(format, text)` | `data.get(format)`, `getText(format)` |

`data.formats` lists them, `data.has(format)` asks for one. Any name of the text that the systems use (`text/plain`,
`UTF8_STRING`, `TEXT`, `STRING`) is the text. The formats of the program are named `application/x-...`: other
applications do not take them (see [To other applications](#to-other-applications)).

## The clipboard

`ui::clipboard()` is the clipboard of the system (`ui::clipboard(primary: true)`: the text selected last, which the
middle button pastes on X11 and Wayland). It is written at once and read in a later event, when the system answers:

```text
ui::clipboard().setData(ui::MimeData(text: card.title).withText("application/x-card", card.id));
ui::clipboard().read(fun (data) { paste(data.getText("application/x-card") ?? data.text ?? ""); });
ui::clipboard().readText((text) => println(text));
```

`read()` takes the formats wanted (`formats: ["image/png"]`; none: all of them). What it holds is followed by the
bindings, also when another application changes it: `formats` and `hasText` (`enabled: ui::clipboard().hasText;` on a
button that pastes), `has(format)`. `setText()`, `clear()`. In the tests and headless the clipboard is in memory, empty
when a test starts.

## Drops

A `ui::DropArea` takes the drags whose data has one of its `keys` (formats; empty: any drag): those of the application
and the files and texts that the user drags from other applications. The handlers say where the drag is and what was
dropped; `onEntered` and `onMoved` may refuse it (`e.ignore()`: it goes to what is under the area) or choose the action
(`e.accept(ui::DropAction::Copy)`). While a drag that it takes is over it, `containsDrag`, `dragX`, `dragY` and
`dragAction` follow it.

The files that the user drops from another application can be read by the program without `--allow-read` (U29): the
user gave them, as with the [dialogs of the system](windows.md#the-dialogs-of-the-system). Only those: a drag of the
application, whose data comes from the program, gives nothing.

```ikui
import ui;
import controls;

use controls::Label;
use controls::theme;

// A card that is dragged: what it carries, and what was done with it.
component Card : ui::Rectangle {
    property title : string = "";
    width: 120.0;
    height: 48.0;
    radius: theme.radius;
    color: theme.accent;
    opacity: if (drag.active) 0.4 else 1.0;
    Label { anchors.centerIn: parent; text: title; color: theme.textOnAccent; }
    ui::Drag {
        id: drag;
        data: ui::MimeData(text: title);
        onFinished(action) {
            if (action == ui::DropAction::Move) {
                title = "(moved)";
            }
        }
    }
    ui::MouseArea { anchors.fill: parent; cursor: ui::Cursor::OpenHand; }
}

export component Main : controls::Window {
    width: 420.0;
    height: 200.0;
    property received : string = "Drop a card or a text here";

    Card { x: 16.0; y: 16.0; title: "Tea"; }
    Card { x: 16.0; y: 80.0; title: "Coffee"; }
    ui::Rectangle {
        x: 200.0;
        y: 16.0;
        width: 204.0;
        height: 168.0;
        radius: theme.radius;
        color: if (zone.containsDrag) theme.accent.mix(theme.surface, 0.8) else theme.surface;
        Label { anchors.centerIn: parent; text: received; }
        ui::DropArea {
            id: zone;
            anchors.fill: parent;
            keys: ["text/plain"];
            onDropped(e) {
                const source = e.source;
                received = (e.data.text ?? "") + (if (source is Card) " (a card)" else "");
            }
        }
    }
}
```

A drop **copies**, **moves** (the source removes what it gave) or **links**: the source says what it allows
(`supportedActions`), the user asks with the keys held (Ctrl copies, Shift moves, both link; Option and Option+Command on
macOS; nothing: the `proposedAction` of the source), the area takes the actions of its `acceptedActions`. The action done
goes back to the source (`onFinished(action)` of its `ui::Drag`).

**From other applications** SDL tells nothing of the data before the drop: before it `e.formats` is empty and `e.has()`
says yes for the text and the files, the only ones that can come; at the drop `e.data` has them (files as
`text/uri-list`, a text). An area of `keys: ["text/uri-list"]` over which a text is dropped refuses it then. They are
always copies.

## Drags of the application

A `ui::Drag` is written in the item it drags, with what it carries: a `ui::MouseArea` in the item (or the item itself)
starts it when its press moves past the threshold, and a Flickable around it no longer takes that press. A **copy of the
item** follows the pointer (`image`: another item, one made for it or one of a tree; `imageShown: false`: only the cursor,
for an item that its MouseArea moves itself with `drag.target`), held where it was pressed (`hotSpot`). The drag goes into
the other windows of the application where the system tells where they are (not on Wayland, nor headless); the copy goes
over them in a window of its own where the system has one, else in the window under the pointer. Escape cancels it, and so does releasing it where nothing takes it.

The data of the application is typed: the drop has the item it comes from, `e.source`, which `is` narrows to the class of
the program (`if (source is Card) { take(source.card); }`). A format of the program (`application/x-card`) tells the
areas which drags are theirs.

`drag.active` follows the drag (a binding that dims the item while it is dragged), `start()` starts it from a handler while
a button is held, `cancel()`, `enabled: false` leaves it to `start()`. Without components: `drag.attachTo(item)`.

## The rows of a view

A view of rows (`ui::ListView`, `GridView`, `TreeView`, `TableView`) with `reorderable: true` lets the user drag its rows
with the mouse: a copy of the row follows the pointer, the other rows make room for it where it would go (in a grid a
mark shows the place), and at the release a `ui::ListModel` moves the element; `onReordered(from, to)` tells it (another
model is changed there). Over another row a row takes its place; Escape puts it back.

A row dragged out of its view goes to what takes the format `application/x-ikizama-row`: another view with it in its
`dropKeys`, whose `onDropped(e, index)` says where it goes (before the row at `index`; `count`: at the end), and whose
`e.source` is what the row holds (`if (source is TaskRow) { tasks.insert(index, source.task); }`). The view it came from
is told what was done, `onDragFinished(index, action)`: after a `Move` it removes the element. `dropKeys` takes other
formats too (files, texts: `e.data`), between the rows. `dropIndex` and `draggedIndex` follow the drag; the textual tree
shows them (`dropAt=1`, `dragging=0`).

## Text fields

A `ui::TextEdit` (`controls::TextField`, `TextArea`) drags the text selected: a press in the selection that moves moves it
(into another field, or another place of the same one), with Ctrl copies it; a press in the selection that does not move
puts the caret there. A field takes the texts dragged onto it, also from other applications, where its caret would be
(shown while the text is over it). A field `readOnly` gives copies and takes nothing; a password is not dragged.

## To other applications

On **Linux** a drag of the application goes on to the other applications when the pointer leaves the windows of the
application and its data has a format for them (one that is not `application/x-...`): X11 through the XDND protocol,
Wayland through a data source of the compositor. The other application asks for the format it wants; the action it did
comes back to `onFinished`. Brought back over a window of the application it is a drag of the application again (its
source and its data). On Wayland the compositor draws the pointer only (no image), on X11 the cursor of the drag.

On **Windows and macOS** a drag stays in the application (SDL 3 has none to other applications): after the 1.0 of the
GUI. The drops of other applications work everywhere.

## In the tests

Everything works headless (DU14): the drags of the application with the mouse of the tests (`ui::test::dragTo(card,
zone)`, or `press()`, `hover()`, `release()`; `hover(..., modifiers: "Ctrl")` holds Ctrl while it moves, the action that
copies), the drops of other applications with `ui::test::drop(target, data, at)`, which returns the action done:

```text
assert(ui::test::drop("#files", ui::MimeData(files: ["notes.txt"])) == ui::DropAction::Copy);
ui::test::dragTo("TaskRow \"Call the bank\"", "#done");
assert(ui::test::clipboard() == "Buy coffee");
```

`ikizama-gui drive` has `drop <selector> [--file <path>]... [--text "..."] [--at x,y]` (the MCP server the tool `drop`),
`clipboard`, and the drags with `press`, `hover`, `release` or `drag ... to ...`. Headless the drags stay in their window
(no positions of the windows) and nothing goes to other applications.

## How it works

- `items/mimedata.h`: `MimeData`, no SDL; the main thread offers it to the clipboard of SDL (`SDL_SetClipboardData`, the
  text by all its names) and reads it (`SDL_GetClipboardData`); `SDL_EVENT_CLIPBOARD_UPDATE` tells the formats to the VM
  thread (`ClipboardState`, followed by the bindings). The items ask through their `SceneHost`.
- `items/dragdrop.h`: `DragInfo` (the drag as the targets see it), `DragEvent` (its decision is shared with the event of
  the script), `Item::acceptsDrops()` and `dragEnter`/`dragMove`/`dragLeave`/`dragDrop`; `InputRouter::dragOver()` gives a
  drag to the topmost item under the point that takes it (refused, to the one under it), `dragDrop()` the drop.
- The drops of the system: `SDL_EVENT_DROP_*` become a `DropInput` of the window (move, leave, drop: plain data), the files
  and the text of the drop wait in the host (`SceneHost::offerDropData()`/`takeDropData()`), as the tests give them.
- `items/drag.h`: `Drag` (what an item drags) and `DragSession`, one for the application (in the `SceneHost` of the VM
  thread): it follows the pointer of the window it started from (the router gives it the moves and the release, Escape and
  the modifiers), finds the window under the point (`SceneHost::screenPosition()`), shows the image and tells the source.
  The image is a `DragImageItem` whose node shows the node of the item (`NodeMirror`: its paint and its children, drawn by
  the render thread from the scene graph of the window of the item), in a window of its own (`SceneHost::openDragWindow()`,
  a passive popup window) or in the overlay of the window.
- `ItemView`: the drag of a row starts from the press filtered from the row (`filterChildPointerEvent()`), its source is
  what the row holds; the rows move by `ViewRow::m_shift`, animated, folded into the change of the model at the drop
  (`ItemModel::moveElement()`).
- `platform/dragout.h`: the drags to other applications (`commands::StartDrag` → `events::SystemDragFinished`): libX11
  and libwayland-client loaded at run time; X11 through the event hook of SDL, Wayland on a queue and a thread of ours
  (SDL reads the data of a drop on the main thread, waiting: ours must be answered from elsewhere).

## Limits

- Windows and macOS: no drags to other applications (after the 1.0).
- From other applications only files and texts come (what SDL gives), always as copies; their formats are not known
  before the drop.
- On Wayland a drag does not go from a window of the application to another one (the windows do not know where they are),
  unless its data goes to other applications too (then through the compositor); the drags to other applications have no
  image.
- The copy of an item is drawn as the item is: a change of the item while it is dragged shows at the next move.
- A view does not scroll by itself when a row is dragged to its edge.
- `ikizama-gui --record` does not record the drops of other applications.
