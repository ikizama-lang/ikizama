#pragma once

#include <ikizama/core/common/diagnostic.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

// T84: the habits of other languages (Python, JavaScript/TypeScript, Rust, Go, Swift, Kotlin, C, C++, Java, C#): the names
// that who comes from them writes for what Ikizama calls another way. None of them is reserved: they are looked up only for a
// name that is not declared, so a program can use them as its own. The constructs (`let x = 1;`, `a ? b : c`) are
// recognized by the parser (foreignparser.cpp).
namespace foreign {

struct Name
{
    // What to write in its place; empty when it is not only another name (then help says what to do).
    std::string replacement;
    // One line; empty: "in Ikizama it is `replacement`".
    std::string help;
    ::ikizama::core::common::Fix::Safety safety = ::ikizama::core::common::Fix::Safety::Safe;
};

// A value: `null`, `True`, `nil`.
[[nodiscard]] std::optional<Name> value(std::string_view name);
// A type: `float`, `String`, `Vec`.
[[nodiscard]] std::optional<Name> type(std::string_view name);
// A function called with one value that is a method in Ikizama: `len(xs)` is `xs.length()`; the replacement is the name of
// the method.
[[nodiscard]] std::optional<Name> function(std::string_view name);
// T68: a container made by calling its type, `heap<int>()`: its empty literal and how its values are written; nullptr for
// another type.
struct Container
{
    const char* empty;
    const char* help;
};
[[nodiscard]] const Container* container(std::string_view type);
// A method: `xs.append(1)`; the replacement is one of `known`, the methods of the value.
[[nodiscard]] std::optional<Name> method(std::string_view name, const std::vector<std::string>& known);

// The keyword that Ikizama has for a word that starts a declaration (`let` -> `var`, `fn` -> `fun`), or nullptr.
[[nodiscard]] const char* declarationKeyword(std::string_view word);

// Adds the help and the fix of a name written at the primary label of the diagnostic.
void explain(::ikizama::core::common::Diagnostic& diagnostic,
             std::string_view written,
             const Name& name,
             const ::ikizama::core::common::Span& at);

} // namespace foreign

} // namespace compiler
} // namespace core
} // namespace ikizama
