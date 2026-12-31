#pragma once

#include <ikizama/core/compiler/environment.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/types.h>

#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

// Builders of the semantic diagnostics shared by the ExpressionAnalyzer and the Compiler (T16d), so that each
// error has one wording: a short message, the primary label on the wrong code, secondary labels on what
// imposed the expectation, help with suggestions. Names and types are quoted with backticks, as in rustc.
namespace semantic {

// `text`
[[nodiscard]] std::string quoted(const std::string& text);
[[nodiscard]] std::string quoted(const ::ikizama::core::common::Type& type);
[[nodiscard]] std::string nameOf(const std::shared_ptr<Token>& token);

// A label on the expression, or on the token when the expression has no span (nodes built by hand).
// T66: it knows its expression, so that mismatchedTypes() can write the conversion.
struct ExprLabel : ::ikizama::core::common::Label
{
    const Expr* expr = nullptr;
};
[[nodiscard]] ExprLabel labelOn(const Expr& expr, const std::shared_ptr<Token>& fallback, std::string message = {});

// "did you mean `x`?" (T16d), with its fix (T66): name, written at a place (without one, where the primary label is), is
// close to one of the candidates, shown after prefix (`geo::`). Returns false when none is close enough.
bool suggestName(::ikizama::core::common::Diagnostic& diagnostic,
                 const std::string& name,
                 const std::vector<std::string>& candidates,
                 const std::string& prefix = {},
                 const std::optional<::ikizama::core::common::Span>& at = std::nullopt);
// T88: the same for a member of something; when none is close, the ones of its family are listed: the names that start with
// the first word of this one (`readText`: `readBytes`, `readFile`).
bool suggestMember(::ikizama::core::common::Diagnostic& diagnostic,
                   const std::string& name,
                   const std::vector<std::string>& candidates,
                   const std::string& prefix = {},
                   const std::optional<::ikizama::core::common::Span>& at = std::nullopt);

// T66: `x` -> `x.toReal()`, `a + b` -> `(a + b).toReal()`: a method called on an expression.
[[nodiscard]] ::ikizama::core::common::Fix callOn(const Expr& expr,
                                                  const std::string& method,
                                                  ::ikizama::core::common::Fix::Safety safety);

// T66: a keyword that should not be there, taken away with the spaces after it.
[[nodiscard]] ::ikizama::core::common::Fix removeWord(const Token& word,
                                                      const std::string& text,
                                                      ::ikizama::core::common::Fix::Safety safety);

// T66: the place where a declaration starts, after its attributes (FixEdit::Adjust::AfterSpaces).
[[nodiscard]] ::ikizama::core::common::Span declarationStart(const Stmt& stmt);

// E0200: `what` is "variable" or "function"; suggests the closest visible name.
[[nodiscard]] ::ikizama::core::common::Diagnostic undefinedName(const std::shared_ptr<Token>& name,
                                                                const std::string& what,
                                                                const std::vector<std::string>& visibleNames);

// E0201: name declared again in the scope of previous.
[[nodiscard]] ::ikizama::core::common::Diagnostic redefinition(const std::shared_ptr<Token>& name,
                                                               const Symbol& previous);

// E0300/E0401 "mismatched types", with the primary label on the value.
[[nodiscard]] ::ikizama::core::common::Diagnostic mismatchedTypes(const char* code,
                                                                  const ::ikizama::core::common::Label& value,
                                                                  const ::ikizama::core::common::Type& expected,
                                                                  const ::ikizama::core::common::Type& found);
// T66: with the fixes that convert the value.
[[nodiscard]] ::ikizama::core::common::Diagnostic mismatchedTypes(const char* code,
                                                                  const ExprLabel& value,
                                                                  const ::ikizama::core::common::Type& expected,
                                                                  const ::ikizama::core::common::Type& found);

// Secondary label explaining the type of a variable or parameter: on its annotation when it was written,
// otherwise on its name.
void addDeclaredType(::ikizama::core::common::Diagnostic& diagnostic, const Symbol& symbol);

// Help for a non-bool value used as a condition or a logical operand (there is no truthiness).
void addTruthinessHelp(::ikizama::core::common::Diagnostic& diagnostic, const ::ikizama::core::common::Type& found);

// E0307: no overload of a library function takes arguments of these types (T27); method: called as a method of a basic
// type (T58), the overloads shown without their first parameter.
[[nodiscard]] ::ikizama::core::common::Diagnostic noMatchingOverload(
    const CallExpr& call,
    const std::shared_ptr<Token>& name,
    const std::vector<const ::ikizama::core::common::NativeFunction*>& overloads,
    const std::vector<::ikizama::core::common::Type>& argumentTypes,
    bool method = false);

// E0308: a library function with several overloads used as a value, without a type that chooses one (T27).
[[nodiscard]] ::ikizama::core::common::Diagnostic ambiguousOverload(
    const std::shared_ptr<Token>& name,
    const std::vector<const ::ikizama::core::common::NativeFunction*>& overloads,
    const std::optional<::ikizama::core::common::Type>& expected);

// T42: E0202, an assignment to a field of an error (they are read-only).
[[nodiscard]] ::ikizama::core::common::Diagnostic errorFieldAssignment(const Token& name);

// "1 argument", "2 arguments".
[[nodiscard]] std::string arguments(std::size_t count);

} // namespace semantic

} // namespace compiler
} // namespace core
} // namespace ikizama
