#pragma once

// What the files of ExpressionAnalyzer share (T92: expressionanalyzer.cpp, operatoranalysis.cpp, callanalysis.cpp, ...).
#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/types.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/token.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::core::compiler {

using namespace common;

// Message of an operator that does not apply to its operands: "cannot add `bool` to `int`" (rustc style).
std::string binaryOperatorMessage(OpBinaryOperatorType op, const Type& left, const Type& right);

// T90: an int literal as the source writes it (`1_000`, `0xff`), and written as a real (`1_000.0`, `255.0`).
std::string literalAsWritten(const Token& literal);

std::string literalAsReal(const Token& literal);

// T32: the expected type, or its member, of a kind (a union has at most one list and one map).
std::optional<Type> expectedMember(const std::optional<Type>& expected, VariableType kind);

// T34d: the operator of a constraint of the operators.
const char* operatorSymbol(TypeConstraint constraint);

// T33: what a constraint allows, for the messages.
std::string constraintMeaning(TypeConstraint constraint);

// T33: `T = int, U = string`, for the notes.
std::string bindingsText(const Type& generic, const std::map<RawString, Type>& bindings);

// T84: the method that another language calls this way, or the one with the closest name.
bool suggestMethod(Diagnostic& diagnostic,
                   const std::string& name,
                   const std::vector<std::string>& names,
                   const Span& at);

Fix callFix(const GetExpr& expr);

// T33b: the type of a generic overload of a library function for these arguments (already analyzed): its type
// parameters given by the arguments, every argument assignable, the constraints satisfied; nothing otherwise.
std::optional<Type> matchGenericOverload(const Type& generic, const std::vector<Type>& arguments);

} // namespace ikizama::core::compiler
