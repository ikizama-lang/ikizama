#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/fixes.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;

namespace {

std::string utf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

// The fixes that prepareFixes() leaves.
std::vector<Fix> prepared(const SourceFile& source, Fix fix)
{
    DiagnosticBag bag;
    bag.add(Diagnostic::error("E0000", "problem").withFix(std::move(fix)));
    prepareFixes(bag, {&source});
    return bag.diagnostics().front().fixes;
}

Diagnostic problem(Fix::Safety safety, std::vector<FixEdit> edits)
{
    return Diagnostic::error("E0000", "problem").withFix(Fix{"fix it", std::move(edits), safety});
}

} // namespace

TEST(FixesTests, theSpansAreMadeExact)
{
    const auto source = SourceFile::fromUtf8("a.iki", "public  fun f() {}\n@out : for\n   var x");
    using Adjust = FixEdit::Adjust;

    auto fixes = prepared(source, Fix{"", {FixEdit{Span{0, 6}, "", "public", Adjust::WithSpacesAfter}}});
    ASSERT_EQ(fixes.size(), 1u);
    EXPECT_EQ(fixes[0].edits[0].span, (Span{0, 8}));
    EXPECT_EQ(fixes[0].edits[0].adjust, Adjust::None);

    fixes = prepared(source, Fix{"", {FixEdit{Span{19, 23}, "", "@out", Adjust::WithColonAfter}}});
    ASSERT_EQ(fixes.size(), 1u);
    EXPECT_EQ(utf8(applyEdits(source.text(), fixes[0].edits)), "public  fun f() {}\nfor\n   var x");

    // After the line break and the indentation.
    fixes = prepared(source, Fix{"", {FixEdit{Span{29, 32}, "const", "var", Adjust::AfterSpaces}}});
    ASSERT_EQ(fixes.size(), 1u);
    EXPECT_EQ(utf8(applyEdits(source.text(), fixes[0].edits)), "public  fun f() {}\n@out : for\n   const x");
}

TEST(FixesTests, theFixesThatDoNotFitTheTextAreDropped)
{
    const auto source = SourceFile::fromUtf8("a.iki", "var x = 1;");
    const auto safe = Fix::Safety::Safe;

    EXPECT_EQ(prepared(source, Fix::replace("", Span{4, 5}, "x", "y", safe)).size(), 1u);
    EXPECT_TRUE(prepared(source, Fix::replace("", Span{4, 5}, "z", "y", safe)).empty());
    EXPECT_TRUE(prepared(source, Fix::insert("", Span{11, 11}, "y", safe)).empty());
    EXPECT_TRUE(prepared(source, Fix::insert("", Span{0, 0, 3}, "y", safe)).empty());
    EXPECT_TRUE(prepared(source, Fix{"nothing", {}, safe}).empty());
}

TEST(FixesTests, applyChoosesTheFixesThatDoNotOverlap)
{
    const auto first = SourceFile::fromUtf8("a.iki", "\xF0\x9F\x98\x80 one two");
    const auto second = SourceFile::fromUtf8("b.iki", "three");
    const auto edit = [](std::int32_t start, std::int32_t end, std::string text, std::int32_t file = 0) {
        return FixEdit{Span{start, end, file}, std::move(text), {}};
    };
    const std::vector<const SourceFile*> sources{&first, &second};
    const std::vector<Diagnostic> diagnostics{
        problem(Fix::Safety::Safe, {edit(3, 6, "1")}),
        // Over the first one: at the next round.
        problem(Fix::Safety::Safe, {edit(5, 8, "x")}),
        problem(Fix::Safety::Maybe, {edit(7, 10, "2")}),
        // In two files: one change.
        problem(Fix::Safety::Safe, {edit(10, 10, "!"), edit(0, 5, "3", 1)}),
    };

    const auto safe = applyFixes(diagnostics, sources);
    EXPECT_EQ(safe.count, 2u);
    EXPECT_EQ(utf8(safe.texts.at(0)), "\xF0\x9F\x98\x80 1 two!");
    EXPECT_EQ(utf8(safe.texts.at(1)), "3");

    const auto all = applyFixes(diagnostics, sources, {.unsafe = true});
    EXPECT_EQ(all.count, 3u);
    EXPECT_EQ(utf8(all.texts.at(0)), "\xF0\x9F\x98\x80 1 2!");

    // Only what is whole in a file.
    const auto one = applyFixes(diagnostics, sources, {.onlyFile = 0});
    EXPECT_EQ(one.count, 1u);
    EXPECT_FALSE(one.texts.contains(1));
}

TEST(FixesTests, renderedAsChangedLines)
{
    const auto source = SourceFile::fromUtf8("a.iki", "match (c) {\n\tA => { }\n}\nvar x = 1;\n");
    const auto module = SourceFile::fromUtf8("b.iki", "fun f() {}\n");
    auto diagnostic = Diagnostic::error("E0341", "missing").withPrimary(Label::at(Span{0, 5}));
    diagnostic.withFix(Fix{"add an arm", {FixEdit{Span{21, 21}, ",\n\tB => { },", {}}}, Fix::Safety::Maybe});
    diagnostic.withFix(Fix{"export it", {FixEdit{Span{0, 0, 1}, "export ", {}}}, Fix::Safety::Safe});

    EXPECT_EQ(DiagnosticRenderer({&source, &module}, DiagnosticRenderer::Options{}).render(diagnostic),
              "error[E0341]: missing\n"
              " --> a.iki:1:1\n"
              "  |\n"
              "1 | match (c) {\n"
              "  | ^^^^^\n"
              "  |\n"
              "  = fix: add an arm (to review)\n"
              "  |\n"
              "2 -     A => { }\n"
              "2 +     A => { },\n"
              "3 +     B => { },\n"
              "  = fix: export it\n"
              " ::: b.iki:1\n"
              "  |\n"
              "1 - fun f() {}\n"
              "1 + export fun f() {}\n");
}

TEST(FixesTests, writtenAsJson)
{
    const auto source = SourceFile::fromUtf8("a.iki", "x;\n\"\xF0\x9F\x98\x80\" + y;\n");
    const auto text = diagnosticToJson(problem(Fix::Safety::Safe, {FixEdit{Span{10, 11}, "\"z\"", {}}}), {&source});

    EXPECT_NE(text.find("\"fixes\":[{\"title\":\"fix it\",\"safety\":\"safe\",\"edits\":[{\"file\":\"a.iki\",\"range\":"
                        "{\"start\":{\"line\":1,\"character\":7},\"end\":{\"line\":1,\"character\":8}},"
                        "\"newText\":\"\\\"z\\\"\"}]}]"),
              std::string::npos)
        << text;
}
