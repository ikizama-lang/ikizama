// Compiler: the functions: declared, anonymous (T56), their default values (T63).
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/narrowing.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/common/opwriter.h>

#include <algorithm>
#include <utility>
#include <cassert>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

void Compiler::writeImplicitReturn(ikisize_t line)
{
    // Always emitted, even after an explicit `return`: a branch (e.g. an `if` without `else` ending with
    // `return`) may still reach the end of the code. The value is pushed explicitly so that the locals left
    // on the stack are never returned by mistake.
    OpConstantWriter(chunk(), line, createConstant()).write();
    OpReturnWriter(chunk(), line).write();
}

Variant Compiler::visit(const FunDeclarationStmt& stmt)
{
    assert(!!stmt.name());
    assert(!!stmt.body());

    // The Function object (and its closure) was created by beforeBlockStatement(): functions are declared only
    // directly in a block.
    const auto pending = m_pendingFunctions.find(&stmt);

    if (pending == m_pendingFunctions.end()) {
        if (m_tolerant) {
            return Variant();
        }

        throw InternalCompilerError("code generation", "function declared outside of a block", stmt.name());
    }

    const auto fn = pending->second.function;
    const auto stackSizeAtCreation = pending->second.stackSizeAtCreation;
    const auto hasClosure = pending->second.hasClosure;
    m_pendingFunctions.erase(pending);

    std::vector<std::optional<Type>> parameterTypes;

    if (stmt.parameters()) {
        for (const auto& [paramToken, paramType] : *stmt.parameters()) {
            parameterTypes.push_back(paramType.isUnresolved() ? std::nullopt : std::optional(paramType));
        }
    }

    compileFunctionBody(stmt, fn, parameterTypes);

    // The closure was created earlier (see BlockFunctions): it can only capture slots that existed then. A redefined
    // function (E0201) has no closure: what it captures does not matter.
    for (const auto& upvalue : fn->upvalues()) {
        if (hasClosure && upvalue.isLocal && upvalue.index >= stackSizeAtCreation) {
            throw InternalCompilerError("code generation",
                                        "function `" + semantic::nameOf(stmt.name()) +
                                            "` captures a variable declared after its closure is created",
                                        stmt.name());
        }
    }

    return Variant();
}

void Compiler::compileFunctionBody(const FunDeclarationStmt& stmt,
                                   const std::shared_ptr<Function>& fn,
                                   const std::vector<std::optional<Type>>& parameterTypes,
                                   const FunctionExpr* anonymous,
                                   bool inferReturn)
{
    // Save outer compiler state and switch to inner
    auto outerFunction = m_function;
    auto outerEnv = m_env;
    auto outerContext = m_currentContext;

    m_function = fn;
    // T53: the identity of the function across compilations (the enclosing function, the scope, the name, and which
    // one of the functions with that name there).
    {
        const auto& written =
            stmt.isAnonymous() || !stmt.name() ? RawString("<lambda>") : RawString(stmt.name()->lexeme().toString());
        const auto part = stmt.memberOf().empty() ? outerEnv->prefix() + written : stmt.memberOf() + "::" + written;
        const auto& parent = outerFunction->debugInfo().id;
        auto id = parent.empty() ? part : parent + "/" + part;

        if (const auto occurrence = ++m_functionIds[id]; occurrence > 1) {
            id += "#" + std::to_string(occurrence);
        }

        fn->debugInfo().id = std::move(id);
        // T53b.
        fn->debugInfo().declaration = stmt.name() && !stmt.isAnonymous() ? stmt.name()->span() : stmt.span();
    }
    // break/continue never cross a function (the parser checks it).
    auto outerLoops = std::exchange(m_loops, {});
    // T42: nor do the handlers of the `try` statements around (a function runs later, with its own).
    auto outerTries = std::exchange(m_tries, {});
    // T32: a function does not see the narrowings of the enclosing code (it can run after they end).
    auto outerNarrowings = std::exchange(m_narrowings, ExpressionAnalyzer::Narrowings(1));
    const auto* outerDeclaration = m_currentDeclaration;
    m_currentDeclaration = &stmt;
    // Function boundary: linked to the enclosing env so captured variables can be resolved,
    // but the boundary stops stack-index accumulation so locals stay frame-relative.
    // A method (T34a) is declared in the scope of the members of its class, but its body sees the names of the scope
    // of the class: the members are reached only through `this`.
    const auto lexicalEnv =
        (stmt.isMethod() || stmt.isStaticMember()) && outerEnv->enclosing() ? outerEnv->enclosing() : outerEnv;
    m_env = std::make_shared<Environment>(lexicalEnv, true);
    m_currentContext = std::make_shared<FunctionContext>(FunctionContext{fn, lexicalEnv, outerContext, &stmt});

    if (m_recorder) {
        // The parameters are visible in the signature and in the body (the span of a method is its signature).
        const auto bodySpan = stmt.body() ? stmt.body()->span() : stmt.span();
        m_recorder->scope(m_env,
                          SemanticRecorder::ScopeKind::Function,
                          bodySpan.length() > 0 ? stmt.span().to(bodySpan) : stmt.span());
    }

    // T33: the type parameters, types in the scope of the function (no slot).
    for (std::size_t i = 0; i < stmt.typeParameterTypes().size() && i < stmt.typeParameters().size(); ++i) {
        if (auto* symbol =
                define(Symbol::Kind::TypeParameter, stmt.typeParameters()[i].name, stmt.typeParameterTypes()[i], 0)) {
            symbol->used = true;
        }
    }

    recordTypeParameterNames(stmt.typeNames());

    // Define parameters as locals starting at index 0
    if (stmt.parameters()) {
        const auto count = stmt.parameters()->size();

        for (std::size_t i = 0; i < count; ++i) {
            m_env->incStack(chunk());
        }

        // T63: the prologue of the default values, each one in the scope of the parameters before it; a method other
        // than `init` has it in its hidden method `$m` (addDefaultsMethod()).
        const bool prologue = !stmt.isMethod() || stmt.isInitializer() || stmt.isDefaultsMethod();

        for (std::size_t i = 0; i < count; ++i) {
            const auto& token = (*stmt.parameters())[i].first;
            const auto type = i < parameterTypes.size() ? parameterTypes[i] : std::nullopt;

            if (prologue && i < stmt.defaults().size() && stmt.defaults()[i]) {
                compileDefaultValue(stmt, i, type);
            }

            auto* symbol = define(Symbol::Kind::Parameter, token, type, static_cast<ikisize_t>(i));

            // U23.
            if (symbol && stmt.hasFollowedParameters() && type && !type->typeArguments().empty()) {
                symbol->followedType = type->typeArguments().front();
            }
        }
    }

    // T43: a generator function: after the default values of its parameters, its frame becomes the generator.
    if (compilingGenerator()) {
        OpGeneratorWriter(chunk(), stmt.name() ? stmt.name()->line() : chunk().currentLine(), GeneratorOperation::Start)
            .write();
    }

    // The closing brace of the body: position of the implicit return and of the missing-return error.
    std::shared_ptr<Token> endOfBodyToken;

    if (stmt.body() && stmt.body()->type() == Stmt::Type::Block) {
        endOfBodyToken = std::static_pointer_cast<BlockStmt>(stmt.body())->closingBrace();
    }

    // Compile body
    try {
        if (anonymous && anonymous->isShort()) {
            // T56: `(x) => value`: returns the value (dropped when the function returns `none`).
            compileShortBody(*anonymous, inferReturn);
        }
        else if (stmt.jsonMethod()) {
            // T44d.
            compileJsonMethod(stmt);
        }
        else if (stmt.derived()) {
            // T34c: `this` (and `other`), the Derive instruction on the fields of the class (the inherited ones first).
            const auto line = stmt.name()->line();
            const auto operation = *stmt.derived();
            const auto klass = m_classes.find(stmt.methodOf());
            const auto fields = klass != m_classes.end() ? klass->second.fields.size() : 0;
            OpLocalVariableWriter(chunk(), line, 0).write();

            if (operation == DeriveOperation::Equals || operation == DeriveOperation::Compare) {
                OpLocalVariableWriter(chunk(), line, 1).write();
            }

            OpDeriveWriter(chunk(), line, operation, static_cast<ikisize_t>(fields)).write();
            OpReturnWriter(chunk(), line).write();

            for (const auto& [name, symbol] : m_env->symbols()) {
                symbol.used = true;
            }
        }
        else if (stmt.body()->type() == Stmt::Type::Block) {
            auto blockStmt = std::static_pointer_cast<BlockStmt>(stmt.body());
            assert(!!blockStmt);

            // The body shares the scope of the parameters: redeclaring a parameter is an error, not shadowing.
            const auto blockFunctions = declareBlockFunctions(blockStmt->statements());

            for (std::size_t i = 0; i < blockStmt->statements()->size(); ++i) {
                beforeBlockStatement(blockFunctions, i);
                compile((*blockStmt->statements())[i]);
            }

            warnUnreachable(*blockStmt->statements());
        }
        else {
            compile(stmt.body());
        }

        warnUnused(*m_env);

        // T43: a generator function returns its generator (at Start).
        if (stmt.body() && !stmt.derived() && !stmt.jsonMethod() && stmt.returnType().kind() != VariableType::None &&
            !stmt.isInitializer() && !stmt.returnType().isUnresolved() && !compilingGenerator() &&
            !diverges(*stmt.body())) {
            const auto returnType = semantic::quoted(stmt.returnType());
            const auto what = stmt.isAnonymous() ? std::string("the anonymous function")
                                                 : "function " + semantic::quoted(semantic::nameOf(stmt.name()));
            auto diagnostic =
                Diagnostic::error("E0400", what + " must return a value of type " + returnType + " on all paths");
            diagnostic.primary = Label::at((endOfBodyToken ? endOfBodyToken : stmt.name())->span(),
                                           "the end of the function can be reached without a `return`");
            if (stmt.returnTypeSpan()) {
                diagnostic.secondary.push_back(
                    Label::at(*stmt.returnTypeSpan(), "expected " + returnType + " because of the return type"));
            }

            diagnostic.notes.push_back(
                "the check is conservative: an `if` counts only with an `else`, a loop only "
                "when its condition is always `true` and it has no `break`");
            diagnostic.help.push_back("add a `return` at the end of the function");
            report(std::move(diagnostic));
        }
    } catch (...) {
        m_function = outerFunction;
        m_env = outerEnv;
        m_currentContext = outerContext;
        m_currentDeclaration = outerDeclaration;
        m_loops = std::move(outerLoops);
        m_tries = std::move(outerTries);
        m_narrowings = std::move(outerNarrowings);
        throw;
    }

    if (stmt.isInitializer()) {
        // T34a: `init` returns the instance, its first parameter.
        const auto line = endOfBodyToken ? endOfBodyToken->line() : chunk().currentLine();
        OpLocalVariableWriter(chunk(), line, 0).write();
        OpReturnWriter(chunk(), line).write();
    }
    else {
        writeImplicitReturn(endOfBodyToken ? endOfBodyToken->line() : chunk().currentLine());
    }

    closeLocals(nullptr, m_function.get());

    // Restore outer compiler state
    m_function = outerFunction;
    m_env = outerEnv;
    m_currentContext = outerContext;
    m_currentDeclaration = outerDeclaration;
    m_loops = std::move(outerLoops);
    m_tries = std::move(outerTries);
    m_narrowings = std::move(outerNarrowings);
}

void Compiler::compileDefaultValue(const FunDeclarationStmt& stmt,
                                   std::size_t parameter,
                                   const std::optional<Type>& type)
{
    const auto& value = stmt.defaults()[parameter];
    const auto& token = (*stmt.parameters())[parameter].first;
    // The mask of CallWithDefaults has 32 bits (`this` is the first parameter of a method).
    constexpr std::size_t MAX_PARAMETER = 31;

    if (parameter > MAX_PARAMETER) {
        const auto first = stmt.isMethod() ? MAX_PARAMETER : MAX_PARAMETER + 1;
        auto diagnostic = Diagnostic::error(
            "E0339",
            "a parameter with a default value must be one of the first " + std::to_string(first) + " parameters");
        diagnostic.primary =
            Label::at(token->span(), "parameter " + std::to_string(parameter + (stmt.isMethod() ? 0 : 1)));
        diagnostic.help.push_back("pass the values of the other parameters in a class or a list");
        report(std::move(diagnostic));
        return;
    }

    // `GotoIfArgument i end; <value>; LocalVariableSet i; Pop; end:`.
    const auto line = token->line();
    const auto jump = chunk().codeSize();
    OpGotoIfArgumentWriter(chunk(), line, static_cast<ikisize_t>(parameter), 0).write();
    const auto& valueType = compile(value, type);

    if (valueType && type && !isAssignable(*type, *valueType)) {
        auto diagnostic = semantic::mismatchedTypes("E0300", semantic::labelOn(*value, token), *type, *valueType);
        diagnostic.secondary.push_back(Label::at(token->span(), "expected due to the type of the parameter"));
        diagnostic.notes.push_back("the default value of the parameter " + semantic::quoted(semantic::nameOf(token)));
        report(std::move(diagnostic));
    }

    OpLocalVariableSetWriter(chunk(), line, static_cast<ikisize_t>(parameter)).write();
    OpPopWriter(chunk(), line).write();
    m_env->decStack(chunk());
    OpGotoIfArgumentWriter(chunk(), line, static_cast<ikisize_t>(parameter), chunk().codeSize()).writeOnlyCodeAt(jump);
}

namespace {

// T56: whether a type mentions one of the type parameters (by their unique names).
bool mentionsAny(const Type& type, const std::set<RawString>& parameters)
{
    if (parameters.empty()) {
        return false;
    }

    switch (type.kind()) {
        case VariableType::TypeParameter:
            return parameters.contains(type.classId());
        case VariableType::Function:
            return mentionsAny(type.returnType(), parameters) ||
                   std::any_of(type.parameters().begin(), type.parameters().end(), [&](const Type& parameter) {
                       return mentionsAny(parameter, parameters);
                   });
        case VariableType::List:
        case VariableType::Set:
        case VariableType::Deque:
        case VariableType::Heap:
        case VariableType::Generator:
            return mentionsAny(type.element(), parameters);
        case VariableType::Map:
            return mentionsAny(type.key(), parameters) || mentionsAny(type.value(), parameters);
        case VariableType::Tuple:
            return std::any_of(type.elements().begin(), type.elements().end(), [&](const Type& element) {
                return mentionsAny(element, parameters);
            });
        case VariableType::Union: {
            const auto members = type.members();
            return std::any_of(
                members.begin(), members.end(), [&](const Type& member) { return mentionsAny(member, parameters); });
        }
        default:
            return false;
    }
}

} // namespace

std::optional<Type> Compiler::compileFunctionExpr(const FunctionExpr& expr,
                                                  const std::optional<Type>& expected,
                                                  const std::set<RawString>& unknown)
{
    // Once per node: an expression can be analyzed again (the facts of a condition).
    if (const auto it = m_functionExprs.find(&expr); it != m_functionExprs.end()) {
        return it->second.type;
    }

    const auto& declaration = *expr.declaration();
    const auto count = declaration.parameters() ? declaration.parameters()->size() : 0;
    // The expected function type gives the types left out, where it knows them.
    const bool fits =
        expected && expected->isFunction() && !expected->isGeneric() && expected->parameters().size() == count;
    const auto known = [&unknown](const Type& type) {
        return !mentionsAny(type, unknown);
    };

    bool failed = false;
    std::vector<std::optional<Type>> parameterTypes;
    std::vector<Type> signature;

    for (std::size_t i = 0; i < count; ++i) {
        auto& [token, type] = (*declaration.parameters())[i];
        const bool typed = i < expr.typedParameters().size() && expr.typedParameters()[i];

        if (typed) {
            // Resolved by resolveTypes().
            parameterTypes.push_back(type.isUnresolved() ? std::nullopt : std::optional(type));
        }
        else if (fits && known(expected->parameters()[i])) {
            type = expected->parameters()[i];
            parameterTypes.push_back(type);
        }
        else {
            const auto name = semantic::nameOf(token);
            auto diagnostic =
                Diagnostic::error("E0327", "cannot infer the type of the parameter " + semantic::quoted(name));
            diagnostic.primary = Label::at(token->span(), "no type written, and none expected here");

            if (expected && expected->isFunction() && !fits) {
                diagnostic.notes.push_back("the expected type is " + semantic::quoted(*expected) + ", with " +
                                           std::to_string(expected->parameters().size()) + " parameter" +
                                           (expected->parameters().size() == 1 ? "" : "s"));
            }
            else if (fits) {
                diagnostic.notes.push_back("the expected type " + semantic::quoted(*expected) +
                                           " does not give it yet");
            }
            else {
                diagnostic.notes.push_back(
                    "the types of the parameters can be left out only where a function type is "
                    "expected (an argument, a variable with its type)");
            }

            diagnostic.help.push_back("write its type: `" + name + " : int`");
            report(std::move(diagnostic));
            parameterTypes.push_back(std::nullopt);
            failed = true;
        }

        if (parameterTypes.back()) {
            signature.push_back(*parameterTypes.back());
        }
    }

    std::optional<Type> returnType;
    bool infer = false;

    if (expr.typedReturn()) {
        if (declaration.returnType().isUnresolved()) {
            failed = true;
        }
        else {
            returnType = declaration.returnType();
        }
    }
    else if (fits && known(expected->returnType())) {
        returnType = expected->returnType();
    }
    else if (expr.isShort()) {
        infer = true;
    }
    else {
        returnType = Type(VariableType::None);
    }

    declaration.setReturnType(returnType.value_or(Type()));

    auto fn = std::make_shared<Function>(Function::Type::Function,
                                         semantic::nameOf(declaration.name()),
                                         returnType.value_or(Type()),
                                         static_cast<ikisize_t>(count));
    compileFunctionBody(declaration, fn, parameterTypes, &expr, infer);

    if (infer) {
        returnType = fn->returnType();

        if (expr.expression()->hasErrorType()) {
            failed = true;
        }
    }

    std::optional<Type> type;

    if (!failed && returnType) {
        type = Type::function(std::move(signature), *returnType);
    }

    m_functionExprs[&expr] = CompiledFunctionExpr{fn, type};
    return type;
}

void Compiler::compileShortBody(const FunctionExpr& expr, bool inferReturn)
{
    const auto& returnType = function()->returnType();
    const bool discarded = !inferReturn && returnType.kind() == VariableType::None;
    const auto& value = expr.expression();
    // T53: the value is the statement of the function, for the debugger.
    const auto codeStart = static_cast<ikisize_t>(chunk().codeSize());
    const auto& valueType = compile(
        value, inferReturn || discarded || returnType.isUnresolved() ? std::nullopt : std::optional(returnType));
    const auto line = value->line();
    recordStatement(*function(), codeStart, line, value->span());

    if (inferReturn) {
        // An error gives `none` (the function has the Error type, see compileFunctionExpr()).
        function()->setReturnType(valueType.value_or(Type()));
        expr.declaration()->setReturnType(function()->returnType());
    }
    else if (discarded) {
        // `(x) => io::println(x)` where a `(int) -> none` is expected: the value is dropped.
        OpPopWriter(chunk(), line).write();
        m_env->decStack(chunk());
        return;
    }
    else if (valueType && !isAssignable(returnType, *valueType) && !expr.boundTo().empty()) {
        // U18: the value of a binding.
        auto diagnostic =
            semantic::mismatchedTypes("E0300", semantic::labelOn(*value, expr.start()), returnType, *valueType);
        diagnostic.notes.push_back(expr.boundTo() + " is of type " + semantic::quoted(returnType));
        report(std::move(diagnostic));
    }
    else if (valueType && !isAssignable(returnType, *valueType)) {
        auto diagnostic =
            semantic::mismatchedTypes("E0401", semantic::labelOn(*value, expr.arrow()), returnType, *valueType);
        diagnostic.notes.push_back("the expected type of the function returns " + semantic::quoted(returnType));
        report(std::move(diagnostic));
    }

    emitReturn(line, "`=>`", value->span());
    m_env->decStack(chunk());
}

Variant Compiler::visit(const FunctionExpr& expr)
{
    // T56: the closure of the function compiled by the analysis.
    const auto it = m_functionExprs.find(&expr);

    if (it == m_functionExprs.end()) {
        if (!m_tolerant) {
            throw InternalCompilerError("code generation", "anonymous function not compiled", expr.start());
        }

        OpConstantWriter(chunk(), expr.line(), createConstant()).write();
        m_env->incStack(chunk());
        return Variant();
    }

    // T32a: a name of an arm of a `match` expression captured with its placeholder slot: now the real one.
    const auto& upvalues = it->second.function->upvalues();

    for (std::size_t i = 0; i < upvalues.size(); ++i) {
        if (upvalues[i].isLocal && upvalues[i].index >= ARM_SLOT_PLACEHOLDER) {
            const auto name = static_cast<std::size_t>(upvalues[i].index - ARM_SLOT_PLACEHOLDER);
            it->second.function->setUpvalueSlot(static_cast<ikisize_t>(i), m_armNames.at(name)->stackIndex);
        }
    }

    auto fnConstant = createConstant(
        std::shared_ptr<Function>(it->second.function), chunk().constantObjects(), IkiObjectType::Function);
    OpClosureWriter(chunk(), expr.line(), fnConstant).write();
    m_env->incStack(chunk());
    return Variant();
}
