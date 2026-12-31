// T70: the examples of the documentation comments (examples.h): which blocks are examples, the program made from each,
// and the way back from its places to the ones of the source. How they run: the e2e tests test_examples*.

#include <ikizama/core/compiler/examples.h>

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

std::string utf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

SourceFile sourceOf(const std::string& text)
{
    return SourceFile::fromUtf8("geo.iki", text);
}

std::vector<DocumentationExample> examplesOf(const std::string& text, const std::string& name = "geo.iki")
{
    return documentationExamples(sourceOf(text), name);
}

} // namespace

TEST(ExamplesTests, KeepsTheCodeInItsPlace)
{
    const auto examples = examplesOf(
        "// One.\n"
        "// ```\n"
        "// const a = 1;\n"
        "// geo::f(a); // => 2 // two\n"
        "// ```\n"
        "export fun f(n : int) : int { return n + 1; }\n");
    ASSERT_EQ(examples.size(), 1u);
    EXPECT_EQ(examples[0].declaration, "f");
    EXPECT_TRUE(examples[0].run);
    EXPECT_FALSE(examples[0].error);
    EXPECT_EQ(utf8(examples[0].program),
              "\n"
              "import \"geo.iki\"; \n"
              "   const a = 1;assert((\n"
              "   geo::f(a)) == (  2));");
}

TEST(ExamplesTests, PlacesInTheSource)
{
    const auto source = sourceOf(
        "  /// ```\n"
        "  /// '🎉'; // => 'è'\n"
        "  /// ```\n"
        "  export const x = 1;\n");
    const auto examples = documentationExamples(source, "geo.iki");
    ASSERT_EQ(examples.size(), 1u);
    const auto& example = examples[0];
    ASSERT_EQ(example.checks.size(), 1u);
    EXPECT_EQ(utf8(source.text(example.checks[0].written)), "'🎉'; // => 'è'");

    // The assertion is the whole check; another place keeps its line and its column.
    const auto start = example.checks[0].start;
    EXPECT_EQ(utf8(UnicodeString(example.program, start, 6)), "assert");
    EXPECT_EQ(example.inSource({start, start + 3, 0}, source), example.checks[0].written);
    const auto value = example.program.indexOf(u"'è'");
    EXPECT_EQ(utf8(source.text(example.inSource({value, value + 3, 0}, source))), "'è'");
    // What is only in the program is at the end of the opening line.
    const auto line = example.inSource({start - 2, start - 1, 0}, source);
    EXPECT_EQ(source.position(line.start).line, 0);
}

TEST(ExamplesTests, WhichBlocksAreExamples)
{
    EXPECT_TRUE(opensExample("```"));
    EXPECT_TRUE(opensExample("  ```ikizama"));
    EXPECT_TRUE(opensExample("``` ikizama no-run"));
    EXPECT_TRUE(opensExample("```no-run"));
    EXPECT_FALSE(opensExample("```text"));
    EXPECT_FALSE(opensExample("```ikizama other"));
    EXPECT_FALSE(opensExample("text ```"));

    const auto examples = examplesOf(
        "// ```text\n"
        "// geo::f(1)\n"
        "// ```\n"
        "// ```no-run\n"
        "// geo::f(2);\n"
        "// ```\n"
        "export fun f(n : int) {}\n"
        "\n"
        "// ```\n"
        "// not the documentation of a declaration\n"
        "// ```\n"
        "\n"
        "f(1);\n");
    ASSERT_EQ(examples.size(), 1u);
    EXPECT_FALSE(examples[0].run);
    EXPECT_TRUE(examplesOf("// ```\n// f();\n// ```\nfun f( {}\n").empty());
}

TEST(ExamplesTests, NamesOfTheDeclarations)
{
    const auto examples = examplesOf(
        "export namespace shapes {\n"
        "    // ```\n"
        "    // ```\n"
        "    // ```\n"
        "    // ```\n"
        "    class Point {\n"
        "        // ```\n"
        "        // ```\n"
        "        fun length() {}\n"
        "    }\n"
        "}\n");
    ASSERT_EQ(examples.size(), 3u);
    EXPECT_EQ(examples[0].declaration, "shapes::Point");
    EXPECT_EQ(examples[0].number, 1);
    EXPECT_EQ(examples[1].declaration, "shapes::Point");
    EXPECT_EQ(examples[1].number, 2);
    EXPECT_EQ(examples[2].declaration, "shapes::Point::length");
}

TEST(ExamplesTests, ImportOfTheFile)
{
    const auto importIn = [](const std::string& name, const std::string& code = "") {
        const auto examples = examplesOf("// ```\n// " + code + "\n// ```\nexport const x = 1;\n", name);
        const auto text = examples.empty() ? std::string("no example") : utf8(examples[0].program);
        return text.substr(0, text.find('\n'));
    };
    EXPECT_EQ(importIn("geo.iki"), "import \"geo.iki\"; ");
    EXPECT_EQ(importIn("my-file.v2.iki"), "import \"my-file.v2.iki\" as my_file_v2; ");
    EXPECT_EQ(importIn("2d.iki"), "import \"2d.iki\" as _2d; ");
    EXPECT_EQ(importIn("match.iki"), "import \"match.iki\" as match_; ");
    EXPECT_EQ(importIn("geo.iki", "import \"geo.iki\" as g;"), "");
    EXPECT_EQ(importIn("geo.iki", "import \"other.iki\";"), "import \"geo.iki\"; ");
}

TEST(ExamplesTests, Output)
{
    const auto examples = examplesOf(
        "// ```\n"
        "// f(); // prints: one\n"
        "// // prints:   two\n"
        "// // prints:\n"
        "// ```\n"
        "export const x = 1;\n");
    ASSERT_EQ(examples.size(), 1u);
    ASSERT_EQ(examples[0].output.size(), 3u);
    EXPECT_EQ(examples[0].output[0].text, "one");
    EXPECT_EQ(examples[0].output[1].text, "  two");
    EXPECT_EQ(examples[0].output[2].text, "");
}

TEST(ExamplesTests, MarkdownForTheEditors)
{
    EXPECT_EQ(documentationMarkdown("No code."), "No code.");
    EXPECT_EQ(documentationMarkdown("A\n```\nf();\n```\n```no-run\ng();\n```\n```text\nh\n```\nB"),
              "A\n```ikizama\nf();\n```\n```ikizama\ng();\n```\n```text\nh\n```\nB");
}
