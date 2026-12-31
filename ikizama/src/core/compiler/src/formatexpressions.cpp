// The formatter (sourceformatter.h): the expressions and the patterns.
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/token.h>

#include "sourceformatter.h"

#include <algorithm>
#include <memory>
#include <vector>

using namespace ikizama::core::common;

namespace ikizama::core::compiler::format {

namespace {

// The precedence of a binary operator (higher binds tighter): operands of the same level form one chain.
int precedence(TT type)
{
    switch (type) {
        case TT::OR:
            return 1;
        case TT::AND:
            return 2;
        case TT::EQUAL_EQUAL:
        case TT::BANG_EQUAL:
        case TT::EQUAL_EQUAL_EQUAL:
        case TT::BANG_EQUAL_EQUAL:
            return 3;
        case TT::LESS:
        case TT::LESS_EQUAL:
        case TT::GREATER:
        case TT::GREATER_EQUAL:
            return 4;
        case TT::QUESTION_QUESTION:
            return 5;
        case TT::PIPE:
            return 6;
        case TT::CARET:
            return 7;
        case TT::AMPERSAND:
            return 8;
        case TT::LESS_LESS:
        case TT::GREATER_GREATER:
            return 9;
        case TT::PLUS:
        case TT::MINUS:
            return 10;
        default:
            return 11;
    }
}

const Token* operatorOf(const Expr& expr)
{
    if (expr.type() == Expr::Type::BINARY) {
        return static_cast<const BinaryExpr&>(expr).operatorToken().get();
    }

    if (expr.type() == Expr::Type::LOGICAL) {
        return static_cast<const LogicalExpr&>(expr).operatorToken().get();
    }

    return nullptr;
}

} // namespace

Doc Formatter::expression(const Expr& expr, bool indented)
{
    if (peekStart() > expr.span().start) {
        fail("lost the start of an expression");
    }

    // Parentheses around a pattern or a destructuring are tokens before the node of its value.
    auto doc = expressionBody(expr, indented);

    if (m_next < m_tokens.size() && peekStart() < expr.span().end && peekType() != TT::END_OF_FILE) {
        fail("left tokens of an expression");
    }

    return doc;
}

Doc Formatter::expressionBody(const Expr& expr, bool indented)
{
    switch (expr.type()) {
        case Expr::Type::LITERAL:
            return takeAny();
        case Expr::Type::VARIABLE:
            return glue(expr.span().end, Context::Type);
        case Expr::Type::GROUPING: {
            auto open = take(TT::LEFT_PAREN);
            auto inner = expression(*static_cast<const GroupingExpr&>(expr).expr());
            return concat({open, inner, take(TT::RIGHT_PAREN)});
        }
        case Expr::Type::UNARY: {
            auto op = takeAny();
            return concat({op, expression(*static_cast<const UnaryExpr&>(expr).rightExpr())});
        }
        case Expr::Type::BINARY:
        case Expr::Type::LOGICAL:
            return operatorChain(expr, indented);
        case Expr::Type::ASSIGNMENT: {
            const auto& assignment = static_cast<const AssignmentExpr&>(expr);
            return assignmentDoc(expr, assignment.value(), nullptr);
        }
        case Expr::Type::SET: {
            const auto& set = static_cast<const SetExpr&>(expr);
            return assignmentDoc(expr, set.value(), set.object().get());
        }
        case Expr::Type::INDEX:
        case Expr::Type::INDEX_SET: {
            const auto& index = static_cast<const IndexExpr&>(expr);

            if (index.value()) {
                return assignmentDoc(expr, index.value(), nullptr);
            }

            return indexDoc(index);
        }
        case Expr::Type::CALL:
            return call(static_cast<const CallExpr&>(expr));
        case Expr::Type::GET: {
            const auto& get = static_cast<const GetExpr&>(expr);

            if (get.superKeyword()) {
                return glue(expr.span().end, Context::Type);
            }

            auto object = expression(*get.object());
            return concat({object, glue(expr.span().end, Context::Type)});
        }
        case Expr::Type::LIST: {
            const auto& elements = static_cast<const ListExpr&>(expr).elements();
            return list(TT::LEFT_SQUARE, TT::RIGHT_SQUARE, elements.size(), [&](std::size_t i) {
                return expression(*elements[i]);
            });
        }
        case Expr::Type::MAP: {
            const auto& entries = static_cast<const MapExpr&>(expr).entries();
            return list(TT::LEFT_BRACE, TT::RIGHT_BRACE, entries.size(), [&](std::size_t i) {
                auto key = expression(*entries[i].first);

                if (!entries[i].second) {
                    return key;
                }

                auto colon = take(TT::COLON);
                return concat({key, colon, text(" "), expression(*entries[i].second)});
            });
        }
        case Expr::Type::TUPLE: {
            const auto& elements = static_cast<const TupleExpr&>(expr).elements();
            return list(TT::LEFT_PAREN, TT::RIGHT_PAREN, elements.size(), [&](std::size_t i) {
                return expression(*elements[i]);
            });
        }
        case Expr::Type::DESTRUCTURE: {
            const auto& destructure = static_cast<const DestructureExpr&>(expr);
            auto target = glueUntil({TT::EQUAL}, Context::Code);
            auto equals = take(TT::EQUAL);
            return concat({target, text(" "), equals, assigned(*destructure.value())});
        }
        case Expr::Type::INTERPOLATION:
            return interpolation(static_cast<const InterpolationExpr&>(expr));
        case Expr::Type::TYPEOF: {
            auto keyword = take(TT::TYPEOF);
            return concat({keyword, condition(*static_cast<const TypeofExpr&>(expr).operand())});
        }
        case Expr::Type::PROPAGATE: {
            auto operand = expression(*static_cast<const PropagateExpr&>(expr).operand());
            return concat({operand, take(TT::QUESTION)});
        }
        case Expr::Type::OPTIONAL_CHAIN:
            return expression(*static_cast<const OptionalChainExpr&>(expr).chain(), indented);
        case Expr::Type::IS: {
            const auto& is = static_cast<const IsExpr&>(expr);
            auto operand = expression(*is.operand());
            auto keyword = take(TT::IS);
            return concat({operand, text(" "), keyword, text(" "), glue(is.typeSpan().end, Context::Type)});
        }
        case Expr::Type::FUNCTION:
            return lambda(static_cast<const FunctionExpr&>(expr));
        case Expr::Type::IF:
            return ifExpression(static_cast<const IfExpr&>(expr));
        case Expr::Type::MATCH: {
            const auto& match = static_cast<const MatchExpr&>(expr);
            return matchDoc(*match.subject(), match.arms(), true);
        }
        case Expr::Type::COMPONENT: // made by the compiler (U18)
        case Expr::Type::ERROR:
            break;
    }

    fail("met an expression it cannot write");
}

Doc Formatter::operatorChain(const Expr& expr, bool indented)
{
    const auto level = precedence(operatorOf(expr)->type());
    std::vector<const Expr*> operands;
    const Expr* left = &expr;

    while (const auto* op = operatorOf(*left)) {
        if (precedence(op->type()) != level) {
            break;
        }

        operands.push_back(left);
        left = left->type() == Expr::Type::BINARY ? static_cast<const BinaryExpr*>(left)->leftExpr().get()
                                                  : static_cast<const LogicalExpr*>(left)->leftExpr().get();
    }

    std::reverse(operands.begin(), operands.end());
    auto first = expression(*left);
    std::vector<Doc> rest;

    for (const auto* node : operands) {
        const auto& right = node->type() == Expr::Type::BINARY ? *static_cast<const BinaryExpr*>(node)->rightExpr()
                                                               : *static_cast<const LogicalExpr*>(node)->rightExpr();
        rest.push_back(text(" "));
        rest.push_back(takeAny());
        rest.push_back(line());
        rest.push_back(expression(right));
    }

    auto tail = concat(std::move(rest));
    return group(concat({first, indented ? indent(tail) : tail}));
}

Doc Formatter::assignmentDoc(const Expr& expr, const std::shared_ptr<Expr>& value, const Expr* object)
{
    const Expr* assignedValue = value.get();
    std::vector<Doc> parts;
    const auto* compound = value->type() == Expr::Type::BINARY && value->span().start == expr.span().start
                               ? static_cast<const BinaryExpr*>(value.get())
                               : nullptr;
    if (compound) {
        parts.push_back(expression(*compound->leftExpr()));
        assignedValue = compound->rightExpr().get();
    }
    else if (expr.type() == Expr::Type::INDEX_SET) {
        parts.push_back(indexDoc(static_cast<const IndexExpr&>(expr)));
    }
    else {
        if (object) {
            parts.push_back(expression(*object));
        }

        parts.push_back(glueUntil({TT::EQUAL}, Context::Type));
    }

    parts.push_back(text(" "));
    parts.push_back(takeAny());
    parts.push_back(assigned(*assignedValue));
    return concat(std::move(parts));
}

Doc Formatter::indexDoc(const IndexExpr& index)
{
    auto object = expression(*index.object());
    auto open = take(TT::LEFT_SQUARE);
    auto inner = expression(*index.index());
    return concat({object, open, inner, take(TT::RIGHT_SQUARE)});
}

Doc Formatter::call(const CallExpr& call)
{
    if (auto chain = memberChain(call)) {
        return chain;
    }

    auto callee = expression(*call.callee());
    return concat({callee, arguments(call)});
}

Doc Formatter::arguments(const CallExpr& call)
{
    const auto& arguments = *call.arguments();
    const auto& names = call.argumentNames();
    return list(TT::LEFT_PAREN, TT::RIGHT_PAREN, arguments.size(), [&](std::size_t i) {
        if (i < names.size() && names[i]) {
            auto name = take(TT::IDENTIFIER);
            auto colon = take(TT::COLON);
            return concat({name, colon, text(" "), expression(*arguments[i])});
        }

        return expression(*arguments[i]);
    });
}

Doc Formatter::memberChain(const CallExpr& outer)
{
    std::vector<const Expr*> nodes;
    const Expr* head = &outer;
    int calls = 0;

    while (true) {
        if (head->type() == Expr::Type::CALL) {
            const auto& callee = *static_cast<const CallExpr*>(head)->callee();
            calls += callee.type() == Expr::Type::GET ? 1 : 0;
            nodes.push_back(head);
            head = &callee;
        }
        else if (head->type() == Expr::Type::GET && !static_cast<const GetExpr*>(head)->superKeyword()) {
            nodes.push_back(head);
            head = static_cast<const GetExpr*>(head)->object().get();
        }
        else if (head->type() == Expr::Type::INDEX) {
            nodes.push_back(head);
            head = static_cast<const IndexExpr*>(head)->object().get();
        }
        else if (head->type() == Expr::Type::PROPAGATE) {
            nodes.push_back(head);
            head = static_cast<const PropagateExpr*>(head)->operand().get();
        }
        else if (head->type() == Expr::Type::OPTIONAL_CHAIN) {
            head = static_cast<const OptionalChainExpr*>(head)->chain().get();
        }
        else {
            break;
        }
    }

    if (calls < 3) {
        return nullptr;
    }

    std::reverse(nodes.begin(), nodes.end());
    std::vector<Doc> start{expression(*head)};
    std::vector<std::vector<Doc>> segments;

    for (const auto* node : nodes) {
        switch (node->type()) {
            case Expr::Type::GET:
                segments.emplace_back();
                segments.back().push_back(glue(node->span().end, Context::Type));
                break;
            case Expr::Type::CALL:
                (segments.empty() ? start : segments.back()).push_back(arguments(*static_cast<const CallExpr*>(node)));
                break;
            case Expr::Type::INDEX: {
                const auto& index = *static_cast<const IndexExpr*>(node);
                auto open = take(TT::LEFT_SQUARE);
                auto inner = expression(*index.index());
                (segments.empty() ? start : segments.back()).push_back(concat({open, inner, take(TT::RIGHT_SQUARE)}));
                break;
            }
            default:
                (segments.empty() ? start : segments.back()).push_back(take(TT::QUESTION));
                break;
        }
    }

    // The property accesses before the first call stay on the line of the value.
    std::size_t first = 0;

    while (first < segments.size() && segments[first].size() == 1) {
        start.push_back(segments[first][0]);
        ++first;
    }

    std::vector<Doc> rest;

    for (auto i = first; i < segments.size(); ++i) {
        rest.push_back(softLine());
        rest.push_back(concat(std::move(segments[i])));
    }

    return group(concat({concat(std::move(start)), indent(concat(std::move(rest)))}));
}

Doc Formatter::interpolation(const InterpolationExpr& expr)
{
    std::vector<Doc> parts{take(TT::INTERPOLATION_START)};

    for (const auto& placeholder : expr.placeholders()) {
        // `{ {"a": 1}["a"] }`: a brace next to the one of the placeholder would be an escaped brace, `{{`.
        const bool brace = at(TT::LEFT_BRACE);
        auto value = flat(expression(*placeholder.value));
        parts.push_back(brace ? concat({text(" "), value}) : value);

        if (m_lastType == TT::RIGHT_BRACE && !at(TT::FORMAT_SPEC)) {
            parts.push_back(text(" "));
        }

        parts.push_back(takeIf(TT::FORMAT_SPEC));

        if (at(TT::INTERPOLATION_MIDDLE) || at(TT::INTERPOLATION_END)) {
            parts.push_back(takeAny());
        }
        else {
            fail("expected the rest of an interpolated string");
        }
    }

    return concat(std::move(parts));
}

Doc Formatter::lambda(const FunctionExpr& expr)
{
    const auto& declaration = *expr.declaration();
    std::vector<Doc> parts;

    if (!expr.isShort()) {
        parts.push_back(take(TT::FUN));
        parts.push_back(text(" "));
    }

    parts.push_back(parameters(declaration));

    if (at(TT::COLON)) {
        parts.push_back(typeAnnotation());
    }

    if (expr.isShort()) {
        parts.push_back(text(" "));
        parts.push_back(take(TT::EQUAL_GREATER));
        parts.push_back(assigned(*expr.expression()));
    }
    else {
        parts.push_back(text(" "));
        parts.push_back(block(*declaration.body()));
    }

    return concat(std::move(parts));
}

Doc Formatter::ifExpression(const IfExpr& expr)
{
    std::vector<Doc> parts;
    const auto* chain = &expr;

    while (true) {
        for (std::size_t i = 0; i < chain->branches().size(); ++i) {
            const auto& branch = chain->branches()[i];

            if (i > 0) {
                parts.push_back(line());
            }

            parts.push_back(i == 0 ? take(TT::IF) : take(TT::ELIF));
            parts.push_back(text(" "));
            parts.push_back(condition(*branch.condition));
            parts.push_back(branchValue(*branch.value));
        }

        parts.push_back(line());
        parts.push_back(take(TT::ELSE));

        if (chain->elseValue()->type() != Expr::Type::IF) {
            break;
        }

        parts.push_back(text(" "));
        chain = static_cast<const IfExpr*>(chain->elseValue().get());
    }

    parts.push_back(branchValue(*chain->elseValue()));
    return group(concat(std::move(parts)));
}

Doc Formatter::branchValue(const Expr& value)
{
    return group(indent(concat({line(), expression(value)})));
}

Doc Formatter::matchDoc(const Expr& subject, const std::vector<MatchArm>& arms, bool isExpression)
{
    auto keyword = take(TT::MATCH);
    auto value = condition(subject);

    if (!isExpression || arms.empty()) {
        auto items = [&]() {
            std::vector<Doc> parts;

            for (std::size_t i = 0; i < arms.size(); ++i) {
                if (i > 0) {
                    parts.push_back(hardLine(blankBeforeNext()));
                }

                parts.push_back(arm(arms[i]));
            }

            return concat(std::move(parts));
        };
        return concat({keyword, text(" "), value, text(" "), braced(items, arms.empty())});
    }

    auto open = take(TT::LEFT_BRACE);
    std::vector<Doc> items{line()};

    for (std::size_t i = 0; i < arms.size(); ++i) {
        if (i > 0) {
            const auto blank = blankBeforeNext();
            items.push_back(blank ? hardLine(true) : line());
        }

        items.push_back(arm(arms[i]));
    }

    const bool trailingComma = m_lastType == TT::COMMA;
    items.push_back(leadingComments(m_next, true));
    auto close = take(TT::RIGHT_BRACE);
    return bracketed(
        concat({keyword, text(" "), value, text(" "), open, indent(concat(std::move(items))), line(), close}),
        trailingComma);
}

Doc Formatter::arm(const MatchArm& arm)
{
    std::vector<Doc> parts{pattern(arm.pattern)};

    if (arm.guard) {
        parts.push_back(text(" "));
        parts.push_back(take(TT::IF));
        parts.push_back(text(" "));
        parts.push_back(expression(*arm.guard));
    }

    parts.push_back(text(" "));
    parts.push_back(take(TT::EQUAL_GREATER));

    if (arm.value) {
        parts.push_back(assigned(*arm.value));
    }
    else if (arm.body && arm.body->type() == Stmt::Type::Block) {
        parts.push_back(text(" "));
        parts.push_back(block(*arm.body));
    }
    else if (arm.body && arm.body->type() == Stmt::Type::Expression) {
        parts.push_back(assigned(*static_cast<const ExpressionStmt&>(*arm.body).expr()));
        parts.push_back(takeIf(TT::SEMICOLON));
    }
    else {
        fail("met an arm without a value");
    }

    parts.push_back(takeIf(TT::COMMA));
    return concat(std::move(parts));
}

int32_t Formatter::patternStart(const MatchPattern& pattern)
{
    switch (pattern.kind) {
        case MatchPattern::Kind::Alternatives:
            return pattern.elements.front().span.start;
        case MatchPattern::Kind::Literal:
            return pattern.literal->span().start;
        case MatchPattern::Kind::Type:
            return pattern.typeSpan.start;
        case MatchPattern::Kind::Variant:
            return pattern.typeSpan.length() > 0 ? pattern.typeSpan.start : pattern.token->span().start;
        default:
            return pattern.token->span().start;
    }
}

Doc Formatter::pattern(const MatchPattern& pattern)
{
    std::vector<Doc> parts;
    int parentheses = 0;

    while (at(TT::LEFT_PAREN) && peekStart() < patternStart(pattern)) {
        parts.push_back(takeAny());
        ++parentheses;
    }

    switch (pattern.kind) {
        case MatchPattern::Kind::Alternatives:
            for (std::size_t i = 0; i < pattern.elements.size(); ++i) {
                if (i > 0) {
                    parts.push_back(text(" "));
                    parts.push_back(take(TT::PIPE));
                    parts.push_back(text(" "));
                }

                parts.push_back(this->pattern(pattern.elements[i]));
            }

            break;
        case MatchPattern::Kind::Tuple:
            parts.push_back(list(TT::LEFT_PAREN, TT::RIGHT_PAREN, pattern.elements.size(), [&](std::size_t i) {
                return this->pattern(pattern.elements[i]);
            }));
            break;
        case MatchPattern::Kind::Binding: {
            parts.push_back(take(TT::IDENTIFIER));
            auto colon = take(TT::COLON);
            parts.push_back(concat({text(" "), colon, text(" "), glue(pattern.typeSpan.end, Context::Type)}));
            break;
        }
        case MatchPattern::Kind::Variant:
            parts.push_back(glueUntil({TT::LEFT_PAREN, TT::LEFT_BRACE}, Context::Type));

            if (pattern.named) {
                parts.push_back(text(" "));
                parts.push_back(variantFields(pattern));
            }
            else {
                parts.push_back(list(TT::LEFT_PAREN, TT::RIGHT_PAREN, pattern.elements.size(), [&](std::size_t i) {
                    return this->pattern(pattern.elements[i]);
                }));
            }

            break;
        default: {
            // A name, a type, a literal, `_`: up to the end of the pattern, without the parentheses around it.
            auto end = pattern.span.end;

            if (parentheses > 0) {
                end = pattern.kind == MatchPattern::Kind::Literal ? pattern.literal->span().end
                      : pattern.kind == MatchPattern::Kind::Type  ? pattern.typeSpan.end
                                                                  : pattern.token->span().end;
            }

            parts.push_back(glue(end, Context::Type));
            break;
        }
    }

    for (int i = 0; i < parentheses; ++i) {
        parts.push_back(take(TT::RIGHT_PAREN));
    }

    return concat(std::move(parts));
}

Doc Formatter::variantFields(const MatchPattern& pattern)
{
    std::vector<Doc> parts{take(TT::LEFT_BRACE)};

    if (pattern.fieldNames.empty()) {
        parts.push_back(take(TT::RIGHT_BRACE));
        return concat(std::move(parts));
    }

    parts.push_back(text(" "));

    for (std::size_t i = 0; i < pattern.fieldNames.size(); ++i) {
        parts.push_back(take(TT::IDENTIFIER));

        if (at(TT::COLON)) {
            parts.push_back(takeAny());
            parts.push_back(text(" "));
            parts.push_back(this->pattern(pattern.elements[i]));
        }

        if (at(TT::COMMA)) {
            parts.push_back(takeAny());
            parts.push_back(text(" "));
        }
    }

    parts.push_back(text(" "));
    parts.push_back(take(TT::RIGHT_BRACE));
    return concat(std::move(parts));
}

} // namespace ikizama::core::compiler::format
