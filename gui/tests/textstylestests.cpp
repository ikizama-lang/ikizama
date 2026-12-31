// U29: the styles of the text of a field: the colors of the syntax a line at a time, the marks, what is found.
#include "texteditor.h"

#include "items/scene.h"
#include "items/scenehost.h"
#include "items/textedit.h"
#include "text/syntax.h"
#include "text/textdocument.h"
#include "textfonts.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

SyntaxRules ikizamaRules()
{
    SyntaxRules rules;
    rules.keywords = {"fun", "return", "if", "else", "const", "var"};
    rules.types = {"int", "string"};
    rules.constants = {"true", "false", "none"};
    rules.lineComment = "//";
    rules.blockCommentStart = "/*";
    rules.blockCommentEnd = "*/";
    rules.nestedComments = true;
    rules.strings = {"\""};
    rules.multilineStrings = {"\"\"\""};
    rules.stringPrefixes = {"r", "b", "$"};
    rules.capitalizedTypes = true;
    rules.functions = true;
    rules.attributeStart = "#[";
    return rules;
}

// The runs of a line as `kind:text` pieces.
std::string pieces(const SyntaxHighlighter& highlighter, std::string_view line, SyntaxState& state)
{
    std::vector<SyntaxRun> runs;
    state = highlighter.highlight(line, state, runs);
    static constexpr const char* Names[] = {"K", "T", "C", "N", "S", "#", "F", "A"};
    std::string text;

    for (const SyntaxRun& run : runs) {
        text += (text.empty() ? "" : " ") + std::string(Names[std::size_t(run.kind)]) + ":" +
                std::string(line.substr(run.start, run.end - run.start));
    }

    return text;
}

} // namespace

TEST(SyntaxTests, Lines)
{
    const SyntaxHighlighter highlighter(ikizamaRules());
    SyntaxState state = 0;
    EXPECT_EQ(pieces(highlighter, "fun area(r : int) : Point { return none; }", state),
              "K:fun F:area T:int T:Point K:return C:none");
    EXPECT_EQ(pieces(highlighter, "const s = $\"{x} \\\"quoted\\\"\" + r\"\\d\"; // the end", state),
              "K:const S:$\"{x} \\\"quoted\\\"\" S:r\"\\d\" #:// the end");
    // A prefix glued to a longer name is not one; a string not closed goes to the end of its line.
    EXPECT_EQ(pieces(highlighter, "bar\"x\" \"open", state), "S:\"x\" S:\"open");
    EXPECT_EQ(state, 0u);
    EXPECT_EQ(pieces(highlighter, "x = 0x1F + 1_000 + 2.5e-3 + t.0;", state), "N:0x1F N:1_000 N:2.5e-3 N:0");
    EXPECT_EQ(pieces(highlighter, "#[test(\"a[1]\")] fun f() {}", state), "A:#[test(\"a[1]\")] K:fun F:f");
}

TEST(SyntaxTests, WhatGoesOnToTheNextLines)
{
    const SyntaxHighlighter highlighter(ikizamaRules());
    SyntaxState state = 0;
    EXPECT_EQ(pieces(highlighter, "var a = 1; /* one /* two", state), "K:var N:1 #:/* one /* two");
    EXPECT_EQ(state, 2u);
    EXPECT_EQ(pieces(highlighter, "still */ in", state), "#:still */ in");
    EXPECT_EQ(pieces(highlighter, "out */ if", state), "#:out */ K:if");
    EXPECT_EQ(state, 0u);
    EXPECT_EQ(pieces(highlighter, "const t = \"\"\"", state), "K:const S:\"\"\"");
    EXPECT_NE(state, 0u);
    EXPECT_EQ(pieces(highlighter, "  fun \"inside\"", state), "S:  fun \"inside\"");
    EXPECT_EQ(pieces(highlighter, "  \"\"\"; fun", state), "S:  \"\"\" K:fun");
    EXPECT_EQ(state, 0u);
    // Without nesting the first end closes it.
    SyntaxRules flat = ikizamaRules();
    flat.nestedComments = false;
    const SyntaxHighlighter plain(flat);
    state = 0;
    EXPECT_EQ(pieces(plain, "/* a /* b */ if", state), "#:/* a /* b */ K:if");
}

// The marks of the program move with the text; the colors of the syntax follow the changes.
TEST(TextEditTests, MarksMoveWithTheText)
{
    Editor editor({300, 200});
    editor.field->setText("one two three\nfour five");
    TextMarkStyle bold;
    bold.weight = 700.0F;
    TextMarkStyle red;
    red.color = Color::rgb(0xff0000);
    editor.field->mark(4, 7, bold); // "two"
    editor.field->mark(8, 18, red); // "three\nfour"
    const auto marks = [&](std::size_t paragraph) {
        std::string text;

        for (const TextMark& mark : editor.field->document().paragraph(paragraph).marks) {
            const std::string& line = editor.field->document().paragraph(paragraph).text;
            text += "[" + line.substr(mark.start, mark.end - mark.start) + "]";
        }

        return text;
    };
    EXPECT_EQ(marks(0), "[two][three]");
    EXPECT_EQ(marks(1), "[four]");
    editor.focus();
    editor.field->setCursorPosition(0);
    editor.type("zero ");
    EXPECT_EQ(marks(0), "[two][three]");
    // Written inside a mark: not marked; a part deleted loses it.
    editor.field->setCursorPosition(11);
    editor.type("X");
    EXPECT_EQ(marks(0), "[tw][o][three]");
    editor.field->select(16, 22);
    editor.key(keys::Delete);
    EXPECT_EQ(editor.field->text(), "zero one twXo thur five");
    EXPECT_EQ(marks(0), "[tw][o][th][ur]");
    editor.field->unmark(10, 15);
    EXPECT_EQ(marks(0), "[t][h][ur]");
    editor.field->unmark();
    EXPECT_EQ(marks(0), "");
    // Drawn: the weight and the color of the glyphs.
    editor.field->setText("ab");
    editor.field->mark(1, 2, red);
    editor.frame();
    const TextLayout* layout = editor.field->document().paragraph(0).layout.get();
    ASSERT_NE(layout, nullptr);
    ASSERT_EQ(layout->glyphs.size(), 2u);
    EXPECT_NE(layout->glyphs[0].color, red.color);
    EXPECT_EQ(layout->glyphs[1].color, red.color);
}

TEST(TextEditTests, ColorsOfTheSyntax)
{
    Editor editor({300, 200});
    auto syntax = std::make_shared<TextEdit::Syntax>(ikizamaRules());
    const Color keyword = Color::rgb(0x0000ff);
    const Color comment = Color::rgb(0x00aa00);
    syntax->styles[std::size_t(SyntaxKind::Keyword)].color = keyword;
    syntax->styles[std::size_t(SyntaxKind::Comment)].color = comment;
    syntax->styles[std::size_t(SyntaxKind::Comment)].italic = true;
    editor.field->setText("if x\nif y\nif z");
    editor.field->setSyntax(syntax);
    editor.frame();
    const auto first = [&](std::size_t paragraph) {
        const TextLayout* layout = editor.field->document().paragraph(paragraph).layout.get();
        return layout != nullptr && !layout->glyphs.empty() ? layout->glyphs.front().color : Color{};
    };
    EXPECT_EQ(first(0), keyword);
    EXPECT_EQ(first(2), keyword);
    // A comment opened on the first line: the others are in it; closed again, they are not.
    editor.focus();
    editor.field->setCursorPosition(0);
    editor.type("/*");
    editor.frame();
    EXPECT_EQ(first(0), comment);
    EXPECT_EQ(first(1), comment);
    EXPECT_EQ(first(2), comment);
    editor.field->setCursorPosition(9);
    editor.type("*/");
    editor.frame();
    EXPECT_EQ(editor.field->text(), "/*if x\nif*/ y\nif z");
    EXPECT_EQ(first(1), comment);
    EXPECT_EQ(first(2), keyword);
    editor.key(keys::Backspace);
    editor.frame();
    EXPECT_EQ(first(2), comment);
    editor.field->setSyntax(nullptr);
    editor.frame();
    EXPECT_NE(first(2), comment);
}

// U29: the colors of the syntax over the large text of the benchmark (IKIZAMA_GUI_BENCHMARK=1).
TEST(TextEditTests, BenchmarkSyntax)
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
    Editor editor({800, 600});
    editor.field->setText(text);
    editor.frame();
    editor.focus();
    editor.field->setCursorPosition(editor.field->document().positionOf({100000, 5}));
    editor.frame();
    auto syntax = std::make_shared<TextEdit::Syntax>(ikizamaRules());
    syntax->styles[std::size_t(SyntaxKind::Keyword)].color = Color::rgb(0x7c3aed);
    syntax->styles[std::size_t(SyntaxKind::Number)].color = Color::rgb(0xb45309);
    measure("the syntax set, in the middle", 1, [&] {
        editor.field->setSyntax(syntax);
        editor.frame();
    });
    measure("a character typed in the middle", 200, [&] { editor.type("x"); });
    measure("a comment opened and closed there", 50, [&] {
        editor.type("/*");
        editor.key(keys::Backspace).key(keys::Backspace);
    });
    measure("to the end", 1, [&] { editor.key(keys::End, Control); });
    measure("a mark on every line in sight", 20, [&] {
        TextMarkStyle marked;
        marked.background = Color::rgb(0xfde68a);
        const std::size_t first = editor.field->document().paragraphCount() - 40;

        for (std::size_t line = first; line < editor.field->document().paragraphCount(); ++line) {
            const std::size_t at = editor.field->document().positionOf({line, 0});
            editor.field->mark(at, at + 4, marked);
        }

        editor.frame();
        editor.field->unmark();
    });
}

TEST(TextEditTests, Find)
{
    Editor editor({300, 200});
    editor.field->setText("Straße und STRASSE\nstraße, Äpfel");
    const auto find = [&](std::string_view text, std::size_t from, bool backwards = false, bool matchCase = false) {
        const std::size_t found = editor.field->find(text, from, backwards, matchCase);
        return found == std::string::npos ? -1 : std::int64_t(editor.field->document().characterOf(found));
    };
    EXPECT_EQ(find("straße", 0), 0);
    EXPECT_EQ(find("straße", 1), 19);
    EXPECT_EQ(find("straße", 1, false, true), 19);
    EXPECT_EQ(find("Straße", 1, false, true), 0);
    EXPECT_EQ(find("äpfel", 0), 27);
    EXPECT_EQ(find("und\nstr", 0), -1);
    EXPECT_EQ(find("STRASSE\nstr", 0), 11);
    // Backwards: the last one before the place, then from the end.
    EXPECT_EQ(find("straße", 19, true), 0);
    EXPECT_EQ(find("straße", 0, true), 19);
    EXPECT_EQ(find("nothing", 0), -1);
    EXPECT_EQ(find("", 0), -1);
}

} // namespace ikizama::gui::tests
