#pragma once

#include <ikizama/core/common/string.h>
#include <ikizama/core/compiler/stmt.h>

#include <memory>
#include <set>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

// T32: the names assigned (`x = ...`, `x += ...`) in statements, for the narrowing of the types (`if (x is int)`):
// a loop forgets the narrowings of the names it assigns, and a name assigned by a function that does not declare it
// (a captured variable, a variable of the script) is never narrowed: a call could change it. By name: conservative.

// The names assigned in the statements (not in the functions declared there).
[[nodiscard]] std::set<::ikizama::core::common::RawString> assignedNames(const Stmt& stmt);
[[nodiscard]] std::set<::ikizama::core::common::RawString> assignedNames(const Expr& expr);

// The names assigned by some function (of these statements, at any depth) that it does not declare itself (as a
// parameter or a local).
[[nodiscard]] std::set<::ikizama::core::common::RawString> unstableNames(
    const std::vector<std::shared_ptr<Stmt>>& statements);

} // namespace compiler
} // namespace core
} // namespace ikizama
