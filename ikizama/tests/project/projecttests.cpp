// T77: the evaluation of the project files and the builds: what is compiled again after a change, the libraries that a
// target sees, the same outputs whatever the number of jobs.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/sha256.h>
#include <ikizama/core/driver/exitcodes.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/project/builder.h>
#include <ikizama/project/project.h>
#include <ikizama/project/sources.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace common = ikizama::core::common;
namespace driver = ikizama::core::driver;
namespace project = ikizama::project;
namespace fs = std::filesystem;
using Status = project::TargetResult::Status;

namespace {

class ProjectTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        root = fs::weakly_canonical(fs::temp_directory_path()) /
               ("ikizama_project_" + std::string(info->name()) + "_" + std::to_string(stamp));
        fs::create_directories(root);
        environment.natives = &ikizama::core::stdlib::standardLibrary();
        environment.libraryDirectories = {root / "others"};
    }

    void TearDown() override
    {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }

    void write(const std::string& path, const std::string& text) const
    {
        const auto file = root / fs::path(std::u8string(path.begin(), path.end()));
        fs::create_directories(file.parent_path());
        std::ofstream(file, std::ios::binary) << text;
    }

    [[nodiscard]] ikizama::embed::Result<project::Project> load(const std::string& declarations) const
    {
        write("project.iki", "import build;\n" + declarations);
        return project::loadProject(root / "project.iki");
    }

    // The error of a project file: its code, with the message checked for a part of it.
    [[nodiscard]] std::string errorOf(const std::string& declarations, const std::string& part) const
    {
        const auto loaded = load(declarations);

        if (loaded) {
            return "no error";
        }

        EXPECT_NE(loaded.error().text.find(part), std::string::npos) << loaded.error().text;
        return loaded.error().code;
    }

    // A chain: `text` uses `core`, `app` uses `text` (and `core` through it), `alone` nothing.
    void writeChain() const
    {
        write("core/core.iki", "export fun twice(x : int) : int { return x * 2; }\n");
        write("text/text.iki", "import core;\nexport fun show(x : int) : string { return $\"<{core::twice(x)}>\"; }\n");
        write("app.iki",
              "import io;\nimport text;\nimport \"helper.iki\";\nio::println(helper::pass(text::show(4)));\n");
        write("helper.iki", "export fun pass(s : string) : string { return s; }\n");
        write("alone.iki", "import io;\nio::println(1);\n");
        write("project.iki", R"(import build;
const core = build::library(name: "core", sources: ["core/core.iki"], version: "1.0.0");
const text = build::library(name: "text", sources: ["text/text.iki"], libraries: [core]);
const app = build::executable(name: "app", main: "app.iki", libraries: [text]);
const alone = build::executable(name: "alone", main: "alone.iki");
build::project(name: "chain", targets: [app, alone]);
)");
    }

    // Builds the targets (all of them by default) and returns what was done to each one: "built", "-", "failed", "skipped".
    std::map<std::string, std::string> build(const std::vector<std::string>& names = {})
    {
        const auto loaded = project::loadProject(root / "project.iki");

        if (!loaded) {
            ADD_FAILURE() << loaded.error().text;
            return {};
        }

        const auto& declared = loaded.value();
        std::vector<std::size_t> targets;

        for (std::size_t i = 0; i < declared.targets.size(); ++i) {
            if (names.empty() || std::find(names.begin(), names.end(), declared.targets[i].name) != names.end()) {
                targets.push_back(i);
            }
        }

        std::map<std::string, std::string> done;
        order.clear();
        diagnostics.clear();
        exitCode = project::build(declared, targets, environment, options, [&](const project::TargetResult& result) {
            static const char* const statuses[] = {"-", "built", "failed", "skipped"};
            const auto& name = declared.targets[result.target].name;
            order.push_back(name);
            done[name] = statuses[static_cast<int>(result.status)];
            diagnostics += result.diagnostics;
        });
        return done;
    }

    [[nodiscard]] std::string output(const std::string& path) const
    {
        const auto bytes = common::readBytecodeFile(root / "build" / path);
        return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

    using Done = std::map<std::string, std::string>;

    fs::path root;
    project::Environment environment;
    project::BuildOptions options;
    std::vector<std::string> order;
    std::string diagnostics;
    int exitCode = 0;
};

} // namespace

TEST_F(ProjectTests, targetsAreOrderedByTheirLibraries)
{
    writeChain();
    const auto loaded = project::loadProject(root / "project.iki");
    ASSERT_TRUE(loaded) << loaded.error().text;
    const auto& declared = loaded.value();
    EXPECT_EQ(declared.name, "chain");
    EXPECT_EQ(declared.version, "0.0.0");
    EXPECT_EQ(declared.root, root);
    EXPECT_TRUE(declared.warnings.empty()) << declared.warnings;
    // The libraries that the project does not list are its targets too, before the ones that use them.
    ASSERT_EQ(declared.targets.size(), 4u);
    EXPECT_EQ(declared.targets[0].name, "core");
    EXPECT_EQ(declared.targets[0].version, "1.0.0");
    EXPECT_EQ(declared.targets[1].name, "text");
    EXPECT_EQ(declared.targets[2].name, "app");
    EXPECT_EQ(declared.targets[2].libraries, std::vector<std::size_t>{1});
    EXPECT_EQ(declared.librariesOf(2), (std::vector<std::size_t>{0, 1}));
    EXPECT_TRUE(declared.librariesOf(3).empty());
}

TEST_F(ProjectTests, filesMatchAPattern)
{
    for (const auto* file : {"src/b.iki",
                             "src/a.iki",
                             "src/deep/er/c.iki",
                             "src/c.txt",
                             "src/.hidden.iki",
                             ".git/x.iki",
                             "build/lib/y.iki",
                             "src/build/z.iki",
                             "src/\xC3\xA9.iki"}) {
        write(file, "");
    }

    const auto files = [&](const std::string& arguments) {
        // The names of the targets are the files.
        const auto loaded = load("const names = build::files(" + arguments +
                                 ");\n"
                                 "build::project(name: \"[\" + names.join(\" \") + \"]\", targets: "
                                 "[build::executable(name: \"x\", main: \"src/a.iki\")]);\n");
        return loaded ? loaded.value().name : loaded.error().text;
    };
    EXPECT_EQ(files("\"src/*.iki\""), "[src/a.iki src/b.iki src/\xC3\xA9.iki]");
    EXPECT_EQ(files("\"src/?.iki\""), "[src/a.iki src/b.iki src/\xC3\xA9.iki]");
    EXPECT_EQ(files("\"./src/**/*.iki\", exclude: \"src/deep/**\""),
              "[src/a.iki src/b.iki src/build/z.iki src/\xC3\xA9.iki]");
    EXPECT_EQ(files("\"**/c.*\""), "[src/c.txt src/deep/er/c.iki]");
    EXPECT_EQ(files("\"src/deep/**/er/*\""), "[src/deep/er/c.iki]");
    EXPECT_EQ(files("\"nothing/*\""), "[]");
}

TEST_F(ProjectTests, errorsOfTheProjectFile)
{
    write("a.iki", "");
    write("a.txt", "");
    const std::string app = "build::executable(name: \"app\", main: \"a.iki\")";
    EXPECT_EQ(errorOf("const n : int = \"x\";", "project.iki:2"), "E0300");
    // The only modules.
    EXPECT_EQ(errorOf("import io;", "a project file can import only `build`, `math` and `strings`"), "E0214");
    EXPECT_EQ(errorOf("import fs;", "a project file can import only"), "E0214");
    EXPECT_EQ(errorOf("", "does not declare a project"), "E0803");
    EXPECT_EQ(errorOf("build::project(name: \"p\", targets: []);", "has no targets"), "E0800");
    EXPECT_EQ(errorOf("build::project(name: \"\", targets: [" + app + "]);", "has no name"), "E0800");
    EXPECT_EQ(errorOf("build::project(name: \"p\", targets: [" + app + "]);\nbuild::project(name: \"q\", targets: [" +
                          app + "]);",
                      "declared twice"),
              "E0802");
    EXPECT_EQ(errorOf("build::project(name: \"p\", targets: [" + app + ", " + app + "]);", "the name `app`"), "E0801");

    const auto library = [&](const std::string& name, const std::string& sources, const std::string& part) {
        return errorOf("build::library(name: \"" + name + "\", sources: " + sources + ");", part);
    };
    EXPECT_EQ(library("2d", "[\"a.iki\"]", "cannot be the name of a library"), "E0800");
    EXPECT_EQ(library("io", "[\"a.iki\"]", "module of the standard library"), "E0800");
    EXPECT_EQ(library("x", "[]", "has no sources"), "E0800");
    EXPECT_EQ(library("x", "[\"a.iki\", \"./a.iki\"]", "twice"), "E0800");
    EXPECT_EQ(library("x", "[\"a.txt\"]", "not an Ikizama file"), "E0800");
    EXPECT_EQ(library("x", "[\"b.iki\"]", "is not a file of the project"), "E0800");
    EXPECT_EQ(library("x", "[\"../b.iki\"]", "leaves the folder"), "E0800");
    EXPECT_EQ(library("x", "[\"/b.iki\"]", "is absolute"), "E0800");
    EXPECT_EQ(library("x", "[\"b\\\\a.iki\"]", "with `/` on every platform"), "E0800");
    EXPECT_EQ(library("x", "[\"\"]", "is empty"), "E0800");
    EXPECT_EQ(errorOf("build::files(\"../*\");", "leaves the folder"), "E0800");
    EXPECT_EQ(errorOf("build::executable(name: \"a/b\", main: \"a.iki\");", "cannot be the name of a target"), "E0800");
    // The limits of the evaluation.
    EXPECT_EQ(errorOf("while (true) {}", "step limit"), "E0504");
    EXPECT_FALSE(project::loadProject(root / "missing.iki"));
}

TEST_F(ProjectTests, aProjectFileCanCompute)
{
    write("samples/one.iki", "");
    write("samples/two.iki", "");
    const auto loaded = load(R"(import strings;
var targets : list<build::Target> = [];
for (file in build::files("samples/*.iki")) {
    const name = file.split("/")[1].replace(".iki", "");
    targets.push(build::executable(name: $"sample-{name}", main: file));
}
build::project(name: "samples", targets: targets);
)");
    ASSERT_TRUE(loaded) << loaded.error().text;
    ASSERT_EQ(loaded.value().targets.size(), 2u);
    EXPECT_EQ(loaded.value().targets[1].name, "sample-two");
}

TEST_F(ProjectTests, onlyWhatChangedIsCompiledAgain)
{
    writeChain();
    EXPECT_EQ(build(), (Done{{"core", "built"}, {"text", "built"}, {"app", "built"}, {"alone", "built"}}));
    EXPECT_EQ(order, (std::vector<std::string>{"core", "text", "app", "alone"}));
    const Done nothing{{"core", "-"}, {"text", "-"}, {"app", "-"}, {"alone", "-"}};
    EXPECT_EQ(build(), nothing);

    // A module that a program imports.
    write("helper.iki", "export fun pass(s : string) : string { return s + \"!\"; }\n");
    EXPECT_EQ(build(), (Done{{"core", "-"}, {"text", "-"}, {"app", "built"}, {"alone", "-"}}));

    // The body of a function of a library, a private function, a comment: not the targets that use it.
    write("core/core.iki",
          "// Doubles.\nfun two() : int { return 2; }\nexport fun twice(x : int) : int { return x * two(); }\n");
    EXPECT_EQ(build(), (Done{{"core", "built"}, {"text", "-"}, {"app", "-"}, {"alone", "-"}}));

    // Its interface: the targets that use it, also through other libraries (their types can come from it).
    write("core/core.iki", "export fun twice(x : int, y : int = 2) : int { return x * y; }\n");
    EXPECT_EQ(build(), (Done{{"core", "built"}, {"text", "built"}, {"app", "built"}, {"alone", "-"}}));

    // An output changed or removed by someone else.
    write("build/bin/alone.ikb", "x");
    fs::remove(root / "build/lib/text.ikl");
    EXPECT_EQ(build(), (Done{{"core", "-"}, {"text", "built"}, {"app", "-"}, {"alone", "built"}}));

    // The options.
    options.debugInfo = false;
    EXPECT_EQ(build({"alone"}), (Done{{"alone", "built"}}));
    options.debugInfo = true;
    EXPECT_EQ(build(), (Done{{"core", "-"}, {"text", "-"}, {"app", "-"}, {"alone", "built"}}));

    // A state that cannot be read.
    write("build/ikizama-build.json", "{");
    EXPECT_EQ(build(), (Done{{"core", "built"}, {"text", "built"}, {"app", "built"}, {"alone", "built"}}));
    EXPECT_EQ(build(), nothing);
}

// Another build can read the state at any moment: it is not touched when nothing changes, and replaced whole when something does.
TEST_F(ProjectTests, theStateIsNeverHalfWritten)
{
    writeChain();
    build();
    const auto state = root / "build/ikizama-build.json";
    const auto before = fs::file_time_type::clock::now() - std::chrono::hours(1);
    fs::last_write_time(state, before);
    const auto written = fs::last_write_time(state);
    build();
    build({"app"});
    EXPECT_EQ(fs::last_write_time(state), written);

    write("alone.iki", "import io;\nio::println(2);\n");
    EXPECT_EQ(build({"alone"}), (Done{{"alone", "built"}}));
    EXPECT_NE(fs::last_write_time(state), written);
    EXPECT_EQ(build(), (Done{{"core", "-"}, {"text", "-"}, {"app", "-"}, {"alone", "-"}}));

    std::set<std::string> files;

    for (const auto& entry : fs::directory_iterator(root / "build")) {
        files.insert(entry.path().filename().string());
    }

    EXPECT_EQ(files, (std::set<std::string>{"bin", "ikizama-build.json", "lib"}));
}

TEST_F(ProjectTests, aFailureStopsOnlyTheTargetsThatNeedIt)
{
    writeChain();
    write("core/core.iki", "export fun twice(x : int) : int { return \"x\"; }\n");
    EXPECT_EQ(build(), (Done{{"core", "failed"}, {"text", "skipped"}, {"app", "skipped"}, {"alone", "built"}}));
    EXPECT_EQ(exitCode, driver::EXIT_COMPILE_ERROR);
    EXPECT_NE(diagnostics.find("core/core.iki:1:"), std::string::npos) << diagnostics;
    writeChain();
    EXPECT_EQ(build(), (Done{{"core", "built"}, {"text", "built"}, {"app", "built"}, {"alone", "-"}}));
    EXPECT_EQ(exitCode, driver::EXIT_OK);
}

TEST_F(ProjectTests, onlyTheTargetsAskedForAndTheirLibraries)
{
    writeChain();
    EXPECT_EQ(build({"text"}), (Done{{"core", "built"}, {"text", "built"}}));
    EXPECT_FALSE(fs::exists(root / "build/bin"));
}

TEST_F(ProjectTests, warningsAreShownAgain)
{
    write("a.iki", "fun f() { var unused = 1; }\nf();\n");
    write("project.iki",
          "import build;\nbuild::project(name: \"p\", targets: [build::executable(name: \"a\", main: \"a.iki\")]);\n");
    options.colors = true;
    EXPECT_EQ(build(), (Done{{"a", "built"}}));
    EXPECT_NE(diagnostics.find("W0001"), std::string::npos);
    options.colors = false;
    EXPECT_EQ(build(), (Done{{"a", "-"}}));
    EXPECT_NE(diagnostics.find("W0001"), std::string::npos);
    EXPECT_EQ(diagnostics.find('\x1b'), std::string::npos);
    options.compilerOptions.warningsAsErrors = true;
    EXPECT_EQ(build(), (Done{{"a", "failed"}}));
}

TEST_F(ProjectTests, aLibraryOfTheProjectMustBeDeclared)
{
    writeChain();
    write("alone.iki", "import text;\ntext::show(1);\n");
    EXPECT_EQ(build()["alone"], "failed");
    EXPECT_NE(diagnostics.find("E0223"), std::string::npos) << diagnostics;
    EXPECT_NE(diagnostics.find("add it to its `libraries`"), std::string::npos) << diagnostics;
    // Also a cycle in the sources.
    write("core/core.iki", "import text;\nexport fun twice(x : int) : int { return x * 2; }\n");
    EXPECT_EQ(build()["core"], "failed");
    EXPECT_NE(diagnostics.find("`text` is a library of the project that `core` does not use"), std::string::npos)
        << diagnostics;
}

TEST_F(ProjectTests, librariesOfOtherProjects)
{
    ikizama::embed::Vm vm;
    const auto compileOther = [&](const std::string& body) {
        const auto bytes = vm.compileLibrary("export fun one() : int { return " + body + "; }", "other", "1.0.0");
        ASSERT_TRUE(bytes) << bytes.error().text;
        fs::create_directories(root / "others");
        common::writeBytecodeFile(root / "others/other.ikl", bytes.value());
    };
    write("a.iki", "import io;\nimport other;\nio::println(other::one());\n");
    write("project.iki",
          "import build;\nbuild::project(name: \"p\", targets: [build::executable(name: \"a\", main: \"a.iki\")]);\n");
    EXPECT_EQ(build(), (Done{{"a", "failed"}}));
    EXPECT_NE(diagnostics.find("E0214"), std::string::npos) << diagnostics;
    compileOther("1");
    EXPECT_EQ(build(), (Done{{"a", "built"}}));
    EXPECT_EQ(build(), (Done{{"a", "-"}}));
    compileOther("2");
    EXPECT_EQ(build(), (Done{{"a", "built"}}));
}

TEST_F(ProjectTests, theSameOutputsInParallel)
{
    std::string declarations = "import build;\nvar all : list<build::Library> = [];\n";
    std::string imports;
    std::string calls;

    for (int i = 0; i < 24; ++i) {
        const auto name = "l" + std::to_string(i);
        // Each library uses the one three places before.
        const auto used = i >= 3 ? "l" + std::to_string(i - 3) : std::string();
        write(name + ".iki",
              (used.empty() ? "" : "import " + used + ";\n") + "export fun f(x : int) : int { return " +
                  (used.empty() ? "x" : used + "::f(x)") + " + 1; }\n");
        declarations += "all.push(build::library(name: \"" + name + "\", sources: [\"" + name + ".iki\"]" +
                        (used.empty() ? "" : ", libraries: [all[" + std::to_string(i - 3) + "]]") + "));\n";
        imports += "import " + name + ";\n";
        calls += "io::println(" + name + "::f(0));\n";
    }

    write("main.iki", "import io;\n" + imports + calls);
    write("project.iki",
          declarations +
              "build::project(name: \"p\", targets: [build::executable(name: \"main\", main: \"main.iki\", "
              "libraries: all)]);\n");
    options.jobs = 1;
    const auto sequential = build();
    EXPECT_EQ(exitCode, 0) << diagnostics;
    const auto sequentialOrder = order;
    std::map<std::string, std::string> outputs;

    for (const auto& name : order) {
        const auto file = name == "main" ? "bin/main.ikb" : "lib/" + name + ".ikl";
        outputs[file] = output(file);
    }

    project::clean(root);
    EXPECT_FALSE(fs::exists(root / "build"));
    options.jobs = 8;
    EXPECT_EQ(build(), sequential);
    EXPECT_EQ(order, sequentialOrder);

    for (const auto& [file, bytes] : outputs) {
        EXPECT_EQ(output(file), bytes) << file;
    }
}

TEST_F(ProjectTests, cleanRemovesOnlyTheOutputs)
{
    writeChain();
    build();
    write("build/CMakeCache.txt", "");
    write("build/lib/libother.a", "");
    const auto removed = project::clean(root);
    EXPECT_EQ(removed.size(), 5u);
    EXPECT_TRUE(fs::exists(root / "build/CMakeCache.txt"));
    EXPECT_TRUE(fs::exists(root / "build/lib/libother.a"));
    EXPECT_FALSE(fs::exists(root / "build/lib/core.ikl"));
    EXPECT_FALSE(fs::exists(root / "build/bin"));
    EXPECT_TRUE(project::clean(root).empty());
    // A state written by someone else does not reach other files.
    write("build/ikizama-build.json", R"({"version":1,"targets":{"../../alone":{"kind":"library"},"..":{}}})");
    write("alone.ikl", "");
    EXPECT_EQ(project::clean(root), std::vector<std::string>{"build/ikizama-build.json"});
    EXPECT_TRUE(fs::exists(root / "alone.ikl"));
}

TEST_F(ProjectTests, theOutputsOfATargetRemovedGo)
{
    writeChain();
    build();
    write("project.iki",
          "import build;\nbuild::project(name: \"p\", targets: [build::executable(name: \"alone\", main: "
          "\"alone.iki\")]);\n");
    EXPECT_EQ(build(), (Done{{"alone", "-"}}));
    EXPECT_FALSE(fs::exists(root / "build/lib/core.ikl"));
    EXPECT_TRUE(fs::exists(root / "build/bin/alone.ikb"));
}

TEST_F(ProjectTests, theProjectFileIsFoundFromBelow)
{
    writeChain();
    fs::create_directories(root / "a/b");
    EXPECT_EQ(project::findProjectFile(root / "a/b"), root / "project.iki");
    EXPECT_EQ(project::findProjectFile(root), root / "project.iki");
}

TEST(Sha256Tests, digests)
{
    EXPECT_EQ(common::sha256Hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(common::sha256Hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST(ThreadTests, runsAndIsJoined)
{
    std::atomic<int> count = 0;

    {
        std::vector<common::platform::Thread> threads;

        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&count] {
                // More stack than a thread of macOS has by default.
                volatile char stack[600 * 1024];
                stack[0] = 1;
                count += stack[0];
            });
        }
    }

    EXPECT_EQ(count, 4);
}

// T77c: the libraries from their sources, as the language server uses them.
TEST_F(ProjectTests, librariesFromTheirSources)
{
    namespace compiler = ikizama::core::compiler;
    writeChain();
    const auto loaded = project::loadProject(root / "project.iki");
    ASSERT_TRUE(loaded) << loaded.error().text;
    const auto& declared = loaded.value();
    const compiler::FileModuleLoader files;
    project::SourceLibraries libraries(declared, environment, files, nullptr);
    const auto app = declared.find("app");
    ASSERT_TRUE(app);
    const auto forApp = libraries.forTarget(app);
    // Compiled in memory, also the library that it uses; the same one while nothing changes.
    const auto first = forApp->load("text");
    ASSERT_NE(first, nullptr);
    EXPECT_FALSE(fs::exists(root / "build"));
    libraries.refresh();
    EXPECT_EQ(forApp->load("text"), first);
    ASSERT_NE(libraries.compilation("core"), nullptr);
    EXPECT_NE(libraries.compilation("core")->model, nullptr);
    EXPECT_TRUE(libraries.files(declared.librariesOf(*app)).contains(files.identify(root / "core/core.iki")));

    // A change of a library compiles again the ones that use it.
    write("core/core.iki", "export fun twice(x : int) : int { return x + x; }\n");
    libraries.refresh();
    const auto second = forApp->load("text");
    EXPECT_NE(second, first);

    // With an error, the ones that use it go on with what it was; its last compilation has the error.
    write("core/core.iki", "export fun twice(x : int) : int { return y; }\n");
    libraries.refresh();
    EXPECT_NE(forApp->load("core"), nullptr);
    EXPECT_NE(forApp->load("text"), nullptr);
    EXPECT_FALSE(libraries.compilation("core")->succeeded());

    // One that never compiled is an error with its place; the ones that a target does not use are an error too.
    project::SourceLibraries fresh(declared, environment, files, nullptr);

    try {
        (void)fresh.forTarget(app)->load("core");
        ADD_FAILURE() << "no error";
    } catch (const common::LibraryLoadError& error) {
        EXPECT_NE(std::string(error.what()).find("core/core.iki:1:42"), std::string::npos) << error.what();
    }

    EXPECT_THROW((void)libraries.forTarget(declared.find("alone"))->load("core"), common::LibraryLoadError);
    // A file that no target lists sees all of them.
    EXPECT_NE(libraries.forTarget(std::nullopt)->load("text"), nullptr);
    EXPECT_EQ(libraries.forTarget(std::nullopt)->load("missing"), nullptr);
}

// T77c: the project files of an editor, not saved; a repository that is not in the cache is not downloaded.
TEST_F(ProjectTests, projectFilesOfTheEditor)
{
    writeChain();
    ikizama::core::compiler::MemoryModuleLoader documents;
    const auto file = root / "project.iki";
    documents.add(
        file,
        "import build;\nbuild::project(name: \"edited\", targets: [build::executable(name: \"a\", main: \"app.iki\")]);\n");
    project::LoadOptions loading;
    loading.offline = true;
    loading.loader = &documents;
    loading.cache = root / "cache";
    const auto edited = project::loadProject(file, loading);
    ASSERT_TRUE(edited) << edited.error().text;
    EXPECT_EQ(edited.value().name, "edited");

    write("project.iki",
          "import build;\nconst geo = build::git(\"https://example.com/geo\", tag: \"v1.0.0\");\n"
          "build::project(name: \"a\", targets: [build::executable(name: \"a\", main: \"app.iki\", "
          "libraries: [geo.library(\"geo\")])]);\n");
    loading.loader = nullptr;
    const auto offline = project::loadProject(file, loading);
    ASSERT_FALSE(offline);
    EXPECT_EQ(offline.error().code, "E0806");
    EXPECT_FALSE(fs::exists(root / "cache"));
}
