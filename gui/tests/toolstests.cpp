// U19: the tools of the language on the components of the GUI, with its real module and its controls: the semantic model
// of the examples and of code being typed (no internal error, the queries answer), and what it knows of the controls. The
// language has its own tests with a small module (ikizama/tests/core/compiler/semanticcomponenttests.cpp).
#include "module/libraries.h"
#include "module/uimodule.h"

#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

using core::common::UnicodeString;
using core::compiler::Compilation;
using core::compiler::SemanticModel;

struct Tools
{
    core::common::NativeRegistry registry;
    std::unique_ptr<UiModule> module;
    std::unique_ptr<GuiLibraryLoader> libraries;

    Tools()
    {
        core::stdlib::addStandardLibrary(registry);
        module = std::make_unique<UiModule>(registry);
        libraries = std::make_unique<GuiLibraryLoader>(std::vector<std::filesystem::path>{}, &registry);
    }

    [[nodiscard]] Compilation compile(const std::filesystem::path& path, const std::string& text) const
    {
        core::compiler::CompilationOptions options;
        options.semanticModel = true;
        options.natives = &registry;
        options.libraries = libraries.get();
        return compileProgram(path.filename().string(), path, text, core::compiler::FileModuleLoader(), options);
    }
};

std::vector<std::filesystem::path> componentFiles(const std::filesystem::path& folder)
{
    std::vector<std::filesystem::path> files;

    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() == ".ikui") {
            files.push_back(entry.path());
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

std::optional<SemanticModel::Member> memberOf(const SemanticModel& model, const std::string& object, const char* name)
{
    for (const auto* component : model.components(0)) {
        for (const auto& item : component->objects) {
            if (item.id != object || !item.type) {
                continue;
            }

            for (auto& member : model.membersOf(*item.type)) {
                if (member.name == name) {
                    return std::move(member);
                }
            }
        }
    }

    return std::nullopt;
}

} // namespace

TEST(ToolsTests, ModelOfTheExamples)
{
    const Tools tools;
    const auto files = componentFiles(IKIZAMA_GUI_EXAMPLES_DIR);
    ASSERT_GT(files.size(), 4u);

    for (const auto& file : files) {
        SCOPED_TRACE(file.filename().string());
        const auto compilation = tools.compile(file, readFile(file));
        EXPECT_TRUE(compilation.succeeded());
        ASSERT_TRUE(compilation.model);
        EXPECT_EQ(compilation.model->internalError(), "");
        const auto components = compilation.model->components(0);
        EXPECT_FALSE(components.empty());

        for (const auto* component : components) {
            EXPECT_TRUE(component->symbol) << component->name;

            for (const auto& object : component->objects) {
                EXPECT_TRUE(object.type) << component->name << "/" << object.className;
                EXPECT_TRUE(object.closed);
            }
        }
    }
}

// The prefixes of the examples and of the controls, as while they are typed.
TEST(ToolsTests, ModelOfCodeBeingTyped)
{
    const Tools tools;
    auto files = componentFiles(IKIZAMA_GUI_EXAMPLES_DIR);

    for (const auto& file : componentFiles(std::filesystem::path(IKIZAMA_GUI_SOURCE_DIR) / ".." / "lib")) {
        files.push_back(file);
    }

    for (const auto& file : files) {
        const auto text = UnicodeString::fromUTF8(readFile(file));
        core::compiler::Scanner scanner(text);
        std::ignore = scanner.scanTokens();
        const auto& tokens = *scanner.tokens();
        // About 10 places per file: each compilation sees the whole module and the controls.
        const auto step = std::max<std::size_t>(1, tokens.size() / 10);

        for (std::size_t i = 0; i < tokens.size(); i += step) {
            const auto offset = tokens[i]->span().end;
            std::string prefix;
            UnicodeString(text, 0, offset).toUTF8String(prefix);
            const auto compilation = tools.compile(file, prefix);
            ASSERT_TRUE(compilation.model) << file << " at " << offset;
            const auto& model = *compilation.model;
            ASSERT_EQ(model.internalError(), "") << file << " at " << offset;
            std::ignore = model.symbolAt(0, offset);
            std::ignore = model.visibleSymbolsAt(0, offset);
            std::ignore = model.membersAt(0, offset);
            std::ignore = model.memberAt(0, offset);
            std::ignore = model.typeAt(0, offset);
            std::ignore = model.signatureAt(0, offset);
            std::ignore = model.assignedTypeAt(0, offset);
            std::ignore = model.documentSymbols(0);

            if (const auto at = model.treePositionAt(0, offset)) {
                ASSERT_LT(at->object, at->component->objects.size());
            }
        }
    }
}

// The controls come from a compiled library: their properties and their signals have their documentation.
TEST(ToolsTests, MembersOfTheControls)
{
    const Tools tools;
    const auto compilation = tools.compile("main.ikui",
                                           "import controls;\n"
                                           "export component Main : controls::Window {\n"
                                           "    controls::Button { id: save; }\n"
                                           "    controls::Slider { id: volume; }\n"
                                           "}\n");
    ASSERT_TRUE(compilation.succeeded());
    const auto& model = *compilation.model;
    const auto primary = memberOf(model, "save", "primary");
    ASSERT_TRUE(primary);
    EXPECT_EQ(primary->kind, SemanticModel::Member::Kind::Property);
    EXPECT_EQ(primary->type->toString(), "bool");
    EXPECT_FALSE(primary->documentation.empty());
    const auto width = memberOf(model, "save", "width");
    ASSERT_TRUE(width);
    EXPECT_EQ(width->type->toString(), "real");
    EXPECT_FALSE(width->documentation.empty());
    const auto moved = memberOf(model, "volume", "moved");
    ASSERT_TRUE(moved);
    EXPECT_EQ(moved->kind, SemanticModel::Member::Kind::Signal);
    EXPECT_EQ(moved->parameters.size(), 1u);
}

} // namespace ikizama::gui::tests
