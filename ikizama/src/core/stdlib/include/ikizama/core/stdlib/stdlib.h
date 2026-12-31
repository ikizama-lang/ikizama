#pragma once

#include <ikizama/core/common/native.h>

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace stdlib {

// The native standard library (T27): the modules `io`, `math`, `strings`, `time` and `utf8` (T44a), `bytes` (T65),
// `fs`, `os`, `path`, `encoding`, `hash` and `args` (T44b), `uuid` (T83), `regex` (T44), catalog in docs/stdlib.md.

// Adds the modules of the standard library to a registry (an application can add its own modules next to them).
void addStandardLibrary(::ikizama::core::common::NativeRegistry& registry);
// T45: only some of them (a sandbox without `fs` and `os`, for example); an unknown name throws std::invalid_argument.
void addStandardLibrary(::ikizama::core::common::NativeRegistry& registry,
                        std::initializer_list<std::string_view> modules);

// The names of the modules of the standard library.
[[nodiscard]] std::vector<std::string> standardLibraryModules();

// A registry with only the standard library, built once (the default of the compiler and of the executables).
[[nodiscard]] const ::ikizama::core::common::NativeRegistry& standardLibrary();

} // namespace stdlib
} // namespace core
} // namespace ikizama
