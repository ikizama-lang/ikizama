// ExpressionAnalyzer: the tests of the types and the narrowing (T32), `x?` and `x?.m` (T42, T57), `typeof`.
#include <ikizama/core/compiler/expressionanalyzer.h>

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

const Type* ExpressionAnalyzer::narrowed(const Symbol* declaration) const
{
    if (!m_narrowings || !declaration) {
        return nullptr;
    }

    for (auto frame = m_narrowings->rbegin(); frame != m_narrowings->rend(); ++frame) {
        if (const auto it = frame->find(declaration); it != frame->end()) {
            return &it->second;
        }
    }

    return nullptr;
}

std::pair<const Symbol*, std::optional<Type>> ExpressionAnalyzer::narrowable(const Expr& expr)
{
    const auto* variable = dynamic_cast<const VariableExpr*>(&expr);

    if (!variable || !m_narrowings || variable->object() || componentMember(variable->name())) {
        return {nullptr, std::nullopt};
    }

    const auto name = nameOf(variable->name());
    const std::set<RawString>* unstable = m_unstableNames;

    if (m_moduleUnstableNames != nullptr) {
        for (const Environment* scope = m_env.get(); scope != nullptr; scope = scope->enclosing().get()) {
            if (const auto found = m_moduleUnstableNames->find(scope); found != m_moduleUnstableNames->end()) {
                unstable = &found->second;
                break;
            }
        }
    }

    if (name.find("::") != std::string::npos || (unstable && unstable->contains(name))) {
        return {nullptr, std::nullopt};
    }

    // Only a slot of the current function: a captured variable can change in a call.
    const auto resolution = resolve(variable->name(), m_env, m_context, false);

    if (resolution.kind != Resolution::Kind::Local || !resolution.symbol || !resolution.symbol->type) {
        return {nullptr, std::nullopt};
    }

    const auto kind = resolution.symbol->kind;

    if (kind != Symbol::Kind::Variable && kind != Symbol::Kind::Parameter && kind != Symbol::Kind::Constant) {
        return {nullptr, std::nullopt};
    }

    const auto* current = narrowed(resolution.declaration);
    const auto type = current ? *current : *resolution.symbol->type;

    // T34: also a class (narrowed to a subclass); T64: an enum with data (narrowed to a variant).
    if (!type.isUnion() && !type.isClass() && !type.isSum()) {
        return {nullptr, std::nullopt};
    }

    return {resolution.declaration, type};
}

ExpressionAnalyzer::Facts ExpressionAnalyzer::nodeFacts(const Expr& expr)
{
    Facts facts;

    if (const auto* grouping = dynamic_cast<const GroupingExpr*>(&expr)) {
        return conditionFacts(*grouping->expr());
    }

    if (const auto* unary = dynamic_cast<const UnaryExpr*>(&expr)) {
        if (unary->operatorToken()->type() == Token::TokenType::BANG) {
            auto inner = conditionFacts(*unary->rightExpr());
            std::swap(inner.whenTrue, inner.whenFalse);
            return inner;
        }

        return facts;
    }

    const auto without = withoutMembers;

    if (const auto* is = dynamic_cast<const IsExpr*>(&expr)) {
        const auto [declaration, type] = narrowable(*is->operand());

        if (declaration && is->testedType() && isAssignable(*type, *is->testedType())) {
            facts.whenTrue[declaration] = *is->testedType();

            if (const auto rest = without(*type, *is->testedType())) {
                facts.whenFalse[declaration] = *rest;
            }
        }
        else if (declaration && is->testedType()) {
            // T64: an enum with data tested on a union with some of its variants: those variants.
            if (const auto tested = testedMembers(*type, *is->testedType())) {
                facts.whenTrue[declaration] = *tested;

                if (const auto rest = without(*type, *tested)) {
                    facts.whenFalse[declaration] = *rest;
                }
            }
        }

        return facts;
    }

    // `x == none`, `x != none` (and `none == x`).
    if (const auto* binary = dynamic_cast<const BinaryExpr*>(&expr)) {
        const auto op = binary->operatorToken()->type();
        // T34c: also `x === none`, `x !== none`.
        const bool equal = op == Token::TokenType::EQUAL_EQUAL || op == Token::TokenType::EQUAL_EQUAL_EQUAL;

        if (!equal && op != Token::TokenType::BANG_EQUAL && op != Token::TokenType::BANG_EQUAL_EQUAL) {
            return facts;
        }

        const auto isNone = [](const Expr& e) {
            const auto* literal = dynamic_cast<const LiteralExpr*>(&e);
            return literal && literal->literal()->type() == Token::TokenType::NONE;
        };
        const Expr* variable = isNone(*binary->rightExpr())  ? binary->leftExpr().get()
                               : isNone(*binary->leftExpr()) ? binary->rightExpr().get()
                                                             : nullptr;
        if (!variable) {
            return facts;
        }

        const auto [declaration, type] = narrowable(*variable);
        const Type none(VariableType::None);

        if (declaration && isAssignable(*type, none)) {
            auto& isNoneFacts = equal ? facts.whenTrue : facts.whenFalse;
            auto& notNoneFacts = equal ? facts.whenFalse : facts.whenTrue;
            isNoneFacts[declaration] = none;

            if (const auto rest = without(*type, none)) {
                notNoneFacts[declaration] = *rest;
            }
        }

        return facts;
    }

    return facts;
}

ExpressionAnalyzer::Facts ExpressionAnalyzer::conditionFacts(const Expr& condition)
{
    if (!isChainNode(condition)) {
        return nodeFacts(condition);
    }

    // A chain: along its left spine (T16b), with the facts of `and` (both true) and `or` (both false).
    const auto spine = leftSpine(condition);
    auto running = conditionFacts(*chainLeft(*spine.front()));

    for (const auto* node : spine) {
        if (node->type() == Expr::Type::BINARY) {
            running = nodeFacts(*node);
            continue;
        }

        const auto& logical = static_cast<const LogicalExpr&>(*node);

        if (logical.operatorToken()->type() == Token::TokenType::QUESTION_QUESTION) {
            running = Facts{};
            continue;
        }

        auto right = conditionFacts(*logical.rightExpr());
        Facts merged;

        if (logical.operatorToken()->type() == Token::TokenType::AND) {
            merged.whenTrue = std::move(running.whenTrue);

            for (auto& [declaration, type] : right.whenTrue) {
                merged.whenTrue[declaration] = std::move(type);
            }
        }
        else {
            merged.whenFalse = std::move(running.whenFalse);

            for (auto& [declaration, type] : right.whenFalse) {
                merged.whenFalse[declaration] = std::move(type);
            }
        }

        running = std::move(merged);
    }

    return running;
}

Variant ExpressionAnalyzer::visit(const IsExpr& expr)
{
    // T32: `x is T`: x of a union type, T a member of it (or a part of it).
    m_expected.reset();
    const auto operandType = analyze(*expr.operand());
    std::optional<Type> tested;

    if (m_typeResolver) {
        tested = m_typeResolver(expr.writtenType(), expr.typeSpan(), expr.typeNames());
    }
    else if (!expr.writtenType().isUnresolved()) {
        tested = expr.writtenType();
    }

    if (tested && operandType) {
        // T35: `x is Option::Some`, with the type arguments of x.
        if (!checkImplicitArguments(*tested, *operandType, expr.typeSpan())) {
            expr.setTestedType(std::nullopt);
            expr.setErrorType();
            return {};
        }

        tested = withArgumentsOf(*tested, *operandType);
    }

    expr.setTestedType(tested);

    if (!operandType || !tested) {
        expr.setErrorType();
        return {};
    }

    // T33: the types given to a type parameter are not known at run time (erased; T35: the class of an instance and the
    // variant of a value are).
    if (testsTypeParameter(*tested)) {
        auto diagnostic = Diagnostic::error("E0326", "the type " + quoted(*tested) + " cannot be tested at run time");
        diagnostic.primary = Label::at(expr.typeSpan(), "contains a type parameter");
        diagnostic.notes.push_back("a type parameter can be any type, and the program does not keep which one");

        if (operandType->isUnion()) {
            diagnostic.help.push_back("test the other types of " + quoted(*operandType) +
                                      " instead: the value is of the type parameter when it is none of them");
        }

        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    if (!checkDeterminedTest(*operandType, *tested, expr.typeSpan())) {
        expr.setErrorType();
        return {};
    }

    // T34: or of a class, tested against one of its subclasses; T64: or of an enum with data, tested against one of
    // its variants.
    const bool subclass = (operandType->isClass() && tested->isClass() && *tested != *operandType &&
                           tested->isClassOrSubclassOf(operandType->classId())) ||
                          (operandType->isSum() && *tested != *operandType);
    if (!operandType->isUnion() && !subclass) {
        auto diagnostic =
            Diagnostic::error("E0318", "`is` needs a value of a union type, found " + quoted(*operandType));
        diagnostic.primary =
            semantic::labelOn(*expr.operand(), expr.keyword(), "always of type " + quoted(*operandType));
        diagnostic.notes.push_back("`is` tells apart the types of the values of a union, such as `int | string`");
        diagnostic.help.push_back("remove the test; after the tests of the other types, the last case is `else`");
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    if ((!isAssignable(*operandType, *tested) && !testedMembers(*operandType, *tested)) || *operandType == *tested) {
        auto diagnostic =
            Diagnostic::error("E0319", quoted(*tested) + " is not one of the types of " + quoted(*operandType));
        diagnostic.primary = Label::at(expr.typeSpan(), "not in " + quoted(*operandType));
        diagnostic.secondary.push_back(semantic::labelOn(*expr.operand(), expr.keyword(), quoted(*operandType)));

        if (*operandType == *tested) {
            diagnostic.notes.push_back("the value is always of this type");
        }
        else if (operandType->isSum()) {
            // T64.
            diagnostic.notes.push_back("the types of " + quoted(*operandType) + " are its variants");
        }

        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    expr.setAnalysis(Type(VariableType::Bool), std::nullopt);
    return {};
}

bool ExpressionAnalyzer::checkImplicitArguments(const Type& type, const Type& subject, const Span& at)
{
    const auto layout = type.layout();

    if (!type.isSum() || !layout || layout->typeParameters.empty() || type.typeArguments() != layout->typeParameters) {
        return true;
    }

    std::vector<Type> types;

    for (const auto& member : subject.members()) {
        if (member.isSum() && member.classId() == type.classId()) {
            const auto whole = member.sumOfVariant();

            if (std::find(types.begin(), types.end(), whole) == types.end()) {
                types.push_back(whole);
            }
        }
    }

    if (types.size() < 2) {
        return true;
    }

    const auto name = type.className() + (type.variant().empty() ? "" : "::" + type.variant());
    auto diagnostic = Diagnostic::error("E0325", quoted(name) + " needs its type arguments here");
    diagnostic.primary = Label::at(at, "of " + quoted(types[0]) + " or of " + quoted(types[1]) + "?");
    diagnostic.notes.push_back("the value can be of several types of the enum " + quoted(type.className()));
    RawString arguments;

    for (const auto& argument : types[0].typeArguments()) {
        arguments += (arguments.empty() ? "<" : ", ") + argument.toString();
    }

    diagnostic.help.push_back("write them after the name of the enum: `" + type.className() + arguments + ">" +
                              (type.variant().empty() ? "" : "::" + type.variant()) + "`");
    report(std::move(diagnostic));
    return false;
}

bool ExpressionAnalyzer::checkDeterminedTest(const Type& operand, const Type& tested, const Span& at)
{
    const auto undetermined = undeterminedTest(operand, tested);

    if (!undetermined) {
        return true;
    }

    const auto& [member, base] = *undetermined;
    auto diagnostic = Diagnostic::error(
        "E0350",
        "the type arguments of " + quoted(member) + " cannot be tested at run time on a value of type " + quoted(base));
    diagnostic.primary = Label::at(at, "not determined by " + quoted(base));
    RawString parameters;

    if (const auto generics = member.generics()) {
        const auto& ancestors = member.ancestors();
        const auto index =
            static_cast<std::size_t>(std::find(ancestors.begin(), ancestors.end(), base.classId()) - ancestors.begin());
        for (const auto& parameter : generics->typeParameters) {
            if (index < generics->ancestors.size() &&
                generics->ancestors[index].substituted({{parameter.classId(), Type(VariableType::None)}}) ==
                    generics->ancestors[index]) {
                parameters += (parameters.empty() ? "`" : ", `") + parameter.className() + "`";
            }
        }
    }

    const auto generic = member.generics() ? member.withTypeArguments(member.generics()->typeParameters) : member;
    diagnostic.notes.push_back(
        "the type arguments of a generic class are not kept at run time: the program knows the class of the value" +
        (base.typeArguments().empty() ? RawString(", which does not give ")
                                      : " and the type arguments of " + quoted(base) + ", which do not give ") +
        parameters + " of " + quoted(generic));
    diagnostic.help.push_back("keep the values in a union of types of " + quoted(Type::named(member.className())) +
                              ", `" + member.toString() + " | ...`: each one keeps its type arguments there");
    report(std::move(diagnostic));
    return false;
}

Variant ExpressionAnalyzer::visit(const PropagateExpr& expr)
{
    // T42: `operand?`, of a type `T | error`: the type T.
    const auto& operandType = analyze(*expr.operand());

    if (!operandType) {
        expr.setErrorType();
        return {};
    }

    const Type errorType(VariableType::Error);
    std::vector<Type> rest;
    bool canFail = false;
    bool canBeNone = false;

    for (const auto& member : operandType->members()) {
        if (member.kind() == VariableType::Error) {
            canFail = true;
        }
        else {
            canBeNone = canBeNone || member.kind() == VariableType::None;
            rest.push_back(member);
        }
    }

    expr.setChaining(false);

    if (expr.isChainable() && (canBeNone || !canFail)) {
        // T57: `x?.m`, by the type of x: an error propagated (below), or none chained.
        analyzeChaining(expr, *operandType);
        return {};
    }

    if (!canFail || rest.empty()) {
        auto diagnostic =
            Diagnostic::error("E0320",
                              canFail ? std::string("`?` on a value that is always an error")
                                      : "`?` on a value of type " + quoted(*operandType) + ", which is never an error");
        diagnostic.primary = Label::at(expr.question()->span(), "`?` propagates an error");
        diagnostic.secondary.push_back(
            semantic::labelOn(*expr.operand(), nullptr, "this is of type " + quoted(*operandType)));
        diagnostic.help.push_back(canFail ? std::string("return it, or stop with `panic(...)`")
                                          : "remove the `?`, or give the value a type such as " +
                                                quoted(Type::unionOf({*operandType, errorType})));
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    // Where the error goes: the script panics with it; a function returns it.
    const auto* function = m_context ? m_context->function.get() : nullptr;
    const auto* declaration = m_context ? m_context->declaration : nullptr;

    if (function && function->type() != Function::Type::Script &&
        ((declaration && declaration->isInitializer()) || !isAssignable(function->returnType(), errorType))) {
        auto diagnostic = Diagnostic::error("E0405", "`?` in a function that cannot return an error");
        diagnostic.primary = Label::at(expr.question()->span(), "this returns the error from the function");

        if (declaration && declaration->isInitializer()) {
            diagnostic.notes.push_back("`init` returns the instance, it cannot return an error");
        }
        else if (declaration && declaration->returnTypeSpan()) {
            diagnostic.secondary.push_back(
                Label::at(*declaration->returnTypeSpan(),
                          "the return type " + quoted(function->returnType()) + " has no `error`"));
            diagnostic.help.push_back("add `error` to the return type: `" +
                                      Type::unionOf({function->returnType(), errorType}).toString() + "`");
        }
        else if (declaration) {
            diagnostic.secondary.push_back(
                Label::at(declaration->name()->span(), quoted(nameOf(declaration->name())) + " returns `none`"));
            diagnostic.help.push_back("declare the return type: `: error?`");
        }

        diagnostic.help.push_back("or handle the error: `if (x is error) { ... }`");
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    expr.setAnalysis(Type::unionOf(rest), std::nullopt);

    if (m_recorder) {
        m_recorder->expression(expr);
    }

    return {};
}

void ExpressionAnalyzer::analyzeChaining(const PropagateExpr& expr, const Type& operandType)
{
    std::vector<Type> rest;
    bool canBeNone = false;
    bool canFail = false;
    // A value that is neither none nor an error: without one, an `error?` has nothing to propagate the error for, and
    // chains over none (`e?.message`).
    bool other = false;

    for (const auto& member : operandType.members()) {
        if (member.kind() == VariableType::None) {
            canBeNone = true;
        }
        else {
            canFail = canFail || member.kind() == VariableType::Error;
            other = other || member.kind() != VariableType::Error;
            rest.push_back(member);
        }
    }

    const auto fail = [&](Diagnostic diagnostic) {
        diagnostic.secondary.push_back(
            semantic::labelOn(*expr.operand(), nullptr, "this is of type " + quoted(operandType)));
        report(std::move(diagnostic));
        expr.setErrorType();
    };

    if (canBeNone && canFail && other) {
        auto diagnostic = Diagnostic::error(
            "E0331", "`?.` on a value of type " + quoted(operandType) + ", which can be an error or `none`");
        diagnostic.primary = Label::at(expr.question()->span(), "propagate the error, or chain over `none`?");
        diagnostic.notes.push_back("`?.` propagates an error (like `?`) and chains over `none` (the chain is `none`)");
        diagnostic.help.push_back(
            "propagate the error first, then chain: put the value and its `?` in parentheses, `(value?)?.member`");
        fail(std::move(diagnostic));
        return;
    }

    if (!canBeNone) {
        auto diagnostic = Diagnostic::error(
            "E0332", "`?.` on a value of type " + quoted(operandType) + ", which is never `none` nor an error");
        diagnostic.primary = Label::at(expr.question()->span(), "nothing to chain over");
        diagnostic.help.push_back("remove the `?`: `value.member`");
        fail(std::move(diagnostic));
        return;
    }

    if (rest.empty()) {
        auto diagnostic = Diagnostic::error("E0332", "`?.` on a value that is always `none`");
        diagnostic.primary = Label::at(expr.question()->span(), "the chain is always `none`");
        diagnostic.help.push_back("a value of type `none` has no members");
        fail(std::move(diagnostic));
        return;
    }

    expr.setChaining(true);

    if (!m_chainings.empty()) {
        m_chainings.back() = true;
    }

    expr.setAnalysis(Type::unionOf(rest), std::nullopt);

    if (m_recorder) {
        m_recorder->expression(expr);
    }
}

Variant ExpressionAnalyzer::visit(const OptionalChainExpr& expr)
{
    // T57: the chain; `none` too when one of its `?.` chains over `none`.
    m_expected.reset();
    m_chainings.push_back(false);
    const auto& type = analyze(*expr.chain());
    const bool chaining = m_chainings.back();
    m_chainings.pop_back();

    if (!type) {
        expr.setErrorType();
        return {};
    }

    expr.setAnalysis(chaining ? Type::unionOf({*type, Type(VariableType::None)}) : *type,
                     chaining ? std::nullopt : expr.chain()->constantValue());
    return {};
}

Variant ExpressionAnalyzer::visit(const TypeofExpr& expr)
{
    // T30: the static type of the operand, as a constant string (its structure, without the aliases).
    m_expected.reset();
    const auto type = analyze(*expr.operand());

    if (!type) {
        expr.setErrorType();
        return {};
    }

    // T33: the type given to a type parameter is not known at run time.
    if (type->isUnion() && type->containsTypeParameter()) {
        auto diagnostic =
            Diagnostic::error("E0326", "the type of a value of " + quoted(*type) + " cannot be known at run time");
        diagnostic.primary = semantic::labelOn(*expr.operand(), expr.keyword(), "of type " + quoted(*type));
        diagnostic.notes.push_back("a type parameter can be any type, and the program does not keep which one");
        diagnostic.help.push_back("test the other types with `is`");
        report(std::move(diagnostic));
        expr.setErrorType();
        return {};
    }

    // T32: a union: the type of the value, at run time (the expression is evaluated).
    if (type->isUnion()) {
        expr.setAnalysis(Type(VariableType::String), std::nullopt);
        return {};
    }

    expr.setAnalysis(Type(VariableType::String), Variant(type->structuralString()));
    return {};
}

std::optional<Type> ikizama::core::compiler::withoutMembers(const Type& type, const Type& removed)
{
    std::vector<Type> rest;
    const auto removedMembers = removed.members();
    std::vector<Type> members;

    for (const auto& member : type.members()) {
        const auto layout = member.layout();
        const bool split = member.isSum() && member.variant().empty() && layout &&
                           std::any_of(removedMembers.begin(), removedMembers.end(), [&member](const Type& r) {
                               return r.isSum() && r.classId() == member.classId() && !r.variant().empty();
                           });
        if (!split) {
            members.push_back(member);
            continue;
        }

        for (const auto& variant : layout->variants) {
            members.push_back(member.variantType(variant.name));
        }
    }

    for (const auto& member : members) {
        if (std::find(removedMembers.begin(), removedMembers.end(), member) == removedMembers.end()) {
            rest.push_back(member);
        }
    }

    if (rest.empty()) {
        return std::nullopt;
    }

    return Type::unionOf(std::move(rest));
}
