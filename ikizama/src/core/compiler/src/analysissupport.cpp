#include <ikizama/core/compiler/expressionanalyzer.h>

#include <ikizama/core/compiler/foreign.h>

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

namespace ikizama::core::compiler {

std::string binaryOperatorMessage(OpBinaryOperatorType op, const Type& left, const Type& right)
{
    const auto l = quoted(left);
    const auto r = quoted(right);

    switch (op) {
        case OpBinaryOperatorType::Plus:
            return "cannot add " + r + " to " + l;
        case OpBinaryOperatorType::Minus:
            return "cannot subtract " + r + " from " + l;
        case OpBinaryOperatorType::Star:
            return "cannot multiply " + l + " by " + r;
        case OpBinaryOperatorType::Slash:
            return "cannot divide " + l + " by " + r;
        case OpBinaryOperatorType::Percent:
            return "cannot compute the remainder of " + l + " divided by " + r;
        case OpBinaryOperatorType::Ampersand:
        case OpBinaryOperatorType::Pipe:
        case OpBinaryOperatorType::Caret:
            return "cannot apply " + quoted(std::string(toString(op))) + " to " + l + " and " + r;
        case OpBinaryOperatorType::ShiftLeft:
        case OpBinaryOperatorType::ShiftRight:
            return "cannot shift " + l + " by " + r;
        default:
            return "cannot compare " + l + " with " + r + " using " + quoted(std::string(toString(op)));
    }
}

std::string literalAsWritten(const Token& literal)
{
    return literal.written().empty() ? literal.lexeme().toString() : literal.written();
}

std::string literalAsReal(const Token& literal)
{
    const auto text = literalAsWritten(literal);
    const bool decimal = text.find_first_not_of("0123456789_") == std::string::npos;
    return (decimal ? text : literal.lexeme().toString()) + ".0";
}

std::optional<Type> expectedMember(const std::optional<Type>& expected, VariableType kind)
{
    if (!expected) {
        return std::nullopt;
    }

    // T32b: not when the union has several members of the kind (`list<int> | list<string>`): the value chooses.
    std::optional<Type> found;

    for (const auto& member : expected->members()) {
        if (member.kind() == kind) {
            if (found) {
                return std::nullopt;
            }

            found = member;
        }
    }

    return found;
}

const char* operatorSymbol(TypeConstraint constraint)
{
    switch (constraint) {
        case TypeConstraint::Add:
            return "+";
        case TypeConstraint::Subtract:
        case TypeConstraint::Negate:
            return "-";
        case TypeConstraint::Multiply:
            return "*";
        case TypeConstraint::Divide:
            return "/";
        case TypeConstraint::Remainder:
            return "%";
        default:
            return "";
    }
}

std::string constraintMeaning(TypeConstraint constraint)
{
    switch (constraint) {
        case TypeConstraint::Equatable:
            return "`equatable` types are compared with `==` and `!=`: every type but the function types";
        case TypeConstraint::Ordered:
            return "`ordered` types are compared with `<`, `<=`, `>` and `>=`: `int`, `real`, `string` and the enums";
        case TypeConstraint::Key:
            return "`key` types are the keys of a map: `int`, `string`, `bool` and the enums";
        case TypeConstraint::Printable:
            return "`printable` types are printed and interpolated: `none`, `bool`, `int`, `real`, `string`, their "
                   "lists, maps, sets, deques and unions";
        case TypeConstraint::Numeric:
            return "`numeric` types take the arithmetic operators: `int` and `real`";
        case TypeConstraint::Add:
            return "`add` types take `+` between two of their values: `int`, `real`, `string` and the classes that "
                   "implement `add`";
        case TypeConstraint::Subtract:
        case TypeConstraint::Multiply:
        case TypeConstraint::Divide:
        case TypeConstraint::Remainder:
            return "`" + std::string(typeConstraintName(constraint)) + "` types take `" + operatorSymbol(constraint) +
                   "` between two of their values: `int`, `real` and the classes that implement `" +
                   std::string(typeConstraintName(constraint)) + "`";
        case TypeConstraint::Negate:
            return "`negate` types take the unary `-`: `int`, `real` and the classes that implement `negate`";
        case TypeConstraint::None:
            break;
    }

    return "";
}

std::string bindingsText(const Type& generic, const std::map<RawString, Type>& bindings)
{
    std::string text;

    for (const auto& parameter : generic.typeParameters()) {
        if (const auto it = bindings.find(parameter.classId()); it != bindings.end()) {
            text += (text.empty() ? "" : ", ") + quoted(parameter.className() + " = " + it->second.toString());
        }
    }

    return text;
}

bool suggestMethod(Diagnostic& diagnostic,
                   const std::string& name,
                   const std::vector<std::string>& names,
                   const Span& at)
{
    if (const auto known = foreign::method(name, names)) {
        foreign::explain(diagnostic, name, *known, at);
        return true;
    }

    return semantic::suggestMember(diagnostic, name, names);
}

Fix callFix(const GetExpr& expr)
{
    const auto& span = expr.name()->span();
    return Fix::insert("call it", Span{span.end, span.end, span.fileId}, "()", Fix::Safety::Safe);
}

} // namespace ikizama::core::compiler
