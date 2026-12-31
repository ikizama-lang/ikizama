// Compiler: the statements, but the loops and what leaves them (compilerloops.cpp).
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/narrowing.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/common/opmapper.h>
#include <ikizama/core/common/opwriter.h>

#include <utility>
#include <cassert>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

Variant Compiler::visit(const ExpressionStmt& stmt)
{
    // D1: the value of an expression statement is discarded.
    compileDiscarded(stmt.expr());
    return Variant();
}

void Compiler::compileDiscarded(const std::shared_ptr<Expr>& expr)
{
    const auto saved =
        std::exchange(m_discardedAssignment, expr->type() == Expr::Type::ASSIGNMENT ? expr.get() : nullptr);
    m_assignmentDiscarded = false;

    try {
        compile(expr);
    } catch (...) {
        m_discardedAssignment = saved;
        throw;
    }

    m_discardedAssignment = saved;

    if (!std::exchange(m_assignmentDiscarded, false)) {
        OpPopWriter(chunk(), chunk().currentLine()).write();
    }

    m_env->decStack(chunk());
}

void Compiler::compileCondition(const std::shared_ptr<Expr>& condition)
{
    const Expr* inner = condition.get();

    while (inner->type() == Expr::Type::GROUPING) {
        inner = static_cast<const GroupingExpr&>(*inner).expr().get();
    }

    const auto saved = std::exchange(m_fusedCondition, inner);
    m_conditionJump.reset();

    try {
        compile(condition);
    } catch (...) {
        m_fusedCondition = saved;
        throw;
    }

    m_fusedCondition = saved;
}

ikisize_t Compiler::writeConditionJump()
{
    const auto pc = chunk().codeSize();

    if (const auto jump = std::exchange(m_conditionJump, std::nullopt)) {
        OpJumpIfNotWriter(chunk(), chunk().currentLine(), jump->first, jump->second, 0).write();
    }
    else {
        OpGotoIfFalseWriter(chunk(), chunk().currentLine(), 0).write();
    }

    m_env->decStack(chunk());
    return pc;
}

void Compiler::landConditionJump(ikisize_t pc)
{
    const auto target = chunk().codeSize();
    const auto op = static_cast<OpCode>(chunk().code()[pc]);

    if (op == OpCode::GotoIfFalse) {
        OpGotoIfFalseWriter(chunk(), 0, target).writeOnlyCodeAt(pc);
        return;
    }

    const auto jump = readInstruction<OpJumpIfNotMapper>(chunk().code() + pc);
    OpJumpIfNotWriter(chunk(), 0, op, jump.data.oper, target).writeOnlyCodeAt(pc);
}

Variant Compiler::visit(const VarDeclarationStmt& stmt)
{
    assert(!!stmt.name());
    // T33: the type parameters named by its type (the other names were recorded by resolveTypes()).
    recordTypeParameterNames(stmt.typeNames());

    // The variable is declared also when its declaration has an error (T16c), so that its uses do not report
    // it as undefined: with the annotated type when there is one, otherwise with the Error type.
    std::optional<Type> variableType = stmt.variableType();
    const auto variableName = semantic::quoted(semantic::nameOf(stmt.name()));
    // A type that names no class (T34a, reported) is the Error type.
    const bool unresolved = stmt.variableType().isUnresolved();

    if (unresolved) {
        variableType.reset();
    }

    if (stmt.expr()) {
        const auto& valueType = compile(stmt.expr(),
                                        stmt.variableType().kind() == VariableType::None || unresolved
                                            ? std::nullopt
                                            : std::optional(stmt.variableType()));

        if (stmt.variableType().kind() == VariableType::None) {
            // Type inference: the type of the variable is the type of the initializer.
            variableType = valueType;
        }
        else if (valueType && !unresolved && !isAssignable(stmt.variableType(), *valueType)) {
            auto diagnostic = semantic::mismatchedTypes(
                "E0300", semantic::labelOn(*stmt.expr(), stmt.name()), stmt.variableType(), *valueType);
            if (stmt.typeSpan()) {
                diagnostic.secondary.push_back(Label::at(*stmt.typeSpan(), "expected due to this"));
            }

            report(std::move(diagnostic));
        }
    }
    else {
        // The default value of the type.
        Constant value = createConstant();

        switch (stmt.variableType().kind()) {
            case VariableType::None: {
                auto diagnostic =
                    Diagnostic::error("E0306", "variable " + variableName + " of type `none` must be initialized");
                diagnostic.primary = Label::at(stmt.name()->span());

                if (stmt.typeSpan()) {
                    diagnostic.secondary.push_back(Label::at(*stmt.typeSpan(), "`none` has no default value"));
                }

                diagnostic.help.push_back("write `var " + semantic::nameOf(stmt.name()) +
                                          " = none;`, or declare another type");
                report(std::move(diagnostic));
                variableType.reset();
                break;
            }
            case VariableType::Bool:
                value = createConstant(static_cast<ikibool_t>(false), chunk().constantObjects());
                break;
            case VariableType::Int:
                value = createConstant(static_cast<ikiint64_t>(0), chunk().constantObjects());
                break;
            case VariableType::Real:
                value = createConstant(static_cast<ikireal64_t>(0.0), chunk().constantObjects());
                break;
            case VariableType::String:
                value = createConstant(RawString(), chunk().constantObjects(), IkiObjectType::RawString);
                break;
            case VariableType::Bytes:
                // T65.
                value = createConstant(RawString(), chunk().constantObjects(), IkiObjectType::Bytes);
                break;
            case VariableType::List:
            case VariableType::Map:
            case VariableType::Set:
            case VariableType::Deque:
            case VariableType::Heap:
                // T35a: an empty container; T35: an empty set, deque or heap made from an empty list.
                if (stmt.variableType().kind() == VariableType::Map) {
                    OpNewMapWriter(chunk(), stmt.name()->line(), 0).write();
                }
                else {
                    OpNewListWriter(chunk(), stmt.name()->line(), 0).write();
                    const auto kind = stmt.variableType().kind();

                    if (kind != VariableType::List) {
                        OpContainerWriter(chunk(),
                                          stmt.name()->line(),
                                          kind == VariableType::Set     ? ContainerOperation::ToSet
                                          : kind == VariableType::Deque ? ContainerOperation::ToDeque
                                                                        : ContainerOperation::ToHeap)
                            .write();
                    }
                }

                m_env->incStack(chunk());

                if (auto* symbol = define(stmt.isConstant() ? Symbol::Kind::Constant : Symbol::Kind::Variable,
                                          stmt.name(),
                                          variableType,
                                          m_env->stackSize() - 1)) {
                    symbol->typeSpan = stmt.typeSpan();
                    symbol->exported = stmt.isExported();
                    symbol->declarationStart = semantic::declarationStart(stmt);
                }

                return Variant();
            case VariableType::Union:
                // T32: none when it is one of the types.
                if (isAssignable(stmt.variableType(), Type(VariableType::None))) {
                    break;
                }

                [[fallthrough]];
            case VariableType::Function:
            case VariableType::Class:
            case VariableType::Enum:
            case VariableType::Sum:
            case VariableType::Error:
            case VariableType::TypeParameter:
            case VariableType::Tuple:
            case VariableType::Generator: {
                if (unresolved) {
                    break;
                }

                const auto type = semantic::quoted(stmt.variableType());
                const bool isClass = stmt.variableType().isClass();
                // T64: also an enum with data (found by the fuzzing of T35).
                const bool isEnum = stmt.variableType().isEnum() || stmt.variableType().isSum();
                const bool isUnion = stmt.variableType().isUnion();
                const bool isError = stmt.variableType().kind() == VariableType::Error;
                const bool isParameter = stmt.variableType().isTypeParameter();
                auto diagnostic = Diagnostic::error(
                    "E0205", "variable " + variableName + " of type " + type + " must be initialized");
                diagnostic.primary = Label::at(stmt.name()->span());

                if (stmt.typeSpan()) {
                    diagnostic.secondary.push_back(
                        Label::at(*stmt.typeSpan(),
                                  isClass                             ? "classes have no default value"
                                  : isEnum                            ? "enums have no default value"
                                  : isUnion                           ? "a union without `none` has no default value"
                                  : isError                           ? "errors have no default value"
                                  : isParameter                       ? "a type parameter has no default value"
                                  : stmt.variableType().isTuple()     ? "tuples have no default value"
                                  : stmt.variableType().isGenerator() ? "generators have no default value"
                                                                      : "function types have no default value"));
                }

                diagnostic.help.push_back(
                    isClass  ? "initialize it with an instance: `" + stmt.variableType().toString() + "(...)`"
                    : isEnum ? "initialize it with one of its values: `" +
                                   (stmt.variableType().isSum() ? stmt.variableType().className()
                                                                : stmt.variableType().toString()) +
                                   "::...`"
                    : isUnion     ? "initialize it with a value of one of its types"
                    : isError     ? "initialize it with an error: `error(\"message\")`"
                    : isParameter ? "initialize it with a value of type " + type + ", or declare it `" +
                                        stmt.variableType().className() + "?` to start with `none`"
                    : stmt.variableType().isTuple() ? "initialize it with a tuple: `(...)`"
                    : stmt.variableType().isGenerator()
                        ? "initialize it with the call of a generator function, or declare it `" +
                              stmt.variableType().toString() + "?` to start with `none`"
                        : "initialize it with a function of type " + type);
                report(std::move(diagnostic));
                break;
            }
            default:
                throw InternalCompilerError("code generation",
                                            "no default value for the type " + semantic::quoted(stmt.variableType()),
                                            stmt.name());
        }

        OpConstantWriter(chunk(), stmt.name()->line(), value).write();
        m_env->incStack(chunk());
    }

    const auto kind = stmt.isConstant() ? Symbol::Kind::Constant : Symbol::Kind::Variable;

    if (stmt.pattern()) {
        // T62: the tuple in a hidden slot (`$tuple`), then one slot per name.
        if (auto* symbol = define(Symbol::Kind::Constant, stmt.name(), variableType, m_env->stackSize() - 1)) {
            symbol->used = true;
        }

        declarePattern(*stmt.pattern(),
                       stmt.expr() && stmt.expr()->hasErrorType() ? std::nullopt : variableType,
                       stmt.expr() ? stmt.expr()->span() : stmt.pattern()->span,
                       kind,
                       [&stmt](Symbol& symbol) {
                           symbol.initialized = true;
                           symbol.exported = stmt.isExported();
                       });
        return Variant();
    }

    if (auto* symbol = define(kind, stmt.name(), variableType, m_env->stackSize() - 1)) {
        symbol->typeSpan = stmt.typeSpan();
        symbol->initialized = stmt.expr() != nullptr;
        symbol->exported = stmt.isExported();
        symbol->declarationStart = semantic::declarationStart(stmt);

        // T36: a constant known at compile time is folded into its uses (its slot still holds the value, read
        // by nothing). A constant computed at run time is an immutable local.
        if (stmt.isConstant() && stmt.expr() && variableType && stmt.expr()->analyzedType() &&
            foldsAs(*stmt.expr()->analyzedType(), *variableType)) {
            symbol->constantValue = stmt.expr()->constantValue();
        }
    }

    return Variant();
}

Variant Compiler::visit(const BlockStmt& stmt)
{
    auto previous = m_env;

    try {
        const auto stackSize = m_env->stackSize();

        m_env = std::make_shared<Environment>(m_env);

        if (m_recorder) {
            m_recorder->scope(m_env, SemanticRecorder::ScopeKind::Block, stmt.span());
        }

        const auto blockFunctions = declareBlockFunctions(stmt.statements());

        for (std::size_t i = 0; i < stmt.statements()->size(); ++i) {
            beforeBlockStatement(blockFunctions, i);
            compile((*stmt.statements())[i]);
        }

        warnUnreachable(*stmt.statements());
        warnUnused(*m_env);

        if (stackSize != m_env->stackSize()) {
            OpStackPopWriter(chunk(), chunk().currentLine(), stackSize).write();
        }
    } catch (...) {
        endScope(previous);
        throw;
    }

    endScope(previous);

    return Variant();
}

Variant Compiler::visit(const IfStmt& stmt)
{
    assert(stmt.ifBranches()->size() > 0);

    ikisize_t pcGotoAfterCondition = 0;
    bool firstIfBranc = true;

    std::vector<ikisize_t> pcGotoAfterStatement;

    // T32: the narrowed types where the conditions so far are false, and whether every branch diverges.
    ExpressionAnalyzer::NarrowingFrame whenFalse;
    bool branchesDiverge = true;
    // Every branch starts from the narrowings before the `if` (an assignment in a branch does not concern the others);
    // after it, the names assigned anywhere in it are forgotten.
    const auto saved = m_narrowings;
    const auto restore = [&] {
        m_narrowings = saved;
    };

    try {
        for (const auto& ifBranch : *stmt.ifBranches()) {
            assert(ifBranch.first);
            assert(ifBranch.second);

            if (!firstIfBranc) {
                assert(pcGotoAfterCondition > 0);
                landConditionJump(pcGotoAfterCondition);
            }
            else {
                firstIfBranc = false;
            }

            restore();
            m_narrowings.push_back(whenFalse);
            compileCondition(ifBranch.first);
            const auto facts = conditionFacts(*ifBranch.first);
            // A name assigned in a condition is not narrowed by the earlier ones after it.
            forgetNarrowings(whenFalse, assignedNames(*ifBranch.first));

            checkCondition(*ifBranch.first, false, ifBranch.second.get());

            pcGotoAfterCondition = writeConditionJump();
            auto whenTrue = whenFalse;

            for (const auto& [declaration, type] : facts.whenTrue) {
                whenTrue[declaration] = type;
            }

            m_narrowings.push_back(std::move(whenTrue));
            compile(ifBranch.second);
            restore();
            branchesDiverge = branchesDiverge && diverges(*ifBranch.second);

            for (const auto& [declaration, type] : facts.whenFalse) {
                whenFalse[declaration] = type;
            }

            pcGotoAfterStatement.push_back(chunk().codeSize());

            OpGotoWriter(chunk(), chunk().currentLine(), 0).write();
        }

        assert(pcGotoAfterCondition > 0);
        landConditionJump(pcGotoAfterCondition);

        if (stmt.elseBranch()) {
            m_narrowings.push_back(whenFalse);
            compile(stmt.elseBranch());
            restore();
        }
    } catch (...) {
        restore();
        throw;
    }

    forgetNarrowings(assignedNames(stmt));

    // T32: when every branch returns (or breaks, continues), the code after the `if` runs only where all the
    // conditions are false: `if (x is none) { return; }` narrows `x` after it.
    if (branchesDiverge && !stmt.elseBranch() && !m_narrowings.empty()) {
        for (const auto& [declaration, type] : whenFalse) {
            m_narrowings.back()[declaration] = type;
        }
    }

    for (auto pc : pcGotoAfterStatement) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    return Variant();
}

Variant Compiler::visit(const NamespaceStmt& stmt)
{
    if (m_tolerant) {
        return Variant(); // not at the top level (E0109)
    }

    // The parser accepts namespaces only at the top level and in namespaces, which flattenNamespaces() expands.
    throw InternalCompilerError(
        "code generation",
        "the namespace `" + labelName(stmt.name()) + "` is not at the top level (the parser rejects it, E0109)");
}

void Compiler::declarePattern(const Pattern& pattern,
                              const std::optional<Type>& type,
                              const Span& where,
                              Symbol::Kind kind,
                              const std::function<void(Symbol&)>& declared)
{
    // T62: the tuple is on top of the stack (in a hidden slot of its own); every name is a new variable or constant in
    // a slot of its own, with its element.
    const auto slot = m_env->stackSize() - 1;
    ExpressionAnalyzer::matchPattern(
        pattern,
        type,
        where,
        *m_diagnostics,
        [&](const Pattern& leaf, const std::vector<std::size_t>& path, const std::optional<Type>& elementType) {
            if (type) {
                emitElement(slot, path, leaf.name->line());
            }
            else {
                // A value with an error: a placeholder (the bytecode is not used).
                OpConstantWriter(chunk(), leaf.name->line(), createConstant()).write();
                m_env->incStack(chunk());
            }

            if (auto* symbol = define(kind, leaf.name, elementType, m_env->stackSize() - 1)) {
                declared(*symbol);
            }
        });
}

Variant Compiler::visit(const EnumStmt&)
{
    // T31: declared by flattenNamespaces() (only at the top level or in a namespace, E0117): no code.
    return Variant();
}

Variant Compiler::visit(const TypeAliasStmt& stmt)
{
    // T30: the aliases of the top level and of the namespaces are declared by flattenNamespaces().
    const auto it = m_aliases.find(&stmt);

    if (it != m_aliases.end() && it->second.hoisted) {
        return Variant();
    }

    if (it == m_aliases.end()) {
        // Not in a block walked by resolveTypes() (it cannot happen): resolved now.
        m_aliases[&stmt] =
            AliasInfo{m_env, m_blockAliases, AliasInfo::State::Pending, false, std::nullopt, {}, nullptr};
        std::ignore = resolveAlias(stmt, stmt.typeSpan());
    }

    const auto& info = m_aliases.at(&stmt);
    const auto definition = m_env->define(Symbol::Kind::TypeAlias, stmt.name(), std::nullopt, 0);

    if (!definition.symbol) {
        report(semantic::redefinition(stmt.name(), *definition.previous));
        return Variant();
    }

    definition.symbol->typeAlias = &stmt;
    definition.symbol->type = info.type;
    definition.symbol->used = true;

    if (m_recorder) {
        const auto scope = m_env;

        for (const auto& use : info.uses) {
            m_recorder->name(
                *use, definition.symbol, SemanticRecorder::Role::Read, [&scope](const std::string& prefix) {
                    return scope->findName(prefix);
                });
        }
    }

    return Variant();
}
