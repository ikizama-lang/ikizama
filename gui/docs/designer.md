# The core of the visual editor

The visual editor of the components (DU15 of the plan) works on the `.ikui` file and nothing else: there is no file of
the designer. Every action of the editor (put an object in a layout, move it, give a property its value, wrap objects in
a `ui::Row`) is a **change of the text**, the smallest one that does it. What the change does not touch keeps its
comments and its layout, and what it writes is laid out by the formatter in the style and at the column of its place. A
person writing the file by hand and the editor work on the same text, even together, and the undo is the editor's.

This page is about the core of the editor (U35): the objects of a file, the operations and the requests that the
language server answers for the editor. The preview in design mode ([tools.md](tools.md), "The preview") shows the
component, and the extension of VS Code connects the two (U36): how to use it is in the [guide](guide.md#the-visual-editor), how it
is made at the end of this page.

## The objects

The objects of a file are those of its components, in the semantic model of the language
(`SemanticModel::components()`). An object is named by its **path** in its component: `Counter/Column/Row/Button#2` is the
second `Button` written in that row. A path is made of the last part of the name of each class from the component down,
and `#2`, `#3`, ... after a path that an object before it already has. It is the same key that the hot reload, the preview
and the textual tree use for the origin of an item (`source=` with `drive`), so an object picked in the preview is an
object of the text.

A path does not change when the values of an object change, nor when an object after it is added or removed; it changes
when its own place does, or when an object of the same class with the same parent path is added before it. After every
operation the language server says the path of the object to select.

The objects in a `for` or in a branch of an `if` are children of the object around them, like those written in it.

## The operations

| Operation | What it writes |
|---|---|
| `insert` | a new object of a class (`ui::Text { }`) at a place, or the members written in `text` (what was copied: its `id`s already in the component get new names); with `import` (`controls`, `"card.ikui"`), the import of what the class needs when the file has not it, after the other imports |
| `remove` | the objects, with the comments on their own lines right above them and the one after them on their last line |
| `move` | the object to another place: in its parent (another order) or in another one |
| `setProperty` | `name: value;`: the value changed in place, or the property given after the other values of the object; a value with `target` names that object (`target` the label, `value` `right`: `label.right`), whose `id` is made when it has none (`parent` and `self` when it is one of them) |
| `setProperty` with `values` | several values of the object in one change (`{"x": "56.0", "y": "40.0"}`): those it has changed in place, the others written together after its values; a number is written as the type of its property writes it (`56.0` for a `real`, `2` for an `int`) |
| `addHandler` | `onOpened(times) { }`: the handler in the object, after its values, with the parameters of its signal (none for a method of the host, `onClicked { }`); refused when the object has it |
| `removeProperty` | the line of the property |
| `setId` | the `id` given (the first member of the object), or renamed with every use of it; without a name, one made from the class (`text`, `text2`) |
| `wrap` | the objects, one after another in the same parent, in a new object of a class |
| `unwrap` | the object replaced by its children (its own values go with it) |
| `duplicate` | a copy of the object right after it, its `id`s (and those of the objects inside it) renamed |

A **place** is an object and a position among the children written in it (its objects, `for` and `if`, in their order;
none: after the last one), or another object to go before (also one in a `for` or an `if`):

```json
{"parent": "Counter/Column", "index": 1}
{"before": "Counter/Column/Text"}
```

How the text changes:

- The canonical order of an object ([ikui.md](ikui.md), "For the tools") decides where a new member goes: its `id` first,
  its values after the values, a child after the children; an empty line separates the groups when there is none.
- In an object written on several lines, what is written takes new lines, laid out at the column of the members there.
  An object written on one line is laid out again (it stays on one line while it fits); a `for` or a branch without
  braces gets them (`for (x in xs) { ui::Item { } ui::Text { text: x; } }`).
- An object that is moved or copied keeps its comments; it is laid out at its new column. The object that loses its last
  child is written `{ }`, as the formatter writes it.
- Nothing else of the file changes: the edit that the language server answers is the lines that changed.

What is refused, with the reason: an object that is not in the file, the component itself as the object of `remove`,
`move`, `wrap`, `unwrap`, `duplicate` and `setId`, a move into the object itself, objects to wrap that are not one after
another, a name that is not one (`2x`), a name already used in the component, a handler named as a property
(`onClicked`), a value that is not an expression. **A file with syntax errors**: the operations work on the sound part.
An object whose `}` is missing, or around one whose `}` is missing, is refused; a change that cuts the text of an error,
or a copy of it, is refused; a change that replaces it whole (a new value for the broken one, the removal of the member)
is done.

**The language server checks** that what an operation makes compiles: it compiles the new text, and an operation that
adds an error (an object whose `id` is still used, a property that the class has not, an object that its parent cannot
take) is refused with that error and its line. While the file has syntax errors the compiler reports only those, so
only they are compared.

## The requests

The language server answers them on its compilation of the document; it says it has them in its capabilities,
`"experimental": {"ikuiDesigner": 1}`. Positions are those of LSP (lines from 0, characters in UTF-16 code units).

### `ikui/designer/model`

`{"textDocument": {"uri": ...}}` → the components of the document and their objects, in source order:

```json
{"version": 3, "components": [{"name": "Card", "range": {...}, "objects": [
  {"path": "Card/Text", "class": "ui::Text", "id": "caption", "parent": "Card", "range": {...}, "classRange": {...},
   "closed": true, "values": [{"name": "text", "value": "title", "literal": false, "range": {...}, "valueRange": {...}}],
   "handlers": [{"name": "onClicked", "range": {...}}], "children": [], "inside": "for"}]}]}
```

`literal` says that the value is a literal (`100.0`, `"Save"`, `true`): the panel changes it in a form, an expression is
code. `inside` (`for`, `if`, `elif`, `else`) is there for an object of a repeater or of a condition, `closed` is false
for an object whose `}` is missing.

### `ikui/designer/properties`

`{"textDocument": ..., "object": "Main/Card"}` → what the panel of the properties shows of an object: the properties
that it can be given (its class's, and for the component itself also its own), those of the groups as `anchors.fill`,
each with its type, its documentation and what the tools know of it; its value when the object gives it; its handlers.

```json
{"object": "Main/Card", "class": "Card", "id": "first", "properties": [
  {"name": "title", "type": "string", "group": "Text", "value": {"text": "\"Main\"", "literal": true, "range": {...}}},
  {"name": "width", "type": "real", "group": "Geometry", "default": "0.0", "minimum": 0.0, "step": 1.0}],
 "handlers": [{"name": "onOpened", "range": {...}}, {"name": "onClicked"}]}
```

`group`, `editor` (`color`, `font`, `file`, `multiline`), `default`, `minimum`, `maximum` and `step` are the metadata of
the property: for a property of an item those of the module (U10), for a property of a component the attribute
`#[ui::metadata("Text", minimum = 0.0)]` written before it. A handler with a `range` is written in the object; the
handler of a signal has the names of its `parameters`. For the editors of the panel (U36): `choices`, the values of a
property whose type is an enum (`["ui::TextWrap::None", "ui::TextWrap::Word"]`), and `suggestions`, the values of the
same type that the libraries the document imports share: the properties of their exported constants
(`controls::theme.accent`, `controls::theme.radius`).

### `ikui/designer/palette`

`{"textDocument": ...}` → the classes that can be objects in the document: the items and objects of the modules it
imports, the components of the file and of the modules and libraries it imports, and the components of the compiled
libraries of its search path that it does not import yet (with the `import` to give to `insert`). The name is the one to
write in the document:

```json
{"items": [{"name": "controls::Switch", "import": "controls", "library": "controls", "category": "Choices",
            "icon": "switch", "documentation": "On or off at once, as a switch on a wall: ...", "base": "controls::Choice"},
           {"name": "Card", "category": "Cards", "icon": "square", "base": "ui::Item"}]}
```

`category` and `icon` come from the attribute `#[ui::palette("Choices", icon = "switch")]` of a component (the icons are
names of [images.md](images.md)); a class without it has only its `library`.

### `ikui/designer/apply`

`{"textDocument": ..., "version": 3, "operation": {...}}` → `{"edit": <WorkspaceEdit>, "object": "Card/Text#2"}`, or
`{"refused": "<why>"}`. The edit has the version of the document (`documentChanges`), which the editor applies as one
change (one undo); `object` is the object to select after it (the parent of the first one after a `remove`). With
`version`, an operation on another version of the document is refused. An operation:

```json
{"kind": "insert", "place": {"parent": "Card", "index": 0}, "class": "controls::Button", "import": "controls"}
{"kind": "insert", "place": {"before": "Card/Text"}, "text": "ui::Text { text: \"copied\"; }"}
{"kind": "remove", "objects": ["Card/Text", "Card/Area"]}
{"kind": "move", "object": "Card/Area", "place": {"parent": "Card/Row", "index": 2}}
{"kind": "setProperty", "object": "Card/Text", "name": "anchors.left", "target": "Card/Image", "value": "right"}
{"kind": "removeProperty", "object": "Card/Text", "name": "width"}
{"kind": "setId", "object": "Card/Text", "name": "caption"}
{"kind": "wrap", "objects": ["Card/Text", "Card/Image"], "class": "ui::Row"}
{"kind": "unwrap", "object": "Card/Row"}
{"kind": "duplicate", "object": "Card/Text"}
{"kind": "setProperty", "object": "Card/Area", "values": {"x": 56, "y": 40, "label": "\"moved\""}}
{"kind": "addHandler", "object": "Main/Card", "name": "onOpened"}
```

(`"object": "..."` is the same as `"objects": ["..."]`.) An operation that is not one (an unknown `kind`, a negative
`index`) is the error `-32602`.

## For a module of the host

The metadata of the properties and the palette are the attributes of the module of the components that its
`NativeComponents` names (`metadata`, `palette`), with the parameters of `PropertyMetadata` (`group`, `editor`,
`minimum`, `maximum`, `step`) and `category`, `icon`; the module `ui` declares them, and an application that embeds the
library with its own items has them for its components too. The core is `ikizama/core/compiler/designer.h`, the requests
are in the language server (`src/core/lsp/src/designer.cpp`).

## Limits

- The index of a place counts the children written in the object (a `for` is one), not the items that it makes: the
  editor turns a position in the preview (`preview/insertion`) into a place of the text.
- A value is given to the object itself: not to the value of a state, nor to a `behavior`, nor to the initial value of a
  `property`.
- When a file has syntax errors, an operation that makes a semantic error is not refused by the language server (the
  compiler reports the syntax errors only).

## The editor in VS Code

The extension (`ikizama/editors/vscode/designer.js`, U36) puts the pieces together: the views Structure and Palette
(tree views) and Properties (a webview) of the container **Ikizama Designer** ask the language server with the requests
above, and the preview in design mode (`ikizama-gui --preview --design --stdio`) shows the component in a window of its
own next to VS Code. The selection is a list of paths shared by the Structure, the cursor of the text (the innermost
object around it) and the preview (`preview/select` with `paths`, `preview/selected`). Every action is an `apply`, whose
edit is applied to the editor of the document, so that the undo is the one of VS Code. The preview gets the new text at
once and reloads (a value changed: in place), and the object that the operation names is selected again. Nothing is
edited in the window of the preview: dragging and resizing there was tried (U36) and left out, the views do it better.
