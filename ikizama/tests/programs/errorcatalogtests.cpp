// Every code of docs/errors.md is produced by at least one test: its code appears in a file below tests/ (a program
// with its expectation or its golden .stderr, a C++ test, an end-to-end or language server session). A code that is
// no longer produced says so at the beginning of its section ("No longer reported", "Reserved") and is skipped.

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace fs = std::filesystem;

namespace {

struct CatalogCode
{
    std::string code;
    bool retired = false;
};

std::string readFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The codes of the catalog, from the headings `### E0200 — ...`; the first line of text after a heading says whether
// the code is retired.
std::vector<CatalogCode> catalogCodes(const fs::path& path)
{
    static const std::regex heading(R"(^### ([EW]\d{4}) )");
    std::vector<CatalogCode> codes;
    std::istringstream lines(readFile(path));
    bool waitingForText = false;

    for (std::string line; std::getline(lines, line);) {
        std::smatch m;

        if (std::regex_search(line, m, heading)) {
            codes.push_back(CatalogCode{m[1].str()});
            waitingForText = true;
        }
        else if (waitingForText && !line.empty()) {
            codes.back().retired = line.starts_with("No longer reported") || line.starts_with("Reserved");
            waitingForText = false;
        }
    }

    return codes;
}

// Every code written in the test files.
std::set<std::string> testedCodes(const fs::path& folder, const fs::path& self)
{
    static const std::set<std::string> extensions{
        ".iki", ".ikui", ".stderr", ".stdout", ".cpp", ".h", ".expected", ".session", ".input", ".json"};
    static const std::regex code(R"([EW]\d{4})");
    std::set<std::string> codes;

    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        if (!entry.is_regular_file() || !extensions.contains(entry.path().extension().string()) ||
            fs::equivalent(entry.path(), self)) {
            continue;
        }

        const auto text = readFile(entry.path());

        for (auto it = std::sregex_iterator(text.begin(), text.end(), code); it != std::sregex_iterator(); ++it) {
            codes.insert(it->str());
        }
    }

    return codes;
}

} // namespace

TEST(ErrorCatalogTests, everyCodeHasATest)
{
    const auto codes = catalogCodes(IKIZAMA_DOCS_DIR "/errors.md");
    ASSERT_GT(codes.size(), 100u) << "no codes found in " IKIZAMA_DOCS_DIR "/errors.md";
    const fs::path tests = fs::path(IKIZAMA_TEST_PROGRAMS_DIR).parent_path();
    const auto tested = testedCodes(tests, fs::path(IKIZAMA_TEST_PROGRAMS_DIR) / "errorcatalogtests.cpp");

    for (const auto& [code, retired] : codes) {
        if (retired) {
            EXPECT_FALSE(tested.contains(code)) << code << " is retired in docs/errors.md but a test produces it";
        }
        else {
            EXPECT_TRUE(tested.contains(code))
                << code << " (docs/errors.md) is not produced by any test below " << tests.generic_string();
        }
    }
}

// T66: the codes whose diagnostics have a fix in the golden files are in the table "Fixes" of the catalog.
TEST(ErrorCatalogTests, theTableOfTheFixesIsComplete)
{
    const auto catalog = readFile(fs::path(IKIZAMA_DOCS_DIR) / "errors.md");
    const auto start = catalog.find("\n## Fixes\n");
    ASSERT_NE(start, std::string::npos);
    const auto table = catalog.substr(start, catalog.find("\n## ", start + 1) - start);
    static const std::regex header(R"(^(?:error|warning)\[([EW]\d{4})\])");
    std::size_t fixes = 0;

    for (const auto& entry : fs::recursive_directory_iterator(IKIZAMA_TEST_PROGRAMS_DIR)) {
        if (entry.path().extension() != ".stderr") {
            continue;
        }

        std::istringstream lines(readFile(entry.path()));
        std::string code;

        for (std::string line; std::getline(lines, line);) {
            std::smatch match;

            if (std::regex_search(line, match, header)) {
                code = match[1];
            }
            else if (line.find("= fix: ") != std::string::npos) {
                ++fixes;
                EXPECT_NE(table.find("`" + code + "`"), std::string::npos)
                    << code << " has a fix (" << entry.path().filename().generic_string()
                    << ") and is not in the table of docs/errors.md";
            }
        }
    }

    EXPECT_GT(fixes, 0U);
}
