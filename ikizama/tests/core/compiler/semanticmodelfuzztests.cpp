// T50: the semantic model of code being typed. The prefixes of every program of tests/programs are compiled with the
// model: no crash, no internal error, and the queries answer at the end of the prefix. By default the prefixes end
// after the tokens that leave the code incomplete (`.`, `::`, `(`, `,`, operators, keywords) and after one token out of
// three (a compilation costs about 1 ms in Debug); with the environment variable IKIZAMA_FUZZ_ALL=1, at every
// character (more than a minute in Debug).

#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/tests/global/componentsmodule.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <set>
#include <string>
#include <vector>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace fs = std::filesystem;

namespace {

std::vector<fs::path> programs()
{
    std::vector<fs::path> paths;

    for (const auto& entry : fs::recursive_directory_iterator(IKIZAMA_TEST_PROGRAMS_DIR)) {
        if (entry.is_regular_file() && (entry.path().extension() == ".iki" || entry.path().extension() == ".ikui")) {
            paths.push_back(entry.path());
        }
    }

    std::sort(paths.begin(), paths.end());
    return paths;
}

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// Exercises every query at the offset.
void query(const SemanticModel& model, int32_t offset)
{
    std::ignore = model.symbolAt(0, offset);
    std::ignore = model.definition(0, offset);
    std::ignore = model.visibleSymbolsAt(0, offset);
    std::ignore = model.membersAt(0, offset);
    std::ignore = model.typeAt(0, offset);
    std::ignore = model.signatureAt(0, offset);
    std::ignore = model.scopeAt(0, offset);
    std::ignore = model.documentSymbols(0);
    std::ignore = model.memberAt(0, offset);
    // U19.
    std::ignore = model.treePositionAt(0, offset);
    std::ignore = model.assignedTypeAt(0, offset);
    std::ignore = model.insideTree(0, offset);

    if (const auto occurrence = model.symbolAt(0, offset)) {
        std::ignore = model.references(occurrence->symbol);
    }
}

} // namespace

// One program out of PARTS, so that the parts run in parallel (a CTest for each).
constexpr int PARTS = 4;

class SemanticModelFuzzTests : public testing::TestWithParam<int>
{
};

TEST_P(SemanticModelFuzzTests, EveryPrefixOfEveryProgram)
{
    std::vector<fs::path> paths;

    for (std::size_t i = 0; const auto& path : programs()) {
        if (i++ % PARTS == static_cast<std::size_t>(GetParam())) {
            paths.push_back(path);
        }
    }

    ASSERT_FALSE(paths.empty()) << "no .iki file found in " << IKIZAMA_TEST_PROGRAMS_DIR;
    const FileModuleLoader loader;
    CompilationOptions options;
    options.semanticModel = true;
    // U19: the components are made of the items of a module (the programs without_library are compiled with it too).
    options.natives = &ikizama::tests::componentsRegistry();

    const char* all = std::getenv("IKIZAMA_FUZZ_ALL");
    const bool everyCharacter = all && std::string(all) == "1";

    std::size_t compilations = 0;

    for (const auto& path : paths) {
        const auto text = UnicodeString::fromUTF8(read(path));
        const auto name = fs::relative(path, IKIZAMA_TEST_PROGRAMS_DIR).generic_string();
        std::set<int32_t> lengths;

        if (everyCharacter) {
            for (int32_t length = 0; length <= text.length(); ++length) {
                lengths.insert(length);
            }
        }
        else {
            Scanner scanner(text);
            scanner.setRecovery(true);
            std::ignore = scanner.scanTokens();
            // After the tokens that leave the code incomplete, and one token out of three.
            std::size_t index = 0;

            for (const auto& token : *scanner.tokens()) {
                const auto type = token->type();
                const bool incomplete = type != Token::TokenType::IDENTIFIER && type != Token::TokenType::NUMBER &&
                                        type != Token::TokenType::STRING && type != Token::TokenType::SEMICOLON &&
                                        type != Token::TokenType::RIGHT_PAREN && type != Token::TokenType::RIGHT_BRACE;
                if (incomplete || index++ % 3 == 0) {
                    lengths.insert(token->span().end);
                }
            }
        }

        for (const auto length : lengths) {
            // Not inside a surrogate pair.
            if (length > 0 && length < text.length() && U16_IS_TRAIL(text.charAt(length))) {
                continue;
            }

            std::string prefix;
            UnicodeString(text, 0, length).toUTF8String(prefix);
            const auto compilation = compileProgram(name, path, prefix, loader, options);
            ++compilations;
            ASSERT_TRUE(compilation.model) << name << " at " << length;
            ASSERT_EQ(compilation.model->internalError(), "") << name << " at " << length;
            ASSERT_NE(compilation.failedStage, Compilation::Stage::Internal) << name << " at " << length;
            query(*compilation.model, length);
        }
    }

    EXPECT_GT(compilations, paths.size());
}

INSTANTIATE_TEST_SUITE_P(Parts, SemanticModelFuzzTests, testing::Range(0, PARTS));
