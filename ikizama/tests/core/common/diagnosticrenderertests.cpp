#include <ikizama/core/common/diagnosticrenderer.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;

namespace {

// Span of the n-th occurrence (0-based) of text in the source.
Span find(const SourceFile& source, const std::u16string& text, int occurrence = 0)
{
    int32_t start = -1;

    for (int i = 0; i <= occurrence; ++i) {
        start = source.text().indexOf(UnicodeString(text.data(), static_cast<int32_t>(text.size())), start + 1);
    }

    EXPECT_GE(start, 0);
    return Span{start, start + static_cast<int32_t>(text.size())};
}

} // namespace

TEST(DiagnosticRendererTests, primaryAndSecondaryLabelsOnTheSameLine)
{
    const auto source = SourceFile::fromUtf8("example.iki", "fun f() {}\nvar x : int = 4.2;\n");
    auto diagnostic = Diagnostic::error("E0300", "mismatched types")
                          .withPrimary(Label::at(find(source, u"4.2"), "expected `int`, found `real`"))
                          .withSecondary(Label::at(find(source, u"int"), "expected due to this"))
                          .withHelp("use an integer literal");

    EXPECT_EQ(DiagnosticRenderer(source).render(diagnostic),
              "error[E0300]: mismatched types\n"
              " --> example.iki:2:15\n"
              "  |\n"
              "2 | var x : int = 4.2;\n"
              "  |         ---   ^^^ expected `int`, found `real`\n"
              "  |         |\n"
              "  |         expected due to this\n"
              "  |\n"
              "  = help: use an integer literal\n");
}

TEST(DiagnosticRendererTests, labelsOnDistantLines)
{
    std::string code = "var count : int = 1;\n";

    for (int i = 0; i < 9; ++i) {
        code += "print 1;\n";
    }

    code += "var count : int = 2;\n";
    const auto source = SourceFile::fromUtf8("lines.iki", code);

    auto diagnostic = Diagnostic::error("E0201", "the name `count` is defined multiple times")
                          .withPrimary(Label::at(find(source, u"count", 1), "redefined here"))
                          .withSecondary(Label::at(find(source, u"count", 0), "previous definition here"))
                          .withNote("names must be unique in a scope");

    EXPECT_EQ(DiagnosticRenderer(source).render(diagnostic),
              "error[E0201]: the name `count` is defined multiple times\n"
              "  --> lines.iki:11:5\n"
              "   |\n"
              " 1 | var count : int = 1;\n"
              "   |     ----- previous definition here\n"
              "...\n"
              "11 | var count : int = 2;\n"
              "   |     ^^^^^ redefined here\n"
              "   |\n"
              "   = note: names must be unique in a scope\n");
}

TEST(DiagnosticRendererTests, wideCharactersAndTabs)
{
    // The emoji and the CJK characters take two cells each, the tab four.
    const auto source = SourceFile::fromUtf8("wide.iki", "\tprint '😀日本' + x;");
    const auto diagnostic =
        Diagnostic::error("E0200", "undefined variable `x`").withPrimary(Label::at(find(source, u"x")));

    EXPECT_EQ(DiagnosticRenderer(source).render(diagnostic),
              "error[E0200]: undefined variable `x`\n"
              " --> wide.iki:1:16\n"
              "  |\n"
              "1 |     print '😀日本' + x;\n"
              "  |                      ^\n");
}

TEST(DiagnosticRendererTests, labelWithoutSpanShowsTheLine)
{
    const auto source = SourceFile::fromUtf8("line.iki", "var a : int = 1;\nwhile (a) {}\n");
    const auto diagnostic =
        Diagnostic::error("E0301", "the condition must be of type `bool`, found `int`").withPrimary(Label::atLine(1));

    EXPECT_EQ(DiagnosticRenderer(source).render(diagnostic),
              "error[E0301]: the condition must be of type `bool`, found `int`\n"
              " --> line.iki:2\n"
              "  |\n"
              "2 | while (a) {}\n");
}

TEST(DiagnosticRendererTests, multiLineNotesAndWarnings)
{
    const auto source = SourceFile::fromUtf8("w.iki", "var unused : int = 1;\n");
    const auto diagnostic = Diagnostic::warning("W0001", "unused variable 'unused'")
                                .withPrimary(Label::at(find(source, u"unused")))
                                .withNote("first line\n  second line");

    EXPECT_EQ(DiagnosticRenderer(source).render(diagnostic),
              "warning[W0001]: unused variable 'unused'\n"
              " --> w.iki:1:5\n"
              "  |\n"
              "1 | var unused : int = 1;\n"
              "  |     ^^^^^^\n"
              "  |\n"
              "  = note: first line\n"
              "            second line\n");
}

TEST(DiagnosticRendererTests, colors)
{
    const auto source = SourceFile::fromUtf8("c.iki", "x;");
    const auto diagnostic = Diagnostic::error("E0200", "undefined variable `x`").withPrimary(Label::at(Span{0, 1}));

    const auto text = DiagnosticRenderer(source, DiagnosticRenderer::Options{true}).render(diagnostic);
    EXPECT_NE(text.find("\x1b[1;31merror[E0200]\x1b[0m"), std::string::npos) << text;
    EXPECT_NE(text.find("\x1b[1;31m^\x1b[0m"), std::string::npos) << text;
}

TEST(DiagnosticRendererTests, summary)
{
    const auto source = SourceFile::fromUtf8("file.iki", "");
    DiagnosticBag bag;
    EXPECT_EQ(DiagnosticRenderer(source).summary(bag), "");

    bag.add(Diagnostic::warning("W0001", "w"));
    EXPECT_EQ(DiagnosticRenderer(source).summary(bag), "warning: `file.iki` generated 1 warning\n");

    bag.add(Diagnostic::error("E0200", "a"));
    EXPECT_EQ(DiagnosticRenderer(source).summary(bag),
              "error: could not compile `file.iki` due to 1 previous error; 1 warning emitted\n");

    bag.add(Diagnostic::error("E0200", "b"));
    bag.add(Diagnostic::warning("W0001", "w"));
    EXPECT_EQ(DiagnosticRenderer(source).summary(bag),
              "error: could not compile `file.iki` due to 2 previous errors; 2 warnings emitted\n");
}

TEST(DiagnosticBagTests, errorsBeyondTheLimitAreCountedButNotStored)
{
    DiagnosticBag bag(2);

    for (int i = 0; i < 5; ++i) {
        bag.add(Diagnostic::error("E0200", "e" + std::to_string(i)));
    }

    EXPECT_EQ(bag.errorCount(), 5u);
    EXPECT_EQ(bag.diagnostics().size(), 2u);
    EXPECT_TRUE(bag.limitReached());
}

TEST(DiagnosticBagTests, sortByPositionKeepsTheDiagnosticsWithoutSpan)
{
    // T16d: the compiler sorts its diagnostics by position; the earlier ones and those without a span stay.
    DiagnosticBag bag;
    bag.add(Diagnostic::error("E0100", "before").withPrimary(Label::at(Span{50, 51})));
    bag.add(Diagnostic::error("E0201", "c").withPrimary(Label::at(Span{30, 31})));
    bag.add(Diagnostic::error("", "no span").withPrimary(Label::atLine(2)));
    bag.add(Diagnostic::error("E0200", "a").withPrimary(Label::at(Span{10, 11})));
    bag.add(Diagnostic::error("E0300", "b").withPrimary(Label::at(Span{10, 12})));

    bag.sortByPosition(1);

    std::string order;

    for (const auto& diagnostic : bag.diagnostics()) {
        order += diagnostic.message + ";";
    }

    EXPECT_EQ(order, "before;a;no span;b;c;");
}
