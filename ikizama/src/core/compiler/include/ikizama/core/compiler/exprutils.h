#pragma once

#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/exprvisitor.h>
#include <ikizama/core/compiler/environment.h>
#include <ikizama/core/common/types.h>

#include <functional>
#include <optional>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {
class Stmt;
namespace exprutils {

// The static type of an expression (ExpressionAnalyzer), empty when the expression has an error.
std::optional<::ikizama::core::common::Type> expressionType(const Expr& expr,
                                                            const std::shared_ptr<const Environment>& env,
                                                            const std::shared_ptr<FunctionContext>& currentContext);

// The default value of a type (a variable or a field declared without a value) as an expression at a token, nullptr for a
// type without one.
[[nodiscard]] std::shared_ptr<Expr> defaultValue(const ::ikizama::core::common::Type& type, const Token& at);

// T56: the expressions directly below an expression, in source order (none below an anonymous function: its body is
// statements, or an expression of another function).
[[nodiscard]] std::vector<const Expr*> children(const Expr& expr);

// T56: calls visit for every anonymous function in an expression, in source order, but not for the ones in their bodies
// (the walks of the statements go into them). Walks with a loop: any depth of expressions.
void forEachFunction(const Expr& expr, const std::function<void(const FunctionExpr&)>& visit);

// T56: the expressions written in a statement, not in the statements in it (the conditions of an `if`, the initializer
// of a variable, the value of a `return`, ...; the initializers of the fields of a class).
[[nodiscard]] std::vector<const Expr*> statementExpressions(const Stmt& stmt);

// T56: forEachFunction() on the expressions of a statement (statementExpressions()).
void forEachFunction(const Stmt& stmt, const std::function<void(const FunctionExpr&)>& visit);

// T32a: the names written in a pattern of a `match`, in source order: given is true for the names that may be new names
// of the arm (`n`, `n : int`, `{ width }`; a name alone can also turn out to be a type or a constant), false for the
// qualified names (`Color::Red`, `geo::Point`), which are uses.
void forEachPatternName(const MatchPattern& pattern,
                        const std::function<void(const std::shared_ptr<Token>& name, bool given)>& visit);

} // namespace exprutils
} // namespace compiler
} // namespace core
} // namespace ikizama
