#include <ikizama/core/stdlib/stdlib.h>

#include "support.h"

#include <stdexcept>
#include <tuple>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

void addModule(NativeRegistry& registry, std::string_view module)
{
    static const std::pair<std::string_view, void (*)(NativeRegistry&)> modules[] = {
        {"args", addArgs},
        {"bytes", addBytes},
        {"debug", addDebug},
        {"encoding", addEncoding},
        {"fs", addFs},
        {"hash", addHash},
        {"io", addIo},
        {"json", addJson},
        {"math", addMath},
        {"os", addOs},
        {"path", addPath},
        {"regex", addRegex},
        {"strings", addStrings},
        {"test", addTest},
        {"time", addTime},
        {"utf8", addUtf8},
        {"uuid", addUuid},
    };

    for (const auto& [name, add] : modules) {
        if (name == module) {
            add(registry);
            // U18: nothing in the standard library reads the properties that the components follow.
            registry.module(std::string(module)).pure();
            return;
        }
    }

    throw std::invalid_argument("no module `" + std::string(module) + "` in the standard library");
}

} // namespace

void ikizama::core::stdlib::addStandardLibrary(NativeRegistry& registry)
{
    for (const auto& module : standardLibraryModules()) {
        addModule(registry, module);
    }
}

void ikizama::core::stdlib::addStandardLibrary(NativeRegistry& registry,
                                               std::initializer_list<std::string_view> modules)
{
    for (const auto module : modules) {
        addModule(registry, module);
    }
}

std::vector<std::string> ikizama::core::stdlib::standardLibraryModules()
{
    return {"args",
            "bytes",
            "debug",
            "encoding",
            "fs",
            "hash",
            "io",
            "json",
            "math",
            "os",
            "path",
            "regex",
            "strings",
            "test",
            "time",
            "utf8",
            "uuid"};
}

const NativeRegistry& ikizama::core::stdlib::standardLibrary()
{
    static NativeRegistry registry;
    static const bool initialized = (addStandardLibrary(registry), true);
    std::ignore = initialized;
    return registry;
}
