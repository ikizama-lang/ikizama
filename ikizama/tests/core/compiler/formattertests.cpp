// T52: the formatter. The cases of tests/format (`name.iki` formatted is `name.expected`, rewritten with
// IKIZAMA_BLESS=1), and every program of tests/programs and examples: formatted without a bug (the formatter checks
// that the text is the same program), and formatted again without a change.

#include <ikizama/core/compiler/formatter.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using ikizama::core::compiler::FormatOptions;
using ikizama::core::compiler::formatSource;

namespace {

std::string readFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool bless()
{
    const char* value = std::getenv("IKIZAMA_BLESS");
    return value != nullptr && std::string(value) == "1";
}

std::vector<fs::path> ikiFiles(const fs::path& directory)
{
    std::vector<fs::path> files;

    for (const auto& entry : fs::recursive_directory_iterator(directory)) {
        if (entry.is_regular_file() && (entry.path().extension() == ".iki" || entry.path().extension() == ".ikui")) {
            files.push_back(entry.path());
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

// The options of a file: U19, the `.ikui` files are components.
FormatOptions optionsOf(const fs::path& file)
{
    FormatOptions options;
    options.components = file.extension() == ".ikui";
    return options;
}

std::string formatText(const std::string& source, const FormatOptions& options = {})
{
    const auto result = formatSource(source, options);
    EXPECT_TRUE(result.text.has_value()) << source;
    return result.text.value_or("");
}

} // namespace

TEST(FormatterTests, Cases)
{
    const fs::path directory = fs::path(IKIZAMA_TEST_PROGRAMS_DIR) / ".." / "format";
    const auto files = ikiFiles(directory);
    ASSERT_FALSE(files.empty());

    for (const auto& file : files) {
        SCOPED_TRACE(file.filename().string());
        const auto options = optionsOf(file);
        const auto formatted = formatText(readFile(file), options);
        auto expectedPath = file;
        expectedPath.replace_extension(".expected");

        if (bless()) {
            std::ofstream(expectedPath, std::ios::binary) << formatted;
        }

        EXPECT_EQ(formatted, readFile(expectedPath));
        EXPECT_EQ(formatText(formatted, options), formatted) << "formatted again";
    }
}

// Every program that parses: no bug of the formatter, and its result is stable.
TEST(FormatterTests, ProgramsAndExamples)
{
    std::vector<fs::path> files = ikiFiles(IKIZAMA_TEST_PROGRAMS_DIR);
    const auto examples = ikiFiles(fs::path(IKIZAMA_TEST_PROGRAMS_DIR) / ".." / ".." / "examples");
    files.insert(files.end(), examples.begin(), examples.end());
    int formattedFiles = 0;

    for (const auto& file : files) {
        SCOPED_TRACE(file.string());
        const auto result = formatSource(readFile(file), optionsOf(file));

        if (!result.text) {
            EXPECT_FALSE(result.diagnostics.diagnostics().empty());
            continue;
        }

        ++formattedFiles;
        EXPECT_EQ(formatText(*result.text, optionsOf(file)), *result.text) << "formatted again";
    }

    EXPECT_GT(formattedFiles, 500);
}

TEST(FormatterTests, SyntaxErrorsLeaveTheTextAlone)
{
    const auto result = formatSource("var x = ;\nfun f( {\n");
    EXPECT_FALSE(result.text.has_value());
    ASSERT_FALSE(result.diagnostics.diagnostics().empty());
    EXPECT_EQ(result.diagnostics.diagnostics().front().code, "E0100");

    const auto scanner = formatSource("var s = \"unterminated;\n");
    EXPECT_FALSE(scanner.text.has_value());
    EXPECT_FALSE(scanner.diagnostics.diagnostics().empty());
}

TEST(FormatterTests, EmptyAndCommentsOnly)
{
    EXPECT_EQ(formatText(""), "");
    EXPECT_EQ(formatText("\n\n  \n"), "");
    EXPECT_EQ(formatText("// only a comment\n\n\n// and another"), "// only a comment\n\n// and another\n");
}

TEST(FormatterTests, Width)
{
    const std::string source = "f(alpha, beta, gamma);\n";
    EXPECT_EQ(formatText(source), source);
    FormatOptions narrow;
    narrow.width = 12;
    EXPECT_EQ(formatText(source, narrow), "f(\n    alpha,\n    beta,\n    gamma\n);\n");
    // A wide character counts two columns: 9 characters, 13 columns.
    EXPECT_EQ(formatText("f(\"日本語\", b);\n", narrow), "f(\n    \"日本語\",\n    b\n);\n");
}

TEST(FormatterTests, Indent)
{
    FormatOptions options;
    options.indent = 2;
    EXPECT_EQ(formatText("fun f() { if (x) { g(); } }", options), "fun f() {\n  if (x) {\n    g();\n  }\n}\n");
}

TEST(FormatterTests, LineBreaksOfTheSource)
{
    EXPECT_EQ(formatText("var a = 1;\r\nvar  b = 2;\r\n"), "var a = 1;\r\nvar b = 2;\r\n");
    EXPECT_EQ(formatText("var a = 1;\nvar  b = 2;\r\n"), "var a = 1;\nvar b = 2;\n");
}

TEST(FormatterTests, MultilineStringsAreKept)
{
    const std::string source = "fun f() {\n    const s = \"\"\"\n      two  \n    lines\n    \"\"\";\n}\n";
    EXPECT_EQ(formatText(source), source);
    // Moved: the text keeps its lines (its value depends on the indentation of the closing line).
    EXPECT_EQ(formatText("const s = \"\"\"\n  a\n  \"\"\";"), "const s = \"\"\"\n  a\n  \"\"\";\n");
}

TEST(FormatterTests, TrailingCommentsAreAligned)
{
    EXPECT_EQ(formatText("a(); // one\nbbbb(); // two\n\nc(); // three\n"),
              "a();    // one\nbbbb(); // two\n\nc(); // three\n");
}

// U19: what a program writes in an object (DU15): the layout of a whole file, at the indentation of its place.
TEST(FormatterTests, MembersOfAnObject)
{
    const auto members = [](const std::string& text, int column, int width = 120) {
        FormatOptions options;
        options.width = width;
        const auto result = ikizama::core::compiler::formatMembers(text, column, options);
        EXPECT_TRUE(result.text.has_value()) << text;
        return result.text.value_or("");
    };
    EXPECT_EQ(members("width:100.0;", 8), "        width: 100.0;\n");
    EXPECT_EQ(members("ui::Text{text:\"a\";}", 4), "    ui::Text { text: \"a\"; }\n");
    EXPECT_EQ(members("ui::Text {\nid:a; text:\"a\"; onClicked{f();}\n}", 4),
              "    ui::Text {\n        id: a;\n        text: \"a\";\n        onClicked { f(); }\n    }\n");
    EXPECT_EQ(members("width: 1.0;\n\n// the rest\nui::Text { }", 0), "width: 1.0;\n\n// the rest\nui::Text { }\n");
    // The column counts in the width.
    EXPECT_EQ(members("ui::Text { text: \"a\"; }", 16, 40), "                ui::Text { text: \"a\"; }\n");
    EXPECT_EQ(members("ui::Text { text: \"a\"; }", 18, 40),
              "                  ui::Text {\n                      text: \"a\";\n                  }\n");
    EXPECT_EQ(members("", 4), "");
    // Also what only an object has, and what only the component has.
    EXPECT_EQ(members("anchors.fill:parent;", 4), "    anchors.fill: parent;\n");
    EXPECT_EQ(members("property count:int=0;", 4), "    property count : int = 0;\n");

    // Not the members of an object: no text, and where it is wrong in the fragment.
    const auto wrong = ikizama::core::compiler::formatMembers("width 100.0;", 4);
    EXPECT_FALSE(wrong.text.has_value());
    ASSERT_FALSE(wrong.diagnostics.diagnostics().empty());
    const auto& diagnostic = wrong.diagnostics.diagnostics().front();
    ASSERT_TRUE(diagnostic.primary && diagnostic.primary->span);
    EXPECT_EQ(diagnostic.primary->span->start, 0);
    EXPECT_FALSE(ikizama::core::compiler::formatMembers("} component Other {", 4).text.has_value());
}
