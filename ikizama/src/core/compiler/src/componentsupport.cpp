#include "componentsupport.h"

#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/exprutils.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;

namespace ikizama::core::compiler {

std::shared_ptr<Token> hiddenToken(const RawString& name, const Token& at)
{
    const Span span{at.span().start, at.span().start, at.span().fileId};
    return std::make_shared<Token>(
        Token::TokenType::IDENTIFIER, at.line(), at.column(), span.start, Variant(name), span);
}

std::shared_ptr<Expr> variable(const RawString& name, const Token& at)
{
    auto token = hiddenToken(name, at);
    const auto span = token->span();
    return placed(std::make_shared<VariableExpr>(std::move(token)), span);
}

std::optional<std::vector<ComponentExpr::Dependency>> ExpressionAnalyzer::Dependencies::find(const Expr& value)
{
    walk(value, false);

    for (const auto& key : m_conditional) {
        // Read by a branch only: the binding would depend on it also when it does not read it (a loop that is not
        // one, a property of an object that is not ready).
        m_dynamic = m_dynamic || !m_found.contains(key);
    }

    return m_dynamic ? std::nullopt : std::optional(std::move(m_dependencies));
}

const std::vector<std::shared_ptr<Token>>& ExpressionAnalyzer::Dependencies::notFollowed() const
{
    return m_notFollowed;
}

std::optional<std::string> ExpressionAnalyzer::Dependencies::stable(const Expr& expr)
{
    const Expr* object = &expr;

    while (true) {
        if (object->replacement()) {
            object = object->replacement().get();
        }
        else if (const auto* grouping = dynamic_cast<const GroupingExpr*>(object)) {
            object = grouping->expr().get();
        }
        else {
            break;
        }
    }

    if (const auto* name = dynamic_cast<const VariableExpr*>(object)) {
        return nameOf(name->name());
    }

    if (const auto* get = dynamic_cast<const GetExpr*>(object)) {
        const auto text = stable(*get->object());
        const bool constant = get->member().kind == MemberAccess::Kind::NativeProperty && !get->member().throughField &&
                              get->member().property && get->member().property->tracking == PropertyTracking::Constant;
        if (text && (get->member().constantField || constant)) {
            return *text + "." + nameOf(get->name());
        }
    }

    return std::nullopt;
}

void ExpressionAnalyzer::Dependencies::name(const VariableExpr& variable)
{
    if (nameOf(variable.name()) == "this") {
        return;
    }

    const auto resolution = resolve(variable.name(), m_analyzer.m_env, m_analyzer.m_context, false);

    if (resolution.kind != Resolution::Kind::NotFound && resolution.symbol->kind == Symbol::Kind::Variable) {
        m_notFollowed.push_back(variable.name());
    }
}

void ExpressionAnalyzer::Dependencies::read(const GetExpr& get, bool conditional)
{
    const auto& member = get.member();

    if (member.kind == MemberAccess::Kind::NativeProperty) {
        const auto object = stable(*get.object());
        const auto tracking = member.throughField ? PropertyTracking::Followed
                              : member.property   ? member.property->tracking
                                                  : PropertyTracking::Dynamic;
        if (!object || tracking == PropertyTracking::Dynamic) {
            m_dynamic = true;
            return;
        }

        walk(*get.object(), conditional);

        if (tracking == PropertyTracking::Constant) {
            return;
        }

        const auto key = *object + "." + nameOf(get.name());

        if (conditional) {
            m_conditional.insert(key);
            return;
        }

        if (m_found.insert(key).second) {
            m_dependencies.push_back(ComponentExpr::Dependency{
                get.object(), member.throughField ? std::optional(member.field) : std::nullopt, nameOf(get.name())});
        }

        return;
    }

    if (member.kind == MemberAccess::Kind::Field && !member.constantField) {
        m_notFollowed.push_back(get.name());
    }

    if (member.kind == MemberAccess::Kind::Field || member.kind == MemberAccess::Kind::TupleElement ||
        member.kind == MemberAccess::Kind::VariantField || member.kind == MemberAccess::Kind::ErrorField) {
        walk(*get.object(), conditional);
        return;
    }

    m_dynamic = true;
}

void ExpressionAnalyzer::Dependencies::call(const CallExpr& call, bool conditional)
{
    bool known = false;

    if (const auto* callee = dynamic_cast<const VariableExpr*>(call.callee().get()); callee && !callee->replacement()) {
        known = callee->isErrorConstructor() || callee->isRange() || !callee->variantOf().empty() ||
                !callee->enumFunctionOf().empty() || (callee->native() && callee->native()->pure);
        if (!callee->constructedClass().empty()) {
            const auto* host = m_analyzer.m_classes->at(callee->constructedClass()).host;
            known = host && host->constructorFunction() && host->constructorFunction()->pure;
        }
    }
    else if (const auto* get = dynamic_cast<const GetExpr*>(call.callee().get())) {
        const auto kind = get->member().kind;
        known = kind == MemberAccess::Kind::Container || kind == MemberAccess::Kind::Enum ||
                kind == MemberAccess::Kind::VariantMethod ||
                (kind == MemberAccess::Kind::NativeMethod && get->member().native && get->member().native->pure);
        if (known) {
            walk(*get->object(), conditional);
        }
    }

    if (!known) {
        m_dynamic = true;
        return;
    }

    for (const auto& argument : call.arguments() ? *call.arguments() : CallExpr::ArgumentsType{}) {
        // A function given to the call runs in it.
        if (argument->type() == Expr::Type::FUNCTION) {
            m_dynamic = true;
            return;
        }

        walk(*argument, conditional);
    }
}

bool ExpressionAnalyzer::Dependencies::runsMethods(const Expr& expr)
{
    const auto& type = expr.analyzedType();

    if (!type) {
        return true;
    }

    const auto members = type->members();
    return std::any_of(members.begin(), members.end(), [](const Type& member) {
        return member.isClass() || member.isContainer() || member.isTuple() || member.isSum() ||
               member.isTypeParameter();
    });
}

void ExpressionAnalyzer::Dependencies::walk(const Expr& expr, bool conditional)
{
    if (m_dynamic || expr.constantValue()) {
        return;
    }

    if (expr.replacement()) {
        walk(*expr.replacement(), conditional);
        return;
    }

    switch (expr.type()) {
        case Expr::Type::LITERAL:
        case Expr::Type::FUNCTION:
            return;
        case Expr::Type::VARIABLE:
            name(static_cast<const VariableExpr&>(expr));
            return;
        case Expr::Type::GET:
            read(static_cast<const GetExpr&>(expr), conditional);
            return;
        case Expr::Type::CALL:
            call(static_cast<const CallExpr&>(expr), conditional);
            return;
        case Expr::Type::BINARY:
        case Expr::Type::LOGICAL: {
            const auto spine = leftSpine(expr);
            walk(*chainLeft(*spine.front()), conditional);

            for (const auto* node : spine) {
                const bool logical = node->type() == Expr::Type::LOGICAL;
                const auto* binary = logical ? nullptr : static_cast<const BinaryExpr*>(node);

                if (binary && (binary->operatorMethod() || runsMethods(*binary->leftExpr()) ||
                               runsMethods(*binary->rightExpr()))) {
                    const auto op = binary->operatorToken()->type();

                    if (binary->operatorMethod() ||
                        (op != Token::TokenType::EQUAL_EQUAL_EQUAL && op != Token::TokenType::BANG_EQUAL_EQUAL &&
                         op != Token::TokenType::PLUS)) {
                        m_dynamic = true;
                        return;
                    }
                }

                walk(*chainRight(*node), conditional || logical);
            }

            return;
        }
        case Expr::Type::UNARY:
            if (static_cast<const UnaryExpr&>(expr).operatorMethod()) {
                m_dynamic = true;
                return;
            }

            break;
        case Expr::Type::INTERPOLATION:
            for (const auto* placeholder : exprutils::children(expr)) {
                if (runsMethods(*placeholder)) {
                    m_dynamic = true;
                    return;
                }
            }

            break;
        case Expr::Type::IF: {
            const auto& branches = static_cast<const IfExpr&>(expr);

            for (std::size_t i = 0; i < branches.branches().size(); ++i) {
                walk(*branches.branches()[i].condition, conditional || i > 0);
                walk(*branches.branches()[i].value, true);
            }

            walk(*branches.elseValue(), true);
            return;
        }
        case Expr::Type::GROUPING:
        case Expr::Type::LIST:
        case Expr::Type::TUPLE:
        case Expr::Type::INDEX:
        case Expr::Type::IS:
        case Expr::Type::TYPEOF:
            break;
        default:
            m_dynamic = true;
            return;
    }

    for (const auto* child : exprutils::children(expr)) {
        walk(*child, conditional);
    }
}

} // namespace ikizama::core::compiler
