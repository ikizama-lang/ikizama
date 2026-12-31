#include "classsupport.h"

#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/exprutils.h>

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using exprutils::defaultValue;
using semantic::nameOf;
using semantic::quoted;

namespace ikizama::core::compiler {

std::shared_ptr<Token> nameToken(const RawString& name, const Span& span, ikisize_t line, ikisize_t column)
{
    return std::make_shared<Token>(Token::TokenType::IDENTIFIER, line, column, span.start, Variant(name), span);
}

const Token* firstThis(const Stmt* stmt)
{
    if (!stmt) {
        return nullptr;
    }

    const auto inList = [](const auto& statements) -> const Token* {
        if (statements) {
            for (const auto& s : *statements) {
                if (const auto* token = firstThis(s.get())) {
                    return token;
                }
            }
        }

        return nullptr;
    };

    switch (stmt->type()) {
        case Stmt::Type::Expression:
            return firstThis(static_cast<const ExpressionStmt*>(stmt)->expr().get());
        case Stmt::Type::VarDeclaration:
            return firstThis(static_cast<const VarDeclarationStmt*>(stmt)->expr().get());
        case Stmt::Type::Return:
            return firstThis(static_cast<const ReturnStmt*>(stmt)->value().get());
        case Stmt::Type::Panic:
            return firstThis(static_cast<const PanicStmt*>(stmt)->value().get());
        case Stmt::Type::Yield:
            return firstThis(static_cast<const YieldStmt*>(stmt)->value().get());
        case Stmt::Type::Try: {
            const auto* tryStmt = static_cast<const TryStmt*>(stmt);

            for (const Stmt* part : {tryStmt->body().get(), tryStmt->catchBody().get(), tryStmt->finallyBody().get()}) {
                if (const auto* token = firstThis(part)) {
                    return token;
                }
            }

            return nullptr;
        }
        case Stmt::Type::Block:
            return inList(static_cast<const BlockStmt*>(stmt)->statements());
        case Stmt::Type::FunDeclaration:
            return firstThis(static_cast<const FunDeclarationStmt*>(stmt)->body().get());
        case Stmt::Type::If: {
            const auto* ifStmt = static_cast<const IfStmt*>(stmt);

            for (const auto& [condition, body] : *ifStmt->ifBranches()) {
                if (const auto* token = firstThis(condition.get())) {
                    return token;
                }

                if (const auto* token = firstThis(body.get())) {
                    return token;
                }
            }

            return firstThis(ifStmt->elseBranch().get());
        }
        case Stmt::Type::While: {
            const auto* loop = static_cast<const WhileStmt*>(stmt);

            if (const auto* token = firstThis(loop->condition().get())) {
                return token;
            }

            if (const auto* token = firstThis(loop->body().get())) {
                return token;
            }

            return firstThis(loop->elseBranch().get());
        }
        case Stmt::Type::Match: {
            // T32a.
            const auto* match = static_cast<const MatchStmt*>(stmt);

            if (const auto* token = firstThis(match->subject().get())) {
                return token;
            }

            for (const auto& arm : match->arms()) {
                if (const auto* token = firstThis(arm.guard.get())) {
                    return token;
                }

                if (const auto* token = firstThis(arm.body.get())) {
                    return token;
                }
            }

            return nullptr;
        }
        case Stmt::Type::For: {
            const auto* loop = static_cast<const ForStmt*>(stmt);

            if (const auto* token = firstThis(loop->iterable().get())) {
                return token;
            }

            for (const Stmt* part : {loop->initializer().get(), loop->body().get(), loop->elseBranch().get()}) {
                if (const auto* token = firstThis(part)) {
                    return token;
                }
            }

            if (const auto* token = firstThis(loop->condition().get())) {
                return token;
            }

            return firstThis(loop->increment().get());
        }
        default:
            return nullptr;
    }
}

const Token* firstThis(const Expr* expr)
{
    if (!expr) {
        return nullptr;
    }

    if (isChainNode(*expr)) {
        // Long chains of operators with a loop (T16b).
        const auto spine = leftSpine(*expr);

        if (const auto* token = firstThis(chainLeft(*spine.front()).get())) {
            return token;
        }

        for (const auto* node : spine) {
            if (const auto* token = firstThis(chainRight(*node).get())) {
                return token;
            }
        }

        return nullptr;
    }

    if (const auto* variable = dynamic_cast<const VariableExpr*>(expr)) {
        return nameOf(variable->name()) == "this" ? variable->name().get() : nullptr;
    }

    if (const auto* assignment = dynamic_cast<const AssignmentExpr*>(expr)) {
        return firstThis(assignment->value().get());
    }

    if (const auto* unary = dynamic_cast<const UnaryExpr*>(expr)) {
        return firstThis(unary->rightExpr().get());
    }

    if (const auto* grouping = dynamic_cast<const GroupingExpr*>(expr)) {
        return firstThis(grouping->expr().get());
    }

    if (const auto* get = dynamic_cast<const GetExpr*>(expr)) {
        return firstThis(get->object().get());
    }

    if (const auto* set = dynamic_cast<const SetExpr*>(expr)) {
        if (const auto* token = firstThis(set->object().get())) {
            return token;
        }

        return firstThis(set->value().get());
    }

    if (const auto* tuple = dynamic_cast<const TupleExpr*>(expr)) {
        // T62.
        for (const auto& element : tuple->elements()) {
            if (const auto* token = firstThis(element.get())) {
                return token;
            }
        }

        return nullptr;
    }

    if (const auto* destructure = dynamic_cast<const DestructureExpr*>(expr)) {
        return firstThis(destructure->value().get());
    }

    if (const auto* list = dynamic_cast<const ListExpr*>(expr)) {
        for (const auto& element : list->elements()) {
            if (const auto* token = firstThis(element.get())) {
                return token;
            }
        }

        return nullptr;
    }

    if (const auto* is = dynamic_cast<const IsExpr*>(expr)) {
        return firstThis(is->operand().get());
    }

    if (const auto* typeOf = dynamic_cast<const TypeofExpr*>(expr)) {
        return firstThis(typeOf->operand().get());
    }

    if (const auto* propagate = dynamic_cast<const PropagateExpr*>(expr)) {
        return firstThis(propagate->operand().get());
    }

    if (const auto* chain = dynamic_cast<const OptionalChainExpr*>(expr)) {
        return firstThis(chain->chain().get());
    }

    if (const auto* interpolation = dynamic_cast<const InterpolationExpr*>(expr)) {
        for (const auto& placeholder : interpolation->placeholders()) {
            if (const auto* token = firstThis(placeholder.value.get())) {
                return token;
            }
        }

        return nullptr;
    }

    if (const auto* map = dynamic_cast<const MapExpr*>(expr)) {
        for (const auto& [key, value] : map->entries()) {
            if (const auto* token = firstThis(key.get())) {
                return token;
            }

            if (const auto* token = value ? firstThis(value.get()) : nullptr) {
                return token;
            }
        }

        return nullptr;
    }

    if (const auto* index = dynamic_cast<const IndexExpr*>(expr)) {
        for (const Expr* part : {index->object().get(), index->index().get(), index->value().get()}) {
            if (const auto* token = firstThis(part)) {
                return token;
            }
        }

        return nullptr;
    }

    if (const auto* call = dynamic_cast<const CallExpr*>(expr)) {
        if (const auto* token = firstThis(call->callee().get())) {
            return token;
        }

        if (call->arguments()) {
            for (const auto& argument : *call->arguments()) {
                if (const auto* token = firstThis(argument.get())) {
                    return token;
                }
            }
        }
    }

    // T56: an anonymous function that uses `this` captures it, like a nested function.
    if (const auto* function = dynamic_cast<const FunctionExpr*>(expr)) {
        return function->isShort() ? firstThis(function->expression().get())
                                   : firstThis(function->declaration()->body().get());
    }

    if (const auto* ifExpr = dynamic_cast<const IfExpr*>(expr)) {
        for (const auto& branch : ifExpr->branches()) {
            for (const Expr* part : {branch.condition.get(), branch.value.get()}) {
                if (const auto* token = firstThis(part)) {
                    return token;
                }
            }
        }

        return firstThis(ifExpr->elseValue().get());
    }

    if (const auto* match = dynamic_cast<const MatchExpr*>(expr)) {
        // T32a.
        if (const auto* token = firstThis(match->subject().get())) {
            return token;
        }

        for (const auto& arm : match->arms()) {
            for (const Expr* part : {arm.guard.get(), arm.value.get()}) {
                if (const auto* token = firstThis(part)) {
                    return token;
                }
            }
        }

        return nullptr;
    }

    if (dynamic_cast<const ComponentExpr*>(expr)) {
        // U18.
        for (const auto* part : exprutils::children(*expr)) {
            if (const auto* token = firstThis(part)) {
                return token;
            }
        }
    }

    return nullptr;
}

RawString assignedField(const Stmt& stmt)
{
    if (stmt.type() != Stmt::Type::Expression) {
        return {};
    }

    const auto* set = dynamic_cast<const SetExpr*>(static_cast<const ExpressionStmt&>(stmt).expr().get());

    if (!set) {
        return {};
    }

    const auto* object = dynamic_cast<const VariableExpr*>(set->object().get());

    if (!object || nameOf(object->name()) != "this") {
        return {};
    }

    // The value may be the instance itself (`this.next = this;`: no field is read), not use it otherwise.
    const auto* value = dynamic_cast<const VariableExpr*>(set->value().get());

    if (!(value && nameOf(value->name()) == "this") && firstThis(set->value().get())) {
        return {};
    }

    return nameOf(set->name());
}

std::vector<Type> methodParameters(const FunDeclarationStmt& method)
{
    std::vector<Type> types;

    if (method.parameters()) {
        for (std::size_t i = 1; i < method.parameters()->size(); ++i) {
            types.push_back((*method.parameters())[i].second);
        }
    }

    return types;
}

Type methodType(const FunDeclarationStmt& method)
{
    // T35: a generic method.
    return method.typeParameterTypes().empty()
               ? Type::function(methodParameters(method), method.returnType())
               : Type::genericFunction(method.typeParameterTypes(), methodParameters(method), method.returnType());
}

} // namespace ikizama::core::compiler
