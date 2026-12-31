#pragma once

// T69: the permissions of a program: what it may access outside the VM, as in Deno. A program reads and writes the
// disk, the environment variables, the network and other processes only through the native functions, and each of them
// asks for its permission: a whole kind (NativeFunction::permission, `os::environment()` needs every variable) or one
// target that depends on the arguments (NativeContext::require(), the path of a file). A permission missing is an
// `error` value (E0518) that names the option that grants it, never a crash.
//
// The console (stdout, stderr, stdin) needs no permission. The permissions belong to the run time: a .ikb is the same
// whatever it is allowed to do. The command-line tools grant nothing by default (`--allow-read`, ... grant), and so does
// an embedding VM (Options::permissions).

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

enum class PermissionKind : std::uint8_t {
    // Reading files and folders, by folder (or file): a folder grants everything below it.
    Read,
    // Writing, creating and removing files and folders, by folder (or file).
    Write,
    // Environment variables, by name.
    Env,
    // The network (T44c), by host (`example.com`, any port) or host and port (`example.com:443`).
    Net,
    // Starting other programs (T44i), by program as written (`git`).
    Run,
};

inline constexpr std::size_t PERMISSION_KINDS = 5;

// "read", "write", "env", "net", "run": the name in the options (`--allow-read`) and in the messages.
[[nodiscard]] std::string_view permissionName(PermissionKind kind);

// What a native function asks for: a kind and its target (UTF-8: a path, relative to the current directory or
// absolute, a variable name, a host, a program), or the whole kind when the target is empty.
struct Permission
{
    PermissionKind kind = PermissionKind::Read;
    std::string target;

    [[nodiscard]] static Permission read(std::string path)
    {
        return {PermissionKind::Read, std::move(path)};
    }
    [[nodiscard]] static Permission write(std::string path)
    {
        return {PermissionKind::Write, std::move(path)};
    }
    [[nodiscard]] static Permission env(std::string name)
    {
        return {PermissionKind::Env, std::move(name)};
    }
    [[nodiscard]] static Permission net(std::string host)
    {
        return {PermissionKind::Net, std::move(host)};
    }
    [[nodiscard]] static Permission run(std::string program)
    {
        return {PermissionKind::Run, std::move(program)};
    }
    // The whole kind.
    [[nodiscard]] static Permission any(PermissionKind kind)
    {
        return {kind, {}};
    }

    // The option that grants it: `--allow-read=/home/me/data/notes.txt` (the absolute path), `--allow-env=HOME`,
    // `--allow-env` for the whole kind.
    [[nodiscard]] std::string option() const;
    // The message of the error E0518: `read access to "data/notes.txt" is not allowed: grant it with
    // --allow-read=/home/me/data/notes.txt`.
    [[nodiscard]] std::string deniedMessage() const;
};

// The permissions granted to a program; default-constructed: none.
class Permissions
{
public:
    Permissions() = default;

    // Everything (`--allow-all`).
    [[nodiscard]] static Permissions all();

    // Grants a whole kind.
    Permissions& allow(PermissionKind kind);
    // Grants one target of a kind (UTF-8). A path is made absolute (against the current directory) and normalized now,
    // its symbolic links resolved, and grants the file or the folder with everything below it. An empty target grants
    // the whole kind.
    Permissions& allow(PermissionKind kind, const std::string& target);
    Permissions& allow(const Permission& permission)
    {
        return allow(permission.kind, permission.target);
    }

    // Whether the permission is granted. A path is resolved the same way before the check (`..` and symbolic links
    // that leave a folder do not reach outside it); a path that cannot be resolved is refused. On Windows the names of
    // the environment variables are compared ignoring the case. The case of the paths always counts (on a file system
    // that ignores it, `/Data/x` is refused when `/data` is granted: a refusal, never an access too many).
    [[nodiscard]] bool allows(const Permission& permission) const;
    // Whether the whole kind is granted.
    [[nodiscard]] bool allowsAll(PermissionKind kind) const
    {
        return m_grants[static_cast<std::size_t>(kind)].all;
    }
    // T71: whether a target is granted by its own name, also when the whole kind is: a deterministic run gives a program only
    // the environment variables named by its options.
    [[nodiscard]] bool names(const Permission& permission) const;
    // Whether nothing is granted.
    [[nodiscard]] bool empty() const;

    // The options of the command line that grant these permissions, one per kind granted (`--allow-read=/a,/b`,
    // `--allow-env`), or `--allow-all`: for the messages and for a runner that passes them on.
    [[nodiscard]] std::vector<std::string> options() const;

    // Reads an option of the command line into the permissions: `--allow-<kind>` (the whole kind),
    // `--allow-<kind>=<target>,<target>...` (targets separated by commas) or `--allow-all`. Returns false for an option
    // that does not start with `--allow-`; throws std::invalid_argument for a malformed one (an unknown kind, an empty
    // list or target, a value for `--allow-all`).
    bool parseOption(std::string_view option);

private:
    struct Grant
    {
        bool all = false;
        // Those of Env are kept also with `all`, for names(); options() leaves them out.
        // Paths absolute and normalized, UTF-8 (Read, Write: resolvePermissionPath()); names, hosts, programs.
        std::vector<std::string> targets;
    };
    std::array<Grant, PERMISSION_KINDS> m_grants;
};

// T69: a path as the permissions compare it: absolute (against the current directory), normalized, the symbolic links
// of its existing part resolved; nullopt when it cannot be resolved. UTF-8.
[[nodiscard]] std::optional<std::string> resolvePermissionPath(const std::string& path);

} // namespace common
} // namespace core
} // namespace ikizama
