# Lists, grids, tables and trees

A **view** shows the elements of a list or of a model of any length (U23): it makes only the rows in sight and a few around
them, and gives the ones that go out of sight to the elements that come in. A hundred thousand rows start and scroll as
twenty do ([performance.md](performance.md)).

`ui::ListView` (rows of any height), `ui::GridView` (cells of one size), `ui::TableView` (cells in columns) and
`ui::TreeView` (the rows of a [tree](#trees)) are `ui::Flickable`s without a look; `controls::ListView`,
`controls::GridView`, `controls::TableView` and `controls::TreeView` are the same in the colors of the theme, with their
scroll bar and, for the table, its header ([controls.md](controls.md#lists)). Every member
is in the [reference](reference.md).

The code: `gui/src/items/itemview.h` (the views: which rows are made, their places, the selection, the keyboard, the
changes animated), `rowheights.h`, `indexranges.h`, `tableview.h`; `gui/src/module/models.h` (the models), `module/treemodel.cpp` (the trees) and
`module/views.h` (the rows made by the program).

```ikui
import controls;
import ui;

class Task {
    public const title : string;
    public const project : string;

    fun init(title : string, project : string) {
        this.title = title;
        this.project = project;
    }
}

export component Main : controls::Window {
    const tasks : ui::ListModel<Task> = ui::ListModel([Task("Buy milk", "Home"), Task("Call Ada", "Work")]);
    property shown : ui::Model<Task> = tasks.filtered((task) => task.title.toLower().contains(search.text.toLower()));

    width: 320.0;
    height: 300.0;

    controls::TextField { id: search; width: parent.width; placeholder: "Search"; }
    controls::ListView {
        id: list;
        anchors.fill: parent;
        anchors.topMargin: search.height + 8.0;

        for (index, task in shown) {
            controls::ListItem { text: $"{index + 1}. {task.title}"; detail: task.project; }
        }
        if (shown.count == 0) controls::Label { text: "Nothing to do."; }

        onActivated(index) { tasks.remove(shown.get(index)); }
    }
}
```

## The rows

In a component the rows are the `for` of the view: the syntax of the [repeaters](ikui.md#objects), over a `list<T>` or a
`ui::Model<T>`. A view has one (`E0266`), and what it writes is a row: its objects one under the other in a list, over each
other in a cell of a grid, **one per column** in a table.

The other objects of the view scroll with the rows: those written before the `for` are above them, those after it under
them (a condition for the empty list, a button that loads more). `header: titles;` names one that stays at the top.

**The element is followed.** The objects of a row are made once; when the row is given to another element, or the element is
replaced in the model, the names of the `for` change as the properties of a component do, and only what reads them is
computed again. In a handler they are the element of now:

```text
for (index, task in tasks) TaskRow {
    title: $"{index + 1}. {task.title}";          // again at each element, and when a row comes in above
    onClicked { open(task); }                     // the one the row shows when it is clicked
}
```

They cannot be written (`E0206`): change the element in the model. The fields read must be `const`, or properties of a
component used as a value (`property done : bool`): a `var` changes without a word (`W0012`), and `tasks.touch(index)` says
that it did.

**What a row keeps for itself goes to the next element.** A property of the row that does not follow the element (it is
open, the text typed in it) stays with the objects, not with the element: a row opened, then scrolled away, would come back
open for another one. Keep such a state in the element, or in a map of the page; or give the view `reuseItems: false`, and
each row is made for its element and thrown away after it. A row that has the focus of the keyboard inside it, or the
pointer pressed, is never given away.

**The heights** of the rows of a list are those of what they hold, measured when they are made; the others count as the
average of those (`estimatedRowHeight` before the first one). When a measure changes what is above the first row in sight
the view does not move; `contentY` and `contentHeight` do.

**From a program** without components, `view.setRows(model, make)`: the function makes the item of a row from two
`ui::Property`, the element and its index, which its bindings follow:

```ikizama
import ui;

const window = ui::Window(title: "Numbers", width: 200.0, height: 300.0);
const numbers = ui::ListModel(range(0, 100000));
const view = ui::ListView(width: 200.0, height: 300.0);
view.setRows(numbers, fun (number, index) {
    const label = ui::Text(height: 24.0);
    label.properties.text.bind(() => $"{index.value}: {number.value * number.value}");
    return label;
});
window.content.add(view);
```

## The models

| | |
|---|---|
| `ui::ListModel<T>` | its own elements: `append`, `insert`, `set`, `removeAt`, `removeAll(indexes)`, `removeWhere`, `move`, `replace`, `clear`, ... |
| `model.filtered(keep)` | the elements of the model that the function keeps |
| `model.sorted(key, descending)` | its elements in the order of a key; `sortBy(key, descending)` gives it another one |
| `ui::TreeModel<T>` | the elements shown of a [tree](#trees) |
| `ui::Model<T>` | what they all are: `count`, `get(index)`, `indexOf(value)`, `items` (a `list<T>`), `filtered`, `sorted` |

A model tells its changes one by one (a range that came, went or moved), so the rows of the elements that stay are not
touched, the selection follows them, and the view animates the change. `replace(list)` finds by itself what changed between
the two lists. A `list<T>` in a `for` does the same at each change: good for some thousands of elements; a model does not
compare them.

**Made from another model**, nothing is copied: a filter keeps the indexes of its elements, a sort their order, and a change
of the source costs the elements that changed. They follow also the properties that their function reads (`search.text`
above, or `task.done` of an element that is a component without a base class). A sort is stable: `tasks.sorted((t) =>
t.title).sorted((t) => t.project)` is by project, then by title.

```ikizama
import io;
import ui;

const words = ui::ListModel(["fig", "apple", "kiwi"]);
const long = words.filtered((word) => word.length() > 3).sorted((word) => word);
words.appendAll(["plum", "date"]);
io::println($"{long.count}: {long.items.join(" ")}"); // 4: apple date kiwi plum
```

A model kept by a component is a `const` field, or a property when it can be another one or when its function reads the
properties of the component (`property shown : ui::Model<Task> = tasks.filtered((task) => task.done == done)`: a field
cannot, `E0220`). An ordinary repeater goes over a model too (`ui::Column { for (tag in tags) ... }`), and makes
every object.

An application written in C++ gives its own models to the views: a `HostModel` is a `ui::Model<T>` whose elements the
application makes when a view first asks for them ([embedding.md](embedding.md), "Models of the application").

## Moving the rows

U26: `reorderable: true` lets the user drag the rows to other places and to other views, `dropKeys` takes other drags
between the rows; `onReordered(from, to)`, `onDropped(e, index)`, `onDragFinished(index, action)`
([dragdrop.md](dragdrop.md#the-rows-of-a-view)).

## The selection and the keyboard

| | |
|---|---|
| `currentIndex` | the row that the keyboard is on, -1 for none; written, the row comes into sight |
| `selectionMode` | `Single` (the default: the current row is the one selected), `Multiple`, `None` |
| `selectedIndexes`, `isSelected(index)` | the rows selected, which a binding can follow; `select`, `deselect`, `selectRange`, `selectAll`, `clearSelection` |
| `onActivated(index)` | a double click, or Return; `activateOnClick: true`: a click |
| `scrollToIndex(index, position, animated)` | `ui::RowPosition::Visible`, `Start`, `Center` or `End` |

What the user chooses changes `currentIndex` and leaves its binding: `currentIndex: chosen; onCurrentIndexChanged(index) {
chosen = index; }`. A click on an item of the row that takes it (a button) is the item's and selects nothing.

With the pointer, in a `Multiple` view, Ctrl (Command on macOS) adds a row or takes it away and Shift extends the selection.
With the keyboard: the arrows, PageUp, PageDown, Home and End move, Shift extends, Ctrl moves without selecting, Space
selects, Ctrl+A selects everything. With `None` the same keys scroll. When rows come and go the selection stays on its
elements; the current row that goes leaves its place to the one after it.

## Sections

`section` gives the name of the section of the row at an index; the rows of a section are together in the model (sort it by
the section). Its title goes above its first row, and stays at the top of the view while its rows are there; `sectionHeader`
makes it from the name (without one, the name in bold):

```text
controls::ListView {
    section: (index) => byName.get(index).name.substring(0, 1);
    for (contact in byName) controls::ListItem { text: contact.name; }
}
```

## Tables

The columns are objects written in the table, the objects of the `for` the cells of a row, in their order:

```ikui
import controls;
import ui;

class File {
    public const name : string;
    public const size : int;

    fun init(name : string, size : int) {
        this.name = name;
        this.size = size;
    }
}

export component Main : controls::Window {
    const files : ui::ListModel<File> = ui::ListModel([File("notes.txt", 12), File("photo.png", 830)]);
    property sorted : ui::SortedModel<File> = files.sorted((file) => file.name);

    width: 360.0;
    height: 200.0;

    controls::TableView {
        anchors.fill: parent;
        sortColumn: 0;
        ui::TableColumn { title: "Name"; stretch: 1.0; sortable: true; }
        ui::TableColumn { title: "Size"; width: 90.0; alignment: ui::Alignment::End; sortable: true; }
        for (file in sorted) {
            controls::Label { text: file.name; }
            controls::Label { text: $"{file.size}"; }
        }
        onSorted(column, descending) {
            if (column == 0) {
                sorted.sortBy((file) => file.name, descending);
            }
            else {
                sorted.sortBy((file) => file.size, descending);
            }
        }
    }
}
```

A `ui::TableColumn` has a `width`, or a `stretch` that shares what the others leave (never less than `minimumWidth`: then
the table scrolls sideways); `alignment` places the cells narrower than it, `visible` takes it away. The header of
`controls::TableView` sorts by a column that is `sortable` and changes the width of one that is `resizable`: the table says
which column (`sortColumn`, `sortDescending`, `onSorted`), the program sorts its model.

## Trees

A `ui::TreeModel<T>` is made of the elements at the top and of a function that gives the ones inside an element: a `list<T>`
or a `ui::Model<T>`. As a model it has a row for each element shown, those inside an open one after it, so that any view
shows it; a **`TreeView`** indents the rows and gives an arrow to the ones that open, and so does a **`TableView`**, in its
first column:

```ikui
import controls;
import ui;

class Folder {
    public const name : string;
    public const folders : ui::ListModel<Folder>;

    fun init(name : string, folders : list<Folder> = []) {
        this.name = name;
        this.folders = ui::ListModel(folders);
    }
}

const music = Folder("Music", [Folder("Jazz", [Folder("1959")]), Folder("Folk")]);

export component Main : controls::Window {
    const tree : ui::TreeModel<Folder> = ui::TreeModel([music, Folder("Pictures")], (folder) => folder.folders);

    width: 300.0;
    height: 240.0;

    controls::TreeView {
        anchors.fill: parent;
        for (index, folder in tree) controls::ListItem {
            text: folder.name;
            icon: if (tree.isExpanded(index)) "folder-open" else "folder";
        }
        // A double click, or Return: as the arrow.
        onActivated(index) { tree.toggle(index); }
    }

    onCompleted { tree.expand(0); }
}
```

A click on the arrow opens and closes a row without selecting it. With the keyboard Right opens the current row, then goes to
the first one inside it; Left closes it, then goes to the one it is in (right to left they are exchanged). When a row that has
the current one inside it is closed, it becomes the current one. `indentation` and `arrowColor` are the look of the levels.

| | |
|---|---|
| `isExpanded(index)`, `hasChildren(index)`, `depth(index)`, `parentIndex(index)` | about the row at an index; a binding follows them |
| `expand(index)`, `collapse(index)`, `toggle(index)` | open and close it |
| `expandAll(levels)`, `collapseAll()` | everything, or the first levels |
| `reveal(value, through)` | opens what an element is in and gives its index: `view.currentIndex = tree.reveal(file)` |
| `roots` | the elements at the top: those that are in both the old and the new ones stay open |
| `touch(index)`, `refresh()` | what is inside an element, or all of them, is asked again |

**When the function is called.** For an element that is opened, and for each one in sight, to know whether it has an arrow.
When asking is slow (the files of a folder), or a tree has no end, give `hasChildren` too, which only says whether there is
something inside: `ui::TreeModel(folders, (f) => read(f), hasChildren: (f) => f.isFolder)`; then the function is called only for
the elements that are opened. The model that it gives may be filled later: the row opens when something comes.

**What changes is followed**: the changes of a model given by the function, and the properties that the function reads. A list
kept in a plain field is asked again when its row is opened again, or with `touch(index)` and `refresh()`. What stays keeps
its rows, and is as open as it was: also what was open inside a row that was closed, and an element that goes and comes back.

**Found, sorted**: `filtered()` and `sorted()` of the tree itself work on its rows, without their levels. To find or to sort in
each branch do it in the function, which is called again when what it reads changes; what is found is opened by
`expandAll()`:

```text
property tree : ui::TreeModel<Entry> = ui::TreeModel(project.entries, (folder) => folder.entries
    .filtered((entry) => entry.has(search.text))
    .sorted((entry) => entry.name));
```

`gui/examples/project.ikui` does both, in a list and in a table over the same tree.

## How the changes are seen

`changeMotion: ui::Ease(180);` animates what a change of the model does: the rows go to their new places, those that come
appear, those that go fade (the controls do it, unless the user asks for less motion; `none` by default). `followEnd: true`
keeps a view that is at its end there when rows are added, until the user scrolls up: a log, a chat.

The background of the rows is `selectionColor`, `hoverColor`, `alternateColor` (every other row), with the corners
`rowRadius`; the outline of the current row while the keyboard is on the view is `focusColor`. A `ui::ScrollBar` written in a
view (or in any `ui::Flickable`) is its own, at its edge; `gutter` keeps the rows clear of it.

In the textual tree a row is `ListRow`, `GridCell`, `TableRow` or `TreeRow` with its states `selected` and `current` (`click
ListRow:nth(2)`, `find ListRow:current`), the title of a section `SectionHeader`. In a tree it is `expanded` or `collapsed` too
when there is something inside it, with its `depth`, and its arrow is a `RowArrow` (`click TreeRow "Music" >> RowArrow`). The rows out of sight do not exist for the
tests: `view.scrollToIndex()` or the keyboard bring them.

## Limits

- The rows of a union (`for (row in rows)` with `rows : list<Task | Title>`) are not narrowed by `is`: use a `match`, which
  gives a name to the value.
- An item in a row that takes the focus is brought into sight under the title of its section, not clear of it.
- With hundreds of thousands of selected rows, `selectedIndexes` makes a list of as many numbers at each read.
- The rows of a tree that fade while their branch closes ask about their index, which is already of another row: what they show
  of `isExpanded(index)` may change while they go.
