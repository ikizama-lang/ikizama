#include <ikizama/core/compiler/semanticrecorder.h>

#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/environment.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

SemanticRecorder::ScopeDraft& SemanticRecorder::draft(const std::shared_ptr<Environment>& env)
{
    if (const auto it = m_scopeIndex.find(env.get()); it != m_scopeIndex.end()) {
        return m_scopes[it->second];
    }

    m_scopeIndex[env.get()] = m_scopes.size();
    m_scopes.push_back(ScopeDraft{env, std::nullopt, {}, {}});
    return m_scopes.back();
}

void SemanticRecorder::scope(const std::shared_ptr<Environment>& env, ScopeKind kind, std::optional<Span> range)
{
    auto& scope = draft(env);
    scope.kind = kind;

    if (range && std::find(scope.ranges.begin(), scope.ranges.end(), *range) == scope.ranges.end()) {
        scope.ranges.push_back(*range);
    }
}

void SemanticRecorder::defined(const std::shared_ptr<Environment>& scope, const Symbol& symbol)
{
    draft(scope);
    const auto index = m_scopeIndex.at(scope.get());
    m_scopes[index].symbols.push_back(&symbol);
    m_symbols.emplace_back(&symbol, index);
}

void SemanticRecorder::name(const Token& name,
                            const Symbol* declaration,
                            Role role,
                            const std::function<const Symbol*(const std::string&)>& prefix)
{
    if (!declaration || name.isMissing()) {
        return;
    }

    const auto text = name.lexeme().toString();
    const auto& span = name.span();

    if (text.find("::") == std::string::npos || span.length() != static_cast<int32_t>(text.size())) {
        m_uses.push_back(Use{span, declaration, nullptr, role});
        return;
    }

    // `a::b::c` written without spaces: `a` and `a::b` are namespaces.
    std::size_t start = 0;

    for (auto separator = text.find("::"); separator != std::string::npos; separator = text.find("::", start)) {
        if (const auto* owner = prefix ? prefix(text.substr(0, separator)) : nullptr) {
            m_uses.push_back(Use{Span{span.start + static_cast<int32_t>(start),
                                      span.start + static_cast<int32_t>(separator),
                                      span.fileId},
                                 owner,
                                 nullptr,
                                 Role::Read});
        }

        start = separator + 2;
    }

    m_uses.push_back(
        Use{Span{span.start + static_cast<int32_t>(start), span.end, span.fileId}, declaration, nullptr, role});
}

void SemanticRecorder::label(const std::shared_ptr<Token>& label)
{
    if (label) {
        m_labels.push_back(label);
    }
}

void SemanticRecorder::labelUse(const Token& use, const std::shared_ptr<Token>& label)
{
    if (label) {
        m_uses.push_back(Use{use.span(), nullptr, label.get(), Role::Read});
    }
}

void SemanticRecorder::expression(const Expr& expr)
{
    // U23: nor the object that holds an element of a view, a name of the compiler.
    if (const auto* name = dynamic_cast<const VariableExpr*>(&expr); name && name->isHolder()) {
        return;
    }

    // U19: not the steps that the compiler makes of the tree of a component.
    if (expr.analyzedType() && expr.span().length() > 0 && expr.type() != Expr::Type::COMPONENT) {
        const auto* literal = dynamic_cast<const LiteralExpr*>(&expr);
        const bool written = literal && !literal->literal()->written().empty() &&
                             literal->literal()->lexeme().variableType() == VariableType::Int;
        m_expressions.push_back(SemanticModel::ExpressionType{
            expr.span(), *expr.analyzedType(), written ? literal->literal()->lexeme().toString() : std::string()});
    }
}

void SemanticRecorder::expressionAgain(const Expr& expr)
{
    if (!expr.analyzedType() || expr.span().length() == 0) {
        return;
    }

    for (auto it = m_expressions.rbegin(); it != m_expressions.rend(); ++it) {
        if (it->span == expr.span()) {
            it->type = *expr.analyzedType();
            return;
        }
    }

    expression(expr);
}

void SemanticRecorder::memberAccess(
    const Expr& object, const Token& name, const Type& objectType, const Symbol* member, Role role)
{
    // T67: the `this` that the compiler writes for the initial value of a field is nowhere in the source.
    const auto start = object.span().end > 0 ? object.span().end : name.span().start;
    const Span site{start, std::max(start, name.span().end), name.span().fileId};
    m_memberAccesses.push_back(SemanticModel::MemberAccess{site, objectType, name.lexeme().toString(), name.span()});

    if (member && !name.isMissing()) {
        m_uses.push_back(Use{name.span(), member, nullptr, role});
    }
}

void SemanticRecorder::call(const CallExpr& expr, std::vector<Signature> signatures, std::size_t active)
{
    SemanticModel::Call call;
    call.span = expr.span();
    call.calleeEnd = expr.callee()->span().end;
    call.closed = expr.paren() && expr.paren()->type() == Token::TokenType::RIGHT_PAREN;
    call.activeSignature = active;
    std::vector<const Token*> declarations;
    std::vector<std::string> nativeDocumentation;
    std::vector<std::vector<std::optional<Span>>> defaults;

    for (auto& signature : signatures) {
        call.signatures.push_back(std::move(signature.signature));
        declarations.push_back(signature.declaration);
        nativeDocumentation.push_back(std::move(signature.nativeDocumentation));
        defaults.push_back(std::move(signature.defaultSpans));
    }

    m_calls.push_back(std::move(call));
    m_callDeclarations.push_back(std::move(declarations));
    m_callNativeDocumentation.push_back(std::move(nativeDocumentation));
    m_callDefaults.push_back(std::move(defaults));
}
