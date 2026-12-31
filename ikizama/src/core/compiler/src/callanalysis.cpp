// ExpressionAnalyzer: the calls: the arguments by position and by name (T63), the overloads.
#include <ikizama/core/compiler/expressionanalyzer.h>
#include "analysissupport.h"

#include <ikizama/core/common/regex.h>
#include <ikizama/core/compiler/basicmethods.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/suggestions.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

bool ExpressionAnalyzer::analyzeOverloadedMethodCall(const CallExpr& expr, const GetExpr& callee)
{
    const auto& objectType = callee.object()->analyzedType();

    if (callee.member().kind != MemberAccess::Kind::Method || !objectType || !objectType->isClass() || !m_classes) {
        return false;
    }

    const auto it = m_classes->find(objectType->classId());
    const auto written = nameOf(callee.name());
    const auto* contract = operatorContractOfMethod(written);
    // Overloads only for an operator that the class implements (else E0201, and the first one is called).
    const auto* constraints = objectType->classConstraints();

    if (it == m_classes->end() || !contract || !constraints || !constraints->operators.contains(contract->constraint) ||
        it->second.overloadSlots(written).size() < 2 || !expr.arguments() || expr.arguments()->size() != 1 ||
        !expr.argumentNames().empty()) {
        return false;
    }

    const auto& argument = analyze(*expr.arguments()->front());

    if (!argument) {
        expr.setErrorType();
        return true;
    }

    const bool right = written != contract->name;
    auto choice = chooseOperatorMethod(*objectType, written, contract->constraint, right, *argument);

    // T90: no overload for an int: the literal as a real.
    if (!choice.method && !choice.ambiguous && intLiteral(*expr.arguments()->front())) {
        const Type real(VariableType::Real);

        if (auto asReal = chooseOperatorMethod(*objectType, written, contract->constraint, right, real);
            asReal.method) {
            choice = std::move(asReal);
            expectLiteral(*expr.arguments()->front(), real);
        }
    }

    if (!choice.method) {
        auto diagnostic = Diagnostic::error(choice.ambiguous ? "E0308" : "E0307",
                                            "no overload of the method " + quoted(written) + " of " +
                                                quoted(*objectType) + " takes " + quoted(*argument));
        diagnostic.primary = semantic::labelOn(*expr.arguments()->front(), nullptr, "of type " + quoted(*argument));
        std::string operands;

        for (std::size_t i = 0; i < choice.operands.size(); ++i) {
            operands += (i == 0 ? "" : ", ") + quoted(choice.operands[i]);
        }

        diagnostic.notes.push_back(choice.ambiguous ? "several overloads take it, none more specific: " + operands
                                                    : "its overloads take " + operands);
        report(std::move(diagnostic));
        expr.setErrorType();
        return true;
    }

    callee.setMember(choice.method->member);
    const auto& declaration = *choice.method->member.method;
    callee.setAnalysis(Type::function({(*declaration.parameters())[1].second}, choice.result), std::nullopt);
    expr.setParameterArguments({0});
    expr.setAnalysis(choice.result, std::nullopt);
    return true;
}

void ExpressionAnalyzer::analyzeArguments(const CallExpr& expr)
{
    if (expr.arguments()) {
        for (const auto& argument : *expr.arguments()) {
            analyze(*argument);
        }
    }
}

const FunDeclarationStmt* ExpressionAnalyzer::defaultsDeclaration(const FunDeclarationStmt* declaration) const
{
    if (!declaration || !declaration->isOverride() || !m_classes) {
        return declaration;
    }

    const auto klass = m_classes->find(declaration->methodOf());

    if (klass == m_classes->end()) {
        return declaration;
    }

    const auto index = klass->second.slotOf(declaration);

    if (!index) {
        return declaration;
    }

    const auto ownerClass = m_classes->find(klass->second.vtable[*index].owner);

    if (ownerClass == m_classes->end() || *index >= ownerClass->second.vtable.size()) {
        return declaration;
    }

    const auto* method = ownerClass->second.vtable[*index].declaration;
    return method ? method : declaration;
}

ExpressionAnalyzer::CallParameters ExpressionAnalyzer::callParameters(const FunDeclarationStmt* declaration,
                                                                      std::size_t offset,
                                                                      const NativeFunction* native,
                                                                      std::size_t arity) const
{
    CallParameters result;
    result.defaults.assign(arity, false);

    if (declaration && declaration->parameters() && declaration->parameters()->size() == arity + offset) {
        // T63: an override takes the default values of the first declaration of the method (it cannot declare its own,
        // E0337), with its own names.
        const auto* withDefaults = defaultsDeclaration(declaration);

        for (std::size_t i = 0; i < arity; ++i) {
            result.names.push_back(nameOf((*declaration->parameters())[i + offset].first));
            result.defaults[i] = withDefaults->hasDefault(i + offset);
        }
    }
    else if (native && native->parameters.size() == arity + offset) {
        for (std::size_t i = 0; i < arity; ++i) {
            result.names.push_back(native->parameters[i + offset].name);
            result.defaults[i] = native->parameters[i + offset].defaultValue.has_value();
        }
    }

    return result;
}

std::optional<std::vector<int>> ExpressionAnalyzer::bindArguments(const CallExpr& expr,
                                                                  const CallParameters& parameters,
                                                                  const std::string& calleeName,
                                                                  const FunDeclarationStmt* declaration,
                                                                  const Type& calleeType,
                                                                  bool report)
{
    const auto argCount = expr.arguments() ? expr.arguments()->size() : 0;
    const auto arity = parameters.defaults.size();
    std::size_t positional = 0;

    while (positional < argCount && !expr.argumentName(positional)) {
        ++positional;
    }

    const bool named = positional < argCount;
    const auto required = parameters.required();
    const auto declaredHere = [&](Diagnostic& diagnostic) {
        if (declaration && declaration->signatureSpan()) {
            diagnostic.secondary.push_back(Label::at(*declaration->signatureSpan(), parameters.declaredLabel));
        }
    };

    // The common case: as many arguments as parameters, in order.
    if (!named && argCount == arity) {
        return std::vector<int>{};
    }

    // The number of the arguments, with the messages of the calls without names (E0304).
    if (positional > arity || (!named && positional < required)) {
        if (report) {
            const auto expectedText = required == arity    ? semantic::arguments(arity)
                                      : positional > arity ? "at most " + semantic::arguments(arity)
                                                           : "at least " + semantic::arguments(required);
            auto diagnostic =
                Diagnostic::error("E0304",
                                  calleeName + " takes " + expectedText + " but " + semantic::arguments(argCount) +
                                      (argCount == 1 ? " was" : " were") + " supplied");
            diagnostic.primary = semantic::labelOn(expr, expr.paren(), "expected " + expectedText);
            declaredHere(diagnostic);
            diagnostic.notes.push_back("the type of the function is " + quoted(calleeType));

            if (required != arity) {
                diagnostic.notes.push_back(std::to_string(arity - required) +
                                           (arity - required == 1 ? " parameter has" : " parameters have") +
                                           " a default value");
            }

            // T91: `m.get(key)` of most of the other languages.
            const auto* method = dynamic_cast<const GetExpr*>(expr.callee().get());

            if (method && argCount == 1 && method->member().kind == MemberAccess::Kind::Container &&
                method->name()->lexeme().toString() == "get") {
                diagnostic.help.push_back(
                    "`get(key, default)` gives another value for a missing key, "
                    "`getOrNone(key)` gives `none`");
                diagnostic.fixes.push_back(
                    Fix{"change to `getOrNone`",
                        {FixEdit{method->name()->span(), "getOrNone", "get", FixEdit::Adjust::WordInside}},
                        Fix::Safety::Maybe});
            }

            this->report(std::move(diagnostic));
        }

        return std::nullopt;
    }

    std::vector<int> binding(arity, CallExpr::NO_ARGUMENT);

    for (std::size_t i = 0; i < positional; ++i) {
        binding[i] = static_cast<int>(i);
    }

    bool failed = false;

    if (named && parameters.names.empty()) {
        // A function value: its type has no names.
        if (report) {
            const auto& name = expr.argumentName(positional);
            auto diagnostic =
                Diagnostic::error("E0336", "named arguments need a function declared with its parameters");
            diagnostic.primary = Label::at(name->span(), "a named argument");

            if (calleeName.starts_with("the variant ")) {
                // T64.
                diagnostic.notes.push_back("the fields of " + calleeName.substr(12) +
                                           " are declared by position, without names");
            }
            else {
                diagnostic.notes.push_back(calleeName + " is a value of type " + quoted(calleeType) +
                                           ", which has no parameter names");
            }

            diagnostic.help.push_back("pass the arguments in order, without their names");
            this->report(std::move(diagnostic));
        }

        return std::nullopt;
    }

    for (std::size_t i = positional; i < argCount; ++i) {
        const auto& name = expr.argumentName(i);

        if (!name) {
            // A positional argument after the named ones (E0121, reported by the parser).
            failed = true;
            continue;
        }

        const auto text = nameOf(name);
        const auto it = std::find(parameters.names.begin(), parameters.names.end(), text);

        if (it == parameters.names.end()) {
            failed = true;

            if (report) {
                auto diagnostic = Diagnostic::error("E0333", calleeName + " has no parameter " + quoted(text));
                diagnostic.primary = Label::at(name->span(), "unknown parameter");
                declaredHere(diagnostic);

                if (const auto close = closestSuggestion(text, parameters.names)) {
                    diagnostic.help.push_back("a parameter with a similar name exists: `" + close->name + "`");
                    diagnostic.fixes.push_back(Fix::replace("change to " + quoted(close->name),
                                                            name->span(),
                                                            text,
                                                            close->name,
                                                            close->certain ? Fix::Safety::Safe : Fix::Safety::Maybe));
                }
                else {
                    std::string list;

                    for (const auto& parameter : parameters.names) {
                        list += (list.empty() ? "" : ", ") + quoted(parameter);
                    }

                    diagnostic.notes.push_back(list.empty() ? calleeName + " has no parameters"
                                                            : "its parameters are " + list);
                }

                this->report(std::move(diagnostic));
            }

            continue;
        }

        const auto parameter = static_cast<std::size_t>(it - parameters.names.begin());

        if (binding[parameter] != CallExpr::NO_ARGUMENT) {
            failed = true;

            if (report) {
                const auto previous = static_cast<std::size_t>(binding[parameter]);
                auto diagnostic =
                    Diagnostic::error("E0334", "the parameter " + quoted(text) + " is given more than one argument");
                diagnostic.primary = Label::at(name->span(), "given again here");
                diagnostic.secondary.push_back(semantic::labelOn(
                    *(*expr.arguments())[previous],
                    expr.paren(),
                    expr.argumentName(previous) ? "given here"
                                                : "given here, as argument " + std::to_string(previous + 1)));
                diagnostic.help.push_back("remove one of them");
                this->report(std::move(diagnostic));
            }

            continue;
        }

        binding[parameter] = static_cast<int>(i);
    }

    std::vector<std::string> missing;

    for (std::size_t i = 0; i < arity; ++i) {
        if (binding[i] == CallExpr::NO_ARGUMENT && !parameters.defaults[i]) {
            missing.push_back(parameters.names.empty() ? std::to_string(i + 1) : parameters.names[i]);
        }
    }

    if (!missing.empty() && !failed) {
        failed = true;

        if (report) {
            std::string list;

            for (std::size_t i = 0; i < missing.size(); ++i) {
                list += (i == 0 ? "" : i + 1 == missing.size() ? " and " : ", ") + quoted(missing[i]);
            }

            auto diagnostic = Diagnostic::error(
                "E0335",
                "missing " + std::string(missing.size() == 1 ? "argument" : "arguments") + " for " + calleeName);
            diagnostic.primary = semantic::labelOn(
                expr,
                expr.paren(),
                (missing.size() == 1 ? "no argument for the parameter " : "no arguments for ") + list);
            declaredHere(diagnostic);
            diagnostic.help.push_back("give " + std::string(missing.size() == 1 ? "it" : "them") +
                                      (named ? " by name: `" + missing.front() + ": ...`" : ""));
            this->report(std::move(diagnostic));
        }
    }

    if (failed) {
        return std::nullopt;
    }

    return binding;
}

Variant ExpressionAnalyzer::visit(const CallExpr& expr)
{
    // The callee is any expression of function type: a name, a call returning a function (f(1)(2)), ...
    // Named callees get messages that mention the name. When the callee is wrong the arguments are still
    // analyzed (their errors are independent) and the call has the Error type.
    // T33: the expected type of the call gives the type parameters that the arguments do not give.
    const auto expected = m_expected;
    const auto calleeVar = std::dynamic_pointer_cast<VariableExpr>(expr.callee());
    expr.setReplacement(nullptr);

    if (const auto member = calleeVar ? componentMember(calleeVar->name()) : nullptr) {
        // U18: `helper(1)` in a component is `this.helper(1)`.
        checkInFieldValue(calleeVar->name());

        if (!calleeVar->typeArguments().empty()) {
            static_cast<GetExpr&>(*member).setTypeArguments(
                calleeVar->typeArguments(), *calleeVar->typeArgumentsSpan(), calleeVar->typeArgumentNames());
        }

        auto call = std::make_shared<CallExpr>(member, expr.paren(), expr.arguments());
        call->setArgumentNames(expr.argumentNames());
        call->setSpan(expr.span());
        replace(expr, std::move(call), expected);
        return {};
    }

    if (calleeVar && !calleeVar->isHolder()) {
        // U23: an element of a view that is a function.
        const auto called = resolve(calleeVar->name(), m_env, m_context, false);

        if (called.kind != Resolution::Kind::NotFound && called.symbol->followedType) {
            record(*calleeVar->name(), called, SemanticRecorder::Role::Read);
            auto call = std::make_shared<CallExpr>(followedElement(calleeVar->name()), expr.paren(), expr.arguments());
            call->setArgumentNames(expr.argumentNames());
            call->setSpan(expr.span());
            replace(expr, std::move(call), expected);
            return {};
        }
    }

    if (calleeVar) {
        calleeVar->setNative(nullptr);
        calleeVar->setConstructedClass({});
        calleeVar->setEnumFunction({}, false);
        calleeVar->setErrorConstructor(false);
        calleeVar->setRange(false);
        calleeVar->setAssert(false);
        calleeVar->setVariant({}, 0);
    }

    // T42: `error(message)` and `error(message, code)`, unless another declaration of `error` is visible.
    if (calleeVar && nameOf(calleeVar->name()) == "error" &&
        resolve(calleeVar->name(), m_env, m_context, false).kind == Resolution::Kind::NotFound) {
        ++m_visitedNodes;
        const Type text(VariableType::String);
        const auto argCount = expr.arguments() ? expr.arguments()->size() : 0;
        const auto type = argCount >= 2 ? Type::function({text, text}, Type(VariableType::Error))
                                        : Type::function({text}, Type(VariableType::Error));
        calleeVar->setAnalysis(type, std::nullopt);
        calleeVar->setErrorConstructor(true);

        if (m_recorder) {
            m_recorder->expression(*calleeVar);
        }
    }

    // T44e: `range(start, end)` and `range(start, end, step)`, unless another declaration of `range` is visible.
    if (calleeVar && nameOf(calleeVar->name()) == "range" &&
        resolve(calleeVar->name(), m_env, m_context, false).kind == Resolution::Kind::NotFound) {
        ++m_visitedNodes;
        const Type integer(VariableType::Int);
        calleeVar->setAnalysis(Type::function({integer, integer, integer}, Type::list(integer)), std::nullopt);
        calleeVar->setRange(true);

        if (m_recorder) {
            m_recorder->expression(*calleeVar);
        }
    }

    // T44f: `assert(condition)` and `assert(condition, message)`, unless another declaration of `assert` is visible.
    if (calleeVar && nameOf(calleeVar->name()) == "assert" &&
        resolve(calleeVar->name(), m_env, m_context, false).kind == Resolution::Kind::NotFound) {
        ++m_visitedNodes;
        calleeVar->setAnalysis(
            Type::function({Type(VariableType::Bool), Type(VariableType::String)}, Type(VariableType::None)),
            std::nullopt);
        calleeVar->setAssert(true);

        if (m_recorder) {
            m_recorder->expression(*calleeVar);
        }
    }

    const auto calleeResolution =
        calleeVar && !calleeVar->isErrorConstructor() && !calleeVar->isRange() && !calleeVar->isAssert()
            ? std::optional(resolveValue(calleeVar->name(), "function", &expr))
            : std::nullopt;
    const Symbol* calleeSymbol = calleeResolution && calleeResolution->symbol ? &*calleeResolution->symbol : nullptr;

    if (calleeResolution && calleeResolution->kind == Resolution::Kind::NotFound) {
        ++m_visitedNodes;
        calleeVar->setErrorType();
        analyzeArguments(expr);
        expr.setErrorType();
        return {};
    }

    // T35: a generic class takes type arguments (`Box<int>(1)`).
    const auto genericClass = [this](const Symbol* symbol) {
        const auto it = m_classes ? m_classes->find(symbol->classId) : ClassTable::const_iterator();
        return m_classes && it != m_classes->end() && it->second.isGeneric();
    };
    // T33: type arguments for what is not a generic function (a class, a library function, `error`).
    const bool genericSymbol = calleeSymbol && calleeSymbol->type && calleeSymbol->type->isGeneric() &&
                               calleeSymbol->kind != Symbol::Kind::Native;
    if (calleeVar && !calleeVar->typeArguments().empty() &&
        (calleeVar->isErrorConstructor() || calleeVar->isRange() || calleeVar->isAssert() ||
         (calleeSymbol && !genericSymbol &&
          ((calleeSymbol->kind == Symbol::Kind::Class && !genericClass(calleeSymbol)) ||
           calleeSymbol->kind == Symbol::Kind::Native || calleeSymbol->kind == Symbol::Kind::EnumFunction ||
           calleeSymbol->kind == Symbol::Kind::Variant)))) {
        ++m_visitedNodes;
        auto diagnostic = Diagnostic::error("E0325", quoted(nameOf(calleeVar->name())) + " takes no type arguments");
        diagnostic.primary =
            Label::at(*calleeVar->typeArgumentsSpan(),
                      calleeSymbol && calleeSymbol->kind == Symbol::Kind::Class ? "a class, not a generic function"
                                                                                : "not a generic function");
        report(std::move(diagnostic));
        calleeVar->setErrorType();
        analyzeArguments(expr);
        expr.setErrorType();
        return {};
    }

    // T33b: also a generic library function (inferred from the arguments like the overloads).
    if (calleeSymbol && calleeSymbol->kind == Symbol::Kind::Native &&
        (calleeSymbol->overloads.size() > 1 ||
         (calleeSymbol->overloads.size() == 1 && calleeSymbol->overloads.front()->type.isGeneric()))) {
        markRead(*calleeResolution);
        record(*calleeVar->name(), *calleeResolution, SemanticRecorder::Role::Read);
        analyzeOverloadedCall(expr, *calleeVar, *calleeSymbol);
        return {};
    }

    // T34a: `Point(1.0, 2.0)` creates an instance: the arguments are the ones of `init`.
    const ClassInfo* constructed = nullptr;
    std::optional<Type> calleeType;

    if (calleeSymbol && calleeSymbol->kind == Symbol::Kind::Variant && calleeSymbol->type &&
        calleeSymbol->type->isFunction()) {
        // T64: `Shape::Circle(1.0)`, a value of the variant.
        markRead(*calleeResolution);
        record(*calleeVar->name(), *calleeResolution, SemanticRecorder::Role::Read);
        ++m_visitedNodes;
        calleeType = calleeSymbol->type;
        calleeVar->setAnalysis(*calleeType, std::nullopt);
        calleeVar->setVariant(calleeSymbol->enumId, calleeSymbol->variantIndex);

        if (m_recorder) {
            m_recorder->expression(*calleeVar);
        }
    }
    else if (calleeSymbol && calleeSymbol->kind == Symbol::Kind::EnumFunction && calleeSymbol->type) {
        // T31: `Color::values()`, `Color::fromInt(i)`.
        markRead(*calleeResolution);
        record(*calleeVar->name(), *calleeResolution, SemanticRecorder::Role::Read);
        ++m_visitedNodes;
        calleeType = calleeSymbol->type;
        calleeVar->setAnalysis(*calleeType, std::nullopt);
        calleeVar->setEnumFunction(calleeSymbol->enumId, calleeSymbol->enumFunction == Symbol::EnumFunction::FromInt);

        if (m_recorder) {
            m_recorder->expression(*calleeVar);
        }
    }
    else if (calleeSymbol && calleeSymbol->kind == Symbol::Kind::Class && m_classes) {
        markRead(*calleeResolution);
        record(*calleeVar->name(), *calleeResolution, SemanticRecorder::Role::Read);
        ++m_visitedNodes;
        const auto it = m_classes->find(calleeSymbol->classId);

        if (it == m_classes->end()) {
            throw InternalCompilerError("type checking", "the class is not in the table", calleeVar->name());
        }

        constructed = &it->second;

        // T34b: a deprecated constructor.
        if (const auto init = constructed->methods.find("init");
            m_deprecations && init != constructed->methods.end() && init->second) {
            m_deprecations->use(*calleeVar->name(), init->second->name().get(), m_diagnostics);
        }

        calleeType = constructorType(*constructed, *calleeVar->name());

        // T35: `Box<int>(1)`.
        if (calleeType && !calleeVar->typeArguments().empty()) {
            calleeType = instantiate(*calleeVar, *calleeType, std::nullopt);
        }

        if (!calleeType) {
            calleeVar->setErrorType();
            analyzeArguments(expr);
            expr.setErrorType();
            return {};
        }

        calleeVar->setAnalysis(*calleeType, std::nullopt);
        calleeVar->setConstructedClass(constructed->id);

        if (m_recorder) {
            m_recorder->expression(*calleeVar);
        }
    }
    else if (calleeVar && (calleeVar->isErrorConstructor() || calleeVar->isRange() || calleeVar->isAssert())) {
        calleeType = calleeVar->analyzedType();
    }
    else if (genericSymbol && calleeVar->typeArguments().empty()) {
        // T33: instantiated from the arguments below.
        markRead(*calleeResolution);
        record(*calleeVar->name(), *calleeResolution, SemanticRecorder::Role::Read);
        ++m_visitedNodes;
        calleeType = calleeSymbol->type;
    }
    else {
        m_callee = expr.callee()->type() == Expr::Type::GET;
        calleeType = analyze(*expr.callee());
        m_callee = false;

        // T34d: a method of an operator with overloads.
        if (const auto* method = dynamic_cast<const GetExpr*>(expr.callee().get());
            method && analyzeOverloadedMethodCall(expr, *method)) {
            return {};
        }

        // T58: a method of a basic type with several overloads.
        if (const auto* method = dynamic_cast<const GetExpr*>(expr.callee().get());
            method && method->member().kind == MemberAccess::Kind::NativeMethod &&
            !method->member().overloads.empty()) {
            analyzeOverloadedCall(expr,
                                  *method,
                                  method->name(),
                                  method->member().overloads,
                                  true,
                                  [method](const NativeFunction* overload, const Type& type) {
                                      if (!overload) {
                                          return;
                                      }

                                      auto access = method->member();
                                      access.native = overload;
                                      method->setMember(access);
                                      method->setAnalysis(type, std::nullopt);
                                  });
            return {};
        }
    }

    if (!calleeType) {
        analyzeArguments(expr);
        expr.setErrorType();
        return {};
    }

    if (!calleeType->isFunction()) {
        auto diagnostic = Diagnostic::error("E0303", "expected function, found " + quoted(*calleeType));
        diagnostic.primary = semantic::labelOn(*expr.callee(), expr.paren(), "call expression requires a function");

        if (calleeSymbol) {
            const auto name = quoted(nameOf(calleeVar->name()));
            diagnostic.secondary.push_back(Label::at(calleeSymbol->declToken->span(),
                                                     name + " is declared here with type " + quoted(*calleeType)));
        }

        report(std::move(diagnostic));
        analyzeArguments(expr);
        expr.setErrorType();
        return {};
    }

    const ikisize_t argCount = expr.arguments() ? static_cast<ikisize_t>(expr.arguments()->size()) : 0;
    expr.setParameterArguments({});

    // The declaration of the called function, when it is a function declared with `fun` (for the labels); a method
    // (its parameters start with `this`) for a constructor or a method called on an instance.
    const FunDeclarationStmt* declaration = calleeSymbol ? calleeSymbol->function : nullptr;
    const auto* get = dynamic_cast<const GetExpr*>(expr.callee().get());

    if (constructed) {
        const auto init = constructed->methods.find("init");
        declaration = init != constructed->methods.end() ? init->second : nullptr;
    }

    if (get) {
        declaration = get->member().method;
    }

    const std::size_t parameterOffset = declaration && declaration->isMethod() ? 1 : 0;
    // T63: a native function (its parameter names and default values).
    const NativeFunction* native = calleeVar ? calleeVar->native() : nullptr;
    std::size_t nativeOffset = 0;

    if (get && get->member().kind == MemberAccess::Kind::NativeMethod) {
        native = get->member().native;
        nativeOffset = 1;
    }
    else if (constructed && constructed->host) {
        native = constructed->host->constructorFunction();
    }

    const auto calleeName =
        constructed                                               ? "the constructor of " + quoted(constructed->type)
        : calleeVar && !calleeVar->variantOf().empty()            ? "the variant " + quoted(nameOf(calleeVar->name()))
        : calleeVar                                               ? "function " + quoted(nameOf(calleeVar->name()))
        : get && get->member().kind == MemberAccess::Kind::Signal ? "the signal " + quoted(nameOf(get->name()))
        : get && (get->member().method || native || get->member().kind == MemberAccess::Kind::Container)
            ? "method " + quoted(nameOf(get->name()))
            : std::string("this function");
    auto parameters = callParameters(declaration,
                                     declaration ? parameterOffset : nativeOffset,
                                     declaration ? nullptr : native,
                                     calleeType->parameters().size());
    // T35: the parameters of the methods of the containers have names.
    if (get && get->member().kind == MemberAccess::Kind::Container && get->object()->analyzedType()) {
        for (const auto& method : containerMethods(*get->object()->analyzedType())) {
            if (method.name == nameOf(get->name()) && method.parameters.size() == parameters.defaults.size()) {
                parameters.names.assign(method.parameters.begin(), method.parameters.end());

                // T44e: the parameters that can be left out (`slice(start, end = length())`).
                for (std::size_t i = 0; i < method.defaults.size() && i < parameters.defaults.size(); ++i) {
                    parameters.defaults[i] = method.defaults[i] != nullptr;
                }
            }
        }
    }

    // U18: the values of a signal have names.
    if (get && get->member().kind == MemberAccess::Kind::Signal) {
        if (const auto* klass = hostedClass(get->object()->analyzedType())) {
            const auto& names = klass->fields[static_cast<std::size_t>(get->member().field)].signalParameters;

            if (names.size() == parameters.defaults.size()) {
                parameters.names.assign(names.begin(), names.end());
            }
        }
    }

    // T44e: `range(start, end, step = 1)`.
    if (calleeVar && calleeVar->isRange() && parameters.defaults.size() == 3) {
        parameters.names = {"start", "end", "step"};
        parameters.defaults = {false, false, true};
    }

    // T44f: `assert(condition, message = "")`.
    if (calleeVar && calleeVar->isAssert() && parameters.defaults.size() == 2) {
        parameters.names = {"condition", "message"};
        parameters.defaults = {false, true};
    }

    // T64: the fields of a variant written by name are its parameters.
    if (calleeVar && !calleeVar->variantOf().empty() && m_enums) {
        if (const auto it = m_enums->find(calleeVar->variantOf()); it != m_enums->end() && it->second.layout) {
            const auto& variant = it->second.layout->variants[calleeVar->variantIndex()];

            if (variant.named && variant.fieldNames.size() == parameters.defaults.size()) {
                parameters.names.assign(variant.fieldNames.begin(), variant.fieldNames.end());
            }
        }
    }

    if (declaration) {
        parameters.declaredLabel = (constructed ? "`init` of " + quoted(constructed->type)
                                    : calleeVar ? quoted(nameOf(calleeVar->name()))
                                                : quoted(nameOf(declaration->name()))) +
                                   " is declared here";
    }

    const auto recordCall = [&](const Type& type) {
        if (!m_recorder) {
            return;
        }

        // T50: what the call calls, for the signature help.
        std::string name;

        if (constructed) {
            name = constructed->type.toString();
        }
        else if (calleeVar) {
            name = nameOf(calleeVar->name());
            name = name.substr(name.rfind("::") == std::string::npos ? 0 : name.rfind("::") + 2);
        }
        else if (get) {
            name = nameOf(get->name());
        }

        auto signature = SemanticRecorder::signature(name,
                                                     type,
                                                     declaration,
                                                     parameterOffset == 1,
                                                     declaration ? nullptr : native,
                                                     defaultsDeclaration(declaration));
        // T64: the names of the fields of a variant.
        for (std::size_t i = 0; i < parameters.names.size() && i < signature.signature.parameters.size(); ++i) {
            if (signature.signature.parameters[i].name.empty()) {
                signature.signature.parameters[i].name = parameters.names[i];
            }
        }

        // T44e: `range`, and the default values of the methods of the containers.
        if (calleeVar && calleeVar->isRange() && signature.signature.parameters.size() == 3) {
            signature.signature.parameters[2].defaultValue = "1";
        }

        if (calleeVar && calleeVar->isAssert() && signature.signature.parameters.size() == 2) {
            signature.signature.parameters[1].defaultValue = "\"\"";
        }

        if (get && get->member().kind == MemberAccess::Kind::Container && get->object()->analyzedType()) {
            for (const auto& method : containerMethods(*get->object()->analyzedType())) {
                for (std::size_t i = 0; method.name == nameOf(get->name()) && i < method.defaults.size() &&
                                        i < signature.signature.parameters.size();
                     ++i) {
                    if (method.defaults[i]) {
                        signature.signature.parameters[i].defaultValue = method.defaults[i];
                    }
                }
            }
        }

        m_recorder->call(expr, {std::move(signature)}, 0);
    };

    // T63: the argument of each parameter.
    const auto binding = bindArguments(expr, parameters, calleeName, declaration, *calleeType, true);

    if (!binding) {
        recordCall(*calleeType);
        analyzeArguments(expr);

        // T33: the type parameters are unknown, and so the type of the call.
        if (calleeType->isGeneric()) {
            expr.setErrorType();
        }
        else {
            expr.setAnalysis(calleeType->returnType(), std::nullopt);
        }

        return {};
    }

    expr.setParameterArguments(*binding);
    // The parameter of each argument.
    std::vector<std::size_t> parameterOf(static_cast<std::size_t>(argCount));

    for (std::size_t i = 0; i < parameterOf.size(); ++i) {
        parameterOf[i] = i;
    }

    bool leftOut = false;

    for (std::size_t p = 0; p < binding->size(); ++p) {
        if ((*binding)[p] == CallExpr::NO_ARGUMENT) {
            leftOut = true;
        }
        else {
            parameterOf[static_cast<std::size_t>((*binding)[p])] = p;
        }
    }

    // T63: `super.m()` calls the method of the base class without the table of the methods, where the default values
    // are computed (Compiler::flattenClass()).
    if (leftOut && get && get->member().kind == MemberAccess::Kind::Method && !get->member().isVirtual && declaration &&
        !declaration->isInitializer()) {
        auto diagnostic = Diagnostic::error("E0338", "a call through `super` must give every argument");
        diagnostic.primary = semantic::labelOn(expr, expr.paren(), "some arguments are left to their default values");

        if (declaration->signatureSpan()) {
            diagnostic.secondary.push_back(Label::at(*declaration->signatureSpan(), "declared here"));
        }

        diagnostic.notes.push_back("the default values are computed by the calls through the instance (`this." +
                                   nameOf(get->name()) + "(...)`)");
        diagnostic.help.push_back("give the missing arguments");
        report(std::move(diagnostic));
    }

    // T44e: `sort()` and `sorted()` without a function compare the elements.
    if (leftOut && get && get->member().kind == MemberAccess::Kind::Container &&
        (get->member().collection == CollectionMethod::Sort || get->member().collection == CollectionMethod::Sorted) &&
        get->object()->analyzedType()) {
        const auto& container = *get->object()->analyzedType();
        (void)checkElementConstraint(container, container.element(), *get->name(), TypeConstraint::Ordered);
    }

    // T33: a generic function called without type arguments: its type parameters from the arguments (analyzed by
    // inferCall()).
    const auto generic = *calleeType;
    std::map<RawString, Type> bindings;
    bool argumentsAnalyzed = false;
    // T35: also a generic method (`box.map(f)`).
    // T44e: also a method of a container (`xs.map(f)`). T78b: a generic method of a class of the host.
    const Expr* genericCallee = calleeVar ? static_cast<const Expr*>(calleeVar.get())
                                : get && (get->member().kind == MemberAccess::Kind::Method ||
                                          get->member().kind == MemberAccess::Kind::Container ||
                                          get->member().kind == MemberAccess::Kind::NativeMethod)
                                    ? get
                                    : nullptr;
    const auto genericName = calleeVar ? nameOf(calleeVar->name()) : get ? nameOf(get->name()) : std::string();

    if (calleeType->isGeneric() && genericCallee) {
        argumentsAnalyzed = true;
        // T35: the type arguments of a class are invariant: `var b : Box<int?> = Box(1);` takes them from the expected
        // type first.
        calleeType = inferCall(expr,
                               genericName,
                               generic,
                               expected,
                               bindings,
                               parameterOf,
                               constructed != nullptr || (calleeVar && !calleeVar->variantOf().empty()));
        if (!calleeType) {
            recordCall(generic);
            genericCallee->setErrorType();
            expr.setErrorType();
            return {};
        }

        genericCallee->setAnalysis(*calleeType, std::nullopt);

        if (m_recorder) {
            m_recorder->expressionAgain(*genericCallee);
        }

        // T82: the sum starts from a zero whose type is known here.
        if (get && get->member().kind == MemberAccess::Kind::Container &&
            get->member().collection == CollectionMethod::SumBy &&
            calleeType->returnType().kind() != VariableType::Int &&
            calleeType->returnType().kind() != VariableType::Real) {
            auto diagnostic = Diagnostic::error(
                "E0324", "`sumBy` adds numbers: its function gives " + quoted(calleeType->returnType()));
            diagnostic.primary = Label::at(get->name()->span(), "needs a function that gives an `int` or a `real`");
            diagnostic.help.push_back("add other values with `reduce`: `values.reduce(initial, (total, x) => ...)`");
            report(std::move(diagnostic));
            recordCall(*calleeType);
            expr.setErrorType();
            return {};
        }
    }

    // From here the type of the call is known (the return type), whatever the errors in the arguments.
    expr.setAnalysis(calleeType->returnType(), std::nullopt);
    recordCall(*calleeType);

    for (ikisize_t i = 0; i < argCount; ++i) {
        const auto& argument = *(*expr.arguments())[i];
        const auto parameterIndex = parameterOf[static_cast<std::size_t>(i)];
        const auto& parameterType = calleeType->parameters()[parameterIndex];
        const auto& argumentType = argumentsAnalyzed ? argument.analyzedType() : analyze(argument, parameterType);

        // T31: a library function that takes a string takes the value of an enum as its name (`io::println(c)`).
        const bool enumAsText = argumentType && argumentType->isEnum() &&
                                parameterType.kind() == VariableType::String && calleeSymbol &&
                                calleeSymbol->kind == Symbol::Kind::Native && calleeVar && calleeVar->native() &&
                                calleeVar->native()->convertsToText;
        // T33a: a printable value of a type known only at run time, by its text.
        const bool printableAsText =
            argumentType && calleeVar && isConvertedToText(calleeVar->native(), parameterType, *argumentType);
        // T32b.
        converted(argument, parameterType);

        // U05: the path of a resource given to a native function or to the constructor of a class of the host.
        if (!declaration && native && parameterIndex + nativeOffset < native->parameters.size()) {
            const auto& parameter = native->parameters[parameterIndex + nativeOffset];

            if (parameter.resource) {
                resolveResource(argument);
            }

            if (parameter.regex) {
                checkRegex(argument);
            }
        }

        if (argumentType && !isAssignable(parameterType, *argumentType) && !enumAsText && !printableAsText) {
            auto diagnostic = semantic::mismatchedTypes(
                "E0300", semantic::labelOn(argument, expr.paren()), parameterType, *argumentType);
            if (declaration && declaration->parameters() &&
                parameterIndex + parameterOffset < declaration->parameters()->size()) {
                const auto& parameter = (*declaration->parameters())[parameterIndex + parameterOffset].first;
                diagnostic.secondary.push_back(
                    Label::at(parameter->span(), "parameter " + quoted(nameOf(parameter)) + " declared here"));
            }

            diagnostic.notes.push_back(
                expr.argumentName(static_cast<std::size_t>(i))
                    ? "argument " + quoted(nameOf(expr.argumentName(static_cast<std::size_t>(i)))) + " of the call"
                    : "argument " + std::to_string(i + 1) + " of the call");
            if (!bindings.empty()) {
                diagnostic.notes.push_back("the type of " + quoted(genericName) + " is " + quoted(generic) + ", with " +
                                           bindingsText(generic, bindings));
            }

            report(std::move(diagnostic));
        }
    }

    return {};
}

void ExpressionAnalyzer::analyzeOverloadedCall(const CallExpr& expr, const VariableExpr& callee, const Symbol& symbol)
{
    analyzeOverloadedCall(
        expr, callee, callee.name(), symbol.overloads, false, [&](const NativeFunction* overload, const Type& type) {
            if (overload) {
                callee.setNative(overload);
                callee.setAnalysis(type, std::nullopt);
            }
            else {
                callee.setErrorType();
            }
        });
}

void ExpressionAnalyzer::analyzeOverloadedCall(const CallExpr& expr,
                                               const Expr& callee,
                                               const std::shared_ptr<Token>& name,
                                               const std::vector<const NativeFunction*>& overloads,
                                               bool method,
                                               const std::function<void(const NativeFunction*, const Type&)>& chosen)
{
    // The callee is not analyzed by itself (it has no type until an overload is chosen).
    ++m_visitedNodes;
    expr.setParameterArguments({});
    const auto argCount = expr.arguments() ? expr.arguments()->size() : 0;
    const auto calleeName = (method ? "method " : "function ") + quoted(nameOf(name));
    // T58: the parameters of an overload as the call gives them (without the value of a method).
    const auto typeOf = [method](const NativeFunction* overload) {
        return method ? methodType(overload->type) : overload->type;
    };
    const std::size_t offset = method ? 1 : 0;

    // T63: the arguments of the parameters of each overload (none when they do not fit it), and the parameter of each
    // argument.
    struct Candidate
    {
        const NativeFunction* overload;
        Type type;
        std::optional<std::vector<int>> binding;
        std::vector<std::size_t> parameterOf;
    };
    std::vector<Candidate> candidates;

    for (const auto* overload : overloads) {
        Candidate candidate{overload, typeOf(overload), std::nullopt, {}};
        const auto arity = candidate.type.parameters().size();
        candidate.binding = bindArguments(
            expr, callParameters(nullptr, offset, overload, arity), calleeName, nullptr, candidate.type, false);
        if (candidate.binding) {
            candidate.parameterOf.resize(argCount);

            for (std::size_t i = 0; i < argCount; ++i) {
                candidate.parameterOf[i] = i;
            }

            for (std::size_t p = 0; p < candidate.binding->size(); ++p) {
                if ((*candidate.binding)[p] != CallExpr::NO_ARGUMENT) {
                    candidate.parameterOf[static_cast<std::size_t>((*candidate.binding)[p])] = p;
                }
            }
        }

        candidates.push_back(std::move(candidate));
    }

    for (std::size_t i = 0; i < argCount; ++i) {
        const auto& argument = *(*expr.arguments())[i];
        // T56: an anonymous function takes its type from the overloads when they all have the same function type
        // there.
        std::optional<Type> expected;

        if (argument.type() == Expr::Type::FUNCTION) {
            for (const auto& candidate : candidates) {
                if (!candidate.binding || candidate.type.isGeneric()) {
                    continue;
                }

                const auto& parameter = candidate.type.parameters()[candidate.parameterOf[i]];

                if (!expected) {
                    expected = parameter;
                }
                else if (*expected != parameter) {
                    expected.reset();
                    break;
                }
            }

            if (expected && !expected->isFunction()) {
                expected.reset();
            }
        }

        analyze(argument, expected);
    }

    // T50: every overload, for the signature help; the chosen one is active.
    const auto recordCall = [&](std::size_t active) {
        if (!m_recorder) {
            return;
        }

        std::vector<SemanticRecorder::Signature> signatures;

        for (const auto* overload : overloads) {
            signatures.push_back(SemanticRecorder::signature(
                method ? nameOf(name) : overload->name, typeOf(overload), nullptr, false, overload));
        }

        m_recorder->call(expr, std::move(signatures), active);
        m_recorder->expression(callee);
    };

    std::vector<Type> argumentTypes;

    if (expr.arguments()) {
        for (const auto& argument : *expr.arguments()) {
            if (!argument->analyzedType()) {
                // An argument with an error: no overload can be chosen, and nothing more is reported.
                chosen(nullptr, Type());
                expr.setErrorType();
                recordCall(0);
                return;
            }

            argumentTypes.push_back(*argument->analyzedType());
        }
    }

    // The types of the parameters of a candidate as the call gives them (a default value has the type of its
    // parameter).
    const auto typesFor = [&](const Candidate& candidate, const std::vector<Type>& types) {
        auto result = candidate.type.parameters();

        for (std::size_t i = 0; i < types.size(); ++i) {
            result[candidate.parameterOf[i]] = types[i];
        }

        return result;
    };
    const auto choose = [&](std::size_t i, const Type& type) {
        chosen(candidates[i].overload, type);
        expr.setAnalysis(type.returnType(), std::nullopt);
        expr.setParameterArguments(*candidates[i].binding);
        recordCall(i);
        // U05: the paths of the resources given to it.
        const auto& parameters = candidates[i].overload->parameters;

        for (std::size_t a = 0; a < argCount; ++a) {
            const std::size_t p = candidates[i].parameterOf[a] + offset;

            if (p < parameters.size() && parameters[p].resource) {
                resolveResource(*(*expr.arguments())[a]);
            }

            if (p < parameters.size() && parameters[p].regex) {
                checkRegex(*(*expr.arguments())[a]);
            }
        }
    };

    // An exact match; else (T31) the values of enums as their names, strings (`io::println(Color::Red)`), for the
    // functions that convert their arguments to text (T33b: not `strings::length(Color::Red)`).
    for (const bool enumAsText : {false, true}) {
        auto types = argumentTypes;

        if (enumAsText) {
            bool anyEnum = false;

            for (auto& type : types) {
                if (type.isEnum()) {
                    type = Type(VariableType::String);
                    anyEnum = true;
                }
            }

            if (!anyEnum) {
                break;
            }
        }

        for (std::size_t i = 0; i < candidates.size(); ++i) {
            const auto* overload = candidates[i].overload;

            if (candidates[i].binding && (!enumAsText || overload->convertsToText) &&
                candidates[i].type.parameters() == typesFor(candidates[i], types)) {
                choose(i, candidates[i].type);
                return;
            }
        }
    }

    // T33b: else a generic overload whose type parameters the arguments give, with their constraints.
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (!candidates[i].binding) {
            continue;
        }

        if (const auto type = matchGenericOverload(candidates[i].type, typesFor(candidates[i], argumentTypes))) {
            choose(i, *type);
            return;
        }
    }

    // T33a: else a printable value of a type known only at run time (a union, a `T : printable`), by its text.
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto* overload = candidates[i].overload;

        if (!candidates[i].binding || !overload->convertsToText || candidates[i].type.isGeneric()) {
            continue;
        }

        const auto& parameters = candidates[i].type.parameters();
        const auto given = typesFor(candidates[i], argumentTypes);
        bool matches = true;

        for (std::size_t j = 0; j < parameters.size() && matches; ++j) {
            matches = parameters[j] == given[j] || isConvertedToText(overload, parameters[j], given[j]);
        }

        if (matches) {
            choose(i, candidates[i].type);
            return;
        }
    }

    // T90: else the int literals as reals (`math::max(1, 2.5)`), when only one overload takes them so.
    std::optional<std::size_t> withLiterals;
    std::optional<Type> literalsType;
    bool severalOverloads = false;

    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (!candidates[i].binding || candidates[i].type.isGeneric()) {
            continue;
        }

        const auto& parameters = candidates[i].type.parameters();
        bool matches = true;

        for (std::size_t a = 0; a < argCount && matches; ++a) {
            const auto& parameter = parameters[candidates[i].parameterOf[a]];
            matches = parameter == argumentTypes[a] ||
                      (intLiteral(*(*expr.arguments())[a]) && takesIntLiteralAsReal(parameter));
        }

        if (matches) {
            severalOverloads = withLiterals.has_value();
            withLiterals = i;
        }
    }

    // The same for a generic one, with every literal a real (`math::max(x, 0)` with `x` a real).
    if (!withLiterals) {
        auto types = argumentTypes;

        for (std::size_t a = 0; a < argCount; ++a) {
            if (intLiteral(*(*expr.arguments())[a])) {
                types[a] = Type(VariableType::Real);
            }
        }

        for (std::size_t i = 0; i < candidates.size() && types != argumentTypes; ++i) {
            if (!candidates[i].binding) {
                continue;
            }

            if (auto type = matchGenericOverload(candidates[i].type, typesFor(candidates[i], types))) {
                severalOverloads = withLiterals.has_value();
                withLiterals = i;
                literalsType = std::move(type);
            }
        }
    }

    if (withLiterals && !severalOverloads) {
        const auto type = literalsType.value_or(candidates[*withLiterals].type);

        for (std::size_t a = 0; a < argCount; ++a) {
            expectLiteral(*(*expr.arguments())[a], type.parameters()[candidates[*withLiterals].parameterOf[a]]);
        }

        choose(*withLiterals, type);
        return;
    }

    // T63: the names of the arguments fit no overload.
    const bool anyBinding =
        std::any_of(candidates.begin(), candidates.end(), [](const Candidate& c) { return c.binding.has_value(); });
    if (expr.hasNamedArguments() && !anyBinding) {
        const auto& first = candidates.front();
        std::ignore = bindArguments(expr,
                                    callParameters(nullptr, offset, first.overload, first.type.parameters().size()),
                                    calleeName,
                                    nullptr,
                                    first.type,
                                    true);
    }
    else {
        report(semantic::noMatchingOverload(expr, name, overloads, argumentTypes, method));
    }

    chosen(nullptr, Type());
    expr.setErrorType();
    recordCall(0);
}
