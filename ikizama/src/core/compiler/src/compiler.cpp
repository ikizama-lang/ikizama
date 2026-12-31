#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/narrowing.h>
#include <ikizama/core/compiler/compileexception.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/diagnostics.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/common/opwriter.h>

#include <algorithm>
#include <utility>
#include <cassert>
#include <limits>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

Compiler::Compiler() : Compiler(CompilerOptions{})
{
}

Compiler::Compiler(CompilerOptions options)
    : m_function(std::make_shared<Function>(Function::Type::Script, "main", Type(), 0))
    , m_env(std::make_shared<Environment>())
    , m_options(std::move(options))
{
}

void Compiler::warn(Diagnostic diagnostic)
{
    if (!m_options.isWarningEnabled(diagnostic.code)) {
        return;
    }

    if (m_options.warningsAsErrors) {
        diagnostic.severity = Severity::Error;
        diagnostic.notes.push_back("warnings are treated as errors (`-W error`)");
    }

    report(std::move(diagnostic));
}

void Compiler::closeLocals(const Environment* env, Function* function)
{
    std::erase_if(m_openLocals, [&](const OpenLocal& local) {
        if (env ? !env->symbols().contains(local.symbol->key) || &env->symbols().at(local.symbol->key) != local.symbol
                : local.function != function) {
            return false;
        }

        const auto& symbol = *local.symbol;
        auto name = symbol.key;

        // The members of a module (T26) are named `$<index>::...`: the prefix is not shown.
        if (name.starts_with("$")) {
            if (const auto separator = name.find("::"); separator != RawString::npos) {
                name = name.substr(separator + 2);
            }
        }

        if (symbol.stackIndex >= 0 && symbol.stackIndex < ARM_SLOT_PLACEHOLDER && !name.empty() &&
            !name.starts_with("$") && symbol.type && !symbol.external) {
            local.function->debugInfo().locals.push_back(
                Function::DebugInfo::Local{name,
                                           symbol.stackIndex,
                                           local.start,
                                           static_cast<ikisize_t>(local.function->chunk().codeSize()),
                                           *symbol.type});
        }

        return true;
    });

    if (!env) {
        std::stable_sort(function->debugInfo().locals.begin(),
                         function->debugInfo().locals.end(),
                         [](const auto& a, const auto& b) { return a.start < b.start; });
    }
}

void Compiler::warnUnused(const Environment& env)
{
    // T53: the locals of a block end with it; the ones of a function (its parameters and the variables of its body) and
    // of the script with its code.
    if (!env.isFunctionBoundary() && env.enclosing()) {
        closeLocals(&env, nullptr);
    }

    // At the end of a scope (T17). A leading underscore marks a name as intentionally unused.
    for (const auto& [name, symbol] : env.symbols()) {
        // The members of a namespace (T25) are named `geo::area`: the underscore goes on the last part.
        // The members of a module (T26) are named `$<index>::...`: the prefix is not shown. Exported names may be
        // used by other programs: not reported.
        const auto shown = name.starts_with("$") ? name.substr(name.find("::") + 2) : name;
        const auto separator = shown.rfind("::");
        const auto prefix = separator == RawString::npos ? RawString() : shown.substr(0, separator + 2);
        const auto shortName = shown.substr(prefix.size());
        // The members of an exported namespace are exported too (T28: a library is used by other programs).
        bool inExportedNamespace = false;

        for (auto end = name.find("::"); end != RawString::npos && !inExportedNamespace;
             end = name.find("::", end + 2)) {
            const auto it = env.symbols().find(name.substr(0, end));
            inExportedNamespace =
                it != env.symbols().end() && it->second.kind == Symbol::Kind::Namespace && it->second.exported;
        }

        if (inExportedNamespace || shortName.starts_with("_") || !symbol.declToken ||
            symbol.kind == Symbol::Kind::Namespace || symbol.kind == Symbol::Kind::Native ||
            symbol.kind == Symbol::Kind::Alias || symbol.kind == Symbol::Kind::Class ||
            symbol.kind == Symbol::Kind::TypeAlias || symbol.kind == Symbol::Kind::Enum ||
            symbol.kind == Symbol::Kind::EnumFunction || symbol.kind == Symbol::Kind::Field ||
            symbol.kind == Symbol::Kind::Variant || symbol.kind == Symbol::Kind::TypeParameter || shortName == "this" ||
            symbol.exported || m_tests.contains(symbol.declToken.get())) {
            continue;
        }

        const auto quotedName = semantic::quoted(shown);
        const auto underscore =
            "if this is intentional, prefix it with an underscore: `" + prefix + "_" + shortName + "`";

        if (!symbol.used) {
            Diagnostic diagnostic;

            switch (symbol.kind) {
                case Symbol::Kind::Constant:
                    diagnostic = Diagnostic::warning("W0001", "unused constant " + quotedName);
                    break;
                case Symbol::Kind::Variable:
                    diagnostic =
                        symbol.reassigned
                            ? Diagnostic::warning("W0001", "variable " + quotedName + " is assigned to, but never used")
                            : Diagnostic::warning("W0001", "unused variable " + quotedName);
                    break;
                case Symbol::Kind::Parameter:
                    diagnostic = Diagnostic::warning("W0002", "unused parameter " + quotedName);
                    break;
                case Symbol::Kind::Function:
                    diagnostic = Diagnostic::warning("W0003", "function " + quotedName + " is never used");

                    if (symbol.usedRecursively) {
                        diagnostic.notes.push_back("calls inside the function itself (recursion) do not count");
                    }

                    // T84: nothing calls it by itself.
                    if (name == "main") {
                        diagnostic.help.push_back(
                            "a program runs its statements from the first one: call it at the end, `main();`");
                    }

                    break;
                    break;
                case Symbol::Kind::Namespace:
                case Symbol::Kind::Native:
                case Symbol::Kind::Alias:
                case Symbol::Kind::Class:
                case Symbol::Kind::Field:
                case Symbol::Kind::TypeAlias:
                case Symbol::Kind::Enum:
                case Symbol::Kind::EnumFunction:
                case Symbol::Kind::TypeParameter:
                case Symbol::Kind::Variant:
                    break;
            }

            diagnostic.primary = Label::at(symbol.declToken->span());
            diagnostic.help.push_back(underscore);

            // T66: only when the declaration is the one place where the name is written.
            if (!symbol.reassigned && !symbol.usedRecursively && symbol.underscore != Symbol::Underscore::Several &&
                !env.symbols().contains(name.substr(0, name.size() - shortName.size()) + "_" + shortName)) {
                diagnostic.fixes.push_back(
                    Fix::replace("prefix it with an underscore (intentionally unused)",
                                 symbol.declToken->span(),
                                 shortName,
                                 (symbol.underscore == Symbol::Underscore::Field ? shortName + ": _" : "_") + shortName,
                                 Fix::Safety::Maybe));
            }

            warn(std::move(diagnostic));
        }
        else if (symbol.kind == Symbol::Kind::Variable && symbol.initialized && !symbol.reassigned) {
            auto diagnostic = Diagnostic::warning("W0007", "variable " + quotedName + " is never reassigned");
            diagnostic.primary = Label::at(symbol.declToken->span());
            diagnostic.help.push_back(symbol.staticOf.empty()
                                          ? "declare it with `const`: `const " + shortName + " = ...`"
                                          : "declare it with `static const`: `static const " + shortName + " = ...`");

            if (symbol.declarationStart) {
                auto start = *symbol.declarationStart;
                start.end = start.start + 3;
                diagnostic.fixes.push_back(Fix{"declare it with `const`",
                                               {FixEdit{start, "const", "var", FixEdit::Adjust::AfterSpaces}},
                                               Fix::Safety::Safe});
            }

            warn(std::move(diagnostic));
        }
    }
}

void Compiler::report(const CompileException& error)
{
    report(toDiagnostic(error));
}

void Compiler::report(Diagnostic diagnostic)
{
    assert(m_diagnostics);
    m_diagnostics->add(std::move(diagnostic));
}

namespace {

// T66: `x = 1` -> `x == 1`, in a condition.
void addComparisonFix(Diagnostic& diagnostic, const AssignmentExpr& assignment)
{
    if (assignment.name()) {
        const auto& name = assignment.name()->span();
        // Not a compound assignment (`x += 1`).
        diagnostic.fixes.push_back(
            Fix{"compare with `==`",
                {FixEdit{Span{name.end, name.end + 1, name.fileId}, "==", "=", FixEdit::Adjust::AfterSpaces}},
                Fix::Safety::Maybe});
    }
}

} // namespace

void Compiler::checkCondition(const Expr& condition, bool isLoop, const Stmt* body)
{
    // An expression with the Error type was already reported.
    const auto& type = condition.analyzedType();

    if (!type) {
        return;
    }

    if (type->kind() == VariableType::Bool) {
        warnCondition(condition, isLoop, body);
        return;
    }

    auto diagnostic =
        Diagnostic::error("E0301", "the condition must be of type `bool`, found " + semantic::quoted(*type));
    diagnostic.primary = Label::at(condition.span(), "expected `bool`, found " + semantic::quoted(*type));

    if (condition.type() == Expr::Type::ASSIGNMENT) {
        diagnostic.help.push_back("this is an assignment; to compare two values use `==`");
        addComparisonFix(diagnostic, static_cast<const AssignmentExpr&>(condition));
    }
    else {
        semantic::addTruthinessHelp(diagnostic, *type);
    }

    report(std::move(diagnostic));
}

void Compiler::warnCondition(const Expr& condition, bool isLoop, const Stmt* body)
{
    // W0005: `if (ok = true)` is valid but almost always a mistake for `==`; parentheses mark it as intended.
    if (condition.type() == Expr::Type::ASSIGNMENT) {
        auto diagnostic = Diagnostic::warning("W0005", "assignment used as a condition");
        diagnostic.primary = Label::at(condition.span(), "this assigns a value, it does not compare");
        diagnostic.help.push_back("to compare two values use `==`");
        diagnostic.help.push_back("if the assignment is intended, put it in parentheses");
        addComparisonFix(diagnostic, static_cast<const AssignmentExpr&>(condition));
        warn(std::move(diagnostic));
        return;
    }

    // W0006: a condition known at compile time. `while (true)` is the idiom of an infinite loop.
    const auto& constant = condition.constantValue();

    if (!constant) {
        return;
    }

    const bool value = constant->toIkiBool();
    const bool literal = condition.type() == Expr::Type::LITERAL;

    if (isLoop && value && literal) {
        return;
    }

    const std::string text = value ? "`true`" : "`false`";
    auto diagnostic = Diagnostic::warning("W0006", "this condition is always " + text);
    diagnostic.primary = Label::at(condition.span());

    if (!value && body && body->span().length() > 0) {
        diagnostic.secondary.push_back(
            Label::at(body->span(), isLoop ? "the body of the loop never runs" : "this branch is never executed"));
    }

    if (isLoop && value) {
        diagnostic.help.push_back("for an intentional infinite loop write `while (true)`");
    }
    else if (!literal) {
        diagnostic.notes.push_back("the operands are constants, so the compiler knows the result");
    }

    warn(std::move(diagnostic));
}

void Compiler::warnUnreachable(const std::vector<std::shared_ptr<Stmt>>& statements)
{
    // W0004: the statements after one that never completes (a `return`, an infinite loop, ...). Function
    // declarations are not code that runs there: they are declared on entering the block (hoisting).
    for (std::size_t i = 0; i < statements.size(); ++i) {
        if (!statements[i] || !diverges(*statements[i])) {
            continue;
        }

        for (std::size_t j = i + 1; j < statements.size(); ++j) {
            const auto& next = statements[j];

            if (next && next->type() != Stmt::Type::FunDeclaration) {
                auto diagnostic = Diagnostic::warning("W0004", "unreachable statement");
                diagnostic.primary = Label::at(next->span(), "unreachable statement");
                diagnostic.secondary.push_back(
                    Label::at(statements[i]->span(), "any code following this statement is unreachable"));
                warn(std::move(diagnostic));
                return;
            }
        }

        return;
    }
}

bool Compiler::compile(const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements,
                       DiagnosticBag& diagnostics)
{
    return compileModules({Module{statements, {}}}, diagnostics);
}

bool Compiler::compileModules(const std::vector<Module>& modules, DiagnosticBag& diagnostics)
{
    m_function =
        std::make_shared<Function>(Function::Type::Script, m_libraryName.empty() ? "main" : m_libraryName, Type(), 0);
    m_pendingFunctions.clear();
    m_functionExprs.clear();
    m_namespaceScopes.clear();
    m_libraryScopes.clear();
    m_classes.clear();
    m_generatedMethods.clear();
    m_compiledScopes.clear();
    m_deprecations.clear();
    m_diagnostics = &diagnostics;

    const auto errorsBefore = diagnostics.errorCount();
    const auto diagnosticsBefore = diagnostics.diagnostics().size();
    bool returnsLastExpression = false;
    // The scope whose exports the host sees (T45): the main module.
    auto exportScope = m_env;

    // Errors are reported and the compilation goes on (T16c), also inside functions and blocks; no bytecode is
    // usable when there are errors. Bugs of the compiler throw InternalCompilerError, which is not caught here.
    try {
        // The members of the namespaces (T25) are statements of the script, each in the scope of its namespace:
        // functions are hoisted across namespaces like in a block. With modules (T26) every module is such a scope
        // (prefix `$<index>::`, not a valid name) and the modules follow each other in the script.
        std::vector<std::shared_ptr<Stmt>> flat;
        std::vector<std::shared_ptr<Environment>> scopes;
        const auto topLevel = m_env;
        auto mainScope = m_env;

        const auto importsFiles = [](const Module& module) {
            return std::any_of(module.imports.begin(), module.imports.end(), [](const Module::Import& import) {
                return import.library == nullptr && !import.compiled;
            });
        };
        // T50: a range that covers any file.
        const auto wholeFile = [](int32_t fileId) {
            return Span{0, std::numeric_limits<int32_t>::max(), fileId};
        };

        // T34b: every attribute of every file, before the imports declare their names (T78a: with the attributes of
        // the native modules the file imports).
        for (const auto& module : modules) {
            m_moduleAttributes.clear();

            for (const auto& import : module.imports) {
                if (import.library) {
                    for (const auto& [attributeName, attribute] : import.library->attributes()) {
                        m_moduleAttributes.emplace(semantic::nameOf(import.name) + "::" + attributeName,
                                                   AttributeDefinition::fromNative(attribute, import.library->name()));
                    }
                }
            }

            if (m_recorder) {
                m_recorder->moduleAttributes(module.fileId, m_moduleAttributes);

                for (const auto file : module.otherFiles) {
                    m_recorder->moduleAttributes(file, m_moduleAttributes);
                }
            }

            if (module.statements) {
                checkAttributes(*module.statements);
            }
        }

        m_moduleAttributes.clear();

        if (modules.size() == 1 && !importsFiles(modules.front())) {
            // One file: its scope is the one of the script (only libraries imported).
            if (m_recorder) {
                m_recorder->scope(m_env, SemanticRecorder::ScopeKind::File, wholeFile(modules.front().fileId));

                for (const auto file : modules.front().otherFiles) {
                    m_recorder->scope(m_env, SemanticRecorder::ScopeKind::File, wholeFile(file));
                }
            }

            for (const auto& import : modules.front().imports) {
                if (import.compiled) {
                    importCompiledLibrary(m_env, import.compiled, import.name);
                }
                else {
                    importLibrary(m_env, *import.library, import.name);
                }
            }

            if (modules.front().statements) {
                flattenNamespaces(*modules.front().statements, m_env, flat, scopes);
                showComponent(modules.front(), m_env, flat, scopes);
            }
        }
        else {
            std::vector<std::shared_ptr<Environment>> moduleScopes;

            for (std::size_t i = 0; i < modules.size(); ++i) {
                moduleScopes.push_back(
                    std::make_shared<Environment>(m_env, "$" + std::to_string(i) + "::", m_env.get()));
                m_namespaceScopes.push_back(moduleScopes.back());

                if (m_recorder) {
                    m_recorder->scope(
                        moduleScopes.back(), SemanticRecorder::ScopeKind::File, wholeFile(modules[i].fileId));

                    for (const auto file : modules[i].otherFiles) {
                        m_recorder->scope(moduleScopes.back(), SemanticRecorder::ScopeKind::File, wholeFile(file));
                    }
                }
            }

            for (std::size_t i = 0; i < modules.size(); ++i) {
                for (const auto& import : modules[i].imports) {
                    if (import.library) {
                        importLibrary(moduleScopes[i], *import.library, import.name);
                        continue;
                    }

                    if (import.compiled) {
                        importCompiledLibrary(moduleScopes[i], import.compiled, import.name);
                        continue;
                    }

                    if (import.module >= i) {
                        throw InternalCompilerError("code generation", "a module imported before its importer");
                    }

                    const auto definition =
                        moduleScopes[i]->define(Symbol::Kind::Namespace, import.name, std::nullopt, 0);
                    if (definition.symbol) {
                        definition.symbol->namespaceEnv = moduleScopes[import.module];
                        definition.symbol->moduleAlias = true;
                        definition.symbol->used = true;
                    }
                    else {
                        report(semantic::redefinition(import.name, *definition.previous));
                    }
                }

                if (modules[i].statements) {
                    // U29: a function assigns by their names only the variables of its module (those of the others
                    // are `lib::x`): the names never narrowed are those of each module.
                    m_moduleUnstableNames[moduleScopes[i].get()] = unstableNames(*modules[i].statements);
                    flattenNamespaces(*modules[i].statements, moduleScopes[i], flat, scopes);
                }
            }

            mainScope = moduleScopes.back();
            exportScope = mainScope;
            showComponent(modules.back(), mainScope, flat, scopes);
        }

        // T32: the names that the functions assign without declaring them are never narrowed.
        m_unstableNames = unstableNames(flat);
        m_narrowings.assign(1, {});

        // T34: the base classes first (the types of the classes get their ancestors).
        m_deferTypeArgumentChecks = true;
        resolveClassHierarchy(flat, scopes);
        // T34c: the constraints of the classes (the keys of the maps in the types need them).
        resolveConstraints();
        // T35: the type arguments of the base classes need them too.
        m_deferTypeArgumentChecks = false;

        for (const auto& pending : std::exchange(m_pendingTypeArguments, {})) {
            checkTypeArguments(pending.type, pending.span);
        }

        // T64: the fields of the variants of the enums with data.
        resolveVariants();

        // T34a: every class is declared now: the types that name them can be resolved, before the functions are
        // declared with their types.
        for (std::size_t i = 0; i < flat.size(); ++i) {
            if (flat[i]) {
                resolveTypes(*flat[i], scopes[i]);
            }
        }

        // T34: the inherited members, the tables of the methods and the constructors of the subclasses.
        completeClasses();

        const auto flatStatements = std::make_shared<std::vector<std::shared_ptr<Stmt>>>(std::move(flat));
        auto blockFunctions = declareBlockFunctions(flatStatements, &scopes);
        planClassObjects(blockFunctions, *flatStatements, scopes);

        for (size_t i = 0; i < flatStatements->size() && !diagnostics.limitReached(); ++i) {
            if (m_cancel && m_cancel->load()) {
                throw CompilationCancelled();
            }

            const auto& stmt = (*flatStatements)[i];
            m_env = scopes[i];

            try {
                beforeBlockStatement(blockFunctions, i, &scopes);

                if (i + 1 == flatStatements->size() && stmt && stmt->type() == Stmt::Type::Expression &&
                    scopes[i] == mainScope) {
                    // D1: the value of a trailing top-level expression statement is the value of the script
                    // (an implicit `return expr;`).
                    const auto& expr = std::static_pointer_cast<ExpressionStmt>(stmt)->expr();
                    // T53: the value of the program is a statement for the debugger.
                    const auto codeStart = static_cast<ikisize_t>(chunk().codeSize());
                    compile(expr);
                    recordStatement(*m_function, codeStart, stmt->line(), stmt->span());
                    OpReturnWriter(chunk(), expr->line()).write();
                    m_env->decStack(chunk());
                    returnsLastExpression = true;
                }
                else {
                    compile(stmt);
                }
            } catch (const CompileException& e) {
                diagnostics.add(toDiagnostic(e));
            }
        }

        m_env = topLevel;
    } catch (const CompileException& e) {
        diagnostics.add(toDiagnostic(e));
    }

    // An InternalCompilerError propagates to the caller (T16e): the compilation stops.

    for (const auto& module : modules) {
        if (module.statements) {
            warnUnreachable(*module.statements);
        }
    }

    checkTests();
    warnUnused(*m_env);

    diagnostics.sortByPosition(diagnosticsBefore);

    if (diagnostics.errorCount() > errorsBefore) {
        return false;
    }

    if (!returnsLastExpression) {
        writeImplicitReturn(chunk().currentLine());
    }

    closeLocals(nullptr, m_function.get());
    collectExports(*exportScope);
    return true;
}

const std::shared_ptr<::ikizama::core::common::Function>& Compiler::function() const
{
    return m_function;
}

namespace {

// Type of a function declared with `fun`.
Type functionType(const FunDeclarationStmt& stmt)
{
    std::vector<Type> parameters;

    if (stmt.parameters()) {
        for (const auto& parameter : *stmt.parameters()) {
            parameters.push_back(parameter.second);
        }
    }

    // T33: a generic function.
    return Type::genericFunction(stmt.typeParameterTypes(), std::move(parameters), stmt.returnType());
}

} // namespace

void Compiler::writeLoad(const Resolution& resolution, ikisize_t line)
{
    assert(resolution.kind != Resolution::Kind::NotFound);

    if (resolution.kind == Resolution::Kind::Local) {
        OpLocalVariableWriter(chunk(), line, resolution.index).write();
    }
    else {
        OpUpvalueVariableWriter(chunk(), line, resolution.index).write();
    }

    m_env->incStack(chunk());
}

void Compiler::flattenNamespaces(const std::vector<std::shared_ptr<Stmt>>& statements,
                                 const std::shared_ptr<Environment>& scope,
                                 std::vector<std::shared_ptr<Stmt>>& flat,
                                 std::vector<std::shared_ptr<Environment>>& scopes)
{
    for (const auto& stmt : statements) {
        // The imports are resolved before the compilation (compileModules()).
        if (stmt && stmt->type() == Stmt::Type::Import) {
            continue;
        }

        // T27: the names of `use` are declared first, like the functions (hoisting); the statement checks the target.
        if (stmt && stmt->type() == Stmt::Type::Use) {
            const auto& use = static_cast<const UseStmt&>(*stmt);
            const auto definition = scope->define(Symbol::Kind::Alias, use.name(), std::nullopt, 0);

            if (definition.symbol) {
                definition.symbol->aliasTarget = semantic::nameOf(use.path());
                definition.symbol->aliasScope = scope.get();
                definition.symbol->used = true;
            }
            else {
                report(semantic::redefinition(use.name(), *definition.previous));
            }

            flat.push_back(stmt);
            scopes.push_back(scope);
            continue;
        }

        if (stmt && stmt->type() == Stmt::Type::Class) {
            flattenClass(stmt, scope, flat, scopes);
            continue;
        }

        // U18: a component is a class.
        if (stmt && stmt->type() == Stmt::Type::Component) {
            if (const auto klass = lowerComponent(static_cast<const ComponentStmt&>(*stmt))) {
                flattenClass(klass, scope, flat, scopes);
            }

            continue;
        }

        // T31: hoisted like the classes.
        if (stmt && stmt->type() == Stmt::Type::Enum) {
            flattenEnum(stmt, scope, flat, scopes);
            continue;
        }

        // T30: hoisted like the classes; the statement resolves the type.
        if (stmt && stmt->type() == Stmt::Type::TypeAlias) {
            declareTypeAlias(stmt, scope);
            flat.push_back(stmt);
            scopes.push_back(scope);
            continue;
        }

        if (!stmt || stmt->type() != Stmt::Type::Namespace) {
            flat.push_back(stmt);
            scopes.push_back(scope);
            continue;
        }

        const auto& namespaceStmt = static_cast<const NamespaceStmt&>(*stmt);
        const auto prefix = scope->prefix() + labelName(namespaceStmt.name()) + "::";
        // The members live in the scope of the script (the root of the chain of scopes).
        auto* storage = m_env.get();
        auto namespaceScope = std::make_shared<Environment>(scope, prefix, storage);
        m_namespaceScopes.push_back(namespaceScope);

        const auto definition = scope->define(Symbol::Kind::Namespace, namespaceStmt.name(), std::nullopt, 0);

        if (definition.symbol) {
            definition.symbol->namespaceEnv = namespaceScope;
            definition.symbol->exported = stmt->isExported();
            definition.symbol->declarationStart = semantic::declarationStart(*stmt);
            // A namespace is not reported as unused: its members are.
            definition.symbol->used = true;
        }
        else if (definition.previous->kind == Symbol::Kind::Namespace && stmt->isExported()) {
            // Reopened with `export`: the namespace becomes exported.
            const_cast<Symbol*>(definition.previous)->exported = true;
            namespaceScope = definition.previous->namespaceEnv.lock();
        }
        else if (definition.previous->kind == Symbol::Kind::Namespace) {
            // Reopened: the members are added to the same namespace.
            namespaceScope = definition.previous->namespaceEnv.lock();
        }
        else {
            // Its members are still compiled (in a scope of their own) to report their errors.
            report(semantic::redefinition(namespaceStmt.name(), *definition.previous));
        }

        if (m_recorder && namespaceScope) {
            m_recorder->scope(namespaceScope, SemanticRecorder::ScopeKind::Namespace, stmt->span());
        }

        if (namespaceStmt.members()) {
            flattenNamespaces(*namespaceStmt.members(), namespaceScope, flat, scopes);
        }
    }
}

BlockFunctions Compiler::declareBlockFunctions(const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements,
                                               const std::vector<std::shared_ptr<Environment>>* scopes)
{
    if (!statements) {
        return BlockFunctions({});
    }

    const auto blockScope = m_env;
    std::vector<RawString> prefixes;

    for (std::size_t i = 0; i < statements->size(); ++i) {
        const auto& stmt = (*statements)[i];

        if (scopes) {
            m_env = (*scopes)[i];
            // T61: the members of a class of a library are named by the unique name of the class (`%geo::Point::`),
            // the code uses its name (`Point::origin`).
            const auto libraryPrefix = "%" + m_libraryName + "::";
            prefixes.push_back(!m_libraryName.empty() && m_env->prefix().starts_with(libraryPrefix)
                                   ? m_env->prefix().substr(libraryPrefix.size())
                                   : m_env->prefix());
        }

        if (stmt->type() == Stmt::Type::Class && scopes) {
            // T34: the slot of the class object (made by NewClass once its methods exist, planClassObjects()).
            const auto& classStmt = static_cast<const ClassStmt&>(*stmt);
            const auto* symbol = m_env->findLocal(classStmt.name());

            if (symbol && symbol->kind == Symbol::Kind::Class && symbol->declToken == classStmt.name()) {
                auto& klass = m_classes.at(symbol->classId);

                if (klass.objectSymbol) {
                    OpConstantWriter(chunk(), classStmt.name()->line(), createConstant()).write();
                    m_env->incStack(chunk());
                    klass.objectSymbol->stackIndex = m_env->stackSize() - 1;
                }
            }
        }

        if (stmt->type() == Stmt::Type::FunDeclaration) {
            auto funDeclarationStmt = std::static_pointer_cast<FunDeclarationStmt>(stmt);

            assert(!!funDeclarationStmt);

            // Reserve a stack slot for this function (placeholder None until its closure is created)
            OpConstantWriter(chunk(), funDeclarationStmt->name()->line(), createConstant()).write();
            m_env->incStack(chunk());

            // A redefinition is reported and the function is not declared: its body is still compiled (see
            // beforeBlockStatement()), the slot stays unused.
            // A type that names no class (reported, T34a) is the Error type.
            const auto type = functionType(*funDeclarationStmt);

            if (auto* symbol = define(Symbol::Kind::Function,
                                      funDeclarationStmt->name(),
                                      type.isUnresolved() ? std::nullopt : std::optional(type),
                                      m_env->stackSize() - 1)) {
                symbol->function = funDeclarationStmt.get();
                symbol->exported = funDeclarationStmt->isExported();
                symbol->declarationStart = semantic::declarationStart(*funDeclarationStmt);
                // The methods (T61: and the static functions) are the interface of their class: never reported as
                // unused.
                symbol->used = funDeclarationStmt->isMethod() || funDeclarationStmt->isStaticMember();
            }
        }
    }

    m_env = blockScope;

    const auto superMethod = [this](const RawString& prefix,
                                    const RawString& name) -> std::optional<const FunDeclarationStmt*> {
        if (!prefix.ends_with("::")) {
            return std::nullopt;
        }

        const auto local = prefix.substr(0, prefix.size() - 2);
        auto klass = m_classes.find(m_libraryName.empty() ? local : "%" + m_libraryName + "::" + local);

        if (klass == m_classes.end()) {
            return std::nullopt;
        }

        while (!klass->second.base.empty()) {
            klass = m_classes.find(klass->second.base);

            if (klass == m_classes.end()) {
                return std::nullopt;
            }

            if (const auto method = klass->second.methods.find(name); method != klass->second.methods.end()) {
                return method->second;
            }
        }

        return nullptr;
    };
    return BlockFunctions(*statements, scopes ? &prefixes : nullptr, superMethod);
}

void Compiler::beforeBlockStatement(const BlockFunctions& functions,
                                    std::size_t index,
                                    const std::vector<std::shared_ptr<Environment>>* scopes)
{
    // The closures first: an error in the uses of this statement must not leave later declarations without
    // their Function object (which would cascade into internal errors).
    for (const auto* blockFunction : functions.createdBefore(index)) {
        const auto& stmt = *blockFunction->declaration;
        // The function may be a member of another namespace than the statement (T25).
        const auto& scope = scopes ? (*scopes)[blockFunction->index] : m_env;
        const auto* symbol = scope->findLocal(stmt.name());
        // False for a redefined function (E0201, see declareBlockFunctions()).
        const bool declared = symbol && symbol->declToken == stmt.name();

        // The body is compiled later, at the declaration, into this same Function object: the closure reads
        // the upvalue descriptors from it at run time.
        // T34d: an overload of an operator method by the name written (`add`, not `add#2`).
        auto fn = std::make_shared<Function>(Function::Type::Function,
                                             writtenMethodName(stmt.name()->lexeme().toString()),
                                             stmt.returnType(),
                                             stmt.parameters() ? static_cast<ikisize_t>(stmt.parameters()->size()) : 0);
        m_pendingFunctions[&stmt] = PendingFunction{fn, m_env->stackSize(), declared};

        if (!declared) {
            continue;
        }

        const auto line = stmt.name()->line();
        auto fnConstant =
            createConstant(std::shared_ptr<Function>(fn), chunk().constantObjects(), IkiObjectType::Function);
        OpClosureWriter(chunk(), line, fnConstant).write();
        m_env->incStack(chunk());
        OpLocalVariableSetWriter(chunk(), line, symbol->stackIndex).write();
        OpPopWriter(chunk(), line).write();
        m_env->decStack(chunk());
    }

    // T34: the class objects whose methods exist now (only at the top level, where the classes are).
    if (scopes) {
        if (const auto it = m_classObjects.find(index); it != m_classObjects.end()) {
            for (const auto* klass : it->second) {
                emitClassObject(*klass);
            }
        }
    }

    for (auto& diagnostic : functions.checkUses(index)) {
        report(std::move(diagnostic));
    }
}

void Compiler::recordStatement(Function& function, ikisize_t offset, ikisize_t line, const Span& span)
{
    // Only a statement that has code: the statements inside it were recorded first, an inner one that starts at the
    // same instruction is kept (the debugger stops at the innermost statement).
    // Not the statements made by the compiler without a position.
    if (static_cast<ikisize_t>(function.chunk().codeSize()) <= offset || span.start < 0 || span.end <= span.start) {
        return;
    }

    // A statement without a line of its own (`for (x in xs)`): the one of its first instruction.
    if (line < 0) {
        line = function.chunk().line(offset).value_or(-1);

        if (line < 0) {
            return;
        }
    }

    auto& statements = function.debugInfo().statements;
    const auto it = std::lower_bound(
        statements.begin(), statements.end(), offset, [](const auto& s, ikisize_t o) { return s.offset < o; });
    if (it != statements.end() && it->offset == offset) {
        return;
    }

    statements.insert(it, Function::DebugInfo::Statement{offset, line, span});
}

Symbol* Compiler::define(Symbol::Kind kind,
                         const std::shared_ptr<Token>& name,
                         const std::optional<Type>& type,
                         ikisize_t stackIndex)
{
    const auto definition = m_env->define(kind, name, type, stackIndex);

    if (definition.previous) {
        report(semantic::redefinition(name, *definition.previous));
    }

    // T53: a named slot of the frame, for the debugger (not the functions and methods declared: they would fill the
    // variables of the scripts).
    if (definition.symbol && type &&
        (kind == Symbol::Kind::Variable || kind == Symbol::Kind::Parameter || kind == Symbol::Kind::Constant)) {
        m_openLocals.push_back(
            OpenLocal{definition.symbol, m_env, m_function.get(), static_cast<ikisize_t>(chunk().codeSize())});
    }

    // T61.
    if (const auto member = m_staticMembers.find(name.get()); definition.symbol && member != m_staticMembers.end()) {
        definition.symbol->staticOf = member->second.classId;
        definition.symbol->visibility = member->second.visibility;
        definition.symbol->used = true;
    }

    return definition.symbol;
}

std::optional<Resolution> Compiler::resolveForEmit(const std::shared_ptr<Token>& name)
{
    // Resolved again with capture: registers the upvalues of the enclosing functions (which may exceed
    // MAX_UPVALUES, E0204).
    try {
        const auto resolution = resolve(name, m_env, m_currentContext, true);
        assert(resolution.kind != Resolution::Kind::NotFound);
        return resolution;
    } catch (const CompileException& e) {
        auto diagnostic = toDiagnostic(e);

        if (diagnostic.primary) {
            diagnostic.primary->message = "one capture too many";
        }

        diagnostic.help.push_back("pass some values as parameters instead of capturing them");
        report(std::move(diagnostic));
        return std::nullopt;
    }
}

void Compiler::compile(const std::shared_ptr<Stmt>& stmt)
{
    if (!stmt) {
        return;
    }

    [[maybe_unused]] const auto env = m_env;
    [[maybe_unused]] const auto stackSizeBefore = m_env->stackSize();

    // T62: a pattern adds a hidden slot for the tuple and one per name.
    const auto declared = [&stmt]() -> ikisize_t {
        if (stmt->type() != Stmt::Type::VarDeclaration) {
            return 0;
        }

        const auto& var = static_cast<const VarDeclarationStmt&>(*stmt);
        return var.pattern() ? 1 + static_cast<ikisize_t>(var.names().size()) : 1;
    };
    const auto expectedStackSize = stackSizeBefore + declared();
    // T53: where the statement starts, for the debugger.
    auto* const function = m_function.get();
    const auto codeStart = static_cast<ikisize_t>(chunk().codeSize());

    // Every statement is checked and compiled, also the ones that can never run (`if (false) ...`): the
    // unreachable code is reported by the warnings (T17), not silently skipped.
    try {
        std::ignore = stmt->accept(*this);
    } catch (const CompileException& e) {
        // Safety net for errors still transported by exceptions: the statement is abandoned, its stack
        // accounting restored so that the next statements are compiled consistently (the bytecode is not used).
        report(e);
        m_env = env;

        if (m_env->stackSize() > expectedStackSize) {
            m_env->decStack(chunk(), m_env->stackSize() - expectedStackSize);
        }
        else if (m_env->stackSize() < expectedStackSize) {
            m_env->incStack(chunk(), expectedStackSize - m_env->stackSize());
        }

        return;
    }

    // Every statement leaves the stack as it found it, except declarations that add a local. Function
    // declarations have their slot reserved in advance by collectFunctionDefinitions().
    assert(m_env == env);

    if (function == m_function.get() && stmt->type() != Stmt::Type::Block) {
        recordStatement(*function, codeStart, stmt->line(), stmt->span());
    }

    assert(m_env->stackSize() == expectedStackSize && "unbalanced stack after statement");
}

const std::optional<Type>& Compiler::compile(const std::shared_ptr<Expr>& expr, const std::optional<Type>& expected)
{
    assert(expr);

    // One analysis of the whole expression (types and constants, T16a), then code from the annotations.
    const auto errorsBefore = m_diagnostics->errorCount();
    ExpressionAnalyzer analyzer(m_env, m_currentContext, *m_diagnostics, &m_classes, m_recorder);
    analyzer.setEnums(&m_enums);
    analyzer.setDeprecations(&m_deprecations);
    prepareAnalyzer(analyzer);
    const auto& type = analyzer.analyze(*expr, expected);

    if (m_diagnostics->errorCount() == errorsBefore) {
        emit(expr);

        // T32b: the value goes where the expected type is (a variable, a return value, a default value).
        if (expected && type) {
            emitEntryTags(entryTags(*type, *expected), expr->line());
        }
    }
    else {
        // No code for an expression with errors (its annotations are incomplete): a placeholder value keeps
        // the stack accounting of the enclosing statement (the bytecode is not used, T16c).
        OpConstantWriter(chunk(), expr->line(), createConstant()).write();
        m_env->incStack(chunk());
    }

    return type;
}

void Compiler::emit(const std::shared_ptr<Expr>& expr)
{
    // An expression with the Error type depends on an error reported before, possibly in another statement (`ada.x`
    // after `const ada = Undefined();`): its annotations are incomplete, no code (the bytecode is not used).
    if (expr->hasErrorType()) {
        OpConstantWriter(chunk(), expr->line(), createConstant()).write();
        m_env->incStack(chunk());
        return;
    }

    // U18: the expression that stands for it.
    if (expr->replacement() && !expr->constantValue()) {
        emit(expr->replacement());
        emitEntryTags(expr->entryTags(), expr->line());
        return;
    }

    // A constant expression (folded by the analysis) is a single instruction.
    if (const auto& constant = expr->constantValue(); constant.has_value()) {
        OpConstantWriter(chunk(), expr->line(), constant->toConstant(chunk().constantObjects())).write();
        m_env->incStack(chunk());

        // T32b: the value of an enum carries its enum (a folded value is an int).
        if (const auto& type = expr->analyzedType(); type && type->isEnum()) {
            emitEnumTag(*type, expr->line());
        }
    }
    else {
        std::ignore = expr->accept(*this);
        emitPropertyTouched(*expr);
    }

    emitEntryTags(expr->entryTags(), expr->line());
}

void Compiler::emitEnumTag(const Type& type, ikisize_t line)
{
    OpEnumWriter(chunk(), line, EnumOperation::Tag, enumDescriptor(m_enums.at(type.classId()))).write();
}

void Compiler::emitEntryTags(const std::vector<Type>& tags, ikisize_t line)
{
    for (const auto& tag : tags) {
        OpTypeTestWriter(
            chunk(), line, TypeTestOperation::Tag, Variant(tag.signature()).toConstant(chunk().constantObjects()))
            .write();
    }
}

ExpressionAnalyzer::Facts Compiler::conditionFacts(const Expr& condition)
{
    ExpressionAnalyzer analyzer(m_env, m_currentContext, *m_diagnostics, &m_classes);
    analyzer.setEnums(&m_enums);
    prepareAnalyzer(analyzer);
    return analyzer.conditionFacts(condition);
}

void Compiler::forgetNarrowings(ExpressionAnalyzer::NarrowingFrame& frame, const std::set<RawString>& names)
{
    for (auto it = frame.begin(); it != frame.end();) {
        it = it->first->declToken && names.contains(semantic::nameOf(it->first->declToken)) ? frame.erase(it)
                                                                                            : std::next(it);
    }
}

void Compiler::forgetNarrowings(const std::set<RawString>& names)
{
    if (names.empty()) {
        return;
    }

    for (auto& frame : m_narrowings) {
        forgetNarrowings(frame, names);
    }
}

void Compiler::endScope(const std::shared_ptr<Environment>& previous)
{
    for (const auto* scope = m_env.get(); scope != nullptr && scope != previous.get();
         scope = scope->enclosing().get()) {
        for (auto& frame : m_narrowings) {
            if (frame.empty()) {
                continue;
            }

            for (const auto& [name, symbol] : scope->symbols()) {
                frame.erase(&symbol);
            }
        }
    }

    m_env = previous;
}

void Compiler::prepareAnalyzer(ExpressionAnalyzer& analyzer)
{
    // T56.
    analyzer.setNatives(m_natives);
    analyzer.setSources(m_sources);
    analyzer.setFunctionCompiler(
        [this](const FunctionExpr& expr, const std::optional<Type>& expected, const std::set<RawString>& unknown) {
            return compileFunctionExpr(expr, expected, unknown);
        });
    // T32a.
    analyzer.setWarner([this](Diagnostic diagnostic) { warn(std::move(diagnostic)); });
    analyzer.setArmScopes(ExpressionAnalyzer::ArmScopes{[this](const MatchArm& arm) { return enterArmScope(arm); },
                                                        [this]() {
                                                            leaveArmScope();
                                                        }});
    // T32.
    if (m_narrowings.empty()) {
        m_narrowings.emplace_back();
    }

    analyzer.setNarrowings(&m_narrowings);
    analyzer.setUnstableNames(&m_unstableNames, &m_moduleUnstableNames);
    analyzer.setTypeResolver([this](const Type& written,
                                    const Span& span,
                                    const std::vector<std::shared_ptr<Token>>& names) -> std::optional<Type> {
        const auto errors = m_diagnostics->errorCount();
        auto type = resolveType(written, m_env, span);
        checkMapKeys(type, span);
        checkUnion(type, span);

        // T34b.
        for (const auto& name : names) {
            if (const auto* symbol = findTypeName(m_env, semantic::nameOf(name))) {
                m_deprecations.use(*name, symbol->declToken.get(), *m_diagnostics);
            }
        }

        if (m_recorder) {
            for (const auto& name : names) {
                const auto* symbol = findTypeName(m_env, semantic::nameOf(name));

                if (symbol && (symbol->kind == Symbol::Kind::Class || symbol->kind == Symbol::Kind::TypeAlias ||
                               symbol->kind == Symbol::Kind::Enum || symbol->kind == Symbol::Kind::TypeParameter ||
                               symbol->kind == Symbol::Kind::Variant)) {
                    const auto scope = m_env;
                    m_recorder->name(*name, symbol, SemanticRecorder::Role::Read, [&scope](const std::string& prefix) {
                        return scope->findName(prefix);
                    });
                }
            }
        }

        if (type.isUnresolved() || m_diagnostics->errorCount() > errors) {
            return std::nullopt;
        }

        return type;
    });
}

const Chunk& Compiler::chunk() const
{
    return m_function->chunk();
}

Chunk& Compiler::chunk()
{
    return m_function->chunk();
}
