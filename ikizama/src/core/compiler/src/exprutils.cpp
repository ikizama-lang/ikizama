#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/exprutils.h>
#include <ikizama/core/compiler/stmt.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

std::optional<::ikizama::core::common::Type> exprutils::expressionType(
    const Expr& expr,
    const std::shared_ptr<const Environment>& env,
    const std::shared_ptr<FunctionContext>& currentContext)
{
    // The type computed by the ExpressionAnalyzer; empty when the expression has an error.
    DiagnosticBag diagnostics;

    try {
        const auto type = ExpressionAnalyzer(env, currentContext, diagnostics).analyze(expr);
        return diagnostics.hasErrors() ? std::nullopt : type;
    } catch (const InternalCompilerError&) {
        return std::nullopt;
    }
}

std::shared_ptr<Expr> exprutils::defaultValue(const Type& type, const Token& at)
{
    Variant value;
    Token::TokenType tokenType = Token::TokenType::NONE;

    switch (type.kind()) {
        case VariableType::None:
            break;
        case VariableType::Bool:
            value = Variant(static_cast<ikibool_t>(false));
            tokenType = Token::TokenType::FALSE;
            break;
        case VariableType::Int:
            value = Variant(static_cast<ikiint64_t>(0));
            tokenType = Token::TokenType::NUMBER;
            break;
        case VariableType::Real:
            value = Variant(static_cast<ikireal64_t>(0.0));
            tokenType = Token::TokenType::NUMBER;
            break;
        case VariableType::String:
            value = Variant(RawString());
            tokenType = Token::TokenType::STRING;
            break;
        case VariableType::Bytes:
            // T65: empty bytes, like an empty string.
            value = Variant(RawString());
            tokenType = Token::TokenType::BYTES;
            break;
        case VariableType::Function:
        case VariableType::Class:
        case VariableType::Enum:          // T31: no value is the default one
        case VariableType::Error:         // T42: nor an error
        case VariableType::TypeParameter: // T33: nor a value of a type parameter
        case VariableType::Tuple:         // T62: nor a tuple
        case VariableType::Sum:           // T64: nor the value of an enum with data
        case VariableType::Generator:     // T43: nor a generator
            return nullptr;
        case VariableType::Union: {
            // T32: none when it is a member.
            const auto members = type.members();

            if (std::none_of(
                    members.begin(), members.end(), [](const Type& t) { return t.kind() == VariableType::None; })) {
                return nullptr;
            }

            break;
        }
        case VariableType::List:
        // T35: an empty deque or heap is an empty list where one is expected.
        case VariableType::Deque:
        case VariableType::Heap: {
            // T35a: a new empty container for each instance.
            auto list = std::make_shared<ListExpr>(std::make_shared<Token>(at), std::vector<std::shared_ptr<Expr>>{});
            list->setSpan(at.span());
            return list;
        }
        // T35: an empty set is `{}` where one is expected.
        case VariableType::Set:
        case VariableType::Map: {
            auto map = std::make_shared<MapExpr>(std::make_shared<Token>(at), std::vector<MapExpr::Entry>{});
            map->setSpan(at.span());
            return map;
        }
    }

    auto literal = std::make_shared<LiteralExpr>(
        std::make_shared<Token>(tokenType, at.line(), at.column(), at.span().start, value, at.span()));
    literal->setSpan(at.span());
    return literal;
}

std::vector<const Expr*> exprutils::children(const Expr& expr)
{
    std::vector<const Expr*> result;
    const auto add = [&result](const std::shared_ptr<Expr>& child) {
        if (child) {
            result.push_back(child.get());
        }
    };

    if (isChainNode(expr)) {
        add(chainLeft(expr));
        add(chainRight(expr));
    }
    else if (const auto* unary = dynamic_cast<const UnaryExpr*>(&expr)) {
        add(unary->rightExpr());
    }
    else if (const auto* grouping = dynamic_cast<const GroupingExpr*>(&expr)) {
        add(grouping->expr());
    }
    else if (const auto* assignment = dynamic_cast<const AssignmentExpr*>(&expr)) {
        add(assignment->value());
    }
    else if (const auto* call = dynamic_cast<const CallExpr*>(&expr)) {
        add(call->callee());

        if (call->arguments()) {
            for (const auto& argument : *call->arguments()) {
                add(argument);
            }
        }
    }
    else if (const auto* get = dynamic_cast<const GetExpr*>(&expr)) {
        add(get->object());
    }
    else if (const auto* set = dynamic_cast<const SetExpr*>(&expr)) {
        add(set->object());
        add(set->value());
    }
    else if (const auto* list = dynamic_cast<const ListExpr*>(&expr)) {
        for (const auto& element : list->elements()) {
            add(element);
        }
    }
    else if (const auto* tuple = dynamic_cast<const TupleExpr*>(&expr)) {
        // T62.
        for (const auto& element : tuple->elements()) {
            add(element);
        }
    }
    else if (const auto* destructure = dynamic_cast<const DestructureExpr*>(&expr)) {
        add(destructure->value());
    }
    else if (const auto* map = dynamic_cast<const MapExpr*>(&expr)) {
        for (const auto& [key, value] : map->entries()) {
            add(key);

            // T35: none in a set.
            if (value) {
                add(value);
            }
        }
    }
    else if (const auto* index = dynamic_cast<const IndexExpr*>(&expr)) {
        add(index->object());
        add(index->index());
        add(index->value());
    }
    else if (const auto* interpolation = dynamic_cast<const InterpolationExpr*>(&expr)) {
        for (const auto& placeholder : interpolation->placeholders()) {
            add(placeholder.value);
        }
    }
    else if (const auto* typeOf = dynamic_cast<const TypeofExpr*>(&expr)) {
        add(typeOf->operand());
    }
    else if (const auto* is = dynamic_cast<const IsExpr*>(&expr)) {
        add(is->operand());
    }
    else if (const auto* propagate = dynamic_cast<const PropagateExpr*>(&expr)) {
        add(propagate->operand());
    }
    else if (const auto* chain = dynamic_cast<const OptionalChainExpr*>(&expr)) {
        add(chain->chain());
    }
    else if (const auto* ifExpr = dynamic_cast<const IfExpr*>(&expr)) {
        for (const auto& branch : ifExpr->branches()) {
            add(branch.condition);
            add(branch.value);
        }

        add(ifExpr->elseValue());
    }
    else if (const auto* match = dynamic_cast<const MatchExpr*>(&expr)) {
        // T32a.
        add(match->subject());

        for (const auto& arm : match->arms()) {
            add(arm.guard);
            add(arm.value);
        }
    }
    else if (const auto* component = dynamic_cast<const ComponentExpr*>(&expr)) {
        // U18.
        add(component->target());
        add(component->group);
        add(component->value);

        for (const auto& value : component->values) {
            add(value);
        }

        for (const auto& function : component->functions) {
            add(function);
        }
    }

    return result;
}

void exprutils::forEachFunction(const Expr& expr, const std::function<void(const FunctionExpr&)>& visit)
{
    std::vector<const Expr*> pending{&expr};

    while (!pending.empty()) {
        const auto* next = pending.back();
        pending.pop_back();

        if (const auto* function = dynamic_cast<const FunctionExpr*>(next)) {
            visit(*function);
            continue;
        }

        const auto below = children(*next);
        pending.insert(pending.end(), below.rbegin(), below.rend());
    }
}

std::vector<const Expr*> exprutils::statementExpressions(const Stmt& stmt)
{
    std::vector<const Expr*> result;
    const auto add = [&result](const std::shared_ptr<Expr>& expr) {
        if (expr) {
            result.push_back(expr.get());
        }
    };

    switch (stmt.type()) {
        case Stmt::Type::Expression:
            add(static_cast<const ExpressionStmt&>(stmt).expr());
            break;
        case Stmt::Type::VarDeclaration:
            add(static_cast<const VarDeclarationStmt&>(stmt).expr());
            break;
        case Stmt::Type::Return:
            add(static_cast<const ReturnStmt&>(stmt).value());
            break;
        case Stmt::Type::Panic:
            add(static_cast<const PanicStmt&>(stmt).value());
            break;
        case Stmt::Type::Yield:
            add(static_cast<const YieldStmt&>(stmt).value());
            break;
        case Stmt::Type::If: {
            const auto& ifStmt = static_cast<const IfStmt&>(stmt);

            if (ifStmt.ifBranches()) {
                for (const auto& branch : *ifStmt.ifBranches()) {
                    add(branch.first);
                }
            }

            break;
        }
        case Stmt::Type::While:
            add(static_cast<const WhileStmt&>(stmt).condition());
            break;
        case Stmt::Type::Match: {
            // T32a: the bodies of the arms are statements.
            const auto& match = static_cast<const MatchStmt&>(stmt);
            add(match.subject());

            for (const auto& arm : match.arms()) {
                add(arm.guard);
            }

            break;
        }
        case Stmt::Type::For: {
            const auto& loop = static_cast<const ForStmt&>(stmt);
            add(loop.condition());
            add(loop.increment());
            add(loop.iterable());
            break;
        }
        case Stmt::Type::Class:
            for (const auto& field : static_cast<const ClassStmt&>(stmt).fields()) {
                add(field.initializer);
            }

            break;
        case Stmt::Type::FunDeclaration:
            // T63: the default values (the body is a statement of its own).
            for (const auto& value : static_cast<const FunDeclarationStmt&>(stmt).defaults()) {
                add(value);
            }

            break;
        case Stmt::Type::Component: {
            // U18: the functions are statements of their own.
            const auto& component = static_cast<const ComponentStmt&>(stmt);

            for (const auto& property : component.properties) {
                add(property.value);
            }

            for (const auto& field : component.fields) {
                add(field.initializer);
            }

            if (component.root) {
                forEachObjectExpression(component.root->members, add);
            }

            break;
        }
        default:
            break;
    }

    return result;
}

void exprutils::forEachFunction(const Stmt& stmt, const std::function<void(const FunctionExpr&)>& visit)
{
    for (const auto* expr : statementExpressions(stmt)) {
        forEachFunction(*expr, visit);
    }
}

void exprutils::forEachPatternName(const MatchPattern& pattern,
                                   const std::function<void(const std::shared_ptr<Token>& name, bool given)>& visit)
{
    switch (pattern.kind) {
        case MatchPattern::Kind::Name:
            if (pattern.token) {
                visit(pattern.token, pattern.token->lexeme().toString().find("::") == std::string::npos);
            }

            break;
        case MatchPattern::Kind::Binding:
            if (pattern.token) {
                visit(pattern.token, true);
            }

            break;
        case MatchPattern::Kind::Variant:
            if (pattern.token) {
                visit(pattern.token, false);
            }

            break;
        default:
            break;
    }

    for (const auto& element : pattern.elements) {
        forEachPatternName(element, visit);
    }
}
