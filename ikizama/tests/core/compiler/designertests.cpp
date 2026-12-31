// U35: the core of the visual editor (designer.h). The cases of tests/designer: `name.ikui` and its operations
// `name.ops` (one JSON object per line, each applied to the file as it is), the changes and the objects after each one in
// `name.expected` (rewritten with IKIZAMA_BLESS=1). What an operation makes compiles without new errors, with the
// module `ui` of the tests; random operations on the files of tests/programs/components give a file that compiles or
// are refused.

#include <ikizama/core/compiler/designer.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/tests/global/componentsmodule.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace json = ikizama::core::common::json;
using namespace ikizama::core::compiler;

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

Compilation compile(const std::string& name, const std::string& text)
{
    CompilationOptions options;
    options.semanticModel = true;
    options.natives = &ikizama::tests::componentsRegistry();
    const MemoryModuleLoader loader;
    return compileProgram(name, name, text, loader, options);
}

// The errors of a compilation, without their places.
std::vector<std::string> errorsOf(const Compilation& compilation)
{
    std::vector<std::string> errors;

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        if (diagnostic.severity == ikizama::core::common::Severity::Error) {
            errors.push_back(diagnostic.code + " " + diagnostic.message);
        }
    }

    std::sort(errors.begin(), errors.end());
    return errors;
}

// The errors of the second that the first has not.
std::vector<std::string> newErrors(const std::vector<std::string>& before, const std::vector<std::string>& after)
{
    std::vector<std::string> result;
    std::set_difference(after.begin(), after.end(), before.begin(), before.end(), std::back_inserter(result));
    return result;
}

// The objects of the components of a file: their paths, ids and classes, indented by depth.
std::string outline(const SemanticModel& model)
{
    std::string text;

    for (const auto* component : model.components(0)) {
        for (const auto& object : component->objects) {
            int depth = 0;

            for (auto parent = object.parent; parent; parent = component->objects[*parent].parent) {
                ++depth;
            }

            text += std::string(static_cast<std::size_t>(depth) * 2, ' ') + object.path;

            if (!object.id.empty()) {
                text += " #" + object.id;
            }

            text += "\n";
        }
    }

    return text;
}

// The changed lines: `@@ line` and the old lines with `-`, the new ones with `+`.
std::string difference(const std::string& before, const std::string& after)
{
    std::vector<std::string> lines;
    std::istringstream in(before);

    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }

    std::string text;

    for (const auto& edit : designer::lineEdits(before, after)) {
        text += "@@ " + std::to_string(edit.first + 1) + "\n";

        for (auto k = edit.first; k < edit.last && k < lines.size(); ++k) {
            text += "-" + lines[k] + "\n";
        }

        std::istringstream added(edit.text);

        for (std::string line; std::getline(added, line);) {
            text += "+" + line + "\n";
        }
    }

    return text;
}

struct Applied
{
    designer::Result result;
    // The errors that the new text has and the old one had not; the object of the result.
    std::vector<std::string> errors;
    std::string object;
    std::string outline;
};

Applied apply(const std::string& name, const std::string& text, const designer::Operation& operation)
{
    const auto before = compile(name, text);
    Applied applied;
    applied.result = designer::apply(text, *before.model, 0, operation, FormatOptions{});

    if (!applied.result.text) {
        return applied;
    }

    const auto after = compile(name, *applied.result.text);
    applied.errors = newErrors(errorsOf(before), errorsOf(after));

    if (after.model) {
        applied.outline = outline(*after.model);

        if (applied.result.object) {
            const auto* object = designer::objectAt(*after.model, 0, *applied.result.object);
            applied.object =
                object != nullptr ? object->path : "<no object at " + std::to_string(*applied.result.object) + ">";
        }
    }

    return applied;
}

} // namespace

TEST(DesignerTests, Cases)
{
    const fs::path directory = fs::path(IKIZAMA_TEST_PROGRAMS_DIR) / ".." / "designer";
    std::vector<fs::path> files;

    for (const auto& entry : fs::directory_iterator(directory)) {
        if (entry.path().extension() == ".ikui") {
            files.push_back(entry.path());
        }
    }

    std::sort(files.begin(), files.end());
    ASSERT_FALSE(files.empty());

    for (const auto& file : files) {
        SCOPED_TRACE(file.filename().string());
        const auto text = readFile(file);
        const auto start = compile(file.filename().string(), text);
        ASSERT_TRUE(errorsOf(start).empty()) << errorsOf(start).front();
        auto opsPath = file;
        opsPath.replace_extension(".ops");
        std::istringstream ops(readFile(opsPath));
        std::string expected = "--- objects\n" + outline(*start.model);

        for (std::string line; std::getline(ops, line);) {
            if (line.empty() || line.starts_with("//")) {
                continue;
            }
            SCOPED_TRACE(line);
            std::string error;
            const auto operation = designer::readOperation(json::parse(line), error);
            ASSERT_TRUE(operation) << error;
            const auto applied = apply(file.filename().string(), text, *operation);
            expected += "\n=== " + line + "\n";

            if (!applied.result.text) {
                expected += "refused: " + applied.result.error + "\n";
                continue;
            }

            EXPECT_TRUE(applied.errors.empty()) << applied.errors.front() << "\n" << *applied.result.text;

            for (const auto& added : applied.errors) {
                expected += "error: " + added + "\n";
            }

            expected += difference(text, *applied.result.text);

            if (!applied.object.empty()) {
                expected += "object: " + applied.object + "\n";
            }

            expected += "--- objects\n" + applied.outline;
        }

        auto expectedPath = file;
        expectedPath.replace_extension(".expected");

        if (bless()) {
            std::ofstream(expectedPath, std::ios::binary) << expected;
        }

        EXPECT_EQ(expected, readFile(expectedPath));
    }
}

TEST(DesignerTests, ReadOperation)
{
    std::string error;
    auto operation = designer::readOperation(
        json::parse(R"({"kind": "move", "object": "A/B", "place": {"parent": "A", "index": 2}})"), error);
    ASSERT_TRUE(operation);
    EXPECT_EQ(operation->kind, designer::Operation::Kind::Move);
    EXPECT_EQ(operation->objects, std::vector<std::string>{"A/B"});
    EXPECT_EQ(operation->place.parent, "A");
    EXPECT_EQ(operation->place.index, 2u);
    EXPECT_FALSE(designer::readOperation(json::parse(R"({"kind": "jump"})"), error));
    EXPECT_EQ(error, "unknown kind of operation `jump`");
    EXPECT_FALSE(designer::readOperation(json::parse(R"([1])"), error));
    EXPECT_FALSE(designer::readOperation(json::parse(R"({"kind": "insert", "place": {"index": -1}})"), error));
    // U36: several values, in their order.
    operation = designer::readOperation(
        json::parse(R"({"kind": "setProperty", "object": "A/B", "values": {"y": "2.0", "x": "1.0"}})"), error);
    ASSERT_TRUE(operation);
    EXPECT_EQ(operation->values, (std::vector<std::pair<std::string, std::string>>{{"y", "2.0"}, {"x", "1.0"}}));
    EXPECT_FALSE(
        designer::readOperation(json::parse(R"({"kind": "setProperty", "object": "A", "values": {"x": 1}})"), error));
    EXPECT_EQ(error, "the value of `x` in `values` is not a text");
}

TEST(DesignerTests, LineEdits)
{
    const auto edits = designer::lineEdits("a\nb\nc\nd\n", "a\nx\nc\nd\ne\n");
    ASSERT_EQ(edits.size(), 2u);
    EXPECT_EQ(edits[0].first, 1u);
    EXPECT_EQ(edits[0].last, 2u);
    EXPECT_EQ(edits[0].text, "x\n");
    EXPECT_EQ(edits[1].first, 4u);
    EXPECT_EQ(edits[1].last, 4u);
    EXPECT_EQ(edits[1].text, "e\n");
    EXPECT_TRUE(designer::lineEdits("same", "same").empty());
}

// A file with a syntax error: the operations that do not touch it work, the others are refused.
TEST(DesignerTests, SyntaxErrors)
{
    const std::string text =
        "import ui;\n"
        "\n"
        "component Card : ui::Item {\n"
        "    ui::Text { text: \"a\"; }\n"
        "    ui::Item {\n"
        "        width: 2.0 +;\n"
        "    }\n"
        "}\n";
    const auto compiled = compile("card.ikui", text);
    std::vector<ikizama::core::common::Span> errors;

    for (const auto& diagnostic : compiled.diagnostics.diagnostics()) {
        if (diagnostic.primary && diagnostic.primary->span) {
            errors.push_back(*diagnostic.primary->span);
        }
    }

    ASSERT_FALSE(errors.empty());
    designer::Operation operation;
    operation.kind = designer::Operation::Kind::SetProperty;
    operation.objects = {"Card/Text"};
    operation.name = "text";
    operation.value = "\"b\"";
    auto result = designer::apply(text, *compiled.model, 0, operation, FormatOptions{}, errors);
    ASSERT_TRUE(result.text) << result.error;
    EXPECT_NE(result.text->find("text: \"b\";"), std::string::npos);
    // A value with an error is replaced (the error goes with it), a copy of it is refused.
    operation.objects = {"Card/Item"};
    operation.name = "width";
    result = designer::apply(text, *compiled.model, 0, operation, FormatOptions{}, errors);
    ASSERT_TRUE(result.text) << result.error;
    EXPECT_NE(result.text->find("width: \"b\";"), std::string::npos);
    operation.kind = designer::Operation::Kind::Duplicate;
    result = designer::apply(text, *compiled.model, 0, operation, FormatOptions{}, errors);
    EXPECT_FALSE(result.text);
    EXPECT_EQ(result.error, "the file has a syntax error there (line 6)");
    // The whole member with the error goes.
    operation.kind = designer::Operation::Kind::RemoveProperty;
    result = designer::apply(text, *compiled.model, 0, operation, FormatOptions{}, errors);
    ASSERT_TRUE(result.text) << result.error;
    EXPECT_EQ(result.text->find("width"), std::string::npos);
    // An object without its `}`.
    const std::string open = "import ui;\n\ncomponent Card : ui::Item {\n    ui::Item {\n        ui::Text { }\n}\n";
    const auto unclosed = compile("card.ikui", open);
    operation.kind = designer::Operation::Kind::Insert;
    operation.place.parent = "Card/Item";
    operation.className = "ui::Text";
    result = designer::apply(open, *unclosed.model, 0, operation, FormatOptions{});
    EXPECT_FALSE(result.text);
    EXPECT_EQ(result.error, "the object `Card` has no `}`");
}

// Random operations on the components of tests/programs/components: each gives a file without new errors, or is
// refused with a reason. IKIZAMA_FUZZ_ALL=1 tries more of them.
TEST(DesignerTests, RandomOperations)
{
    const fs::path directory = fs::path(IKIZAMA_TEST_PROGRAMS_DIR) / "components" / "run";
    std::vector<fs::path> files;

    for (const auto& entry : fs::directory_iterator(directory)) {
        if (entry.path().extension() == ".ikui") {
            files.push_back(entry.path());
        }
    }

    std::sort(files.begin(), files.end());
    files.push_back(fs::path(IKIZAMA_TEST_PROGRAMS_DIR) / ".." / "designer" / "objects.ikui");
    const bool all = std::getenv("IKIZAMA_FUZZ_ALL") != nullptr;
    std::mt19937 random(35);
    int done = 0;
    int refused = 0;

    for (const auto& file : files) {
        SCOPED_TRACE(file.filename().string());
        const auto text = readFile(file);
        const auto start = compile(file.filename().string(), text);

        if (!errorsOf(start).empty() || !start.model) {
            continue;
        }

        std::vector<const SemanticModel::TreeObject*> objects;

        for (const auto* component : start.model->components(0)) {
            for (const auto& object : component->objects) {
                objects.push_back(&object);
            }
        }

        if (objects.size() < 2) {
            continue;
        }

        const auto pick = [&]() {
            return objects[random() % objects.size()]->path;
        };

        for (int i = 0; i < (all ? 200 : 25); ++i) {
            designer::Operation operation;
            operation.kind = static_cast<designer::Operation::Kind>(random() % 9);
            operation.objects = {pick()};

            if (operation.kind == designer::Operation::Kind::Wrap && random() % 2 == 0) {
                operation.objects.push_back(pick());
            }

            operation.place.parent = pick();

            if (random() % 3 == 0) {
                operation.place.index = random() % 3;
            }

            if (random() % 4 == 0) {
                operation.place.parent.clear();
                operation.place.before = pick();
            }

            operation.className = "ui::Item";
            const char* names[] = {"label", "width", "visible", "color"};
            const char* values[] = {"\"x\"", "12.0", "false", "none"};
            const auto property = random() % 4;
            operation.name = operation.kind == designer::Operation::Kind::SetId ? "" : names[property];
            operation.value = values[property];
            SCOPED_TRACE(json::Value::makeObject({{"kind", static_cast<std::int64_t>(operation.kind)},
                                                  {"object", operation.objects.front()},
                                                  {"parent", operation.place.parent},
                                                  {"before", operation.place.before}})
                             .dump());
            const auto applied = apply(file.filename().string(), text, operation);

            if (!applied.result.text) {
                EXPECT_FALSE(applied.result.error.empty());
                ++refused;
                continue;
            }

            ++done;

            // The language decides whether the object can be there, the value given, a name used elsewhere (the
            // language server refuses what makes new errors); never a syntax error.
            for (const auto& error : applied.errors) {
                EXPECT_GE(error.substr(0, 5), "E0200") << error << "\n" << *applied.result.text;
            }

            // Laid out as the formatter would.
            FormatOptions options;
            options.components = true;
            const auto formatted = formatSource(*applied.result.text, options);

            if (formatted.text && formatSource(text, options).text == text) {
                EXPECT_EQ(*formatted.text, *applied.result.text);
            }
        }
    }

    EXPECT_GT(done, 50);
    EXPECT_GT(refused, 0);
}
