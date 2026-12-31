// U11: the documentation of the GUI checked by its tests: every ```ikizama block of the guide (docs/guide.md) is a
// complete program, run headless without warnings and errors (as GuideTests does for the guide of the language); the
// reference of the module ui (docs/reference.md) is the one written from its declarations (IKIZAMA_BLESS=1 rewrites
// it). U14: the catalog of the errors of the GUI (docs/errors.md) has every code the library uses, each produced by a
// test.
#include "module/libraries.h"
#include "module/reference.h"
#include "module/scriptlogic.h"
#include "testing/testrunner.h"
#include "window/application.h"

#include <ikizama/core/compiler/formatter.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

const std::filesystem::path DocsDirectory = IKIZAMA_GUI_DOCS_DIR;

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

struct Block
{
    int line = 0;
    std::string source;
    // U18: a ```ikui block, a file of components.
    bool component = false;
    std::string file = "guide.md";
};

// The ```ikizama and ```ikui blocks of a Markdown file, with the line of their first line.
std::vector<Block> ikizamaBlocks(const std::string& text)
{
    std::vector<Block> blocks;
    std::istringstream lines(text);
    std::string line;
    int number = 0;
    bool inside = false;
    bool other = false;
    Block block;

    while (std::getline(lines, line)) {
        ++number;

        if (!inside && !other && line.starts_with("```")) {
            if (line == "```ikizama" || line == "```ikui") {
                inside = true;
                block = Block{number + 1, {}, line == "```ikui", "guide.md"};
            }
            else {
                other = true;
            }

            continue;
        }

        if ((inside || other) && line == "```") {
            if (inside) {
                blocks.push_back(block);
            }

            inside = false;
            other = false;
            continue;
        }

        if (inside) {
            block.source += line + "\n";
        }
    }

    return blocks;
}

// A program with tests.
bool isTest(const Block& block)
{
    return block.source.find("#[test") != std::string::npos;
}

} // namespace

TEST(GuideTests, ProgramsRunWithoutWarnings)
{
    auto blocks = ikizamaBlocks(readFile(DocsDirectory / "guide.md"));
    ASSERT_GE(blocks.size(), 5u);

    // U18: the components of their reference; U20: the controls; U15: the animations; U16: the states; U32: the preview.
    for (const char* name : {"ikui.md",
                             "controls.md",
                             "textedit.md",
                             "images.md",
                             "animations.md",
                             "states.md",
                             "lists.md",
                             "windows.md",
                             "menus.md",
                             "dragdrop.md",
                             "desktop.md",
                             "accessibility.md",
                             "tools.md"}) {
        for (auto& block : ikizamaBlocks(readFile(DocsDirectory / name))) {
            block.file = name;
            blocks.push_back(std::move(block));
        }
    }

    // Without the tests, which need their runner (below).
    std::erase_if(blocks, isTest);

    for (const Block& block : blocks) {
        SCOPED_TRACE(block.file + ":" + std::to_string(block.line));
        std::mutex mutex;
        std::vector<std::string> problems;
        ScriptOptions script;
        script.source = block.source;
        script.name = block.component ? "guide.ikui" : "guide.md";
        script.onError = [&](const embed::Error& error) {
            const std::lock_guard lock(mutex);
            problems.push_back(error.text);
        };
        auto logic = std::make_unique<ScriptLogic>(std::move(script));
        ApplicationOptions options;
        options.headless = true;
        options.gpu = false;
        options.fonts.systemFonts = false;
        options.vm.natives = &logic->natives();
        const GuiLibraryLoader libraries({}, &logic->natives());
        options.vm.libraries = &libraries;
        options.vm.onOutput = [](std::string_view) {
        };
        options.log = [&](LogLevel level, std::string_view message) {
            if (level != LogLevel::Info) {
                const std::lock_guard lock(mutex);
                problems.emplace_back(message);
            }
        };
        Application application(std::move(options), std::move(logic));
        std::string error;
        ASSERT_TRUE(application.start(error)) << error;

        // Two seconds of virtual time: the timers of the examples fire.
        for (int frame = 0; frame < 120 && application.iterate(); ++frame) {
        }

        application.shutdown();
        EXPECT_EQ(application.exitCode(), 0);

        for (const auto& problem : problems) {
            ADD_FAILURE() << problem;
        }
    }
}

// U19: the blocks of components have the layout of `ikizama-dev fmt`.
TEST(GuideTests, ComponentsAreFormatted)
{
    for (const char* name : {"guide.md",
                             "ikui.md",
                             "controls.md",
                             "textedit.md",
                             "images.md",
                             "animations.md",
                             "states.md",
                             "lists.md",
                             "windows.md",
                             "menus.md",
                             "dragdrop.md",
                             "desktop.md",
                             "accessibility.md",
                             "tools.md"}) {
        for (const auto& block : ikizamaBlocks(readFile(DocsDirectory / name))) {
            if (block.component) {
                core::compiler::FormatOptions options;
                options.components = true;
                const auto result = core::compiler::formatSource(block.source, options);
                ASSERT_TRUE(result.text.has_value()) << name << ":" << block.line;
                EXPECT_EQ(*result.text, block.source) << name << ":" << block.line << " is not formatted";
            }
        }
    }
}

// U12: the programs with tests, of the guide, of testing.md, (U20) of controls.md and (U22) of textedit.md (U28: of
// accessibility.md): their tests pass.
TEST(GuideTests, TestsPass)
{
    const auto folder = std::filesystem::path(IKIZAMA_GUI_TEST_DIR) / "doctests";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    for (const char* name : {"guide", "testing", "controls", "textedit", "menus", "desktop", "accessibility"}) {
        auto blocks = ikizamaBlocks(readFile(DocsDirectory / (std::string(name) + ".md")));
        std::erase_if(blocks, [](const Block& block) { return !isTest(block); });
        EXPECT_FALSE(blocks.empty()) << name;

        for (const Block& block : blocks) {
            SCOPED_TRACE(std::string(name) + ".md:" + std::to_string(block.line));
            const auto file =
                folder / (std::string(name) + std::to_string(block.line) + (block.component ? ".ikui" : ".iki"));
            std::ofstream(file, std::ios::binary) << block.source;
            apptest::RunnerOptions options;
            options.gpu = false;
            // Their snapshots are new.
            options.bless = true;
            options.colors = false;
            const auto path = file.generic_u8string();
            const auto report = apptest::testFile({path.begin(), path.end()}, options);
            EXPECT_FALSE(report.error) << report.error->text;
            EXPECT_EQ(report.warnings, "");
            EXPECT_FALSE(report.runs.empty());

            for (const auto& run : report.runs) {
                EXPECT_EQ(run.result.outcome, embed::TestResult::Outcome::Passed) << run.errorText;
            }
        }
    }
}

TEST(ReferenceTests, ReferenceIsUpToDate)
{
    core::common::NativeRegistry registry;
    core::stdlib::addStandardLibrary(registry);
    const UiModule module(registry);
    const std::string reference = moduleReference(registry, "ui") + "\n";
    const auto path = DocsDirectory / "reference.md";

    if (const char* bless = std::getenv("IKIZAMA_BLESS"); bless != nullptr && std::string(bless) == "1") {
        std::ofstream(path, std::ios::binary) << reference;
        return;
    }

    ASSERT_TRUE(std::filesystem::exists(path)) << "missing " << path << " (run with IKIZAMA_BLESS=1)";
    EXPECT_EQ(readFile(path), reference) << "docs/reference.md is out of date: run the tests with IKIZAMA_BLESS=1";
}

namespace {

// The codes U0xxx written in the files of the folder (recursively) with one of the extensions.
std::set<std::string> codesIn(const std::filesystem::path& folder, const std::set<std::string>& extensions)
{
    static const std::regex Code("U0[0-9]{3}");
    std::set<std::string> codes;

    for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
        if (!entry.is_regular_file() || !extensions.contains(entry.path().extension().string())) {
            continue;
        }

        const std::string text = readFile(entry.path());

        for (auto it = std::sregex_iterator(text.begin(), text.end(), Code); it != std::sregex_iterator(); ++it) {
            codes.insert(it->str());
        }
    }

    return codes;
}

} // namespace

TEST(GuiErrorCatalogTests, EveryCodeIsCatalogedAndTested)
{
    // The sections of the catalog: `### <code> — <title>`.
    std::set<std::string> cataloged;
    std::istringstream lines(readFile(DocsDirectory / "errors.md"));

    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with("### U0")) {
            cataloged.insert(line.substr(4, 5));
        }
    }

    ASSERT_FALSE(cataloged.empty());
    const auto used = codesIn(IKIZAMA_GUI_SOURCE_DIR, {".cpp", ".h"});

    for (const auto& code : used) {
        EXPECT_TRUE(cataloged.contains(code)) << code << " is used by the library but not in docs/errors.md";
    }

    for (const auto& code : cataloged) {
        EXPECT_TRUE(used.contains(code)) << code << " is in docs/errors.md but the library does not use it";
    }

    // Produced by a test: a C++ test, a test in Ikizama or the expected output of an end-to-end test.
    const auto tested =
        codesIn(IKIZAMA_GUI_TESTS_SOURCE_DIR, {".cpp", ".iki", ".transcript", ".stdout", ".stderr", ".json", ".txt"});
    for (const auto& code : cataloged) {
        EXPECT_TRUE(tested.contains(code)) << code << " is produced by no test of gui/tests";
    }
}

} // namespace ikizama::gui::tests
