#pragma once

// T67: the interface of a module: its declarations with their types and their documentation, without the bodies.

#include "answers.h"

#include <ikizama/core/compiler/semanticmodel.h>

#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace query {

struct OutlineItem
{
    SemanticModel::SymbolInfo symbol;
    // A member of a class: what its declaration says.
    std::optional<SemanticModel::Member> member;
    std::vector<OutlineItem> members;
};

// The declarations of a scope: the exported ones, or all of them. privateMembers: also the members of the classes that
// only the class can use.
[[nodiscard]] std::vector<OutlineItem> outlineOf(const SemanticModel& model,
                                                 SemanticModel::ScopeId scope,
                                                 bool all,
                                                 bool privateMembers);

// In the syntax of Ikizama, with a `;` in place of the bodies and `...` for the values that are not known. exports:
// `export` before the declarations that have it.
[[nodiscard]] std::string outlineText(const std::vector<OutlineItem>& items, bool exports);
[[nodiscard]] Value outlineValue(const SemanticModel& model,
                                 const std::vector<OutlineItem>& items,
                                 const Places* places);

} // namespace query
} // namespace ikizama
