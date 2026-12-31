// The examples of docs/guide.md: every ```ikizama block is a complete program that compiles without errors or warnings
// and runs without a runtime error (the blocks marked ```text are not checked). T52: the ```ikizama blocks of the guide and
// of docs/embedding.md are formatted (`ikizama-dev fmt`). T68: the ones of docs/ai-reference.md run too (not formatted:
// the columns of their comments would be read for nothing) and what their comments say is checked: `value; // => 3` is
// equal to 3, `// prints: a` is the next line of the output. T59: the blocks of docs/getting-started.md are formatted too,
// and the block after `It prints:` is the output of the example before it.

#include <ikizama/core/compiler/formatter.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/tests/global/runner.h>

#include <algorithm>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace {

struct Example
{
    std::size_t line = 0;
    std::string code;
};

std::vector<Example> examples(const std::string& path)
{
    std::ifstream in(path);
    std::vector<Example> result;
    std::string text;
    std::size_t number = 0;
    bool inside = false;

    while (std::getline(in, text)) {
        ++number;

        if (!inside && text == "```ikizama") {
            inside = true;
            result.push_back(Example{number + 1, {}});
        }
        else if (inside && text == "```") {
            inside = false;
        }
        else if (inside) {
            result.back().code += text + "\n";
        }
    }

    return result;
}

// The example with an assertion for each `value; // => expected`, on the same lines.
std::string withChecks(const std::string& code)
{
    const std::string mark = "; // => ";
    std::istringstream lines(code);
    std::string result;
    // Where the statement that ends at a `}` starts: after an empty line or the end of another statement.
    std::size_t statement = 0;

    for (std::string line; std::getline(lines, line);) {
        const auto start = result.size();
        const auto end = line.find(mark);

        if (end == std::string::npos) {
            result += line + "\n";

            if (line.empty() || (!line.starts_with(" ") && line.ends_with(";"))) {
                statement = result.size();
            }

            continue;
        }

        result += line.substr(0, end) + ") == (" + line.substr(end + mark.size()) + "));\n";
        result.insert(line.starts_with("}") ? statement : start, "assert((");
        statement = result.size();
    }

    return result;
}

// The lines `// prints: ...`.
std::string printedLines(const std::string& code)
{
    const std::string mark = "// prints: ";
    std::istringstream lines(code);
    std::string result;

    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with(mark)) {
            result += line.substr(mark.size()) + "\n";
        }
    }

    return result;
}

// The ```text block after the line `It prints:` that follows the example.
std::optional<std::string> outputAfter(const std::string& path, const Example& example)
{
    std::ifstream in(path);
    std::string text;
    const auto last =
        example.line + static_cast<std::size_t>(std::count(example.code.begin(), example.code.end(), '\n'));

    for (std::size_t number = 0; number < last && std::getline(in, text); ++number) {
    }

    for (const char* expected : {"", "It prints:", "", "```text"}) {
        if (!std::getline(in, text) || text != expected) {
            return std::nullopt;
        }
    }

    std::string result;

    while (std::getline(in, text) && text != "```") {
        result += text + "\n";
    }

    return result;
}

} // namespace

TEST(GuideTests, everyExampleRuns)
{
    const std::string path = IKIZAMA_DOCS_DIR "/guide.md";
    const auto all = examples(path);
    ASSERT_GT(all.size(), 20u) << "no examples found in " << path;

    for (const auto& example : all) {
        ikizama::tests::RunOptions options;
        options.fileName = "guide.md";
        const auto result = ikizama::tests::runSource(example.code, options);
        EXPECT_FALSE(result.error) << "the example at docs/guide.md:" << example.line << "\n" << result.diagnostics;
        EXPECT_EQ(result.diagnostics, "") << "the example at docs/guide.md:" << example.line;
    }
}

TEST(GuideTests, everyExampleForBeginnersPrintsWhatItSays)
{
    const std::string path = IKIZAMA_DOCS_DIR "/getting-started.md";
    const auto all = examples(path);
    ASSERT_GT(all.size(), 8u) << "no examples found in " << path;
    std::size_t checked = 0;

    for (const auto& example : all) {
        ikizama::tests::RunOptions options;
        options.fileName = "getting-started.md";
        const auto result = ikizama::tests::runSource(example.code, options);
        const auto place = "the example at docs/getting-started.md:" + std::to_string(example.line);
        EXPECT_FALSE(result.error) << place << "\n" << result.diagnostics;
        EXPECT_EQ(result.diagnostics, "") << place;

        if (const auto expected = outputAfter(path, example)) {
            EXPECT_EQ(result.output, *expected) << place;
            ++checked;
        }
    }

    EXPECT_GT(checked, 5u);
}

TEST(GuideTests, theReferenceForAssistantsIsTrue)
{
    const std::string path = IKIZAMA_DOCS_DIR "/ai-reference.md";
    const auto all = examples(path);
    ASSERT_GT(all.size(), 8u) << "no examples found in " << path;

    for (const auto& example : all) {
        ikizama::tests::RunOptions options;
        options.fileName = "ai-reference.md";
        const auto result = ikizama::tests::runSource(withChecks(example.code), options);
        const auto place = "the example at docs/ai-reference.md:" + std::to_string(example.line);
        EXPECT_FALSE(result.error) << place << "\n" << result.diagnostics;
        EXPECT_EQ(result.diagnostics, "") << place;
        EXPECT_EQ(result.output, printedLines(example.code)) << place;
    }
}

// Every keyword and every library is in the reference (the signatures of the libraries: QueryTests).
TEST(GuideTests, theReferenceForAssistantsIsComplete)
{
    std::ifstream in(IKIZAMA_DOCS_DIR "/ai-reference.md");
    std::stringstream buffer;
    buffer << in.rdbuf();
    const auto text = buffer.str();
    const auto start = text.find("## Keywords");
    const auto end = text.find("\n## ", start);
    ASSERT_NE(end, std::string::npos);
    std::string words = text.substr(start, end - start);
    std::replace_if(words.begin(), words.end(), [](char c) { return c == '`' || c == '\n'; }, ' ');

    for (const bool reserved : {false, true}) {
        for (const auto& word : ikizama::core::compiler::Scanner::keywords(reserved)) {
            EXPECT_NE(words.find(" " + word + " "), std::string::npos) << word;
        }
    }

    for (const auto& name : ikizama::core::stdlib::standardLibrary().moduleNames()) {
        EXPECT_NE(text.find("### `" + name + "`"), std::string::npos) << name;
    }
}

TEST(GuideTests, everyExampleIsFormatted)
{
    for (const std::string name : {"guide.md", "getting-started.md", "embedding.md"}) {
        const auto path = IKIZAMA_DOCS_DIR "/" + name;

        for (const auto& example : examples(path)) {
            const auto result = ikizama::core::compiler::formatSource(example.code);
            ASSERT_TRUE(result.text.has_value()) << "the example at docs/" << name << ":" << example.line;
            EXPECT_EQ(*result.text, example.code)
                << "the example at docs/" << name << ":" << example.line << " is not formatted (ikizama-dev fmt)";
        }
    }
}
