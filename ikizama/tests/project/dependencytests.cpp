// T77b: the projects that a project uses, by path and from git repositories made here, the lock file, the packages.

#include "archive.h"
#include "dlls.h"
#include "versions.h"

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/sha256.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/driver/exitcodes.h>
#include <ikizama/core/driver/packagedprogram.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/project/builder.h>
#include <ikizama/project/package.h>
#include <ikizama/project/project.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

namespace common = ikizama::core::common;
namespace driver = ikizama::core::driver;
namespace platform = ikizama::core::common::platform;
namespace project = ikizama::project;
namespace fs = std::filesystem;
using project::Version;
using project::VersionRange;
using Status = project::TargetResult::Status;

namespace {

std::string readAll(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::vector<std::byte> bytesOf(const std::string& text)
{
    const auto bytes = std::as_bytes(std::span(text));
    return {bytes.begin(), bytes.end()};
}

class DependencyTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        root = fs::weakly_canonical(fs::temp_directory_path()) /
               ("ikizama_dependency_" + std::string(info->name()) + "_" + std::to_string(stamp));
        fs::create_directories(root);
        load.cache = root / "cache";
        load.onDownload = [this](const std::string& what) {
            downloads.push_back(what);
        };
        environment.natives = &ikizama::core::stdlib::standardLibrary();
    }

    void TearDown() override
    {
        std::error_code ignored;

        // The objects of git are read-only, which Windows does not remove.
        for (fs::recursive_directory_iterator it(root, ignored), end; !ignored && it != end; it.increment(ignored)) {
            std::error_code unchanged;
            fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, unchanged);
        }

        fs::remove_all(root, ignored);
    }

    void write(const std::string& path, const std::string& text) const
    {
        fs::create_directories((root / path).parent_path());
        std::ofstream(root / path, std::ios::binary) << text;
    }

    // A project `geo` in a folder, with a library that returns a number.
    void writeGeo(const std::string& folder, const std::string& version, int number) const
    {
        write(folder + "/project.iki",
              "import build;\nconst geo = build::library(name: \"geo\", sources: [\"geo.iki\"], version: \"" + version +
                  "\");\nbuild::project(name: \"geo\", version: \"" + version + "\", targets: [geo]);\n");
        write(folder + "/geo.iki", "export fun one() : int { return " + std::to_string(number) + "; }\n");
    }

    // The project `app`, a program that uses the library `geo` of the dependency written so.
    void writeApp(const std::string& dependency) const
    {
        write("app/project.iki",
              "import build;\nconst geo = " + dependency +
                  ";\nconst app = build::executable(name: \"app\", main: \"main.iki\", libraries: "
                  "[geo.library(\"geo\")]);\nbuild::project(name: \"app\", targets: [app]);\n");
        write("app/main.iki", "import io;\nimport geo;\nio::println(geo::one());\n");
    }

    void git(const std::string& folder, std::vector<std::string> arguments) const
    {
        arguments.insert(arguments.begin(),
                         {"git",
                          "-c",
                          "user.name=test",
                          "-c",
                          "user.email=test@example.com",
                          "-c",
                          "commit.gpgsign=false",
                          "-c",
                          "tag.gpgsign=false",
                          "-C",
                          driver::pathToUtf8(root / folder)});
        const auto code =
            platform::runProcess(arguments, root / "git.out", root / "git.err", {.withoutVariables = {"GIT_DIR"}});
        ASSERT_EQ(code, 0) << readAll(root / "git.err");
    }

    [[nodiscard]] bool hasGit() const
    {
        return platform::runProcess({"git", "--version"}, root / "git.out", root / "git.err") == 0;
    }

    // The repository `geo`, with a tag per version whose library returns 100, 120, ...
    void makeRepository(const std::vector<std::string>& versions) const
    {
        fs::create_directories(root / "geo");
        git("geo", {"init", "--quiet", "--initial-branch=main"});

        for (const auto& version : versions) {
            release(version);
        }
    }

    void release(const std::string& version) const
    {
        const auto number = std::stoi(version.substr(0, 1) + version.substr(2, 1) + version.substr(4, 1));
        writeGeo("geo", version, number);
        git("geo", {"add", "."});
        git("geo", {"commit", "--quiet", "-m", version});
        git("geo", {"tag", "-a", "v" + version, "-m", version});
    }

    [[nodiscard]] std::string url() const
    {
        const auto path = (root / "geo").generic_u8string();
        return (path.starts_with(u8"/") ? "file://" : "file:///") + std::string(path.begin(), path.end());
    }

    [[nodiscard]] ikizama::embed::Result<project::Project> loadApp() const
    {
        return project::loadProject(root / "app/project.iki", load);
    }

    // Loads the app and writes its lock file; what was chosen of its first dependency, or the code of the error.
    std::string chosen()
    {
        const auto loaded = loadApp();

        if (!loaded) {
            error = loaded.error().text;
            return loaded.error().code;
        }

        project::writeLock(loaded.value());
        return loaded.value().dependencies.at(0).reference;
    }

    // Builds the targets of a project: "geo:built app:-".
    std::string build(const std::string& folder = "app")
    {
        const auto loaded = project::loadProject(root / folder / "project.iki", load);

        if (!loaded) {
            return loaded.error().text;
        }

        std::vector<std::size_t> targets;

        for (std::size_t i = 0; i < loaded.value().targets.size(); ++i) {
            targets.push_back(i);
        }

        std::string done;
        diagnostics.clear();
        project::build(loaded.value(), targets, environment, options, [&](const project::TargetResult& result) {
            static const char* const statuses[] = {"-", "built", "failed", "skipped"};
            done += (done.empty() ? "" : " ") + loaded.value().targets[result.target].name + ":" +
                    statuses[static_cast<int>(result.status)];
            diagnostics += result.diagnostics;
        });
        return done;
    }

    fs::path root;
    project::LoadOptions load;
    project::Environment environment;
    project::BuildOptions options;
    std::vector<std::string> downloads;
    std::string diagnostics;
    std::string error;
};

// The same, skipped where git is not installed.
class GitDependencyTests : public DependencyTests
{
protected:
    void SetUp() override
    {
        DependencyTests::SetUp();

        if (!hasGit()) {
            GTEST_SKIP() << "git is not installed";
        }
    }
};

bool contains(const std::string& range, const std::string& version)
{
    const auto parsed = VersionRange::parse(range);
    EXPECT_TRUE(parsed) << range;
    return parsed && parsed->contains(*Version::parse(version));
}

} // namespace

TEST(VersionTests, order)
{
    // The one of semver.org.
    const std::vector<std::string> ordered{"0.9.9",
                                           "1.0.0-alpha",
                                           "1.0.0-alpha.1",
                                           "1.0.0-alpha.beta",
                                           "1.0.0-beta",
                                           "1.0.0-beta.2",
                                           "1.0.0-beta.11",
                                           "1.0.0-rc.1",
                                           "1.0.0",
                                           "1.0.1",
                                           "1.2.0",
                                           "1.10.0",
                                           "2.0.0"};

    for (std::size_t i = 0; i + 1 < ordered.size(); ++i) {
        EXPECT_LT(*Version::parse(ordered[i]), *Version::parse(ordered[i + 1])) << ordered[i];
        EXPECT_GT(*Version::parse(ordered[i + 1]), *Version::parse(ordered[i])) << ordered[i];
    }

    EXPECT_EQ(Version::parse("1.0.0+linux"), Version::parse("1.0.0"));
    EXPECT_EQ(Version::ofTag("v1.2.3"), Version::parse("1.2.3"));

    for (const auto* wrong :
         {"", "1", "1.2", "1.2.x", "01.2.3", "1.2.3.4", "1.2.3-", "1.2.3-a..b", "-1.0.0", "vv1.0.0"}) {
        EXPECT_FALSE(Version::parse(wrong)) << wrong;
    }

    EXPECT_FALSE(Version::ofTag("latest"));
}

TEST(VersionTests, ranges)
{
    EXPECT_TRUE(contains(">=1.2, <2", "1.2.0"));
    EXPECT_TRUE(contains(">=1.2,<2", "1.99.3"));
    EXPECT_FALSE(contains(">=1.2, <2", "1.1.9"));
    EXPECT_FALSE(contains(">=1.2, <2", "2.0.0"));
    EXPECT_TRUE(contains("=1.2.3", "1.2.3"));
    EXPECT_FALSE(contains("= 1.2.3", "1.2.4"));
    EXPECT_FALSE(contains(">1", "1.0.0"));
    EXPECT_TRUE(contains("<=1", "1.0.0"));
    // The pre-releases only where they are named.
    EXPECT_FALSE(contains("<2", "2.0.0-beta"));
    EXPECT_FALSE(contains(">=1", "2.0.0-beta"));
    EXPECT_TRUE(contains(">=2.0.0-alpha", "2.0.0-beta"));
    EXPECT_TRUE(contains(">=2.0.0-alpha", "2.1.0"));

    for (const auto* wrong : {"", "1.2", ">=", ">=1.2,", "~1", ">=1 <2", ">=1.2-beta"}) {
        EXPECT_FALSE(VersionRange::parse(wrong)) << wrong;
    }
}

// The archives are extracted by CMake, which checks their checksums.
TEST_F(DependencyTests, archivesAreReadByOthers)
{
    std::string noise;
    std::uint32_t seed = 1;

    for (int i = 0; i < 100'000; ++i) {
        seed = seed * 1103515245u + 12345u;
        noise += static_cast<char>(seed >> 16);
    }

    const std::string far = noise.substr(0, 40'000) + noise.substr(0, 40'000);
    const std::vector<std::pair<std::string, std::string>> contents{{"p/empty", ""},
                                                                    {"p/one", "a"},
                                                                    {"p/run", std::string(100'000, 'x')},
                                                                    {"p/noise", noise},
                                                                    {"p/far", far},
                                                                    {"p/window", noise.substr(0, 32'768) + noise},
                                                                    {"p/" + std::string(120, 'n') + ".txt", "long"},
                                                                    {"p/\xC3\xA8.txt", "unicode"}};
    std::vector<project::ArchiveFile> files;

    for (const auto& [path, text] : contents) {
        files.push_back({path, bytesOf(text), path == "p/run"});
    }

    // Repeated data gets smaller.
    EXPECT_LT(project::deflate(files[2].bytes).size(), 1000u);
    EXPECT_EQ(project::tarGz(files), project::tarGz(files));

    for (const auto* name : {"a.tar.gz", "a.zip"}) {
        const auto isZip = std::string(name) == "a.zip";
        common::writeBytecodeFile(root / name, isZip ? project::zip(files) : project::tarGz(files));
        fs::remove_all(root / "p");
        // CMake extracts in its current folder.
        write("extract.cmake",
              "file(ARCHIVE_EXTRACT INPUT \"${CMAKE_CURRENT_LIST_DIR}/" + std::string(name) +
                  "\" DESTINATION \"${CMAKE_CURRENT_LIST_DIR}\")\n");
        ASSERT_EQ(platform::runProcess({IKIZAMA_CMAKE_COMMAND, "-P", driver::pathToUtf8(root / "extract.cmake")},
                                       root / "cmake.out",
                                       root / "cmake.err"),
                  0)
            << readAll(root / "cmake.err");

        for (const auto& [path, text] : contents) {
            EXPECT_TRUE(readAll(root / driver::pathFromUtf8(path)) == text) << name << " " << path;
        }

        if (!platform::WINDOWS_PATHS) {
            const auto isExecutable = [&](const char* file) {
                return (fs::status(root / file).permissions() & fs::perms::owner_exec) != fs::perms::none;
            };
            EXPECT_TRUE(isExecutable("p/run")) << name;
            EXPECT_FALSE(isExecutable("p/one")) << name;
        }
    }
}

TEST_F(DependencyTests, aProgramAtTheEndOfTheVm)
{
    const auto vm = bytesOf("the bytes of the VM");
    driver::PackagedProgram program{
        "app", "1.0.0", {"--allow-read=data"}, bytesOf("program"), {{"a", bytesOf("first")}, {"b", {}}}};
    auto bytes = driver::packProgram(vm, program);
    common::writeBytecodeFile(root / "app", bytes);
    const auto read = driver::readPackagedProgram(root / "app");
    ASSERT_TRUE(read);
    EXPECT_EQ(read->name, "app");
    EXPECT_EQ(read->version, "1.0.0");
    EXPECT_EQ(read->permissions, program.permissions);
    EXPECT_EQ(read->program, program.program);
    EXPECT_EQ(read->libraries, program.libraries);
    EXPECT_THROW((void)driver::packProgram(bytes, program), std::runtime_error);

    // Any byte changed after the VM.
    for (auto i = vm.size(); i < bytes.size() - 8; ++i) {
        auto damaged = bytes;
        damaged[i] ^= std::byte{0x10};
        common::writeBytecodeFile(root / "damaged", damaged);
        EXPECT_THROW((void)driver::readPackagedProgram(root / "damaged"), std::runtime_error) << i;
    }

    common::writeBytecodeFile(root / "vm", vm);
    EXPECT_FALSE(driver::readPackagedProgram(root / "vm"));
    EXPECT_FALSE(driver::readPackagedProgram(root / "missing"));
}

// On Windows the folder of the VM has the DLLs of the GUI too: only those of the VM go with a program.
TEST(PackageTests, theDllsOfTheVm)
{
    using namespace std::string_literals;
    const std::map<std::string, std::vector<std::byte>> libraries{{"icuuc78.dll", bytesOf("..\0ICUDT78.dll\0"s)},
                                                                  {"icudt78.dll", bytesOf("data")},
                                                                  {"icuin78.dll", bytesOf("\0icuuc78.dll\0"s)},
                                                                  {"SDL3.dll", bytesOf("\0KERNEL32.dll\0"s)},
                                                                  {"freetype.dll", bytesOf("\0zlib1.dll\0"s)},
                                                                  {"zlib1.dll", bytesOf("")}};
    const auto needed = [&](const std::string& executable) {
        return project::neededDlls(bytesOf(executable), libraries);
    };
    using Names = std::vector<std::string>;
    EXPECT_EQ(needed("MZ..\0KERNEL32.dll\0ICUUC78.dll\0"s), (Names{"icudt78.dll", "icuuc78.dll"}));
    EXPECT_EQ(needed("sdl3.dll\0icuin78.dll\0"s), (Names{"SDL3.dll", "icudt78.dll", "icuin78.dll", "icuuc78.dll"}));
    // A part of another name, a text that goes on.
    EXPECT_EQ(needed("myzlib1.dll\0freetype.dll is not here\0"s), Names{});
    EXPECT_EQ(needed(""), Names{});
}

TEST_F(DependencyTests, aProjectOfThisMachine)
{
    writeGeo("geo", "1.2.0", 1);
    writeApp("build::path(\"../geo\", version: \">=1.2, <2\")");
    const auto loaded = loadApp();
    ASSERT_TRUE(loaded) << loaded.error().text;
    ASSERT_EQ(loaded.value().dependencies.size(), 1u);
    EXPECT_EQ(loaded.value().dependencies[0].root, root / "geo");
    EXPECT_EQ(loaded.value().dependencies[0].version, "1.2.0");
    EXPECT_EQ(loaded.value().targets[0].dependency, 0u);
    EXPECT_FALSE(loaded.value().targets[1].dependency);
    // Nothing to lock.
    EXPECT_FALSE(project::writeLock(loaded.value()));

    // Its libraries are targets like the others, written in the folder of who builds.
    EXPECT_EQ(build(), "geo:built app:built");
    EXPECT_EQ(build(), "geo:- app:-");
    EXPECT_FALSE(fs::exists(root / "geo/build"));
    EXPECT_TRUE(fs::exists(root / "app/build/lib/geo.ikl"));
    writeGeo("geo", "1.2.0", 2);
    EXPECT_EQ(build(), "geo:built app:-");

    // Its errors are shown from here.
    write("geo/geo.iki", "export fun one() : int { return \"\"; }\n");
    EXPECT_EQ(build(), "geo:failed app:skipped");
    EXPECT_NE(diagnostics.find("--> ../geo/geo.iki:1:"), std::string::npos) << diagnostics;
}

TEST_F(DependencyTests, oneProjectUsedTwice)
{
    writeGeo("geo", "1.0.0", 1);
    write("shapes/project.iki", R"(import build;
const geo = build::path("../geo").library("geo");
const shapes = build::library(name: "shapes", sources: ["shapes.iki"], libraries: [geo]);
build::project(name: "shapes", targets: [shapes]);
)");
    write("shapes/shapes.iki", "import geo;\nexport fun two() : int { return geo::one() * 2; }\n");
    write("app/project.iki", R"(import build;
const geo = build::path("../geo");
const shapes = build::path("../shapes");
const app = build::executable(name: "app", main: "main.iki",
                              libraries: [geo.library("geo"), shapes.library("shapes")]);
build::project(name: $"app-{geo.name}-{geo.version}", targets: [app]);
)");
    write("app/main.iki", "import geo;\nimport shapes;\ngeo::one() + shapes::two();\n");
    const auto loaded = loadApp();
    ASSERT_TRUE(loaded) << loaded.error().text;
    EXPECT_EQ(loaded.value().name, "app-geo-1.0.0");
    EXPECT_EQ(loaded.value().dependencies.size(), 2u);
    EXPECT_EQ(build(), "geo:built shapes:built app:built") << diagnostics;
}

TEST_F(DependencyTests, wrongDependencies)
{
    writeGeo("geo", "1.2.0", 1);
    const auto expect = [&](const std::string& dependency, const std::string& code, const std::string& part) {
        writeApp(dependency);
        EXPECT_EQ(chosen(), code) << dependency;
        EXPECT_NE(error.find(part), std::string::npos) << error;
    };
    expect("build::path(\"../nothing\")", "E0804", "there is no project in `../nothing`");
    expect("build::path(\"/geo\")", "E0804", "must be relative");
    expect("build::path(\"..\\\\geo\")", "E0804", "must be relative");
    expect("build::path(\"../geo\", version: \"1.2\")", "E0804", "is not a range of versions");
    expect("build::path(\"../geo\", version: \"<1.2\")", "E0805", "has the version 1.2.0, not `<1.2`");
    expect("build::path(\".\")", "E0804", "the projects use each other: `project.iki` uses `project.iki`");
    expect("build::git(\"https://example.com/geo\")", "E0804", "takes one of");
    expect("build::git(\"https://example.com/geo\", tag: \"a\", branch: \"b\")", "E0804", "takes one of");
    expect("build::git(\"https://example.com/geo\", commit: \"abc\")", "E0804", "is not a commit");
    expect("build::git(\"https://example.com/geo\", tag: \"\")", "E0804", "is empty");

    // Never given to git: an option, a program to run, a password for the lock file.
    for (const auto* wrong : {"--upload-pack=x", "ext::sh -c x", "x::a@b:c/d", "/geo", "a@b", "https://a b"}) {
        expect("build::git(\"" + std::string(wrong) + "\", tag: \"v1\")", "E0804", "is not the URL");
    }

    expect("build::git(\"https://me:secret@example.com/geo\", tag: \"v1\")", "E0804", "has a password");
    EXPECT_EQ(error.find("secret@example.com/geo is"), std::string::npos);
    EXPECT_TRUE(downloads.empty());

    writeApp("build::path(\"../geo\")");
    write(
        "app/project.iki",
        "import build;\nconst g = build::path(\"../geo\").library(\"x\");\nbuild::project(name: \"a\", targets: [g]);\n");
    EXPECT_EQ(chosen(), "E0804");
    EXPECT_NE(error.find("has no library `x`: it has `geo`"), std::string::npos) << error;

    // The errors of its project file come first.
    writeApp("build::path(\"../geo\")");
    write("geo/project.iki", "import build;\nconst x : int = \"\";\n");
    EXPECT_EQ(chosen(), "E0804");
    EXPECT_LT(error.find("--> ../geo/project.iki:2:"), error.find("its project file has errors")) << error;

    // Two projects that use each other.
    write("geo/project.iki", "import build;\nbuild::path(\"../app\");\n");
    EXPECT_EQ(chosen(), "E0804");
    EXPECT_NE(error.find("`project.iki` uses `../geo/project.iki` uses `project.iki`"), std::string::npos) << error;
}

TEST_F(DependencyTests, twoLibrariesWithTheSameName)
{
    writeGeo("geo", "1.0.0", 1);
    writeGeo("other", "1.0.0", 2);
    write("app/project.iki", R"(import build;
const a = build::path("../geo").library("geo");
const b = build::path("../other").library("geo");
build::project(name: "app", targets: [a, b]);
)");
    EXPECT_EQ(chosen(), "E0801");
    EXPECT_NE(error.find("the name `geo`: one of `../geo` and one of `../other`"), std::string::npos) << error;
}

TEST_F(GitDependencyTests, theLockFileKeepsTheCommit)
{
    makeRepository({"1.0.0", "1.2.0", "2.0.0"});
    writeApp("build::git(\"" + url() + "\", version: \">=1, <2\")");
    EXPECT_EQ(chosen(), "tag v1.2.0") << error;
    EXPECT_EQ(downloads.size(), 2u);
    const auto locked = project::readLock(root / "app");
    ASSERT_EQ(locked.size(), 1u);
    EXPECT_EQ(locked[0].name, "geo");
    EXPECT_EQ(locked[0].url, url());
    EXPECT_EQ(locked[0].commit.size(), 40u);
    EXPECT_EQ(build(), "geo:built app:built") << diagnostics;

    // A new version does not change the project, nor needs the repository.
    release("1.3.0");
    downloads.clear();
    EXPECT_EQ(chosen(), "tag v1.2.0") << error;
    EXPECT_TRUE(downloads.empty());
    EXPECT_EQ(project::readLock(root / "app"), locked);

    // On another machine, the same commit, also when the tag was moved.
    git("geo", {"tag", "-f", "v1.2.0"});
    fs::remove_all(root / "cache");
    EXPECT_EQ(chosen(), "tag v1.2.0") << error;
    EXPECT_EQ(downloads.size(), 1u);
    EXPECT_EQ(project::readLock(root / "app"), locked);
    EXPECT_EQ(build(), "geo:- app:-");

    // Until it is updated.
    load.update = std::vector<std::string>{"geo"};
    EXPECT_EQ(chosen(), "tag v1.3.0") << error;
    load.update.reset();
    EXPECT_NE(project::readLock(root / "app"), locked);
    EXPECT_EQ(build(), "geo:built app:built");
    load.update = std::vector<std::string>{"nothing"};
    EXPECT_THROW((void)loadApp(), driver::UsageError);
    load.update.reset();

    // The project file asks for something else.
    writeApp("build::git(\"" + url() + ".git/\", tag: \"v1.0.0\")");
    EXPECT_EQ(chosen(), "tag v1.0.0") << error;

    // No longer used: the lock file goes.
    write(
        "app/project.iki",
        "import build;\nbuild::project(name: \"app\", targets: [build::executable(name: \"a\", main: \"a.iki\")]);\n");
    write("app/a.iki", "");
    ASSERT_TRUE(loadApp());
    EXPECT_TRUE(project::writeLock(loadApp().value()));
    EXPECT_FALSE(fs::exists(root / "app/project.lock"));
}

TEST_F(GitDependencyTests, branchesAndCommits)
{
    makeRepository({"1.0.0"});
    writeApp("build::git(\"" + url() + "\", branch: \"main\")");
    EXPECT_EQ(chosen(), "branch main") << error;
    const auto commit = project::readLock(root / "app").at(0).commit;
    release("1.1.0");
    EXPECT_EQ(chosen(), "branch main");
    EXPECT_EQ(project::readLock(root / "app").at(0).commit, commit);
    load.update.emplace();
    EXPECT_EQ(chosen(), "branch main");
    EXPECT_NE(project::readLock(root / "app").at(0).commit, commit);
    load.update.reset();

    writeApp("build::git(\"" + url() + "\", commit: \"" + commit + "\")");
    EXPECT_EQ(chosen(), "commit " + commit) << error;
    EXPECT_EQ(loadApp().value().dependencies[0].version, "1.0.0");

    writeApp("build::git(\"" + url() + "\", tag: \"v9\")");
    EXPECT_EQ(chosen(), "E0806");
    EXPECT_NE(error.find("has no tag v9"), std::string::npos) << error;
    writeApp("build::git(\"" + url() + "x\", tag: \"v9\")");
    EXPECT_EQ(chosen(), "E0806");
    EXPECT_NE(error.find("cannot read the repository"), std::string::npos) << error;
}

TEST_F(GitDependencyTests, oneVersionForWhoeverAsks)
{
    makeRepository({"1.0.0", "1.2.0", "1.3.0", "2.0.0"});
    const auto shapes = [&](const std::string& range) {
        write("shapes/project.iki",
              "import build;\nconst geo = build::git(\"" + url() + "\", version: \"" + range +
                  "\");\nconst shapes = build::library(name: \"shapes\", sources: [\"shapes.iki\"], libraries: "
                  "[geo.library(\"geo\")]);\nbuild::project(name: \"shapes\", targets: [shapes]);\n");
    };
    write("shapes/shapes.iki", "import geo;\nexport fun two() : int { return geo::one() * 2; }\n");
    write("app/project.iki",
          "import build;\nconst geo = build::git(\"" + url() +
              "\", version: \">=1.1\");\nconst shapes = build::path(\"../shapes\");\nconst app = "
              "build::executable(name: \"app\", main: \"main.iki\", libraries: [geo.library(\"geo\"), "
              "shapes.library(\"shapes\")]);\nbuild::project(name: \"app\", targets: [app]);\n");
    write("app/main.iki", "import geo;\nimport shapes;\ngeo::one() + shapes::two();\n");
    shapes("<1.3");
    // The highest one that both accept, although the first asks before the second is read.
    EXPECT_EQ(chosen(), "tag v1.2.0") << error;
    EXPECT_EQ(build(), "geo:built shapes:built app:built") << diagnostics;

    fs::remove(root / "app/project.lock");
    shapes("<1.1");
    EXPECT_EQ(chosen(), "E0805");
    EXPECT_NE(error.find("`project.iki` asks for version >=1.1"), std::string::npos) << error;
    EXPECT_NE(error.find("`../shapes/project.iki` asks for version <1.1"), std::string::npos) << error;
}

TEST_F(GitDependencyTests, theContentIsChecked)
{
    makeRepository({"1.0.0"});
    writeApp("build::git(\"" + url() + "\", tag: \"v1.0.0\")");
    ASSERT_EQ(chosen(), "tag v1.0.0") << error;
    const auto folder = loadApp().value().dependencies[0].root;

    // A file changed in the cache: downloaded again.
    std::ofstream(folder / "geo.iki") << "changed";
    downloads.clear();
    EXPECT_EQ(chosen(), "tag v1.0.0") << error;
    EXPECT_EQ(downloads.size(), 1u);
    EXPECT_NE(readAll(folder / "geo.iki"), "changed");

    // Another content under the same commit.
    auto lock = readAll(root / "app/project.lock");
    const auto sha256 = project::readLock(root / "app").at(0).sha256;
    lock.replace(lock.find(sha256), sha256.size(), std::string(64, '0'));
    write("app/project.lock", lock);
    EXPECT_EQ(chosen(), "E0806");
    EXPECT_NE(error.find("is not the one of the lock file"), std::string::npos) << error;

    // A lock file with a merge in it: only a whole update does without it.
    write("app/project.lock", "<<<<<<< HEAD\n");
    EXPECT_THROW((void)loadApp(), std::runtime_error);
    load.update.emplace();
    EXPECT_EQ(chosen(), "tag v1.0.0") << error;
    load.update.reset();
    EXPECT_EQ(chosen(), "tag v1.0.0") << error;
}

TEST_F(GitDependencyTests, aRepositoryStaysInItsFolder)
{
    makeRepository({});
    writeGeo("geo/inner", "1.0.0", 1);
    const auto outer = [&](const std::string& path) {
        write("geo/project.iki",
              "import build;\nconst inner = build::path(\"" + path +
                  "\").library(\"geo\");\nconst outer = build::library(name: \"outer\", sources: [\"outer.iki\"], "
                  "libraries: [inner]);\nbuild::project(name: \"outer\", targets: [outer]);\n");
        git("geo", {"add", "."});
        git("geo", {"commit", "--quiet", "-m", "x"});
    };
    // A warning, which is not of who builds.
    write("geo/outer.iki", "import geo;\nexport fun one() : int { const unused = 1; return geo::one(); }\n");
    write("app/project.iki",
          "import build;\nconst outer = build::git(\"" + url() +
              "\", branch: \"main\").library(\"outer\");\nbuild::project(name: \"app\", targets: [outer]);\n");
    outer("inner");
    options.compilerOptions.warningsAsErrors = true;
    EXPECT_EQ(build(), "geo:built outer:built") << diagnostics;
    EXPECT_EQ(diagnostics, "");
    outer("../../../../app");
    EXPECT_EQ(chosen(), "E0804");
    EXPECT_NE(error.find("is outside the repository"), std::string::npos) << error;
}

TEST_F(GitDependencyTests, aHookOfGitDoesNotReachTheRepositoryOfTheUser)
{
    if (platform::WINDOWS_PATHS) {
        GTEST_SKIP() << "setenv";
    }

#ifndef _WIN32
    makeRepository({"1.0.0"});
    fs::create_directories(root / "user");
    git("user", {"init", "--quiet"});
    writeApp("build::git(\"" + url() + "\", tag: \"v1.0.0\")");
    ::setenv("GIT_DIR", (root / "user/.git").c_str(), 1);
    EXPECT_EQ(chosen(), "tag v1.0.0") << error;
    ::unsetenv("GIT_DIR");
    EXPECT_FALSE(fs::exists(root / "user/.git/FETCH_HEAD"));
#endif
}

TEST_F(DependencyTests, aPackageOfSourcesIsAProject)
{
    writeGeo("shapes/inner", "1.0.0", 7);
    write("shapes/inner/notes.txt", "not needed");
    write("shapes/project.iki", R"(import build;
import "names.iki";
const geo = build::path("inner").library("geo");
const shapes = build::library(name: names::SHAPES, sources: ["src/shapes.iki"], libraries: [geo]);
const tests = build::test(name: "tests", sources: build::files("tests/*.iki"), libraries: [shapes]);
build::project(name: "shapes", version: "1.0/..", targets: [shapes, tests], files: ["data/x.txt"]);
)");
    write("shapes/names.iki", "export const SHAPES = \"shapes\";\n");
    write("shapes/src/shapes.iki",
          "import geo;\nimport \"help.iki\";\nexport fun two() : int { return geo::one(); }\n");
    write("shapes/src/help.iki", "");
    write("shapes/tests/one.iki", "import shapes;\nimport \"../testing/tools.iki\";\n");
    write("shapes/testing/tools.iki", "");
    write("shapes/data/x.txt", "x");
    write("shapes/LICENSE", "free");
    write("shapes/secret.txt", "secret");
    const auto loaded = project::loadProject(root / "shapes/project.iki", load);
    ASSERT_TRUE(loaded) << loaded.error().text;
    const auto file = project::packageSources(loaded.value(), environment, load);
    EXPECT_TRUE(file.starts_with("build/package/shapes-1.0---")) << file;
    write("extract.cmake",
          "file(ARCHIVE_EXTRACT INPUT \"${CMAKE_CURRENT_LIST_DIR}/shapes/" + file +
              "\" DESTINATION \"${CMAKE_CURRENT_LIST_DIR}/vendor\")\n");
    ASSERT_EQ(platform::runProcess({IKIZAMA_CMAKE_COMMAND, "-P", driver::pathToUtf8(root / "extract.cmake")},
                                   root / "cmake.out",
                                   root / "cmake.err"),
              0)
        << readAll(root / "cmake.err");
    std::vector<std::string> names;

    for (const auto& entry : fs::recursive_directory_iterator(root / "vendor/shapes-1.0---")) {
        if (entry.is_regular_file()) {
            names.push_back(entry.path().lexically_relative(root / "vendor/shapes-1.0---").generic_string());
        }
    }

    std::sort(names.begin(), names.end());
    EXPECT_EQ(names,
              (std::vector<std::string>{"LICENSE",
                                        "data/x.txt",
                                        "inner/geo.iki",
                                        "inner/project.iki",
                                        "names.iki",
                                        "project.iki",
                                        "src/help.iki",
                                        "src/shapes.iki",
                                        "testing/tools.iki",
                                        "tests/one.iki"}));

    // Another project uses it.
    write("app/project.iki", R"(import build;
const shapes = build::path("../vendor/shapes-1.0---").library("shapes");
build::project(name: "app", targets: [build::executable(name: "app", main: "main.iki", libraries: [shapes])]);
)");
    write("app/main.iki", "import shapes;\nshapes::two();\n");
    EXPECT_EQ(build(), "geo:built shapes:built app:built") << diagnostics;

    EXPECT_EQ(project::clean(root / "shapes").size(), 2u);
    EXPECT_FALSE(fs::exists(root / "shapes/build"));

    // A project beside it is not where the package will be.
    writeGeo("geo", "1.0.0", 1);
    writeApp("build::path(\"../geo\")");
    const auto outside = loadApp();
    ASSERT_TRUE(outside);

    try {
        (void)project::packageSources(outside.value(), environment, load);
        FAIL();
    } catch (const project::PackageError& e) {
        EXPECT_NE(std::string(e.what()).find("'../geo', which is outside its folder"), std::string::npos) << e.what();
    }
}

TEST_F(DependencyTests, theFilesOfThePackagesExist)
{
    write("app/a.iki", "");
    write("app/project.iki",
          "import build;\nbuild::project(name: \"app\", targets: [build::executable(name: \"a\", main: \"a.iki\")], "
          "files: [\"b.txt\"]);\n");
    EXPECT_EQ(chosen(), "E0800");
    EXPECT_NE(error.find("`b.txt` is not a file of the project"), std::string::npos) << error;
}
