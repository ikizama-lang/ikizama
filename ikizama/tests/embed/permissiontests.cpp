// T69: the permissions of the scripts in a VM: the functions of the host that declare a whole kind
// (NativeModule::permission(), Library::permission()) and the ones that check a target (NativeContext::require()); a
// missing permission is an `error` value E0518, or a runtime error when the function cannot return one.

#include <ikizama/embed.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace ::ikizama::embed;

namespace fs = std::filesystem;

namespace {

const Type NONE{VariableType::None};
const Type INT{VariableType::Int};
const Type STRING{VariableType::String};
const Type ERROR{VariableType::Error};

const std::string& stringOf(const Constant& value)
{
    return *value.p.data.as.ikiObject->toRawStringPtr();
}

std::string utf8(const fs::path& path)
{
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

// A module `files` of the host, which only records what it would do: `read(path)` and `copy(from, to)` check their
// paths, `home()` needs every environment variable, `count()` (which cannot return an error) needs to run programs.
struct Host
{
    Host()
    {
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        auto& files = registry.module("files");
        files.add("read",
                  Type::function({STRING}, Type::unionOf({STRING, ERROR})),
                  [this](NativeContext& context, std::span<const Constant> args) {
                      const auto& path = stringOf(args[0]);

                      if (auto denied = context.require(Permission::read(path))) {
                          return *denied;
                      }

                      done.push_back("read " + path);
                      return context.makeString("text of " + path);
                  });
        files.add("copy",
                  Type::function({STRING, STRING}, Type::unionOf({NONE, ERROR})),
                  [this](NativeContext& context, std::span<const Constant> args) {
                      const auto& from = stringOf(args[0]);
                      const auto& to = stringOf(args[1]);

                      // Both checked before anything is done.
                      if (auto denied = context.require(Permission::read(from))) {
                          return *denied;
                      }

                      if (auto denied = context.require(Permission::write(to))) {
                          return *denied;
                      }

                      done.push_back("copy " + from + " " + to);
                      return createConstant();
                  });
        files.add("home",
                  Type::function({}, Type::unionOf({STRING, ERROR})),
                  [this](NativeContext& context, std::span<const Constant>) {
                      done.push_back("home");
                      return context.makeString("/home/me");
                  });
        files.permission("home", PermissionKind::Env);
        files.add("count", Type::function({}, INT), [this](NativeContext&, std::span<const Constant>) {
            done.push_back("count");
            ::ikizama::core::common::GarbageObjectsListType unused;
            return createConstant(static_cast<std::int64_t>(7), unused);
        });
        files.permission("count", PermissionKind::Run);
        Library(registry, "secrets")
            .function("token",
                      [this]() -> std::int64_t {
                          done.push_back("token");
                          return 42;
                      })
            .permission("token", PermissionKind::Env);
    }

    std::unique_ptr<Vm> vm(Permissions permissions)
    {
        Options options;
        options.natives = &registry;
        options.permissions = std::move(permissions);
        options.onOutput = [this](std::string_view text) {
            output += text;
        };
        return std::make_unique<Vm>(std::move(options));
    }

    NativeRegistry registry;
    std::vector<std::string> done;
    std::string output;
};

constexpr const char* SCRIPT = R"(import files;
import secrets;
import io;

export fun readIt(path : string) : string {
    const text = files::read(path);
    if (text is error) {
        return text.code + ": " + text.message;
    }
    return text;
}

export fun copyIt(from : string, to : string) : string {
    const result = files::copy(from, to);
    if (result is error) {
        return result.code + ": " + result.message;
    }
    return "copied";
}

export fun home() : string {
    const result = files::home();
    if (result is error) {
        return result.code + ": " + result.message;
    }
    return result;
}

export fun count() : int {
    return files::count();
}

export fun countOrZero() : int {
    try {
        return files::count();
    } catch (e) {
        io::println(e.code);
        return 0;
    }
}

export fun token() : int {
    return secrets::token();
}

io::println("the console needs no permission");
)";

class PermissionTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_root = fs::temp_directory_path() / "ikizama-embed-permissions";
        fs::remove_all(m_root);
        fs::create_directories(m_root / "data");
        std::ofstream(m_root / "data" / "notes.txt") << "notes";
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

    std::unique_ptr<Vm> start(Permissions permissions)
    {
        auto vm = m_host.vm(std::move(permissions));
        auto program = vm->compile(SCRIPT, "permissions.iki");
        EXPECT_TRUE(program.ok()) << program.error().text;
        auto result = vm->run(program.value());
        EXPECT_TRUE(result.ok()) << result.error().text;
        return vm;
    }

    std::string call(Vm& vm, const std::string& name, std::vector<Value> arguments = {})
    {
        auto result = vm.call(name, std::move(arguments));

        if (!result.ok()) {
            return "runtime " + result.error().code + ": " + result.error().message;
        }

        return result.value().asString();
    }

    Host m_host;
    fs::path m_root;
};

} // namespace

TEST_F(PermissionTests, nothingIsAllowedByDefault)
{
    auto vm = start({});
    EXPECT_EQ(m_host.output, "the console needs no permission\n");
    EXPECT_TRUE(vm->permissions().empty());

    EXPECT_EQ(call(*vm, "readIt", {path("data/notes.txt")}),
              "E0518: read access to \"" + path("data/notes.txt") +
                  "\" is not allowed: grant it with --allow-read=" + path("data/notes.txt"));
    EXPECT_EQ(call(*vm, "home"),
              "E0518: access to the environment variables is not allowed: grant it with --allow-env");
    // The function cannot return an error: a runtime error, which a `catch` handles.
    const auto count = vm->call("count");
    ASSERT_FALSE(count.ok());
    EXPECT_EQ(count.error().kind, Error::Kind::Runtime);
    EXPECT_EQ(count.error().code, "E0518");
    EXPECT_EQ(count.error().message, "running other programs is not allowed: grant it with --allow-run");
    EXPECT_NE(count.error().text.find("files::count"), std::string::npos) << count.error().text;
    EXPECT_EQ(vm->call("countOrZero").value().asInt(), 0);
    EXPECT_EQ(m_host.output, "the console needs no permission\nE0518\n");
    EXPECT_EQ(vm->call("token").error().code, "E0518");
    // The functions of the host never ran.
    EXPECT_TRUE(m_host.done.empty());
}

TEST_F(PermissionTests, granted)
{
    auto vm = start(Permissions::all());
    EXPECT_EQ(call(*vm, "readIt", {path("data/notes.txt")}), "text of " + path("data/notes.txt"));
    EXPECT_EQ(call(*vm, "home"), "/home/me");
    EXPECT_EQ(vm->call("count").value().asInt(), 7);
    EXPECT_EQ(vm->call("token").value().asInt(), 42);
    EXPECT_EQ(m_host.done, (std::vector<std::string>{"read " + path("data/notes.txt"), "home", "count", "token"}));
}

TEST_F(PermissionTests, restrictedToAFolder)
{
    Permissions permissions;
    permissions.allow(PermissionKind::Read, path("data"));
    permissions.allow(PermissionKind::Write, path("data/out"));
    auto vm = start(std::move(permissions));

    EXPECT_EQ(call(*vm, "readIt", {path("data/notes.txt")}), "text of " + path("data/notes.txt"));
    EXPECT_EQ(call(*vm, "readIt", {path("data/../secret.txt")}),
              "E0518: read access to \"" + path("data/../secret.txt") +
                  "\" is not allowed: grant it with --allow-read=" + path("secret.txt"));

    // No partial access: the copy is refused before anything is read.
    EXPECT_EQ(call(*vm, "copyIt", {path("data/notes.txt"), path("data/notes2.txt")}),
              "E0518: write access to \"" + path("data/notes2.txt") +
                  "\" is not allowed: grant it with --allow-write=" + path("data/notes2.txt"));
    EXPECT_EQ(call(*vm, "copyIt", {path("data/notes.txt"), path("data/out/notes.txt")}), "copied");
    EXPECT_EQ(m_host.done,
              (std::vector<std::string>{"read " + path("data/notes.txt"),
                                        "copy " + path("data/notes.txt") + " " + path("data/out/notes.txt")}));

    // A variable by name does not grant every variable.
    Permissions one;
    one.allow(PermissionKind::Env, "HOME");
    vm->setPermissions(std::move(one));
    EXPECT_EQ(call(*vm, "home"),
              "E0518: access to the environment variables is not allowed: grant it with --allow-env");
    EXPECT_EQ(call(*vm, "readIt", {path("data/notes.txt")}).substr(0, 6), "E0518:");
}

TEST_F(PermissionTests, changedBetweenCalls)
{
    auto vm = start({});
    EXPECT_EQ(vm->call("token").error().code, "E0518");
    Permissions env;
    env.allow(PermissionKind::Env);
    vm->setPermissions(std::move(env));
    EXPECT_EQ(vm->call("token").value().asInt(), 42);
    EXPECT_TRUE(vm->permissions().allowsAll(PermissionKind::Env));
    EXPECT_FALSE(vm->permissions().allowsAll(PermissionKind::Read));
}
