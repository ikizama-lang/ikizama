// U22: the text field without a GPU: TextEdit with synthetic input (DU14): typing, the caret by grapheme, word, line and page, bidi,
// the selection with the mouse and the keyboard, the clipboard, the history, the limits, passwords, the input method, the
// scrolling that follows the caret, and large texts. Benchmark: IKIZAMA_GUI_BENCHMARK=1.
#include "texteditor.h"

#include "items/scene.h"
#include "items/scenehost.h"
#include "items/textedit.h"
#include "items/treedump.h"
#include "textfonts.h"
#include "window/sdlinput.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

// The field.

TEST(TextEditTests, TypesAtTheCaret)
{
    Editor editor;
    editor.type("not for it");
    EXPECT_EQ(editor.shown(), "|");
    editor.focus();
    editor.type("Hello").key(keys::Return).type("world");
    EXPECT_EQ(editor.shown(), "Hello\nworld|");
    EXPECT_EQ(editor.edits, 3);
    editor.key(keys::Left).key(keys::Left).type("X");
    EXPECT_EQ(editor.shown(), "Hello\nworX|ld");
    editor.key(keys::Backspace).key(keys::Delete);
    EXPECT_EQ(editor.shown(), "Hello\nwor|d");
    // Across the line feed.
    editor.key(keys::Home).key(keys::Left);
    EXPECT_EQ(editor.shown(), "Hello|\nword");
    editor.key(keys::Delete);
    EXPECT_EQ(editor.shown(), "Hello|word");
}

TEST(TextEditTests, DeletesByGrapheme)
{
    Editor editor;
    editor.focus();
    editor.type("a👨‍👩‍👧e\xCC\x81🇮🇹");
    editor.key(keys::Backspace);
    EXPECT_EQ(editor.field->text(), "a👨‍👩‍👧e\xCC\x81");
    editor.key(keys::Backspace);
    EXPECT_EQ(editor.field->text(), "a👨‍👩‍👧");
    editor.key(keys::Left);
    EXPECT_EQ(editor.field->cursorPosition(), 1u);
    editor.key(keys::Delete);
    EXPECT_EQ(editor.field->text(), "a");
}

TEST(TextEditTests, MovesByWordsLinesAndPages)
{
    Editor editor({200, 100});
    editor.field->setText("one two\nthree four\n\nlast");
    editor.focus();
    EXPECT_EQ(editor.shown(), "|one two\nthree four\n\nlast");
    editor.key(keys::Right, Control);
    EXPECT_EQ(editor.field->cursorPosition(), 4u);
    editor.key(keys::Right, Control).key(keys::Right, Control);
    EXPECT_EQ(editor.field->cursorPosition(), 8u);
    editor.key(keys::Left, Control).key(keys::Left, Control);
    EXPECT_EQ(editor.field->cursorPosition(), 4u);
    // Down and up keep the column across shorter lines.
    editor.key(keys::Down).key(keys::End);
    EXPECT_EQ(editor.field->cursorPosition(), 18u);
    editor.key(keys::Down);
    EXPECT_EQ(editor.field->cursorPosition(), 19u);
    editor.key(keys::Down);
    EXPECT_EQ(editor.shown(), "one two\nthree four\n\nlast|");
    editor.key(keys::Up).key(keys::Up);
    EXPECT_EQ(editor.field->cursorPosition(), 18u);
    // Past the first and the last line: their ends.
    editor.key(keys::Home).key(keys::Up);
    EXPECT_EQ(editor.field->cursorPosition(), 0u);
    editor.key(keys::Up);
    EXPECT_EQ(editor.field->cursorPosition(), 0u);
    editor.key(keys::End, Control);
    EXPECT_EQ(editor.field->cursorPosition(), editor.field->document().size());
    editor.key(keys::PageUp);
    EXPECT_EQ(editor.field->document().placeOf(editor.field->cursorPosition()).paragraph, 0u);
    // Words deleted.
    editor.field->setText("one two three");
    editor.field->setCursorPosition(7);
    editor.key(keys::Backspace, Control);
    EXPECT_EQ(editor.shown(), "one | three");
    editor.key(keys::Delete, Control);
    EXPECT_EQ(editor.shown(), "one |");
}

TEST(TextEditTests, WrappedLines)
{
    Editor editor({100, 100});
    editor.field->setText("several words that wrap in more lines");
    editor.focus();
    const float line = editor.field->cursorRect().height;
    editor.key(keys::End);
    // Before the space the line wraps at.
    const std::size_t end = editor.field->cursorPosition();
    EXPECT_GT(end, 5u);
    EXPECT_EQ(editor.field->text()[end], ' ');
    EXPECT_EQ(editor.field->cursorRect().y, 0);
    editor.key(keys::Down).key(keys::Home);
    EXPECT_EQ(editor.field->cursorPosition(), end + 1);
    EXPECT_EQ(editor.field->cursorRect().y, line);
    // Without a space: the end of a line is the start of the next one, and the caret knows which one it is on.
    editor.field->setText("漢字漢字漢字漢字漢字漢字漢字漢字");
    editor.key(keys::Home, Control).key(keys::End);
    const std::size_t wrapped = editor.field->cursorPosition();
    EXPECT_EQ(editor.field->cursorRect().y, 0);
    EXPECT_GT(editor.field->cursorRect().x, 60);
    editor.key(keys::End);
    EXPECT_EQ(editor.field->cursorPosition(), wrapped);
    editor.key(keys::Right);
    EXPECT_EQ(editor.field->cursorPosition(), wrapped + 3);
    EXPECT_EQ(editor.field->cursorRect().y, editor.field->cursorRect().height);
    editor.key(keys::Left);
    EXPECT_EQ(editor.field->cursorPosition(), wrapped);
    EXPECT_EQ(editor.field->cursorRect().x, 0);
    // A click past the end of the line stays on it.
    editor.click({98, 5});
    EXPECT_EQ(editor.field->cursorPosition(), wrapped);
    EXPECT_EQ(editor.field->cursorRect().y, 0);
}

TEST(TextEditTests, RightToLeft)
{
    Editor editor;
    // "shalom olam" in Hebrew.
    const std::string text = "שלום עולם";
    editor.field->setText(text);
    editor.focus();
    // It starts on the right, and Left goes on.
    EXPECT_GT(editor.field->cursorRect().x, 190);
    editor.key(keys::Left);
    EXPECT_EQ(editor.field->cursorPosition(), 2u);
    editor.key(keys::Right);
    EXPECT_EQ(editor.field->cursorPosition(), 0u);
    editor.key(keys::Left, Control);
    EXPECT_EQ(editor.field->cursorPosition(), std::string("שלום ").size());
    editor.key(keys::End);
    EXPECT_EQ(editor.field->cursorPosition(), text.size());
    EXPECT_LT(editor.field->cursorRect().x, 160);
    // The spaces at its end are on its left.
    const float before = editor.field->cursorRect().x;
    editor.type("  ");
    EXPECT_LT(editor.field->cursorRect().x, before);
    // Both directions in a line: each position has its place, every character is reached.
    editor.field->setText("abc שלום def");
    editor.key(keys::Home, Control);
    int steps = 0;

    while (editor.field->cursorPosition() < editor.field->document().size() && steps < 50) {
        editor.key(keys::Right);
        ++steps;
    }

    EXPECT_EQ(steps, 12);
}

TEST(TextEditTests, SelectsWithTheKeyboard)
{
    Editor editor;
    editor.focus();
    editor.type("one two three");
    editor.key(keys::Left, Control | Shift);
    EXPECT_EQ(editor.shown(), "one two [|three]");
    editor.type("four");
    EXPECT_EQ(editor.shown(), "one two four|");
    editor.key(keys::Home, Shift);
    EXPECT_EQ(editor.shown(), "[|one two four]");
    // An arrow goes to the side of the selection it points to.
    editor.key(keys::Right);
    EXPECT_EQ(editor.shown(), "one two four|");
    editor.key(keys::character('a'), Control);
    EXPECT_EQ(editor.shown(), "[one two four|]");
    editor.key(keys::Left);
    EXPECT_EQ(editor.shown(), "|one two four");
    editor.key(keys::Right, Shift).key(keys::Right, Shift).key(keys::Backspace);
    EXPECT_EQ(editor.shown(), "|e two four");
}

TEST(TextEditTests, SelectsWithTheMouse)
{
    Editor editor({300, 100});
    editor.field->setText("one two three\nsecond line");
    editor.click(editor.at(5));
    EXPECT_TRUE(editor.field->hasActiveFocus());
    EXPECT_EQ(editor.field->cursorPosition(), 5u);
    editor.click(editor.at(9), 1, Shift);
    EXPECT_EQ(editor.shown(), "one t[wo t|]hree\nsecond line");
    editor.click(editor.at(5), 2);
    EXPECT_EQ(editor.shown(), "one [two|] three\nsecond line");
    editor.click(editor.at(5), 3);
    EXPECT_EQ(editor.shown(), "[one two three|]\nsecond line");
    // A drag, by characters (U26: a press in the selection would drag its text: none first).
    editor.click(editor.at(0));
    editor.pointer(PointerInput::Kind::Press, editor.at(4));
    editor.pointer(PointerInput::Kind::Move, editor.at(16));
    EXPECT_EQ(editor.shown(), "one [two three\nse|]cond line");
    editor.pointer(PointerInput::Kind::Move, editor.at(1));
    EXPECT_EQ(editor.shown(), "o[|ne ]two three\nsecond line");
    editor.pointer(PointerInput::Kind::Release, editor.at(1));
    // By words after a double click, also backwards.
    editor.pointer(PointerInput::Kind::Press, editor.at(5), 2);
    editor.pointer(PointerInput::Kind::Move, editor.at(10), 2);
    EXPECT_EQ(editor.shown(), "one [two three|]\nsecond line");
    editor.pointer(PointerInput::Kind::Move, editor.at(1), 2);
    EXPECT_EQ(editor.shown(), "[|one two] three\nsecond line");
    editor.pointer(PointerInput::Kind::Release, editor.at(1), 2);
}

TEST(TextEditTests, PrimarySelection)
{
    Editor editor({300, 100});
    editor.field->setText("one two three");
    editor.click(editor.at(5), 2);
    EXPECT_EQ(editor.host.clipboard(ClipboardKind::Primary), "two");
    EXPECT_EQ(editor.host.clipboard(), "");
    const Point end = editor.at(13);
    editor.pointer(PointerInput::Kind::Press, end, 1, modifiers::None, buttons::Middle);
    editor.pointer(PointerInput::Kind::Release, end, 1, modifiers::None, buttons::Middle);
    EXPECT_EQ(editor.shown(), "one two threetwo|");
    editor.host.given.primarySelection = false;
    editor.pointer(PointerInput::Kind::Press, end, 1, modifiers::None, buttons::Middle);
    editor.pointer(PointerInput::Kind::Release, end, 1, modifiers::None, buttons::Middle);
    EXPECT_EQ(editor.shown(), "one two threetwo|");
}

TEST(TextEditTests, Clipboard)
{
    Editor editor;
    editor.focus();
    editor.type("one two").key(keys::Left, Control | Shift).key(keys::character('c'), Control);
    EXPECT_EQ(editor.host.clipboard(), "two");
    editor.key(keys::character('x'), Control);
    EXPECT_EQ(editor.shown(), "one |");
    editor.key(keys::character('v'), Control).key(keys::Insert, Shift);
    EXPECT_EQ(editor.shown(), "one twotwo|");
    // The keys of another script: the place of the key.
    editor.key(0x444, Control, 4);
    EXPECT_EQ(editor.shown(), "[one twotwo|]");
    editor.key(0x441, Control, 6);
    EXPECT_EQ(editor.host.clipboard(), "one twotwo");
    // Nothing selected: the clipboard stays.
    editor.key(keys::Right).key(keys::character('c'), Control);
    EXPECT_EQ(editor.host.clipboard(), "one twotwo");
    // The line ends of other systems.
    editor.field->setText("");
    editor.host.setClipboardText(ClipboardKind::Clipboard, "a\r\nb");
    editor.key(keys::character('v'), Control);
    EXPECT_EQ(editor.field->text(), "a\nb");
    Editor line({200, 0}, false);
    line.focus();
    line.host.setClipboardText(ClipboardKind::Clipboard, "a\r\nb");
    line.key(keys::character('v'), Control);
    EXPECT_EQ(line.field->text(), "a b");
}

TEST(TextEditTests, PasteThatArrivesLate)
{
    Editor editor;
    editor.focus();
    editor.host.late = true;
    editor.host.setClipboardText(ClipboardKind::Clipboard, "PASTE");
    editor.type("ab").key(keys::Left).key(keys::character('v'), Control).type("xy");
    EXPECT_EQ(editor.shown(), "axy|b");
    editor.host.answer();
    editor.frame();
    EXPECT_EQ(editor.shown(), "aPASTExy|b");
    // What the paste was to replace is gone already.
    editor.key(keys::character('a'), Control).key(keys::character('v'), Control).type("z");
    editor.host.answer();
    EXPECT_EQ(editor.shown(), "PASTEz|");
    // A change before it moves it.
    editor.key(keys::character('v'), Control);
    editor.field->remove(0, 2);
    editor.host.answer();
    EXPECT_EQ(editor.field->text(), "STEzPASTE");
    // The field is gone when the text comes.
    editor.key(keys::character('v'), Control);
    editor.field->removeFromParent();
    editor.field.reset();
    editor.host.answer();
}

TEST(TextEditTests, History)
{
    Editor editor;
    editor.focus();
    EXPECT_FALSE(editor.field->canUndo());
    editor.typeKeys("one two three");
    // A word at a time.
    editor.key(keys::character('z'), Control);
    EXPECT_EQ(editor.shown(), "one two |");
    editor.key(keys::character('z'), Control);
    EXPECT_EQ(editor.shown(), "one |");
    EXPECT_TRUE(editor.field->canRedo());
    editor.key(keys::character('y'), Control);
    EXPECT_EQ(editor.shown(), "one two |");
    editor.key(keys::character('z'), Control | Shift);
    EXPECT_EQ(editor.shown(), "one two three|");
    EXPECT_FALSE(editor.field->canRedo());
    // The deletions together, and the caret back where it was.
    editor.key(keys::Backspace).key(keys::Backspace).key(keys::Backspace);
    EXPECT_EQ(editor.shown(), "one two th|");
    editor.key(keys::character('z'), Control);
    EXPECT_EQ(editor.shown(), "one two three|");
    editor.key(keys::Home).key(keys::Delete).key(keys::Delete);
    editor.key(keys::character('z'), Control);
    EXPECT_EQ(editor.shown(), "|one two three");
    // What replaced a selection gives it back.
    editor.key(keys::End, Shift).type("new");
    editor.key(keys::character('z'), Control);
    EXPECT_EQ(editor.shown(), "[one two three|]");
    // A new change forgets what was undone; a text of the program everything.
    editor.key(keys::Right).type("!");
    EXPECT_FALSE(editor.field->canRedo());
    editor.field->setText("other");
    EXPECT_FALSE(editor.field->canUndo());
    editor.key(keys::character('z'), Control);
    EXPECT_EQ(editor.field->text(), "other");
}

TEST(TextEditTests, HistoryOfRandomEdits)
{
    std::mt19937 random(11);
    Editor editor;
    editor.focus();
    std::vector<std::string> states{""};

    for (int turn = 0; turn < 300; ++turn) {
        const std::size_t size = editor.field->document().size();
        editor.field->select(random() % (size + 1), random() % (size + 1));
        static const std::vector<std::string> Pieces{"x", "two words", "\n", "é漢", "a\nb\nc"};

        if (editor.field->insert(random() % 4 == 0 ? std::string() : Pieces[random() % Pieces.size()])) {
            states.push_back(editor.field->text());
        }
    }

    for (std::size_t index = states.size() - 1; index > 0; --index) {
        ASSERT_EQ(editor.field->text(), states[index]);
        editor.field->undo();
    }

    EXPECT_EQ(editor.field->text(), "");
    EXPECT_FALSE(editor.field->canUndo());

    for (std::size_t index = 1; index < states.size(); ++index) {
        editor.field->redo();
        ASSERT_EQ(editor.field->text(), states[index]);
    }
}

TEST(TextEditTests, TextOfTheProgram)
{
    Editor editor;
    editor.focus();
    editor.type("hello world");
    editor.key(keys::Left, Control);
    const int edits = editor.edits;
    // The same text: the history stays.
    editor.field->setText("hello world");
    EXPECT_TRUE(editor.field->canUndo());
    // The caret stays on what it was on.
    editor.field->setText("HELLO, hello world");
    EXPECT_EQ(editor.shown(), "HELLO, hello |world");
    editor.field->setText("hello world");
    EXPECT_EQ(editor.shown(), "hello |world");
    EXPECT_EQ(editor.edits, edits);
    // A field nobody uses: the end of a line, the start of a page.
    Editor line({200, 0}, false);
    line.field->setText("line\nfeed");
    EXPECT_EQ(line.shown(), "line feed|");
    Editor page;
    page.field->setText("a page");
    EXPECT_EQ(page.shown(), "|a page");
    page.field->setMultiline(false);
    page.field->setText("a\nb");
    EXPECT_EQ(page.field->text(), "a b");
}

TEST(TextEditTests, OneLine)
{
    Editor editor({100, 0}, false);
    EXPECT_GT(editor.field->height(), 10);
    auto* field = editor.field.get();
    field->setText("value");
    auto second = std::make_shared<TextEdit>();
    second->setPosition({10, 100});
    editor.scene.root().appendChild(second);
    // Tab selects what it finds, a click does not.
    editor.key(keys::Tab);
    EXPECT_EQ(editor.shown(), "[value|]");
    editor.type("new").key(keys::Return);
    EXPECT_EQ(field->text(), "new");
    EXPECT_EQ(editor.accepted, 1);
    editor.key(keys::Up).key(keys::Down);
    EXPECT_EQ(editor.shown(), "new|");
    // The text scrolls with the caret.
    editor.type(" and a text longer than the field");
    EXPECT_GT(field->contentX(), 50);
    EXPECT_NEAR(field->cursorRect().right(), field->width(), 0.01);
    editor.key(keys::Home);
    EXPECT_EQ(field->contentX(), 0);
    editor.key(keys::End);

    for (int index = 0; index < 20; ++index) {
        editor.key(keys::Backspace);
    }

    EXPECT_NEAR(field->cursorRect().right(), field->width(), 0.01);
    // Left by the focus, it shows its start.
    editor.key(keys::Tab);
    EXPECT_TRUE(second->hasFocus());
    EXPECT_EQ(field->contentX(), 0);
}

TEST(TextEditTests, TabInAnEditorOfCode)
{
    Editor editor;
    editor.focus();
    editor.key(keys::Tab);
    EXPECT_EQ(editor.field->text(), "");
    editor.field->setTabInserts(true);
    editor.key(keys::Tab);
    EXPECT_EQ(editor.field->text(), "\t");
}

TEST(TextEditTests, Limits)
{
    Editor editor({200, 0}, false);
    editor.focus();
    editor.field->setMaximumLength(5);
    editor.typeKeys("abcdefgh");
    EXPECT_EQ(editor.field->text(), "abcde");
    editor.key(keys::Left, Shift).type("XYZ");
    EXPECT_EQ(editor.field->text(), "abcdX");
    editor.field->setText("");
    editor.host.setClipboardText(ClipboardKind::Clipboard, "日本語日本語日本語");
    editor.key(keys::character('v'), Control);
    EXPECT_EQ(editor.field->text(), "日本語日本");
    // The program is not limited.
    editor.field->setText("longer than five");
    EXPECT_EQ(editor.field->text(), "longer than five");
}

TEST(TextEditTests, Mask)
{
    Editor editor({200, 0}, false);
    editor.focus();
    editor.field->setMask("##/##/####");
    editor.typeKeys("2512");
    EXPECT_EQ(editor.shown(), "25/12/|");
    editor.typeKeys("x");
    EXPECT_EQ(editor.shown(), "25/12/|");
    editor.typeKeys("2026");
    EXPECT_EQ(editor.shown(), "25/12/2026|");
    editor.typeKeys("7");
    EXPECT_EQ(editor.shown(), "25/12/2026|");

    for (int index = 0; index < 5; ++index) {
        editor.key(keys::Backspace);
    }

    EXPECT_EQ(editor.shown(), "25/12|");
    editor.typeKeys("3");
    EXPECT_EQ(editor.shown(), "25/12/3|");
    editor.key(keys::character('a'), Control);
    editor.host.setClipboardText(ClipboardKind::Clipboard, "1-2-1999");
    editor.key(keys::character('v'), Control);
    EXPECT_EQ(editor.shown(), "12/19/99|");
    editor.key(keys::character('z'), Control);
    EXPECT_EQ(editor.shown(), "[25/12/3|]");
}

TEST(TextEditTests, Password)
{
    Editor editor({200, 0}, false);
    editor.field->setPassword(true);
    editor.focus();
    editor.typeKeys("né 日!");
    EXPECT_EQ(editor.field->text(), "né 日!");
    // Nothing tells it: the tree, the clipboard, the words.
    const std::string tree = dumpTree(*editor.field, {.references = false});
    EXPECT_NE(tree.find("\"•••••\""), std::string::npos) << tree;
    EXPECT_EQ(tree.find("日"), std::string::npos) << tree;
    editor.key(keys::character('a'), Control).key(keys::character('c'), Control).key(keys::character('x'), Control);
    EXPECT_EQ(editor.host.clipboard(), "");
    EXPECT_EQ(editor.field->text(), "né 日!");
    EXPECT_EQ(editor.field->selectedText(), "");
    editor.key(keys::Right).key(keys::Left, Control);
    EXPECT_EQ(editor.field->cursorPosition(), 0u);
    // The places are those of the dots.
    const float width = editor.field->rectOf(1).x - editor.field->rectOf(0).x;
    EXPECT_NEAR(editor.field->rectOf(std::string("né 日").size()).x, 4 * width, 0.01);
    editor.click(editor.at(std::string("né ").size()));
    EXPECT_EQ(editor.field->cursorPosition(), std::string("né ").size());
    EXPECT_EQ(editor.field->textInputPurpose(), TextInputPurpose::Password);
}

TEST(TextEditTests, ReadOnly)
{
    Editor editor;
    editor.field->setText("to read");
    editor.field->setReadOnly(true);
    editor.focus();
    EXPECT_FALSE(editor.field->acceptsTextInput());
    editor.type("x").key(keys::Return).key(keys::Backspace).key(keys::Delete);
    editor.key(keys::character('v'), Control).key(keys::character('z'), Control);
    EXPECT_EQ(editor.field->text(), "to read");
    editor.key(keys::character('a'), Control).key(keys::character('c'), Control);
    EXPECT_EQ(editor.host.clipboard(), "to read");
    EXPECT_EQ(editor.edits, 0);
}

// The input method.

TEST(TextEditTests, Composition)
{
    Editor editor({300, 100});
    std::vector<TextInputState> states;
    Rect area;
    editor.scene.input().setOnTextInput([&](const TextInputState& state) { states.push_back(state); });
    editor.scene.input().setOnTextInputArea([&](const Rect& rect) { area = rect; });
    editor.field->setText("ab");
    editor.focus();
    editor.key(keys::Right);
    EXPECT_EQ(states, (std::vector<TextInputState>{{true, TextInputPurpose::Text}}));
    const float before = editor.field->cursorRect().x;
    EXPECT_NEAR(area.x, before + 10, 0.01);
    EXPECT_NEAR(area.height, editor.field->cursorRect().height, 0.01);

    editor.compose("にほんご", 4);
    EXPECT_TRUE(editor.field->isComposing());
    EXPECT_EQ(editor.field->text(), "ab");
    EXPECT_EQ(editor.edits, 0);
    EXPECT_GT(editor.field->cursorRect().x, before + 50);
    // The candidates stay where the composition starts.
    EXPECT_NEAR(area.x, before + 10, 0.01);
    const std::string tree = dumpTree(*editor.field, {.references = false});
    EXPECT_NE(tree.find("composing=にほんご"), std::string::npos) << tree;
    // The keys are the input method's.
    editor.key(keys::Return).key(keys::Left).key(keys::Backspace);
    EXPECT_EQ(editor.field->text(), "ab");
    EXPECT_EQ(editor.field->composition(), "にほんご");
    // The positions around it are the ones of the text.
    EXPECT_EQ(editor.field->positionAt({299, 5}), 2u);
    EXPECT_EQ(editor.field->positionAt({0, 5}), 0u);
    editor.compose("日本語", 0, 3);
    editor.compose("", 0);
    EXPECT_FALSE(editor.field->isComposing());
    editor.type("日本語");
    EXPECT_EQ(editor.shown(), "a日本語|b");
    EXPECT_EQ(editor.edits, 1);
    // The result may come before the end of the composition.
    editor.compose("か", 1);
    editor.type("火");
    EXPECT_FALSE(editor.field->isComposing());
    EXPECT_EQ(editor.shown(), "a日本語火|b");
    EXPECT_EQ(states.size(), 1u);
}

TEST(TextEditTests, CompositionLeft)
{
    Editor editor({300, 100});
    std::vector<TextInputState> states;
    editor.scene.input().setOnTextInput([&](const TextInputState& state) { states.push_back(state); });
    editor.focus();
    editor.type("one").key(keys::character('a'), Control);
    // It takes the place of the selection.
    editor.compose("かな", 2);
    EXPECT_EQ(editor.field->text(), "");
    // A click makes it text, and the input method starts again.
    editor.click({250, 5});
    EXPECT_EQ(editor.shown(), "かな|");
    EXPECT_EQ(states.size(), 2u);
    EXPECT_TRUE(states.back().enabled);
    // So does the focus that goes.
    auto other = std::make_shared<TextEdit>();
    editor.scene.root().appendChild(other);
    editor.compose("ka", 2);
    other->forceActiveFocus();
    EXPECT_EQ(editor.field->text(), "かなka");
    EXPECT_FALSE(editor.field->isComposing());
    // From a field to another the input method starts again.
    EXPECT_TRUE(states.back().enabled);
    const std::size_t count = states.size();
    other->setPassword(true);
    EXPECT_EQ(states.size(), count + 1);
    EXPECT_EQ(states.back().purpose, TextInputPurpose::Password);
    other->setReadOnly(true);
    EXPECT_FALSE(states.back().enabled);
    // A text of the program drops it.
    editor.focus();
    editor.compose("x", 1);
    editor.field->setText("program");
    EXPECT_FALSE(editor.field->isComposing());
    EXPECT_EQ(editor.field->text(), "program");
}

TEST(TextEditTests, LongComposition)
{
    Editor editor({300, 100});
    editor.focus();
    std::string text;

    for (int index = 0; index < 40; ++index) {
        text += "あ";
    }

    EXPECT_EQ(CompositionInput::split(text, 40, 0).size(), 2u);
    editor.compose(text, 40);
    EXPECT_EQ(editor.field->composition(), text);
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_EDITING;
    event.edit.text = text.c_str();
    event.edit.start = 3;
    event.edit.length = -1;
    event.edit.windowID = 7;
    EXPECT_EQ(SdlInputTranslator::windowOf(event), 7u);
    std::vector<InputEvent> inputs;
    SdlInputTranslator translator;
    translator.translate(event, 1, {400, 300}, inputs);
    ASSERT_EQ(inputs.size(), 2u);
    EXPECT_FALSE(std::get<CompositionInput>(inputs[0]).last);
    EXPECT_TRUE(std::get<CompositionInput>(inputs[1]).last);
    EXPECT_EQ(std::get<CompositionInput>(inputs[1]).start, 3);
    EXPECT_EQ(std::get<CompositionInput>(inputs[1]).length, 0);
}

// The keys of macOS.

TEST(TextEditTests, MacKeys)
{
    Editor editor({300, 100});
    editor.host.given.mac = true;
    editor.focus();
    editor.type("one two three").key(keys::Return).type("four");
    constexpr Modifiers Command = modifiers::Super;
    constexpr Modifiers Option = modifiers::Alt;
    editor.key(keys::Up, Command);
    EXPECT_EQ(editor.field->cursorPosition(), 0u);
    editor.key(keys::Right, Option);
    EXPECT_EQ(editor.field->cursorPosition(), 3u);
    editor.key(keys::Right, Command);
    EXPECT_EQ(editor.field->cursorPosition(), 13u);
    editor.key(keys::Left, Option);
    EXPECT_EQ(editor.field->cursorPosition(), 8u);
    editor.key(keys::Backspace, Command);
    EXPECT_EQ(editor.shown(), "|three\nfour");
    editor.key(keys::character('z'), Command);
    EXPECT_EQ(editor.shown(), "one two |three\nfour");
    editor.key(keys::character('a'), Command).key(keys::character('c'), Command);
    EXPECT_EQ(editor.host.clipboard(), "one two three\nfour");
    editor.key(keys::Right).key(keys::Backspace, Option);
    EXPECT_EQ(editor.shown(), "one two three\n|");
}

// The view.

TEST(TextEditTests, FollowsTheCaret)
{
    Editor editor({200, 100});
    std::string text;

    for (int line = 0; line < 100; ++line) {
        text += "line " + std::to_string(line) + "\n";
    }

    editor.field->setText(text);
    editor.frame();
    EXPECT_EQ(editor.field->contentY(), 0);
    editor.focus();
    editor.key(keys::End, Control);
    EXPECT_NEAR(editor.field->contentY(), editor.field->maximumContentY(), 0.01);
    EXPECT_NEAR(editor.field->cursorRect().bottom(), 100, 0.01);
    editor.key(keys::PageUp);
    EXPECT_GE(editor.field->cursorRect().y, -0.01);
    editor.key(keys::Home, Control);
    EXPECT_EQ(editor.field->contentY(), 0);
    // Scrolled away, the caret brings the view back when it is used.
    WheelInput wheel;
    wheel.position = {50, 50};
    wheel.delta = {0, -20};
    wheel.precise = true;
    editor.dispatch(wheel);
    EXPECT_GT(editor.field->contentY(), 500);
    EXPECT_LT(editor.field->cursorRect().bottom(), 0);
    editor.type("x");
    EXPECT_EQ(editor.field->contentY(), 0);
    // A drag out of the view scrolls it, as long as it is held.
    editor.pointer(PointerInput::Kind::Press, {50, 50});
    editor.pointer(PointerInput::Kind::Move, {50, 130});

    for (int frame = 0; frame < 60; ++frame) {
        editor.frame();
    }

    EXPECT_GT(editor.field->contentY(), 100);
    EXPECT_GT(editor.field->selectedText().size(), 80u);
    editor.pointer(PointerInput::Kind::Release, {50, 130});
    const float stopped = editor.field->contentY();
    editor.frame();
    EXPECT_EQ(editor.field->contentY(), stopped);
}

TEST(TextEditTests, AFingerScrollsAndTaps)
{
    Editor editor({200, 100});
    std::string text;

    for (int line = 0; line < 100; ++line) {
        text += "line " + std::to_string(line) + "\n";
    }

    editor.field->setText(text);
    editor.frame();
    const auto touch = [&](PointerInput::Kind kind, Point point) {
        editor.pointer(kind, point, 1, modifiers::None, buttons::Left, PointerType::Touch);
    };
    touch(PointerInput::Kind::Press, {50, 80});
    touch(PointerInput::Kind::Move, {50, 60});
    touch(PointerInput::Kind::Move, {50, 20});
    EXPECT_NEAR(editor.field->contentY(), 40, 0.01);
    EXPECT_FALSE(editor.field->hasSelection());
    touch(PointerInput::Kind::Release, {50, 20});
    editor.field->stop();
    EXPECT_EQ(editor.field->cursorPosition(), 0u);
    touch(PointerInput::Kind::Press, {20, 50});
    touch(PointerInput::Kind::Release, {20, 50});
    EXPECT_GT(editor.field->cursorPosition(), 20u);
}

TEST(TextEditTests, NaturalSize)
{
    Editor editor({0, 0});
    const float line = editor.field->height();
    EXPECT_GT(line, 10);
    editor.focus();
    editor.type("one");
    const float width = editor.field->width();
    editor.key(keys::Return).type("two three");
    EXPECT_NEAR(editor.field->height(), 2 * line, 0.01);
    EXPECT_GT(editor.field->width(), width);
    // With a width the lines wrap, the height follows.
    editor.field->setWidth(40);
    editor.frame();
    EXPECT_NEAR(editor.field->height(), 3 * line, 0.01);
    EXPECT_GT(editor.field->implicitWidth(), width);
    // The alignments.
    editor.field->setWidth(200);
    TextStyle style = editor.field->style();
    style.alignment = TextAlignment::Right;
    editor.field->setStyle(style);
    editor.frame();
    EXPECT_NEAR(editor.field->cursorRect().right(), 200, 0.01);
    style.wrap = TextWrap::None;
    editor.field->setStyle(style);
    editor.frame();
    EXPECT_NEAR(editor.field->cursorRect().right(), 200, 0.01);
    editor.field->setHeight(100);
    editor.field->setVerticalAlignment(VerticalAlignment::Center);
    editor.frame();
    EXPECT_NEAR(editor.field->cursorRect().bottom(), 50 + line, 0.01);
    EXPECT_EQ(editor.field->positionAt({199, 99}), editor.field->document().size());
}

TEST(TextEditTests, CaretBlinks)
{
    class Clock : public SceneHost
    {
    public:
        std::vector<std::function<void()>> timers;
        [[nodiscard]] EditingConventions conventions() const override
        {
            return {.caretBlink = 0.5};
        }
        std::uint64_t startTimer(double /*delay*/, std::function<void()> function) override
        {
            timers.push_back(std::move(function));
            return timers.size();
        }
        void stopTimer(std::uint64_t timer) override
        {
            timers[timer - 1] = nullptr;
        }
        bool fire()
        {
            for (auto& timer : timers) {
                if (timer) {
                    std::exchange(timer, nullptr)();
                    return true;
                }
            }

            return false;
        }
    } clock;
    Editor editor;
    editor.scene.setHost(&clock);
    const auto boxes = [&] {
        // paint() is protected: called through its address, that a derived class may take.
        struct Painter : TextEdit
        {
            static void paintOf(const TextEdit& field, RenderList& list)
            {
                (field.*(&Painter::paint))(list);
            }
        };
        RenderList list;
        Painter::paintOf(*editor.field, list);
        return list.boxes().size();
    };
    EXPECT_FALSE(clock.fire());
    editor.focus();
    EXPECT_EQ(boxes(), 1u);
    EXPECT_TRUE(clock.fire());
    EXPECT_EQ(boxes(), 0u);
    // Typing shows it.
    editor.type("a");
    EXPECT_EQ(boxes(), 1u);
    // Then it rests, shown.
    int turns = 0;

    while (clock.fire()) {
        ASSERT_LT(++turns, 100);
    }

    EXPECT_EQ(turns, 20);
    EXPECT_EQ(boxes(), 1u);
    editor.scene.input().setFocus(nullptr, FocusReason::Program);
    EXPECT_EQ(boxes(), 0u);
    EXPECT_FALSE(clock.fire());
}

TEST(TextEditTests, OutOfAScene)
{
    TextEdit edit;
    edit.setText("one\ntwo");
    edit.select(1, 3);
    EXPECT_EQ(edit.selectedText(), "ne");
    EXPECT_TRUE(edit.insert("X"));
    EXPECT_EQ(edit.text(), "oX\ntwo");
    edit.undo();
    EXPECT_EQ(edit.text(), "one\ntwo");
    edit.copy();
    edit.paste();
    EXPECT_LE(edit.positionAt({5, 5}), edit.document().size());
}

// The large texts.

TEST(TextEditTests, LargeTextIsLaidOutWhereItIsSeen)
{
    Editor editor({300, 200});
    editor.field->setText(largeText(20000));
    editor.frame();
    const auto laidOut = [&] {
        std::size_t count = 0;
        const TextDocument& document = editor.field->document();

        for (std::size_t index = 0; index < document.paragraphCount(); ++index) {
            count += document.paragraph(index).layout != nullptr ? 1 : 0;
        }

        return count;
    };
    EXPECT_LT(laidOut(), 30u);
    editor.focus();
    editor.key(keys::End, Control);
    EXPECT_NEAR(editor.field->contentY(), editor.field->maximumContentY(), 0.5);
    EXPECT_NEAR(editor.field->cursorRect().bottom(), 200, 0.5);
    // Back up, into what was never measured: what is seen moves by what the wheel asks, whatever the estimates.
    WheelInput wheel;
    wheel.position = {50, 50};
    wheel.precise = true;
    wheel.delta = {0, 0.5f};

    for (int turn = 0; turn < 200; ++turn) {
        const std::size_t seen = editor.field->positionAt({1, 100});
        const float before = editor.field->rectOf(seen).y;
        editor.dispatch(wheel);
        ASSERT_NEAR(editor.field->rectOf(seen).y, before + 24, 1.1) << turn;
    }

    for (int page = 0; page < 300; ++page) {
        editor.key(keys::PageUp);
    }

    EXPECT_LT(laidOut(), 900u);
    editor.type("typed");
    EXPECT_TRUE(editor.field->canUndo());
}

TEST(TextEditTests, Benchmark)
{
    if (std::getenv("IKIZAMA_GUI_BENCHMARK") == nullptr) {
        GTEST_SKIP() << "IKIZAMA_GUI_BENCHMARK=1 runs it";
    }

    using Clock = std::chrono::steady_clock;
    const auto measure = [](const char* what, int times, const std::function<void()>& function) {
        const auto start = Clock::now();

        for (int turn = 0; turn < times; ++turn) {
            function();
        }

        const double passed = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        std::printf("%-40s %10.1f us\n", what, passed / times);
    };
    const std::string text = largeText(200000);
    std::printf("%.1f MB, 200000 lines\n", double(text.size()) / 1e6);
    Editor editor({800, 600});
    measure("setText and the first frame", 1, [&] {
        editor.field->setText(text);
        editor.frame();
    });
    editor.focus();
    editor.field->setCursorPosition(editor.field->document().positionOf({100000, 5}));
    editor.frame();
    measure("a character typed in the middle", 200, [&] { editor.type("x"); });
    measure("a line down", 200, [&] { editor.key(keys::Down); });
    measure("the text read whole", 5, [&] { (void)editor.field->text(); });
    measure("a new width", 3, [&] {
        editor.field->setWidth(editor.field->width() - 10);
        editor.frame();
    });
    measure("the same text set again", 5, [&] { editor.field->setText(editor.field->text()); });
}

} // namespace ikizama::gui::tests
