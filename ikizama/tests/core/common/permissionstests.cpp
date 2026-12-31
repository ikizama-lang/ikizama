// T69: the permissions of the scripts (common/permissions.h): grants by kind and by target, folders with `..` and
// symbolic links that leave them, the options of the command line and the messages.

#include <ikizama/core/common/permissions.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

using namespace ikizama::core::common;

namespace fs = std::filesystem;

namespace {

std::string utf8(const fs::path& path)
{
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

// A folder of its own below the temporary folder, removed at the end: `data/inside.txt`, `outside.txt`.
class PermissionFolder : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_root =
            fs::temp_directory_path() /
            ("ikizama-permissions-" + std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        fs::remove_all(m_root);
        fs::create_directories(m_root / "data" / "sub");
        fs::create_directories(m_root / "database");
        std::ofstream(m_root / "data" / "inside.txt") << "in";
        std::ofstream(m_root / "outside.txt") << "out";
        // Canonical, so that the expected options are comparable (macOS: /var is /private/var).
        m_root = fs::canonical(m_root);
    }

    void TearDown() override
    {
        std::error_code ignored;
        fs::remove_all(m_root, ignored);
    }

    std::string path(const std::string& relative) const
    {
        return utf8(m_root / fs::path(relative).make_preferred());
    }

    fs::path m_root;
};

} // namespace

TEST(PermissionsTests, nothingByDefault)
{
    const Permissions none;
    EXPECT_TRUE(none.empty());

    for (const auto kind :
         {PermissionKind::Read, PermissionKind::Write, PermissionKind::Env, PermissionKind::Net, PermissionKind::Run}) {
        EXPECT_FALSE(none.allowsAll(kind));
        EXPECT_FALSE(none.allows(Permission::any(kind)));
    }

    EXPECT_FALSE(none.allows(Permission::env("HOME")));
    EXPECT_FALSE(none.allows(Permission::read(".")));
    EXPECT_TRUE(none.options().empty());
}

TEST(PermissionsTests, everything)
{
    const auto all = Permissions::all();
    EXPECT_FALSE(all.empty());
    EXPECT_TRUE(all.allows(Permission::read("/anything")));
    EXPECT_TRUE(all.allows(Permission::write("relative/path")));
    EXPECT_TRUE(all.allows(Permission::env("HOME")));
    EXPECT_TRUE(all.allows(Permission::net("example.com:443")));
    EXPECT_TRUE(all.allows(Permission::run("git")));
    EXPECT_EQ(all.options(), std::vector<std::string>{"--allow-all"});
}

TEST(PermissionsTests, environmentVariablesByName)
{
    Permissions permissions;
    permissions.allow(PermissionKind::Env, "HOME").allow(PermissionKind::Env, "LANG");
    EXPECT_TRUE(permissions.allows(Permission::env("HOME")));
    EXPECT_TRUE(permissions.allows(Permission::env("LANG")));
    EXPECT_FALSE(permissions.allows(Permission::env("PATH")));
    EXPECT_FALSE(permissions.allows(Permission::env("HOMEPATH")));
    // Every variable (`os::environment()`) needs the whole kind.
    EXPECT_FALSE(permissions.allows(Permission::any(PermissionKind::Env)));
    EXPECT_EQ(permissions.options(), std::vector<std::string>{"--allow-env=HOME,LANG"});

    permissions.allow(PermissionKind::Env);
    EXPECT_TRUE(permissions.allows(Permission::any(PermissionKind::Env)));
    EXPECT_TRUE(permissions.allows(Permission::env("PATH")));
    EXPECT_EQ(permissions.options(), std::vector<std::string>{"--allow-env"});
}

// T71: the variables of a deterministic run.
TEST(PermissionsTests, variablesNamedBesideTheWholeKind)
{
    for (const std::vector<std::string>& options : {std::vector<std::string>{"--allow-env=HOME"},
                                                    {"--allow-env=HOME", "--allow-env"},
                                                    {"--allow-env", "--allow-env=HOME"},
                                                    {"--allow-all", "--allow-env=HOME"},
                                                    {"--allow-env=HOME", "--allow-all"}}) {
        Permissions permissions;

        for (const auto& option : options) {
            EXPECT_TRUE(permissions.parseOption(option));
        }

        EXPECT_TRUE(permissions.names(Permission::env("HOME"))) << options.front();
        EXPECT_FALSE(permissions.names(Permission::env("PATH"))) << options.front();
        EXPECT_EQ(permissions.allows(Permission::env("PATH")), options.size() > 1) << options.front();
    }

    EXPECT_FALSE(Permissions::all().names(Permission::env("HOME")));
}

TEST(PermissionsTests, networkByHostAndPort)
{
    Permissions permissions;
    permissions.allow(PermissionKind::Net, "example.com").allow(PermissionKind::Net, "localhost:8080");
    permissions.allow(PermissionKind::Net, "[::1]");
    EXPECT_TRUE(permissions.allows(Permission::net("example.com")));
    EXPECT_TRUE(permissions.allows(Permission::net("example.com:443")));
    EXPECT_TRUE(permissions.allows(Permission::net("localhost:8080")));
    EXPECT_FALSE(permissions.allows(Permission::net("localhost:8081")));
    EXPECT_FALSE(permissions.allows(Permission::net("localhost")));
    EXPECT_FALSE(permissions.allows(Permission::net("www.example.com")));
    EXPECT_TRUE(permissions.allows(Permission::net("[::1]:80")));
    EXPECT_FALSE(permissions.allows(Permission::net("[::2]:80")));
}

TEST(PermissionsTests, programsByName)
{
    Permissions permissions;
    permissions.allow(PermissionKind::Run, "git");
    EXPECT_TRUE(permissions.allows(Permission::run("git")));
    EXPECT_FALSE(permissions.allows(Permission::run("rm")));
    EXPECT_FALSE(permissions.allows(Permission::any(PermissionKind::Run)));
}

TEST_F(PermissionFolder, aFolderGrantsEverythingBelowIt)
{
    Permissions permissions;
    permissions.allow(PermissionKind::Read, path("data"));
    EXPECT_TRUE(permissions.allows(Permission::read(path("data"))));
    EXPECT_TRUE(permissions.allows(Permission::read(path("data/inside.txt"))));
    EXPECT_TRUE(permissions.allows(Permission::read(path("data/sub/new.txt"))));
    EXPECT_TRUE(permissions.allows(Permission::read(path("data/missing/../inside.txt"))));
    // Not a prefix of the text: `database` is not below `data`.
    EXPECT_FALSE(permissions.allows(Permission::read(path("database"))));
    EXPECT_FALSE(permissions.allows(Permission::read(path("outside.txt"))));
    EXPECT_FALSE(permissions.allows(Permission::read(utf8(m_root))));
    // Reading is not writing.
    EXPECT_FALSE(permissions.allows(Permission::write(path("data/inside.txt"))));
    EXPECT_FALSE(permissions.allows(Permission::read("")));
}

TEST_F(PermissionFolder, aFileGrantsOnlyItself)
{
    Permissions permissions;
    permissions.allow(PermissionKind::Write, path("data/inside.txt"));
    EXPECT_TRUE(permissions.allows(Permission::write(path("data/inside.txt"))));
    EXPECT_FALSE(permissions.allows(Permission::write(path("data/inside.txt2"))));
    EXPECT_FALSE(permissions.allows(Permission::write(path("data"))));
}

TEST_F(PermissionFolder, dotDotDoesNotLeaveTheFolder)
{
    Permissions permissions;
    permissions.allow(PermissionKind::Read, path("data"));
    EXPECT_FALSE(permissions.allows(Permission::read(path("data/../outside.txt"))));
    EXPECT_FALSE(permissions.allows(Permission::read(path("data/sub/../../outside.txt"))));
    EXPECT_FALSE(permissions.allows(Permission::read(path("data/missing/../../outside.txt"))));
    EXPECT_TRUE(permissions.allows(Permission::read(path("data/sub/../inside.txt"))));
}

TEST_F(PermissionFolder, symbolicLinksAreResolved)
{
    std::error_code error;
    fs::create_directory_symlink(m_root, m_root / "data" / "up", error);

    if (error) {
        GTEST_SKIP() << "no symbolic links here: " << error.message();
    }

    fs::create_directory_symlink(m_root / "data", m_root / "alias", error);
    ASSERT_FALSE(error) << error.message();

    Permissions permissions;
    permissions.allow(PermissionKind::Read, path("data"));
    // A link inside the folder that points out of it.
    EXPECT_FALSE(permissions.allows(Permission::read(path("data/up/outside.txt"))));
    EXPECT_TRUE(permissions.allows(Permission::read(path("data/up/data/inside.txt"))));
    // A link outside the folder that points into it.
    EXPECT_TRUE(permissions.allows(Permission::read(path("alias/inside.txt"))));

    // A folder granted through a link is the folder it points to.
    Permissions throughLink;
    throughLink.allow(PermissionKind::Read, path("alias"));
    EXPECT_TRUE(throughLink.allows(Permission::read(path("data/inside.txt"))));
    EXPECT_EQ(throughLink.options(), std::vector<std::string>{"--allow-read=" + path("data")});
}

TEST_F(PermissionFolder, relativePathsAreRelativeToTheCurrentFolder)
{
    const auto current = fs::current_path();
    fs::current_path(m_root);
    Permissions permissions;
    permissions.allow(PermissionKind::Read, "data");
    EXPECT_TRUE(permissions.allows(Permission::read("data/inside.txt")));
    EXPECT_TRUE(permissions.allows(Permission::read(path("data/inside.txt"))));
    EXPECT_FALSE(permissions.allows(Permission::read("outside.txt")));
    EXPECT_EQ(Permission::read("outside.txt").option(), "--allow-read=" + path("outside.txt"));
    fs::current_path(current);
}

TEST_F(PermissionFolder, optionsOfTheCommandLine)
{
    Permissions permissions;
    EXPECT_FALSE(permissions.parseOption("--lib-path=x"));
    EXPECT_FALSE(permissions.parseOption("data"));
    EXPECT_TRUE(permissions.parseOption("--allow-read=" + path("data") + "," + path("outside.txt")));
    EXPECT_TRUE(permissions.parseOption("--allow-env=HOME"));
    EXPECT_TRUE(permissions.parseOption("--allow-run"));
    EXPECT_TRUE(permissions.allows(Permission::read(path("data/inside.txt"))));
    EXPECT_TRUE(permissions.allows(Permission::read(path("outside.txt"))));
    EXPECT_FALSE(permissions.allows(Permission::read(path("database"))));
    EXPECT_TRUE(permissions.allows(Permission::env("HOME")));
    EXPECT_TRUE(permissions.allows(Permission::run("anything")));
    EXPECT_FALSE(permissions.allows(Permission::any(PermissionKind::Write)));
    EXPECT_EQ(permissions.options(),
              (std::vector<std::string>{
                  "--allow-read=" + path("data") + "," + path("outside.txt"), "--allow-env=HOME", "--allow-run"}));

    // The options read back give the same permissions.
    Permissions again;

    for (const auto& option : permissions.options()) {
        EXPECT_TRUE(again.parseOption(option));
    }

    EXPECT_EQ(again.options(), permissions.options());

    Permissions all;
    EXPECT_TRUE(all.parseOption("--allow-all"));
    EXPECT_TRUE(all.allows(Permission::net("example.com")));

    Permissions bad;
    EXPECT_THROW(bad.parseOption("--allow-reed"), std::invalid_argument);
    EXPECT_THROW(bad.parseOption("--allow-env="), std::invalid_argument);
    EXPECT_THROW(bad.parseOption("--allow-env=HOME,,LANG"), std::invalid_argument);
    EXPECT_THROW(bad.parseOption("--allow-env=HOME,"), std::invalid_argument);
    EXPECT_THROW(bad.parseOption("--allow-all=yes"), std::invalid_argument);

    try {
        (void)bad.parseOption("--allow-disk=/");
        FAIL();
    } catch (const std::invalid_argument& e) {
        EXPECT_EQ(std::string(e.what()),
                  "unknown option --allow-disk (the permissions are --allow-read, --allow-write, --allow-env, "
                  "--allow-net, --allow-run and --allow-all)");
    }
}

TEST_F(PermissionFolder, messages)
{
    EXPECT_EQ(Permission::read(path("data/inside.txt")).deniedMessage(),
              "read access to \"" + path("data/inside.txt") +
                  "\" is not allowed: grant it with --allow-read=" + path("data/inside.txt"));
    EXPECT_EQ(Permission::write(path("data/../outside.txt")).deniedMessage(),
              "write access to \"" + path("data/../outside.txt") +
                  "\" is not allowed: grant it with --allow-write=" + path("outside.txt"));
    EXPECT_EQ(Permission::env("HOME").deniedMessage(),
              "access to the environment variable \"HOME\" is not allowed: grant it with --allow-env=HOME");
    EXPECT_EQ(Permission::net("example.com:443").deniedMessage(),
              "network access to \"example.com:443\" is not allowed: grant it with --allow-net=example.com:443");
    EXPECT_EQ(Permission::run("git").deniedMessage(),
              "running the program \"git\" is not allowed: grant it with --allow-run=git");
    EXPECT_EQ(Permission::any(PermissionKind::Env).deniedMessage(),
              "access to the environment variables is not allowed: grant it with --allow-env");
    EXPECT_EQ(Permission::any(PermissionKind::Net).deniedMessage(),
              "network access is not allowed: grant it with --allow-net");
    EXPECT_EQ(Permission::any(PermissionKind::Run).deniedMessage(),
              "running other programs is not allowed: grant it with --allow-run");
    EXPECT_EQ(Permission::any(PermissionKind::Read).deniedMessage(),
              "read access to the files is not allowed: grant it with --allow-read");
}
