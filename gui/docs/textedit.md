# The text field

How a text is edited (U22 of the plan, [docs/GUI-PLAN.md](../../docs/GUI-PLAN.md)): the item `ui::TextEdit`, under the
controls `TextField`, `TextArea`, `SelectableLabel` and `SpinBox` ([controls.md](controls.md#fields)). The code is in
`src/items/textedit.h` (the item), `src/text/textdocument.h` (the text), `textsegments.h` (graphemes and words),
`textmask.h` (the masks) and `src/items/scenehost.h` (the clipboard and the timers). An application uses the controls;
the item alone is for an editor of its own:

```ikui
import ui;

// A page to write on, with the place of the cursor under it.
export component Notes : ui::Window {
    title: "Notes";
    width: 420.0;
    height: 300.0;

    ui::TextEdit {
        id: page;
        anchors.fill: parent;
        anchors.margins: 12.0;
        anchors.bottomMargin: 32.0;
        placeholder: "Write here";
    }
    ui::ScrollBar {
        anchors.right: parent.right;
        anchors.top: parent.top;
        anchors.bottom: parent.bottom;
        flickable: page;
    }
    ui::Text {
        id: place;
        x: 12.0;
        anchors.bottom: parent.bottom;
        anchors.bottomMargin: 8.0;
        text: $"Line {page.cursorLine + 1} of {page.lineCount}, column {page.cursorColumn + 1}";
    }
}

#[test]
fun writes() {
    ui::test::click("#page");
    ui::test::typeText("First line\nsecond");
    assert(ui::test::text("#place") == "Line 2 of 2, column 7");
    ui::test::pressKey("Ctrl+A");
    ui::test::pressKey("Ctrl+C");
    assert(ui::test::clipboard() == "First line\nsecond");
}
```

## The item

A `TextEdit` draws its text, the selection, the cursor and the placeholder, nothing around them. It **is a `Flickable`**
on its text: the wheel, a finger and a `ui::ScrollBar` scroll it, and the view follows the cursor when the user moves it or
writes, also in the flickables around the item. Without a height it is as high as its text. On one line (`multiline: false`)
it scrolls sideways, leaves the wheel to the page and the arrows up and down to the control around it, and goes back to
its start when the focus leaves it.

The positions are in characters, as `length()` and `substring()` count them, in the scripts; in C++ they are byte offsets
in UTF-8. They are always between two graphemes: an emoji with its modifiers is one step of the cursor and one
Backspace.

**The text of the program and the one of the user.** `text` is both: the user's changes notify it (`onEdited` runs, the
bindings that read it follow) without breaking a binding on it; `cursorPosition`, `selectedText`, `canUndo` follow in the
same way. A write of the program replaces only what differs, so that the cursor stays on what it was on, and forgets the
history; the same text changes nothing.

## The keys

| | Windows, Linux | macOS |
|---|---|---|
| a character, a line, a page | arrows, PageUp, PageDown | the same |
| a word | Ctrl+Left, Ctrl+Right (the start of the next) | Option+Left, Option+Right (the end of the word) |
| the ends of the line | Home, End | the same, Command+Left, Command+Right |
| the ends of the text | Ctrl+Home, Ctrl+End | the same, Command+Up, Command+Down |
| select | any of them with Shift; Ctrl+A | with Shift; Command+A |
| delete | Backspace, Delete; a word with Ctrl | the same; a word with Option, to the start of the line with Command+Backspace |
| clipboard | Ctrl+C, X, V; Ctrl+Insert, Shift+Delete, Shift+Insert | Command+C, X, V |
| history | Ctrl+Z; Ctrl+Y, Ctrl+Shift+Z | Command+Z, Command+Shift+Z |
| `onAccepted` | Return on one line, Ctrl+Return on more | Return, Command+Return |

In a text right to left the arrows go where they point. In a line of both directions the cursor goes by the order of the
text, so inside a run of the other direction it moves against the arrow (as in Qt and in Windows). With the keyboard in
another script the shortcuts are the keys in the same place. A handler of the program (`onKeyPressed`) sees the keys first
and lets go with `ignore()` the ones it does not want. Tab moves the focus, unless `tabInserts`.

**The mouse**: a click, a double click on a word, a triple click on a line, each extended by a drag (the view scrolls when
the pointer leaves it) and by Shift. On Linux the text selected with the mouse is the primary selection, which the middle
button pastes. A finger scrolls, a tap puts the cursor, a double tap selects a word. The menu of the right button comes
with the menus (U25).

**The history** undoes a word at a time, the deletions in a row together, a paste or a new line alone, and gives back the
selection there was.

## Input methods

A Japanese, Chinese or Korean input method (and the dead keys on some systems) **composes** a text before typing it. The
field shows it at the cursor, underlined, with a thicker line under the part being converted; it is not in `text` until
the method types its result, so a page never sees half a word. `composing` tells it (the placeholder goes away). The
keys pressed meanwhile are the input method's: the Return that chooses a candidate does not send a form. A click elsewhere
in the text, or the focus that leaves, make a text of what is composed.

The window of the candidates is the one of the system, next to the composition (`Item::textInputArea()` → the router of
the window → `SDL_SetTextInputArea`). The router starts the text input of the window for the item with the focus, and
starts it again when the focus goes to another field, so that a composition never moves from one to the other. A password
is never composed; `purpose: ui::TextPurpose::Number` asks for a keyboard of digits where it is on the screen.

## Limits on what is written

- `maximumLength`: the most characters; a paste is cut.
- `mask`: the shape of a text on one line, `##/##/####`: `#` a digit, `A` a letter, `N` one or the other, `*` any
  character, after a `\` the sign itself. What no place takes is not written, the other signs are written by the field,
  and deleted as any character. `maskFilled` tells that every place has its character.
- `readOnly`: the text can be selected and copied.
- `password`: a dot for each character. It is not copied, its words are not told by the keys, and the textual tree and
  the selectors of the tests see the dots. `text` has it, and so does a session recorded with `--record`.

They hold for what the user writes; the program writes any text.

## Styles

U29: pieces of the text can look different: a word in bold, a link underlined, the matches of a search behind a color,
the code in the colors of its syntax. The style of a piece is a `ui::SpanStyle`, a value: a `color`, a `background`
(drawn behind the piece, under the selection), a `weight`, `italic`, `underline`, `strikethrough`; what it leaves out is the
style of the text.

- **Marks**: `mark(start, end, style)` gives the characters from `start` to `end` the style, over the marks there
  before. Marks belong to the text: they move with it when the user writes before them, a character deleted loses its
  marks, and a character written among them has none. `unmark(start, end)` removes them (`unmark()`: all of them).
- **The colors of the syntax**: `syntax` is a `ui::Syntax`, a small lexer described by data: the words of each kind
  (keywords, types, constants), the comments to the end of a line and those of more lines (nested or not), the delimiters
  of the strings and of those of more lines, what is written just before a string (`r"..."`), numbers, the names that start
  with a capital letter as types, the names before `(` as functions, attributes (`#[` to `]`), and the `ui::SpanStyle` of
  each `ui::SyntaxKind`. A line is read from what the line before left open (a comment, a string): the paragraphs are
  colored as they come into view, and after a change only the lines that follow it until they are as before. The marks
  go over these colors.
- **Search**: `find(text, from, backwards, matchCase)` is where the text is next (in characters, -1 when it is nowhere),
  going on from the other end; without `matchCase` the letters are compared without their case (`Straße` finds
  `straße`; one letter for one: not `STRASSE`). It reads the whole text, as `text` does.

```ikizama
import ui;

const window = ui::Window(title: "Styles", width: 420.0, height: 160.0);
const code = ui::TextEdit(x: 10.0, y: 10.0, width: 400.0, height: 140.0, fontFamily: "monospace");
code.syntax = ui::Syntax(
    keywords: ["fun", "return", "if", "else"],
    lineComment: "//",
    blockComment: ("/*", "*/"),
    capitalizedTypes: true,
    styles: [
        (ui::SyntaxKind::Keyword, ui::SpanStyle(color: ui::color("#7c3aed"), weight: 600)),
        (ui::SyntaxKind::Comment, ui::SpanStyle(color: ui::color("#6b7280"), italic: true)),
        (ui::SyntaxKind::Number, ui::SpanStyle(color: ui::color("#b45309"))),
        (ui::SyntaxKind::Type, ui::SpanStyle(color: ui::color("#0e7490")))
    ]
);
code.text = "// The area of a circle.\nfun area(r : Real) {\n    return 3.14 * r * r;\n}";
window.content.add(code);
// The first match of "r" behind a yellow color.
const found = code.find("r", 30, matchCase: true);
code.mark(found, found + 1, ui::SpanStyle(background: ui::color("#fde68a")));
ui::quit();
```

`controls::TextArea` has `syntax` too; its `editor()` is the `ui::TextEdit` inside it, for the marks and the search. The
example editor (`gui/examples/editor/`) colors the files of Ikizama and searches in them.

## Large texts

The text is kept as its paragraphs (the pieces between two line feeds), in blocks of some hundreds with their totals: a
change touches one block. Each paragraph is laid out on its own, when it comes into view; the height of the others is an
estimate from the number of their characters, and when one is measured the view stays on what it shows, only the thumb
of the scroll bar moves. A text up to 64 KB is measured whole.

Measured on the user's machine (Release, GCC, `TextEditTests.Benchmark`, `IKIZAMA_GUI_BENCHMARK=1`), a text of 30 MB in
200,000 lines that wrap: 126 ms from `setText()` to the first frame, 0.18 ms for a character typed in the middle with its
frame, 4 ms for a new width. Reading `text` copies it (5 ms here): an editor of large files reads it to save it, not in a
binding; `controls::TextArea` copies it at each change, which is for notes, not for logs.

## Limits

- One caret at a boundary between two directions (as the layout, [text.md](text.md)).
- A single paragraph is laid out whole: a line of megabytes is slow to type in.
- A view of more than some hundreds of thousands of lines scrolls by steps of a pixel or more (the positions of the items
  are 32 bit numbers).
- A text without a height inside a page that scrolls is laid out whole: give a height to a large one.
- The colors of a syntax are those of a lexer of a line at a time: no regular expressions, no grammar; a string of one
  line that is not closed goes to its end.
- While an input method composes, the paragraph of the cursor is shown in one style; a password never has styles.
- The clipboard is text only; the selected text cannot be dragged (U26).
- The input methods are tested with the events of SDL; with a real one (IBus, Fcitx, Windows, macOS) by hand.

## Drag and drop

U26: the text selected is dragged (a press in the selection that moves; Ctrl copies it), and a field takes the texts dragged
onto it, also from other applications ([dragdrop.md](dragdrop.md#text-fields)).

## Tests

`gui/tests/textedittests.cpp`: the segments, the document against a plain string with random edits, the masks, then the
item with synthetic events (every key of the table, the mouse, the clipboard that answers late, the history with random
edits, the compositions, the scrolling, large texts). `WindowedTests.TextFieldUsesTheClipboardAndTheInputMethod` goes
through a window and the clipboard of SDL. The controls are in `gui/tests/apps/controls.iki`. A test of an application
uses `ui::test::typeText()`, `pressKey()`, `compose()`, `clipboard()` and `setClipboard()`
([testing.md](testing.md#using-the-application)): the keys are the ones of Windows and Linux on every system, the
clipboard is in memory, the caret does not blink.
