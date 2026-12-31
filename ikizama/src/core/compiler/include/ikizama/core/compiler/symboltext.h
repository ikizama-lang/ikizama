#pragma once

// T67: how the tools write a symbol of the semantic model, in the syntax of Ikizama: the same in the editor (the hover of
// the language server) and on the command line (`ikizama-dev query`).

#include <ikizama/core/compiler/semanticmodel.h>

#include <string>

namespace ikizama {
namespace core {
namespace compiler {

// `fun geo::area(w : real, h : real = 1.0) : real`, `const total : real`: with the qualified name; a line per overload of a
// native function.
[[nodiscard]] std::string symbolSignature(const SemanticModel::SymbolInfo& symbol);

// `<T, U : ordered>`, the type parameters of a generic function, class or enum; empty for the others.
[[nodiscard]] std::string typeParametersText(const std::vector<::ikizama::core::common::Type>& parameters);

// A member of a type as a symbol without an id, also when it has no declaration (a class of the host, a list); its
// qualified name is its name.
[[nodiscard]] SemanticModel::SymbolInfo memberSymbol(const SemanticModel::Member& member);

// The kind of a symbol for the programs that read the answers: `function`, `class`, `component`, `typeParameter`.
[[nodiscard]] std::string symbolKindName(const SemanticModel::SymbolInfo& symbol);
[[nodiscard]] std::string symbolKindName(SemanticModel::SymbolInfo::Kind kind);

} // namespace compiler
} // namespace core
} // namespace ikizama
