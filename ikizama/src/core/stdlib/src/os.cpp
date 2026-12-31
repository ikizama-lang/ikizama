// The `os` module of the standard library (T44b): docs/stdlib.md. The arguments of the program, its environment
// variables (with the permission `--allow-env`), its exit code and the platform.

#include "support.h"

#include <ikizama/core/common/platform.h>

#include <filesystem>
#include <limits>
#include <system_error>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

void ikizama::core::stdlib::support::addOs(NativeRegistry& registry)
{
    auto& os = registry.module("os");
    os.add("args", fn({}, STRING_LIST), [](NativeContext& context, Args) {
        const auto& arguments = context.arguments();
        return makeStringList(context, std::vector<RawString>(arguments.begin(), arguments.end()));
    });
    os.add("env",
           fn({STRING}, Type::unionOf({STRING, NONE, ERROR})),
           [](NativeContext& context, Args args) {
               const auto& name = asString(args[0]);

               if (auto denied = context.require(Permission::env(name))) {
                   return *denied;
               }

               // T71: a deterministic run has only the variables named by its permissions.
               if (context.determinism() && !context.permissions().names(Permission::env(name))) {
                   return none();
               }

               const auto value = platform::environmentVariableUtf8(name);
               return value ? context.makeString(*value) : none();
           },
           {"name"});
    os.add("exit",
           fn({INT}, NONE),
           [](NativeContext&, Args args) -> Constant {
               const auto code = asInt(args[0]);

               if (code < 0 || code > 255) {
                   invalidArgument("os::exit: the exit code " + std::to_string(code) + " is not between 0 and 255");
               }

               throw ProgramExit(static_cast<int>(code));
           },
           {{"code", Variant(ikiint64_t{0})}});
    os.add("platform", fn({}, STRING), [](NativeContext& context, Args) {
        return context.makeString(platform::PLATFORM_NAME);
    });
    // The current folder: it needs to read it (`--allow-read` of the folder).
    os.add("currentDirectory", fn({}, orError(STRING)), [](NativeContext& context, Args) {
        std::error_code error;
        const auto current = std::filesystem::current_path(error);

        if (error) {
            return context.makeError("E0522", "the current folder cannot be read: " + error.message());
        }

        const auto path = utf8Of(current);

        if (auto denied = context.require(Permission::read(path))) {
            return *denied;
        }

        return context.makeString(path);
    });
    // T82: the folder of the user, with the permission to read it, as the current one.
    os.add("homeDirectory", fn({}, orError(STRING)), [](NativeContext& context, Args) {
        const auto home = platform::homeFolder();

        if (home.empty()) {
            return context.makeError("E0522", "the system does not tell the folder of the user");
        }

        const auto path = utf8Of(home);

        if (auto denied = context.require(Permission::read(path))) {
            return *denied;
        }

        return context.makeString(path);
    });
    // T82: the names of the environment variables: the permission for all of them.
    os.add("envNames", fn({}, orError(STRING_LIST)), [](NativeContext& context, Args) {
        if (auto denied = context.require(Permission::any(PermissionKind::Env))) {
            return *denied;
        }

        std::vector<RawString> names;

        for (auto& name : platform::environmentNames()) {
            // T71: as os::env().
            if (!context.determinism() || context.permissions().names(Permission::env(name))) {
                names.push_back(std::move(name));
            }
        }

        return makeStringList(context, names);
    });
    // The folder of the temporary files of the system (no permission: it names a folder, it does not read it).
    os.add("tempDirectory", fn({}, orError(STRING)), [](NativeContext& context, Args) {
        std::error_code error;
        const auto temporary = std::filesystem::temp_directory_path(error);

        if (error) {
            return context.makeError("E0522", "there is no folder for the temporary files: " + error.message());
        }

        return context.makeString(utf8Of(temporary));
    });
}
