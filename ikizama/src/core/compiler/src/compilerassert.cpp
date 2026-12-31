// T44f: the built-in `assert(condition, message)`.
//
// The condition is computed; when it is false the message is made (only then: an interpolated message costs nothing
// while the assertion holds) and the `Error Assert` instruction stops with the runtime error E0527, which a `catch` can
// catch. The message quotes the condition as it is written; a comparison (`assert(total(xs) == 10)`) keeps its two
// operands in hidden slots and shows their values when they are printable:
//
//     assertion `total(xs) == 10` failed: the message
//       left: 9
//       right: 10
#include <ikizama/core/compiler/compiler.h>

#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/compiler/internalerror.h>

#include "codewriter.h"

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using ::ikizama::core::compiler::detail::CodeWriter;

namespace {

// The text of an expression as written, on one line (the whitespace with line breaks becomes a space).
RawString writtenText(const std::vector<SourceFile>* sources, const Span& span)
{
    if (!sources || span.fileId < 0 || static_cast<std::size_t>(span.fileId) >= sources->size()) {
        return {};
    }

    std::string text;
    (*sources)[static_cast<std::size_t>(span.fileId)].text(span).toUTF8String(text);
    RawString result;
    bool space = false;

    for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            space = true;
            continue;
        }

        if (space && !result.empty()) {
            result += ' ';
        }

        space = false;
        result += c;
    }

    return result;
}

// The comparison whose operands the message shows: `a == b`, `a < b`, `a === b`, ... (inside parentheses too), not
// folded to a constant and without the method of an operator.
const BinaryExpr* shownComparison(const Expr* condition)
{
    while (condition && condition->type() == Expr::Type::GROUPING && !condition->constantValue()) {
        condition = static_cast<const GroupingExpr*>(condition)->expr().get();
    }

    if (!condition || condition->type() != Expr::Type::BINARY || condition->constantValue()) {
        return nullptr;
    }

    const auto& binary = static_cast<const BinaryExpr&>(*condition);

    if (binary.operatorMethod()) {
        return nullptr;
    }

    const auto op = Token::opBinaryFromTokenType(binary.operatorToken()->type());

    if (!op ||
        !(isComparison(*op) || *op == OpBinaryOperatorType::Identical || *op == OpBinaryOperatorType::NotIdentical)) {
        return nullptr;
    }

    const auto& left = binary.leftExpr()->analyzedType();
    const auto& right = binary.rightExpr()->analyzedType();

    if (!left || !right || !satisfies(*left, TypeConstraint::Printable) ||
        !satisfies(*right, TypeConstraint::Printable)) {
        return nullptr;
    }

    return &binary;
}

} // namespace

void Compiler::compileAssert(const CallExpr& expr)
{
    CodeWriter code(chunk(), *m_env, expr.paren()->line(), expr.span());
    const auto line = expr.paren()->line();
    const auto base = code.height();

    // The arguments by parameter (named or left out: T63).
    const auto& arguments = *expr.arguments();
    const auto& binding = expr.parameterArguments();
    const auto argument = [&](std::size_t parameter) -> const Expr* {
        if (binding.empty()) {
            return parameter < arguments.size() ? arguments[parameter].get() : nullptr;
        }

        return parameter < binding.size() && binding[parameter] != CallExpr::NO_ARGUMENT
                   ? arguments[static_cast<std::size_t>(binding[parameter])].get()
                   : nullptr;
    };
    const auto* condition = argument(0);
    const auto* message = argument(1);

    if (!condition) {
        throw InternalCompilerError("code generation", "an assert without its condition", expr.paren());
    }

    const auto find = [&](const Expr* wanted) {
        for (const auto& written : arguments) {
            if (written.get() == wanted) {
                return written;
            }
        }

        throw InternalCompilerError("code generation", "an argument of assert not found", expr.paren());
    };

    // The condition, or the operands of the comparison in two slots and the comparison of copies of them.
    const auto* comparison = shownComparison(condition);

    if (comparison) {
        emit(comparison->leftExpr());
        emit(comparison->rightExpr());
        code.local(base);
        code.local(base + 1);
        code.binary(*Token::opBinaryFromTokenType(comparison->operatorToken()->type()));
    }
    else {
        emit(find(condition));
    }

    const auto failed = code.jumpIfFalse();
    code.popTo(base);
    const auto end = code.jumpForward();

    // The message: `assertion `<condition>` failed`, `: <message>`, the values of the operands.
    code.landJumpIfFalse(failed);
    const auto text = [&](const RawString& value) {
        code.constant(Variant(value).toConstant(chunk().constantObjects()));
    };
    ikisize_t pieces = 0;
    const auto written = writtenText(m_sources, condition->span());
    text(written.empty() ? RawString("assertion failed") : "assertion `" + written + "` failed");
    ++pieces;

    if (message) {
        text(": ");
        emit(find(message));
        pieces += 2;
    }

    if (comparison) {
        // A value as `$"{value}"` writes it, a string between quotes.
        const auto value = [&](const RawString& label, ikisize_t slot, const Expr& operand) {
            const auto& type = *operand.analyzedType();
            const auto kind = type.kind();
            const bool isString = kind == VariableType::String;
            text(label + (isString ? "\"" : ""));
            code.local(slot);
            if (type.isEnum()) {
                OpEnumWriter(chunk(), line, EnumOperation::QualifiedName, enumDescriptor(m_enums.at(type.classId())))
                    .write();
            }
            else if (!isString && kind != VariableType::None && kind != VariableType::Bool &&
                     kind != VariableType::Int && kind != VariableType::Real) {
                // The scalars are converted by Concat, as in an interpolated string.
                OpFormatWriter(chunk(), line, Variant(RawString()).toConstant(chunk().constantObjects())).write();
            }
            pieces += 2;

            if (isString) {
                text("\"");
                ++pieces;
            }
        };
        value("\n  left: ", base, *comparison->leftExpr());
        value("\n  right: ", base + 1, *comparison->rightExpr());
    }

    if (pieces > 1) {
        OpConcatWriter(chunk(), line, pieces).write();
        m_env->decStack(chunk(), pieces - 1);
    }

    OpErrorWriter(chunk(), line, ErrorOperation::Assert).withSpan(expr.span()).write();
    m_env->decStack(chunk());

    // The value of the call: none.
    code.landJump(end);
    code.setHeight(base);
    code.none();
}
