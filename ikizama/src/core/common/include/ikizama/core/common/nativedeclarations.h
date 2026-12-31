#pragma once

#include <ikizama/core/common/native.h>

#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// T80: the declarations of native modules: what the tools (ikizamac, ikizama-dev, ikizama-lsp) need to know of the
// modules of an application that embeds the VM to compile its scripts, without the application. A JSON file (format in
// docs/embedding.md, "Declarations of the native modules"): the functions with their overloads, parameters and default
// values, the classes of the host with their type parameters, base, constructor, methods (overridable or not),
// properties, static functions and constants, the constraints they implement, the enums, the constants, the attributes,
// and the documentation of all of them. Written from a registry by the application (the CMake function
// ikizama_natives(), cmake/IkizamaNatives.cmake), read into a registry of declarations only: a call of one of their
// functions stops the program with E0516. A .ikb compiled with them runs in the application, which resolves the native
// functions by name and type (T27).

// The version of the format, written in the file ("ikizama-natives": 1); a file with another version is refused.
inline constexpr int NATIVE_DECLARATIONS_VERSION = 1;

class NativeDeclarationsError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

// The declarations of the modules of the registry (all, or only the ones named), as JSON text: deterministic (sorted by
// name), one member per line except the short ones.
[[nodiscard]] std::string writeNativeDeclarations(const NativeRegistry& registry,
                                                  const std::vector<RawString>& modules = {});

// Adds the modules declared by a JSON text to the registry; source names the file in the messages and in the error of a
// call. Throws NativeDeclarationsError when the text is not valid (not JSON, another version, a type that cannot be
// read, a class or an enum that does not exist, a module declared twice, ...): then the registry may have some of the
// modules. A module that the registry already has is an error, or with skipKnownModules is left out (the first
// declaration of a module wins: the tools read the files given on the command line before the installed ones).
void readNativeDeclarations(std::string_view text,
                            NativeRegistry& registry,
                            const std::string& source = {},
                            bool skipKnownModules = false);

} // namespace common
} // namespace core
} // namespace ikizama
