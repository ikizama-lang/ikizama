#include <ikizama/core/compiler/narrowing.h>
#include <ikizama/core/compiler/exprutils.h>

#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

// Walks statements and expressions; the functions met are given to onFunction, not walked.
class Walker
{
public:
    std::set<RawString> assigned;
    std::set<RawString> declared;
    std::vector<const FunDeclarationStmt*> functions;
    // T56: the anonymous functions met (not walked either).
    std::vector<const FunctionExpr*> anonymous;

    void statement(const Stmt* stmt)
    {
        if (!stmt) {
            return;
        }

        switch (stmt->type()) {
            case Stmt::Type::Expression:
                expression(static_cast<const ExpressionStmt&>(*stmt).expr().get());
                break;
            case Stmt::Type::VarDeclaration: {
                const auto& var = static_cast<const VarDeclarationStmt&>(*stmt);

                for (const auto& name : var.names()) {
                    declared.insert(semantic::nameOf(name));
                }

                expression(var.expr().get());
                break;
            }
            case Stmt::Type::FunDeclaration: {
                const auto& function = static_cast<const FunDeclarationStmt&>(*stmt);
                declared.insert(semantic::nameOf(function.name()));
                functions.push_back(&function);
                break;
            }
            case Stmt::Type::Block:
                statements(static_cast<const BlockStmt&>(*stmt).statements());
                break;
            case Stmt::Type::If: {
                const auto& ifStmt = static_cast<const IfStmt&>(*stmt);

                for (const auto& [condition, body] : *ifStmt.ifBranches()) {
                    expression(condition.get());
                    statement(body.get());
                }

                statement(ifStmt.elseBranch().get());
                break;
            }
            case Stmt::Type::While: {
                const auto& loop = static_cast<const WhileStmt&>(*stmt);
                expression(loop.condition().get());
                statement(loop.body().get());
                statement(loop.elseBranch().get());
                break;
            }
            case Stmt::Type::For: {
                const auto& loop = static_cast<const ForStmt&>(*stmt);

                if (loop.isForIn()) {
                    for (const auto& variable : loop.variableNames()) {
                        declared.insert(semantic::nameOf(variable));
                    }

                    expression(loop.iterable().get());
                }

                statement(loop.initializer().get());
                expression(loop.condition().get());
                expression(loop.increment().get());
                statement(loop.body().get());
                statement(loop.elseBranch().get());
                break;
            }
            case Stmt::Type::Return:
                expression(static_cast<const ReturnStmt&>(*stmt).value().get());
                break;
            case Stmt::Type::Panic:
                expression(static_cast<const PanicStmt&>(*stmt).value().get());
                break;
            case Stmt::Type::Yield:
                expression(static_cast<const YieldStmt&>(*stmt).value().get());
                break;
            case Stmt::Type::Match: {
                // T32a.
                const auto& match = static_cast<const MatchStmt&>(*stmt);
                expression(match.subject().get());

                for (const auto& arm : match.arms()) {
                    declarePatternNames(arm.pattern);
                    expression(arm.guard.get());
                    statement(arm.body.get());
                }

                break;
            }
            case Stmt::Type::Try: {
                const auto& tryStmt = static_cast<const TryStmt&>(*stmt);
                statement(tryStmt.body().get());

                if (tryStmt.catchName()) {
                    declared.insert(semantic::nameOf(tryStmt.catchName()));
                }

                statement(tryStmt.catchBody().get());
                statement(tryStmt.finallyBody().get());
                break;
            }
            case Stmt::Type::Namespace: {
                const auto& space = static_cast<const NamespaceStmt&>(*stmt);
                statements(space.members());
                break;
            }
            case Stmt::Type::Class:
                for (const auto& method : static_cast<const ClassStmt&>(*stmt).methods()) {
                    functions.push_back(method.get());
                }

                break;
            default:
                break;
        }
    }

    template <typename List>
    void statements(const List& list)
    {
        if (list) {
            for (const auto& s : *list) {
                statement(s.get());
            }
        }
    }

    void expression(const Expr* expr)
    {
        if (!expr) {
            return;
        }

        if (isChainNode(*expr)) {
            // Along the left spine (T16b): long chains do not recurse.
            const auto spine = leftSpine(*expr);
            expression(chainLeft(*spine.front()).get());

            for (const auto* node : spine) {
                expression(chainRight(*node).get());
            }

            return;
        }

        if (const auto* assignment = dynamic_cast<const AssignmentExpr*>(expr)) {
            assigned.insert(semantic::nameOf(assignment->name()));
            expression(assignment->value().get());
        }
        else if (const auto* destructure = dynamic_cast<const DestructureExpr*>(expr)) {
            // T62.
            for (const auto& name : destructure->target().names()) {
                assigned.insert(semantic::nameOf(name));
            }

            expression(destructure->value().get());
        }
        else if (const auto* tuple = dynamic_cast<const TupleExpr*>(expr)) {
            for (const auto& element : tuple->elements()) {
                expression(element.get());
            }
        }
        else if (const auto* grouping = dynamic_cast<const GroupingExpr*>(expr)) {
            expression(grouping->expr().get());
        }
        else if (const auto* unary = dynamic_cast<const UnaryExpr*>(expr)) {
            expression(unary->rightExpr().get());
        }
        else if (const auto* call = dynamic_cast<const CallExpr*>(expr)) {
            expression(call->callee().get());

            if (call->arguments()) {
                for (const auto& argument : *call->arguments()) {
                    expression(argument.get());
                }
            }
        }
        else if (const auto* get = dynamic_cast<const GetExpr*>(expr)) {
            expression(get->object().get());
        }
        else if (const auto* set = dynamic_cast<const SetExpr*>(expr)) {
            expression(set->object().get());
            expression(set->value().get());
        }
        else if (const auto* list = dynamic_cast<const ListExpr*>(expr)) {
            for (const auto& element : list->elements()) {
                expression(element.get());
            }
        }
        else if (const auto* map = dynamic_cast<const MapExpr*>(expr)) {
            for (const auto& [key, value] : map->entries()) {
                expression(key.get());

                // T35: none in a set.
                if (value) {
                    expression(value.get());
                }
            }
        }
        else if (const auto* index = dynamic_cast<const IndexExpr*>(expr)) {
            expression(index->object().get());
            expression(index->index().get());
            expression(index->value().get());
        }
        else if (const auto* interpolation = dynamic_cast<const InterpolationExpr*>(expr)) {
            for (const auto& placeholder : interpolation->placeholders()) {
                expression(placeholder.value.get());
            }
        }
        else if (const auto* typeOf = dynamic_cast<const TypeofExpr*>(expr)) {
            expression(typeOf->operand().get());
        }
        else if (const auto* is = dynamic_cast<const IsExpr*>(expr)) {
            expression(is->operand().get());
        }
        else if (const auto* propagate = dynamic_cast<const PropagateExpr*>(expr)) {
            expression(propagate->operand().get());
        }
        else if (const auto* chain = dynamic_cast<const OptionalChainExpr*>(expr)) {
            expression(chain->chain().get());
        }
        else if (const auto* function = dynamic_cast<const FunctionExpr*>(expr)) {
            anonymous.push_back(function);
        }
        else if (const auto* ifExpr = dynamic_cast<const IfExpr*>(expr)) {
            for (const auto& branch : ifExpr->branches()) {
                expression(branch.condition.get());
                expression(branch.value.get());
            }

            expression(ifExpr->elseValue().get());
        }
        else if (const auto* match = dynamic_cast<const MatchExpr*>(expr)) {
            // T32a.
            expression(match->subject().get());

            for (const auto& arm : match->arms()) {
                declarePatternNames(arm.pattern);
                expression(arm.guard.get());
                expression(arm.value.get());
            }
        }
        else if (expr->type() == Expr::Type::COMPONENT) {
            // U18.
            for (const auto* part : exprutils::children(*expr)) {
                expression(part);
            }
        }
    }

    void declarePatternNames(const MatchPattern& pattern)
    {
        exprutils::forEachPatternName(pattern, [this](const std::shared_ptr<Token>& name, bool given) {
            if (given) {
                declared.insert(semantic::nameOf(name));
            }
        });
    }
};

} // namespace

std::set<RawString> ikizama::core::compiler::assignedNames(const Stmt& stmt)
{
    Walker walker;
    walker.statement(&stmt);
    return walker.assigned;
}

std::set<RawString> ikizama::core::compiler::assignedNames(const Expr& expr)
{
    Walker walker;
    walker.expression(&expr);
    return walker.assigned;
}

std::set<RawString> ikizama::core::compiler::unstableNames(const std::vector<std::shared_ptr<Stmt>>& statements)
{
    std::set<RawString> result;
    Walker top;

    for (const auto& stmt : statements) {
        top.statement(stmt.get());
    }

    auto pending = top.functions;
    auto pendingAnonymous = top.anonymous;
    std::set<const FunDeclarationStmt*> seen;

    while (!pending.empty() || !pendingAnonymous.empty()) {
        Walker walker;
        const FunDeclarationStmt* function = nullptr;
        const FunctionExpr* anonymous = nullptr;

        if (!pending.empty()) {
            function = pending.back();
            pending.pop_back();
        }
        else {
            // T56: an anonymous function, like a nested one.
            anonymous = pendingAnonymous.back();
            pendingAnonymous.pop_back();
            function = anonymous->declaration().get();
        }

        if (!function || !seen.insert(function).second) {
            continue;
        }

        if (function->parameters()) {
            for (const auto& [name, type] : *function->parameters()) {
                walker.declared.insert(semantic::nameOf(name));
            }
        }

        // T63.
        for (const auto& value : function->defaults()) {
            walker.expression(value.get());
        }

        if (anonymous && anonymous->isShort()) {
            walker.expression(anonymous->expression().get());
        }
        else {
            walker.statement(function->body().get());
        }

        for (const auto& name : walker.assigned) {
            if (!walker.declared.contains(name)) {
                result.insert(name);
            }
        }

        pending.insert(pending.end(), walker.functions.begin(), walker.functions.end());
        pendingAnonymous.insert(pendingAnonymous.end(), walker.anonymous.begin(), walker.anonymous.end());
    }

    return result;
}
