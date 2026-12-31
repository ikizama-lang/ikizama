#include <ikizama/core/compiler/expressionanalyzer.h>
#include "analysissupport.h"

#include <ikizama/core/common/regex.h>
#include <ikizama/core/compiler/diagnostics.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/common/constantoperation.h>

#include <algorithm>
#include <cassert>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

using semantic::nameOf;
using semantic::quoted;

} // namespace

ExpressionAnalyzer::ExpressionAnalyzer(const std::shared_ptr<const Environment>& env,
                                       const std::shared_ptr<FunctionContext>& context,
                                       DiagnosticBag& diagnostics,
                                       const ClassTable* classes,
                                       SemanticRecorder* recorder)
    : m_env(env)
    , m_context(context)
    , m_diagnostics(diagnostics)
    , m_classes(classes)
    , m_recorder(recorder)
{
}

const std::optional<Type>& ExpressionAnalyzer::analyze(const Expr& expr)
{
    return analyze(expr, std::nullopt);
}

const std::optional<Type>& ExpressionAnalyzer::analyze(const Expr& expr, const std::optional<Type>& expected)
{
    m_expected = expected;
    ++m_visitedNodes;
    expr.setEntryTags({});
    std::ignore = expr.accept(*this);
    assert(expr.isAnalyzed());

    if (m_recorder) {
        m_recorder->expression(expr);
    }

    return expr.analyzedType();
}

void ExpressionAnalyzer::record(const Token& name, const Resolution& resolution, SemanticRecorder::Role role)
{
    if (resolution.kind == Resolution::Kind::NotFound) {
        return;
    }

    // T34b: a deprecated name, and the deprecated enum or class before `::` (`Color::Red`).
    if (m_deprecations && !m_deprecations->empty() && resolution.declaration) {
        m_deprecations->use(name, resolution.declaration->declToken.get(), m_diagnostics);
        const auto text = name.lexeme().toString();

        for (auto separator = text.find("::"); separator != std::string::npos;
             separator = text.find("::", separator + 2)) {
            const auto token = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                       name.line(),
                                                       name.column(),
                                                       name.span().start,
                                                       Variant(RawString(text.substr(0, separator))),
                                                       name.span());
            if (const auto* prefix = resolve(token, m_env, m_context, false).declaration; prefix) {
                m_deprecations->use(name, prefix->declToken.get(), m_diagnostics);
            }
        }
    }

    if (!m_recorder) {
        return;
    }

    // The namespaces of a qualified name are found like the name (`a::b` from the same scope).
    m_recorder->name(name, resolution.declaration, role, [this, &name](const std::string& prefix) -> const Symbol* {
        const auto token = std::make_shared<Token>(
            Token::TokenType::IDENTIFIER, name.line(), name.column(), name.span().start, Variant(prefix), name.span());
        return resolve(token, m_env, m_context, false).declaration;
    });
}

void ExpressionAnalyzer::recordMember(const Expr& object,
                                      const Token& name,
                                      const Type& objectType,
                                      const ClassInfo* klass,
                                      SemanticRecorder::Role role,
                                      const Symbol* known)
{
    // T34b: a deprecated field or method (also inherited).
    if (m_deprecations && !m_deprecations->empty() && klass) {
        const auto text = name.lexeme().toString();
        const Token* declaration = nullptr;

        for (const auto& field : klass->fields) {
            if (field.name == text) {
                declaration = field.token.get();
            }
        }

        for (std::size_t i = 0; !declaration && i <= klass->ancestors->size(); ++i) {
            const ClassInfo* owner = klass;

            if (i > 0) {
                const auto base =
                    m_classes ? m_classes->find((*klass->ancestors)[i - 1]) : ClassTable::const_iterator();
                if (!m_classes || base == m_classes->end()) {
                    continue;
                }

                owner = &base->second;
            }

            if (const auto method = owner->methods.find(text); method != owner->methods.end() && method->second) {
                declaration = method->second->name().get();
            }
        }

        m_deprecations->use(name, declaration, m_diagnostics);
    }

    if (!m_recorder) {
        return;
    }

    const auto text = name.lexeme().toString();
    const Symbol* member = known ? known : klass && klass->scope ? klass->scope->findMember(text, false) : nullptr;

    // T34: a member inherited from a base class.
    for (std::size_t i = 0; klass && m_classes && !member && i < klass->ancestors->size(); ++i) {
        if (const auto base = m_classes->find((*klass->ancestors)[i]); base != m_classes->end() && base->second.scope) {
            member = base->second.scope->findMember(text, false);
        }
    }

    m_recorder->memberAccess(object, name, objectType, member, role);
}

void ExpressionAnalyzer::converted(const Expr& value, const Type& to) const
{
    if (const auto& from = value.analyzedType()) {
        value.setEntryTags(entryTags(*from, to));
    }
}

void ExpressionAnalyzer::resolveResource(const Expr& value) const
{
    if (m_sources == nullptr || m_sources->empty()) {
        return;
    }

    // The literals of the branches of an `if` and of a grouping, and the value folded from them.
    if (value.type() == Expr::Type::IF) {
        const auto& choice = static_cast<const IfExpr&>(value);

        for (const auto& branch : choice.branches()) {
            if (branch.value) {
                resolveResource(*branch.value);
            }
        }

        if (choice.elseValue()) {
            resolveResource(*choice.elseValue());
        }
    }
    else if (value.type() == Expr::Type::GROUPING) {
        if (const auto& inner = static_cast<const GroupingExpr&>(value).expr()) {
            resolveResource(*inner);
        }
    }
    else if (value.type() != Expr::Type::LITERAL) {
        return;
    }

    const auto& constant = value.constantValue();
    const auto file = value.span().fileId;

    if (!constant || !value.analyzedType() || value.analyzedType()->kind() != VariableType::String || file <= 0 ||
        static_cast<std::size_t>(file) >= m_sources->size()) {
        return;
    }

    const auto text = constant->toString();
    const auto path = resourcePath(text, (*m_sources)[static_cast<std::size_t>(file)].name());

    if (path != text) {
        value.setAnalysis(*value.analyzedType(), Variant(RawString(path)));
    }
}

void ExpressionAnalyzer::checkRegex(const Expr& value)
{
    const auto& constant = value.constantValue();

    if (!constant || !value.analyzedType() || value.analyzedType()->kind() != VariableType::String) {
        return;
    }

    const auto pattern = icu::UnicodeString::fromUTF8(constant->toString());
    const auto compiled = Regex::compile(pattern);
    const auto* problem = std::get_if<RegexProblem>(&compiled);

    if (problem == nullptr) {
        return;
    }

    auto diagnostic = Diagnostic::error("E0352", "invalid regular expression");
    auto span = value.span();
    const auto file = static_cast<std::size_t>(span.fileId);
    bool exact = false;

    // The place in the pattern, when the literal is written as its value (a raw string, no escape sequences).
    if (value.type() == Expr::Type::LITERAL && m_sources != nullptr && span.fileId >= 0 && file < m_sources->size()) {
        const auto written = (*m_sources)[file].text(span);
        const auto quote = written.indexOf(u'"');

        if (quote >= 0 && written.length() == quote + pattern.length() + 2 &&
            written.compare(quote + 1, pattern.length(), pattern) == 0) {
            // At the end of the pattern, its closing quote.
            const auto length =
                problem->offset < pattern.length() ? pattern.moveIndex32(problem->offset, 1) - problem->offset : 1;
            span.start += quote + 1 + problem->offset;
            span.end = span.start + length;
            exact = true;
        }
    }

    diagnostic.primary = Label::at(span, problem->message);

    if (!exact) {
        diagnostic.notes.push_back("the pattern is " + quoted(constant->toString()) + ", the error is at its index " +
                                   std::to_string(pattern.countChar32(0, problem->offset)));
    }

    diagnostic.help.push_back(
        "for a pattern that comes from outside the program, `regex::Regex::parse` returns an `error`");
    report(std::move(diagnostic));
}

void ExpressionAnalyzer::markRead(const Resolution& resolution) const
{
    // A function used only inside its own body (recursion) is not used (T17).
    const auto& symbol = *resolution.declaration;

    if (symbol.kind == Symbol::Kind::Function) {
        for (auto context = m_context; context; context = context->enclosing) {
            if (context->declaration && context->declaration == symbol.function) {
                symbol.usedRecursively = true;
                return;
            }
        }
    }

    symbol.used = true;
}

void ExpressionAnalyzer::report(Diagnostic diagnostic)
{
    m_diagnostics.add(std::move(diagnostic));
}

std::optional<Variant> ExpressionAnalyzer::fold(const Expr& expr, const RawString& error, const Constant& result)
{
    // A constant operation that fails (division by zero, integer overflow) is a compile error positioned on the
    // whole expression, with the same message as at run time. The node keeps its type, without a value.
    if (!error.empty()) {
        const char* code = constantoperation::errorCode(error);
        auto diagnostic = Diagnostic::error(code, error);
        diagnostic.primary = Label::at(expr.span(), "this constant expression always fails");
        diagnostic.notes.push_back("an expression of constants is evaluated by the compiler");
        report(std::move(diagnostic));
        return std::nullopt;
    }

    return Variant::fromConstant(result);
}

Type ikizama::core::compiler::withArgumentsOf(const Type& type, const Type& subject)
{
    const auto layout = type.layout();

    if (!type.isSum() || !layout || layout->typeParameters.empty() || type.typeArguments() != layout->typeParameters) {
        return type;
    }

    for (const auto& member : subject.members()) {
        if (member.isSum() && member.classId() == type.classId()) {
            return type.withTypeArguments(member.typeArguments());
        }
    }

    return type;
}

std::optional<Type> ikizama::core::compiler::commonType(const std::vector<Type>& types,
                                                        const std::optional<Type>& expected)
{
    const auto all = [&](const Type& candidate) {
        return std::all_of(
            types.begin(), types.end(), [&candidate](const Type& type) { return isAssignable(candidate, type); });
    };

    if (expected && all(*expected)) {
        return *expected;
    }

    for (const auto& type : types) {
        if (all(type)) {
            return type;
        }
    }

    return std::nullopt;
}

const Token* ikizama::core::compiler::intLiteral(const Expr& expr)
{
    if (expr.type() == Expr::Type::GROUPING) {
        const auto& inner = static_cast<const GroupingExpr&>(expr).expr();
        return inner ? intLiteral(*inner) : nullptr;
    }

    if (expr.type() == Expr::Type::UNARY) {
        const auto& unary = static_cast<const UnaryExpr&>(expr);
        return unary.operatorToken()->type() == Token::TokenType::MINUS ? intLiteral(*unary.rightExpr()) : nullptr;
    }

    if (expr.type() != Expr::Type::LITERAL) {
        return nullptr;
    }

    const auto& token = static_cast<const LiteralExpr&>(expr).literal();
    return token->lexeme().variableType() == VariableType::Int ? token.get() : nullptr;
}

bool ikizama::core::compiler::takesIntLiteralAsReal(const Type& expected)
{
    bool real = false;

    for (const auto& member : expected.members()) {
        if (member.kind() == VariableType::Int) {
            return false;
        }

        real = real || member.kind() == VariableType::Real;
    }

    return real;
}

std::optional<ikireal64_t> ikizama::core::compiler::exactReal(ikiint64_t value)
{
    const auto real = static_cast<ikireal64_t>(value);

    // 2^63, the nearest real of the largest ints, is not an int.
    if (real >= 9223372036854775808.0 || static_cast<ikiint64_t>(real) != value) {
        return std::nullopt;
    }

    return real;
}

void ExpressionAnalyzer::expectLiteral(const Expr& argument, const Type& type)
{
    if (!intLiteral(argument) || !takesIntLiteralAsReal(type)) {
        return;
    }

    // Analyzed again, its records replaced.
    auto* recorder = std::exchange(m_recorder, nullptr);
    std::ignore = analyze(argument, type);
    m_recorder = recorder;

    for (const auto* node = &argument; m_recorder && node;) {
        m_recorder->expressionAgain(*node);
        node = node->type() == Expr::Type::GROUPING ? static_cast<const GroupingExpr&>(*node).expr().get()
               : node->type() == Expr::Type::UNARY  ? static_cast<const UnaryExpr&>(*node).rightExpr().get()
                                                    : nullptr;
    }
}

Variant ExpressionAnalyzer::visit(const GroupingExpr& expr)
{
    // T91: the parentheses change nothing of what is expected of the value: `([])`, `(if (c) none else 1)`, `(100)`.
    const auto expected = m_expected;
    const auto& type = analyze(*expr.expr(), expected);

    if (type) {
        expr.setAnalysis(*type, expr.expr()->constantValue());
    }
    else {
        expr.setErrorType();
    }

    return {};
}

Variant ExpressionAnalyzer::visit(const LiteralExpr& expr)
{
    const auto& value = expr.literal()->lexeme();

    if (expr.literal()->type() == Token::TokenType::BYTES) {
        // T65: not folded (a Variant has no bytes): the compiler writes its constant.
        expr.setAnalysis(Type(VariableType::Bytes), std::nullopt);
        return {};
    }

    // T90: an int literal where a real is expected is a real.
    if (value.variableType() == VariableType::Int && m_expected && takesIntLiteralAsReal(*m_expected)) {
        const auto integer = value.toIkiInt64();
        const auto real = exactReal(integer);

        if (!real) {
            const auto rounded = ikireal64_to_chars(static_cast<ikireal64_t>(integer));
            auto diagnostic = Diagnostic::error(
                "E0351", "the int literal " + quoted(literalAsWritten(*expr.literal())) + " has no exact `real` value");
            diagnostic.primary = Label::at(expr.span(), "a `real` is expected here: it would be " + quoted(rounded));
            diagnostic.notes.push_back("a `real` holds every int only up to 2^53 (9007199254740992)");
            diagnostic.help.push_back("if the nearest `real` is meant, write a real literal: " +
                                      quoted(literalAsReal(*expr.literal())));
            report(std::move(diagnostic));
            expr.setErrorType();
            return {};
        }

        expr.setAnalysis(Type(VariableType::Real), Variant(*real));
        return {};
    }

    expr.setAnalysis(Type(value.variableType()), value);
    return {};
}

Variant ExpressionAnalyzer::visit(const ErrorExpr& expr)
{
    // T50: a missing expression, already reported by the parser.
    expr.setErrorType();
    return {};
}

Variant ExpressionAnalyzer::visit(const FunctionExpr& expr)
{
    // T56: compiled by the compiler (the body is statements), which gives the type.
    auto expected = m_expected;

    // U23: where `((int) -> string)?` is expected, the function of the union.
    if (expected && expected->isUnion()) {
        const auto members = expected->members();
        const auto isFunction = [](const Type& member) {
            return member.isFunction();
        };

        if (std::count_if(members.begin(), members.end(), isFunction) == 1) {
            expected = *std::find_if(members.begin(), members.end(), isFunction);
        }
    }

    const auto* unknown = std::exchange(m_unknownTypeParameters, nullptr);
    static const std::set<RawString> noParameters;
    std::optional<Type> type;

    if (m_functionCompiler) {
        type = m_functionCompiler(expr, expected, unknown ? *unknown : noParameters);
    }
    else if (expr.isAnalyzed()) {
        // An analysis that only looks at an expression already analyzed (exprutils).
        type = expr.analyzedType();
    }

    if (type) {
        expr.setAnalysis(*type, std::nullopt);
    }
    else {
        expr.setErrorType();
    }

    return {};
}

Variant ExpressionAnalyzer::visit(const IfExpr& expr)
{
    // T56: the conditions in order, each where the ones before are false; a value where its condition is true.
    const auto expected = m_expected;
    NarrowingFrame whenFalse;
    bool failed = false;
    // The branch chosen by constant conditions (the `else` is the last one), when the conditions are constants.
    std::optional<std::size_t> chosen;
    bool constant = true;
    std::vector<const Expr*> values;
    const auto analyzeValue = [&](const Expr& value, NarrowingFrame frame) {
        if (m_narrowings) {
            m_narrowings->push_back(std::move(frame));
        }

        if (!analyze(value, expected)) {
            failed = true;
        }

        if (m_narrowings) {
            m_narrowings->pop_back();
        }

        values.push_back(&value);
    };

    for (std::size_t i = 0; i < expr.branches().size(); ++i) {
        const auto& branch = expr.branches()[i];

        if (m_narrowings) {
            m_narrowings->push_back(whenFalse);
        }

        const auto& conditionType = analyze(*branch.condition);
        Facts facts;

        if (m_narrowings) {
            facts = conditionFacts(*branch.condition);
            m_narrowings->pop_back();
        }

        if (!conditionType) {
            failed = true;
        }
        else if (conditionType->kind() != VariableType::Bool) {
            auto diagnostic =
                Diagnostic::error("E0301", "the condition must be of type `bool`, found " + quoted(*conditionType));
            diagnostic.primary =
                Label::at(branch.condition->span(), "expected `bool`, found " + quoted(*conditionType));
            semantic::addTruthinessHelp(diagnostic, *conditionType);
            report(std::move(diagnostic));
            failed = true;
        }

        if (constant && !chosen) {
            if (const auto& value = branch.condition->constantValue();
                value && conditionType && conditionType->kind() == VariableType::Bool) {
                if (value->toIkiBool()) {
                    chosen = i;
                }
            }
            else {
                constant = false;
            }
        }

        auto whenTrue = whenFalse;

        for (const auto& [declaration, type] : facts.whenTrue) {
            whenTrue[declaration] = type;
        }

        analyzeValue(*branch.value, std::move(whenTrue));

        for (const auto& [declaration, type] : facts.whenFalse) {
            whenFalse[declaration] = type;
        }
    }

    analyzeValue(*expr.elseValue(), std::move(whenFalse));

    if (constant && !chosen) {
        chosen = expr.branches().size();
    }

    if (failed) {
        expr.setErrorType();
        return {};
    }

    // The type: the expected one when every value is of it, else the type of a value that contains the others.
    std::vector<Type> types;

    for (const auto* value : values) {
        types.push_back(*value->analyzedType());
    }

    const auto type = commonType(types, expected);

    if (!type) {
        const auto& first = *values.front()->analyzedType();
        const Expr* other = values.front();

        for (const auto* value : values) {
            if (!isAssignable(first, *value->analyzedType())) {
                other = value;
                break;
            }
        }

        const auto& second = *other->analyzedType();
        auto diagnostic = Diagnostic::error(
            "E0328", "the values of the `if` have different types: " + quoted(first) + " and " + quoted(second));
        diagnostic.primary = semantic::labelOn(*other, nullptr, "this is of type " + quoted(second));
        diagnostic.secondary.push_back(semantic::labelOn(*values.front(), nullptr, "this is of type " + quoted(first)));
        diagnostic.notes.push_back(
            "the type of an `if` is the type of its values, or the one that contains the others");
        diagnostic.help.push_back("if both are meant, declare the type: `const x : " +
                                  Type::unionOf({first, second}).toString() + " = if (...) ...;`");
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    std::optional<Variant> value;

    if (chosen && foldsAs(*values[*chosen]->analyzedType(), *type)) {
        value = values[*chosen]->constantValue();
    }

    // T32b.
    for (const auto* branch : values) {
        converted(*branch, *type);
    }

    expr.setAnalysis(*type, value);
    return {};
}
