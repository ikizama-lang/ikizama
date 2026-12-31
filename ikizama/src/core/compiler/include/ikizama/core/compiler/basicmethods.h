#pragma once

#include <ikizama/core/common/native.h>
#include <ikizama/core/common/types.h>

#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

// T58: a method of the values of a basic type (`s.trim()`, `n.toString()`): a function of the native library called
// with the value as its first argument. The functions stay in their library (`strings::trim(s)`), the method is the
// same native function: no import is needed, and a compiled program refers to the function by its name.
struct BasicMethod
{
    // The name of the method.
    const char* name;
    // The library function that it calls: `strings::parseInt` for `s.toInt()`.
    const char* module;
    const char* function;
};

// The methods of the values of a type: `string`, `int`, `real`, `bool`, `bytes` (T65), sorted by name; `toString()` also for the other
// printable values whose type is known only at run time (`none`, a union of printable types, a `T : printable`). Empty
// for the other types (the enums, the containers and the classes have their own members).
[[nodiscard]] std::vector<BasicMethod> basicMethods(const ::ikizama::core::common::Type& type);

// Whether the methods of the type are those of a basic type (`string`, `int`, `real`, `bool`, T65: `bytes`), not only
// `toString()`.
[[nodiscard]] bool isBasicType(const ::ikizama::core::common::Type& type);

// The overloads of the function of a method that take a value of this type as their first parameter: the ones that
// take exactly it, else the ones that take its text (NativeFunction::convertsToText). Empty when the registry does not
// have the library of the method.
[[nodiscard]] std::vector<const ::ikizama::core::common::NativeFunction*> basicMethodOverloads(
    const ::ikizama::core::common::NativeRegistry& natives,
    const ::ikizama::core::common::Type& receiver,
    const BasicMethod& method);

// The type of a function called as a method: without its first parameter (a generic function stays generic).
[[nodiscard]] ::ikizama::core::common::Type methodType(const ::ikizama::core::common::Type& function);

} // namespace compiler
} // namespace core
} // namespace ikizama
