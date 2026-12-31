// Compiler: the loops, the generators (T43), the errors (T42), and the ways out of them (`return`, `break`, `?`) with the finally blocks.
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/narrowing.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/common/opmapper.h>
#include <ikizama/core/common/opwriter.h>

#include <algorithm>
#include <utility>
#include <cassert>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

// T42: the codes of the ways out of the body of a `try` with a finally block (in its first hidden slot); a
// break/continue has a code from FINALLY_EXIT_JUMPS.
constexpr int FINALLY_EXIT_NORMAL = 0;
constexpr int FINALLY_EXIT_ERROR = 1;
constexpr int FINALLY_EXIT_RETURN = 2;
constexpr int FINALLY_EXIT_JUMPS = 3;

// True for a condition that is the constant `true` (annotated by the analysis). A constant of another type is an
// error already reported (E0301): it counts as `true`, so that it causes no other error (E0400).
bool alwaysTrue(const std::shared_ptr<Expr>& condition)
{
    if (!condition || !condition->constantValue()) {
        return false;
    }

    const auto& type = condition->analyzedType();
    return !type || type->kind() != VariableType::Bool || condition->constantValue()->toIkiBool();
}

} // namespace

bool Compiler::diverges(const Stmt& stmt)
{
    // Uses the annotations of the analysis, so it is called after the statement has been compiled. The `if`
    // conditions are not evaluated (`if (true) return 1;` does not count): an `if` diverges only when all its
    // branches, `else` included, do. A loop diverges when it has no `break` (T23) and it never ends (condition
    // always `true`) or it ends only through an `else` branch that diverges. `break` and `continue` do not
    // complete normally either (the code after them is unreachable). A nested function declaration does not
    // return from the enclosing one.
    switch (stmt.type()) {
        case Stmt::Type::Return:
        case Stmt::Type::Break:
        case Stmt::Type::Continue:
        case Stmt::Type::Panic: // T42
            return true;
        case Stmt::Type::Try: {
            // T42: the body and the catch (an error that is not caught does not complete the statement either), or
            // the finally block.
            const auto& tryStmt = static_cast<const TryStmt&>(stmt);
            const bool bodyDiverges =
                diverges(*tryStmt.body()) && (!tryStmt.catchBody() || diverges(*tryStmt.catchBody()));
            return bodyDiverges || (tryStmt.finallyBody() && diverges(*tryStmt.finallyBody()));
        }
        case Stmt::Type::Block: {
            const auto& statements = static_cast<const BlockStmt&>(stmt).statements();
            return statements &&
                   std::any_of(statements->begin(), statements->end(), [](const auto& s) { return s && diverges(*s); });
        }
        case Stmt::Type::If: {
            const auto& ifStmt = static_cast<const IfStmt&>(stmt);

            if (!ifStmt.elseBranch() || !diverges(*ifStmt.elseBranch())) {
                return false;
            }

            return std::all_of(ifStmt.ifBranches()->begin(), ifStmt.ifBranches()->end(), [](const auto& branch) {
                return branch.second && diverges(*branch.second);
            });
        }
        case Stmt::Type::Match: {
            // T32a: a `match` is complete (else it is an error), it diverges when every arm does.
            const auto& arms = static_cast<const MatchStmt&>(stmt).arms();
            return !arms.empty() && std::all_of(arms.begin(), arms.end(), [](const MatchArm& arm) {
                return arm.body && diverges(*arm.body);
            });
        }
        case Stmt::Type::While: {
            const auto& whileStmt = static_cast<const WhileStmt&>(stmt);
            const bool endless = alwaysTrue(whileStmt.condition());
            const bool elseDiverges = whileStmt.elseBranch() && diverges(*whileStmt.elseBranch());
            return (endless || elseDiverges) && !breaksOut(*whileStmt.body(), labelName(whileStmt.label()));
        }
        case Stmt::Type::For: {
            const auto& forStmt = static_cast<const ForStmt&>(stmt);
            // T35a: a `for (x in c)` always ends.
            const bool endless = !forStmt.isForIn() && (!forStmt.condition() || alwaysTrue(forStmt.condition()));
            const bool elseDiverges = forStmt.elseBranch() && diverges(*forStmt.elseBranch());
            return (endless || elseDiverges) && !breaksOut(*forStmt.body(), labelName(forStmt.label()));
        }
        default:
            return false;
    }
}

bool Compiler::breaksOut(const Stmt& stmt, const RawString& label)
{
    // nested: inside the body of a loop nested in the one of the label, where only a labeled break exits it.
    const auto search = [&label](const auto& self, const Stmt& s, bool nested) -> bool {
        const auto any = [&](const auto& statements) {
            return statements && std::any_of(statements->begin(), statements->end(), [&](const auto& child) {
                       return child && self(self, *child, nested);
                   });
        };

        switch (s.type()) {
            case Stmt::Type::Break: {
                const auto& target = static_cast<const LoopControlStmt&>(s).label();
                return target ? !label.empty() && labelName(target) == label : !nested;
            }
            case Stmt::Type::Block:
                return any(static_cast<const BlockStmt&>(s).statements());
            case Stmt::Type::Try: {
                const auto& tryStmt = static_cast<const TryStmt&>(s);
                return self(self, *tryStmt.body(), nested) ||
                       (tryStmt.catchBody() && self(self, *tryStmt.catchBody(), nested)) ||
                       (tryStmt.finallyBody() && self(self, *tryStmt.finallyBody(), nested));
            }
            case Stmt::Type::If: {
                const auto& ifStmt = static_cast<const IfStmt&>(s);
                const bool inBranches =
                    std::any_of(ifStmt.ifBranches()->begin(), ifStmt.ifBranches()->end(), [&](const auto& branch) {
                        return branch.second && self(self, *branch.second, nested);
                    });
                return inBranches || (ifStmt.elseBranch() && self(self, *ifStmt.elseBranch(), nested));
            }
            case Stmt::Type::Match: {
                // T32a.
                const auto& arms = static_cast<const MatchStmt&>(s).arms();
                return std::any_of(arms.begin(), arms.end(), [&](const MatchArm& arm) {
                    return arm.body && self(self, *arm.body, nested);
                });
            }
            // The body of a nested loop belongs to it (only a labeled break there exits the outer loop); its else
            // branch is outside of it.
            case Stmt::Type::While: {
                const auto& loop = static_cast<const WhileStmt&>(s);
                return self(self, *loop.body(), true) || (loop.elseBranch() && self(self, *loop.elseBranch(), nested));
            }
            case Stmt::Type::For: {
                const auto& loop = static_cast<const ForStmt&>(s);
                return self(self, *loop.body(), true) || (loop.elseBranch() && self(self, *loop.elseBranch(), nested));
            }
            default:
                return false;
        }
    };
    return search(search, stmt, false);
}

Variant Compiler::visit(const WhileStmt& stmt)
{
    assert(stmt.condition());
    assert(stmt.body());

    // condition; GotoIfFalse else; body; Goto condition; else: else branch; end (target of `break`).
    auto pcPreCondition = chunk().codeSize();

    // T32: the names assigned in the loop are not narrowed in it (the next iteration sees the assignment) nor after.
    forgetNarrowings(assignedNames(stmt));
    compileCondition(stmt.condition());
    const auto facts = conditionFacts(*stmt.condition());

    checkCondition(*stmt.condition(), true, stmt.body().get());

    const auto pcAfterCondition = writeConditionJump();

    if (m_recorder) {
        m_recorder->label(stmt.label());
    }

    m_loops.push_back(LoopContext{m_env->stackSize(), pcPreCondition, {}, {}, stmt.label()});
    const auto depth = m_narrowings.size();
    m_narrowings.push_back(facts.whenTrue);

    try {
        compile(stmt.body());
    } catch (...) {
        m_narrowings.resize(depth);
        m_loops.pop_back();
        throw;
    }

    m_narrowings.resize(depth);
    const auto loop = popLoop();

    OpGotoWriter(chunk(), chunk().currentLine(), pcPreCondition).write();

    landConditionJump(pcAfterCondition);

    if (stmt.elseBranch()) {
        compile(stmt.elseBranch());
    }

    for (const auto pc : loop.breakJumps) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    return Variant();
}

Variant Compiler::visit(const ForStmt& stmt)
{
    assert(stmt.body());

    // The loop has its own scope: the variable declared by the initializer is not visible after the loop
    // and its stack slot is released when the loop ends.
    const auto previous = m_env;
    const auto stackSize = m_env->stackSize();
    // T32: the names assigned in the loop are not narrowed in it nor after.
    forgetNarrowings(assignedNames(stmt));
    m_env = std::make_shared<Environment>(m_env);

    if (m_recorder) {
        m_recorder->scope(m_env, SemanticRecorder::ScopeKind::Block, stmt.span());
        m_recorder->label(stmt.label());
    }

    try {
        if (stmt.isForIn()) {
            compileForIn(stmt);
        }
        else {
            compileForLoop(stmt);
        }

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

void Compiler::compileForLoop(const ForStmt& stmt)
{
    if (stmt.initializer()) {
        compile(stmt.initializer());
    }

    auto pcPreCondition = chunk().codeSize();
    ikisize_t pc = pcPreCondition;
    ikisize_t pcGotoAfterCondition = 0;

    if (stmt.condition()) {
        compileCondition(stmt.condition());

        checkCondition(*stmt.condition(), true, stmt.body().get());

        pcGotoAfterCondition = writeConditionJump();
    }

    // initializer; condition; GotoIfFalse else; body; continue: close the upvalues of the loop variable, increment,
    // Goto condition; else: else branch (the loop variable is still visible); end (target of `break`).
    m_loops.push_back(LoopContext{m_env->stackSize(), -1, {}, {}, stmt.label()});

    try {
        compile(stmt.body());
    } catch (...) {
        m_loops.pop_back();
        throw;
    }

    const auto loop = popLoop();

    for (const auto jump : loop.continueJumps) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(jump);
    }

    // Each iteration has its own copy of the loop variable: closures created in the body keep the value of
    // their iteration, the increment works on a fresh variable.
    if (stmt.initializer() && stmt.initializer()->type() == Stmt::Type::VarDeclaration) {
        const auto& name = std::static_pointer_cast<VarDeclarationStmt>(stmt.initializer())->name();

        if (const auto* symbol = m_env->findLocal(name); symbol && symbol->captured) {
            OpCloseUpvaluesWriter(chunk(), chunk().currentLine(), symbol->stackIndex).write();
        }
    }

    if (stmt.increment()) {
        // The increment is an expression evaluated for its side effects only.
        compileDiscarded(stmt.increment());
    }

    OpGotoWriter(chunk(), chunk().currentLine(), pc).write();

    if (stmt.condition()) {
        landConditionJump(pcGotoAfterCondition);
    }

    if (stmt.elseBranch()) {
        compile(stmt.elseBranch());
    }

    for (const auto jump : loop.breakJumps) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(jump);
    }
}

Compiler::LoopContext Compiler::popLoop()
{
    auto loop = std::move(m_loops.back());
    m_loops.pop_back();

    // W0008: a label that no break/continue uses (T37); `@_name` silences it.
    if (loop.label && !loop.labelUsed && !labelName(loop.label).starts_with("@_")) {
        const auto name = labelName(loop.label);
        auto diagnostic = Diagnostic::warning("W0008", "unused label `" + name + "`");
        diagnostic.primary = Label::at(loop.label->span());
        diagnostic.help.push_back("remove it, or prefix it with an underscore: `@_" + name.substr(1) + "`");
        diagnostic.fixes.push_back(Fix{"remove the label",
                                       {FixEdit{loop.label->span(), "", name, FixEdit::Adjust::WithColonAfter}},
                                       Fix::Safety::Safe});
        warn(std::move(diagnostic));
    }

    return loop;
}

Variant Compiler::visit(const LoopControlStmt& stmt)
{
    if (m_loops.empty()) {
        if (m_tolerant) {
            return Variant();
        }

        // The parser reports E0106 and the compiler runs only on programs without syntax errors.
        throw InternalCompilerError("code generation",
                                    std::string("`") + (stmt.isBreak() ? "break" : "continue") +
                                        "` outside of a loop reached the compiler (the parser rejects it, E0106)");
    }

    // The target: the innermost loop, or the one with the label (T37: the parser checked that it exists).
    auto target = m_loops.rbegin();

    if (stmt.label()) {
        target = std::find_if(m_loops.rbegin(), m_loops.rend(), [&](const LoopContext& loop) {
            return loop.label && labelName(loop.label) == labelName(stmt.label());
        });

        if (target == m_loops.rend()) {
            if (m_tolerant) {
                return Variant();
            }

            throw InternalCompilerError("code generation",
                                        "the label `" + labelName(stmt.label()) +
                                            "` of a break/continue is not the one of an enclosing loop (the parser "
                                            "rejects it, E0107)");
        }

        target->labelUsed = true;

        if (m_recorder) {
            m_recorder->labelUse(*stmt.label(), target->label);
        }
    }

    // The code after the jump is unreachable, so the stack size known by the environment does not change.
    const auto index = static_cast<std::size_t>(std::distance(target, m_loops.rend()) - 1);
    emitLoopExit(index, stmt.isBreak(), stmt.line(), stmt.keyword() ? stmt.keyword()->span() : stmt.span());

    return Variant();
}

void Compiler::reportFinallyExit(const TryContext& block, const std::string& what, const Span& at)
{
    auto diagnostic = Diagnostic::error("E0404", what + " cannot leave a `finally` block");
    diagnostic.primary = Label::at(at, "this would leave the `finally` block");

    if (block.keyword) {
        diagnostic.secondary.push_back(Label::at(block.keyword->span(), "the `finally` block starts here"));
    }

    diagnostic.notes.push_back(
        "a `finally` block always completes, so that it cannot hide the error or the `return` that is leaving");
    report(std::move(diagnostic));
}

void Compiler::emitLoopExit(std::size_t loopIndex, bool isBreak, ikisize_t line, const Span& at)
{
    // T42: the `try` statements between here and the loop: the handlers are removed; a finally block runs first, and
    // goes on with the jump.
    for (auto it = m_tries.rbegin(); it != m_tries.rend() && it->loopDepth > loopIndex; ++it) {
        if (it->kind == TryContext::Kind::FinallyBlock) {
            reportFinallyExit(*it, isBreak ? "`break`" : "`continue`", at);
            return;
        }

        if (it->kind == TryContext::Kind::Finally) {
            auto& block = *it;
            int code = -1;

            for (const auto& exit : block.exits) {
                if (!exit.isReturn && exit.isBreak == isBreak && exit.loop == loopIndex) {
                    code = exit.code;
                }
            }

            if (code < 0) {
                code = FINALLY_EXIT_JUMPS + static_cast<int>(block.exits.size());
                block.exits.push_back(TryContext::Exit{code, false, isBreak, loopIndex});
            }

            if (m_env->stackSize() != block.stackSize + 2) {
                OpStackPopWriter(chunk(), line, block.stackSize + 2).write();
            }

            OpTryEndWriter(chunk(), line).write();
            GarbageObjectsListType unused;
            OpConstantWriter(chunk(), line, createConstant(static_cast<ikiint64_t>(code), unused)).write();
            OpLocalVariableSetWriter(chunk(), line, block.stackSize).write();
            OpPopWriter(chunk(), line).write();
            block.jumps.push_back(chunk().codeSize());
            OpGotoWriter(chunk(), line, 0).write();
            return;
        }

        OpTryEndWriter(chunk(), line).write();
    }

    // Drop the slots of the scopes inside the loop (closing their upvalues), then jump.
    auto& loop = m_loops[loopIndex];

    if (m_env->stackSize() != loop.stackSize) {
        OpStackPopWriter(chunk(), line, loop.stackSize).write();
    }

    if (!isBreak && loop.continueTarget >= 0) {
        OpGotoWriter(chunk(), line, loop.continueTarget).write();
    }
    else {
        (isBreak ? loop.breakJumps : loop.continueJumps).push_back(chunk().codeSize());
        OpGotoWriter(chunk(), line, 0).write();
    }
}

void Compiler::emitReturn(ikisize_t line, const std::string& what, const Span& at)
{
    // T42: the value is on top of the stack; the handlers of the `try` statements around are removed, and a finally
    // block runs first, then returns the value (kept in its hidden slot).
    for (auto it = m_tries.rbegin(); it != m_tries.rend(); ++it) {
        if (it->kind == TryContext::Kind::FinallyBlock) {
            reportFinallyExit(*it, what, at);
            return;
        }

        if (it->kind == TryContext::Kind::Finally) {
            auto& block = *it;

            if (std::none_of(block.exits.begin(), block.exits.end(), [](const auto& exit) { return exit.isReturn; })) {
                block.exits.push_back(TryContext::Exit{FINALLY_EXIT_RETURN, true, false, 0});
            }

            OpLocalVariableSetWriter(chunk(), line, block.stackSize + 1).write();
            OpPopWriter(chunk(), line).write();

            if (m_env->stackSize() - 1 != block.stackSize + 2) {
                OpStackPopWriter(chunk(), line, block.stackSize + 2).write();
            }

            OpTryEndWriter(chunk(), line).write();
            GarbageObjectsListType unused;
            OpConstantWriter(chunk(), line, createConstant(static_cast<ikiint64_t>(FINALLY_EXIT_RETURN), unused))
                .write();
            OpLocalVariableSetWriter(chunk(), line, block.stackSize).write();
            OpPopWriter(chunk(), line).write();
            block.jumps.push_back(chunk().codeSize());
            OpGotoWriter(chunk(), line, 0).write();
            return;
        }

        OpTryEndWriter(chunk(), line).write();
    }

    OpReturnWriter(chunk(), line).write();
}

Variant Compiler::visit(const ReturnStmt& stmt)
{
    // T34a: `init` returns the instance; `return;` ends it early.
    if (function()->type() == Function::Type::Function && m_currentDeclaration &&
        m_currentDeclaration->isInitializer()) {
        if (stmt.value()) {
            auto diagnostic = Diagnostic::error("E0403", "`init` cannot return a value");
            diagnostic.primary =
                semantic::labelOn(*stmt.value(), stmt.keyword(), "the constructor returns the instance");
            diagnostic.help.push_back("remove the value: `return;`");
            report(std::move(diagnostic));
        }

        OpLocalVariableWriter(chunk(), stmt.line(), 0).write();
        m_env->incStack(chunk());
        emitReturn(stmt.line(), "`return`", stmt.keyword() ? stmt.keyword()->span() : stmt.span());
        m_env->decStack(chunk());
        return Variant();
    }

    // Errors point at the value or at the `return` keyword (top-level code may return a value of any type, D1).
    const auto* declaration = function()->type() == Function::Type::Function ? m_currentDeclaration : nullptr;
    const auto& returnType = function()->returnType();
    const auto addReturnTypeLabel = [&](Diagnostic& diagnostic) {
        if (declaration && declaration->returnTypeSpan()) {
            diagnostic.secondary.push_back(
                Label::at(*declaration->returnTypeSpan(),
                          "expected " + semantic::quoted(returnType) + " because of the return type"));
        }
        else if (declaration) {
            diagnostic.secondary.push_back(Label::at(
                declaration->name()->span(),
                semantic::quoted(semantic::nameOf(declaration->name())) + " has no return type: it returns `none`"));
        }
    };

    // T43: a generator function ends with `return;` (its generator has no more values).
    const bool generator = compilingGenerator();

    if (stmt.value() && generator) {
        auto diagnostic = Diagnostic::error("E0408", "a generator function cannot return a value");
        diagnostic.primary = semantic::labelOn(*stmt.value(), stmt.keyword(), "a value returned");
        addReturnTypeLabel(diagnostic);
        diagnostic.help.push_back("give it with `yield` and end the function with `return;`");
        report(std::move(diagnostic));
    }

    if (stmt.value() && !generator) {
        // The value is compiled first so that errors inside it are reported before the type mismatch.
        const auto& valueType =
            compile(stmt.value(), declaration && !returnType.isUnresolved() ? std::optional(returnType) : std::nullopt);

        if (declaration && valueType && !returnType.isUnresolved() && !isAssignable(returnType, *valueType)) {
            auto diagnostic = semantic::mismatchedTypes(
                "E0401", semantic::labelOn(*stmt.value(), stmt.keyword()), returnType, *valueType);
            addReturnTypeLabel(diagnostic);

            if (returnType.kind() == VariableType::None) {
                diagnostic.help.push_back("remove the value, or declare the return type: `fun " +
                                          semantic::nameOf(declaration->name()) + "(...) : " + valueType->toString() +
                                          "`");
            }

            report(std::move(diagnostic));
        }

        emitReturn(stmt.line(), "`return`", stmt.keyword() ? stmt.keyword()->span() : stmt.span());
        m_env->decStack(chunk());
    }
    else {
        if (declaration && returnType.kind() != VariableType::None && !generator) {
            auto diagnostic = Diagnostic::error("E0402",
                                                "`return` without a value in function " +
                                                    semantic::quoted(semantic::nameOf(declaration->name())) +
                                                    ", which returns " + semantic::quoted(returnType));
            if (stmt.keyword()) {
                diagnostic.primary =
                    Label::at(stmt.keyword()->span(), "expected a value of type " + semantic::quoted(returnType));
            }
            else {
                diagnostic.primary = Label::atLine(stmt.line());
            }

            addReturnTypeLabel(diagnostic);
            report(std::move(diagnostic));
        }

        OpConstantWriter(chunk(), stmt.line(), createConstant()).write();
        m_env->incStack(chunk());
        emitReturn(stmt.line(), "`return`", stmt.keyword() ? stmt.keyword()->span() : stmt.span());
        m_env->decStack(chunk());
    }

    return Variant();
}

void Compiler::compileForIn(const ForStmt& stmt)
{
    // Hidden locals of the scope of the loop: the container, its version (a change of its length stops the loop with
    // an error) and the position. `$` makes names that the source cannot write.
    const auto line = stmt.iterable()->line();
    const auto hidden = [&](const char* name) {
        const auto token = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                   line,
                                                   stmt.iterable()->column(),
                                                   stmt.iterable()->span().start,
                                                   Variant(RawString(name)),
                                                   stmt.iterable()->span());
        auto* symbol = define(Symbol::Kind::Variable, token, std::nullopt, m_env->stackSize() - 1);

        if (symbol) {
            symbol->used = true;
            symbol->reassigned = true;
        }

        return m_env->stackSize() - 1;
    };

    // T44e: `for (i in range(...))` counts.
    const auto* rangeCall = dynamic_cast<const CallExpr*>(stmt.iterable().get());
    const auto* rangeCallee = rangeCall ? dynamic_cast<const VariableExpr*>(rangeCall->callee().get()) : nullptr;

    if (rangeCallee && semantic::nameOf(rangeCallee->name()) == "range" && stmt.variables().size() == 1 &&
        (stmt.patterns().empty() || !stmt.patterns()[0])) {
        m_rangeLoop = rangeCall;
        m_rangeOperands.reset();
    }

    const auto& containerType = compile(stmt.iterable());
    m_rangeLoop = nullptr;

    if (const auto start = std::exchange(m_rangeOperands, std::nullopt)) {
        compileForRange(stmt, *start);
        return;
    }

    const auto container = hidden("$container");

    if (containerType && containerType->isGenerator()) {
        // T43.
        compileForGenerator(stmt, *containerType, container);
        return;
    }

    // T35: also a set and a deque; not a heap (its order is not the one of its elements). T65: bytes, their bytes.
    const bool isBytes = containerType && containerType->kind() == VariableType::Bytes;
    const bool iterable =
        isBytes || (containerType && containerType->isContainer() && containerType->kind() != VariableType::Heap);
    if (containerType && !iterable) {
        auto diagnostic =
            Diagnostic::error("E0314", "cannot iterate over a value of type " + semantic::quoted(*containerType));
        diagnostic.primary =
            semantic::labelOn(*stmt.iterable(), nullptr, "of type " + semantic::quoted(*containerType));
        diagnostic.notes.push_back(
            "`for (... in ...)` goes over the elements of a list, a set or a deque, the keys of a map, the values "
            "of a generator, or bytes");
        if (containerType->kind() == VariableType::Heap) {
            diagnostic.help.push_back("a heap gives its elements in order with `pop()`, or sorted with `toList()`");
        }

        report(std::move(diagnostic));
    }

    const bool usable = iterable;
    const bool isMap = usable && containerType->kind() == VariableType::Map;
    OpLocalVariableWriter(chunk(), line, container).write();
    OpContainerWriter(chunk(), line, ContainerOperation::Version).write();
    m_env->incStack(chunk());
    const auto version = hidden("$version");
    GarbageObjectsListType unused;
    OpConstantWriter(chunk(), line, createConstant(static_cast<ikiint64_t>(0), unused)).write();
    m_env->incStack(chunk());
    const auto position = hidden("$position");

    // The container must not have changed: asked before the length, or the loop would end in silence when what is left
    // is shorter than the position (T91).
    const auto pcCondition = chunk().codeSize();
    OpLocalVariableWriter(chunk(), line, container).write();
    OpLocalVariableWriter(chunk(), line, version).write();
    OpContainerWriter(chunk(), line, ContainerOperation::CheckVersion).withSpan(stmt.iterable()->span()).write();
    // condition: position < length
    OpLocalVariableWriter(chunk(), line, position).write();
    OpLocalVariableWriter(chunk(), line, container).write();
    OpContainerWriter(chunk(), line, ContainerOperation::Length).write();
    OpBinaryWriter(chunk(), line, OpBinaryOperatorType::Less).write();
    const auto pcExit = chunk().codeSize();
    OpGotoIfFalseWriter(chunk(), line, 0).write();

    // The variables of the iteration, in a scope of their own (closures keep the values of their iteration).
    const auto iterationBase = m_env->stackSize();
    const auto loopEnv = m_env;
    m_env = std::make_shared<Environment>(loopEnv);

    if (m_recorder) {
        m_recorder->scope(m_env, SemanticRecorder::ScopeKind::Block, stmt.span());
    }

    std::size_t variableIndex = 0;
    const auto defineVariable = [&](const std::shared_ptr<Token>& name, const std::optional<Type>& type) {
        m_env->incStack(chunk());
        const auto& pattern = stmt.patterns()[variableIndex++];

        if (pattern) {
            // T62: `for ((k, v) in pairs)`: the element in a hidden slot, then one variable per name.
            if (auto* symbol = define(Symbol::Kind::Variable, name, type, m_env->stackSize() - 1)) {
                symbol->used = true;
                symbol->reassigned = true;
            }

            declarePattern(*pattern, type, pattern->span, Symbol::Kind::Variable, [](Symbol& symbol) {
                symbol.reassigned = true;
            });
            return;
        }

        // A variable of the iteration (assigning it does not change the container): never "never reassigned".
        if (auto* symbol = define(Symbol::Kind::Variable, name, type, m_env->stackSize() - 1)) {
            symbol->reassigned = true;
        }
    };
    std::optional<Type> first;
    std::optional<Type> second;

    if (usable) {
        if (isMap) {
            first = containerType->key();
            second = containerType->value();
        }
        else if (stmt.variables().size() == 2) {
            first = Type(VariableType::Int);
            second = isBytes ? Type(VariableType::Int) : containerType->element();
        }
        else {
            first = isBytes ? Type(VariableType::Int) : containerType->element();
        }
    }

    if (stmt.variables().size() == 2 && usable && !isMap) {
        // `for (i, x in list)`: the position, then the element.
        OpLocalVariableWriter(chunk(), line, position).write();
        defineVariable(stmt.variables()[0], first);
        OpLocalVariableWriter(chunk(), line, container).write();
        OpLocalVariableWriter(chunk(), line, position).write();
        OpContainerWriter(chunk(), line, ContainerOperation::KeyAt).write();
        defineVariable(stmt.variables()[1], second);
    }
    else {
        // The element of a list, or the key of a map (and its value).
        OpLocalVariableWriter(chunk(), line, container).write();
        OpLocalVariableWriter(chunk(), line, position).write();
        OpContainerWriter(chunk(), line, ContainerOperation::KeyAt).write();
        defineVariable(stmt.variables()[0], first);

        if (stmt.variables().size() == 2) {
            OpLocalVariableWriter(chunk(), line, container).write();
            OpLocalVariableWriter(chunk(), line, position).write();
            OpContainerWriter(chunk(), line, ContainerOperation::ValueAt).write();
            defineVariable(stmt.variables()[1], second);
        }
    }

    m_loops.push_back(LoopContext{iterationBase, -1, {}, {}, stmt.label()});

    try {
        compile(stmt.body());
    } catch (...) {
        m_loops.pop_back();
        endScope(loopEnv);
        throw;
    }

    const auto loop = popLoop();
    warnUnused(*m_env);
    endScope(loopEnv);
    // End of the iteration: its variables go (and the closures that captured them keep their values).
    OpStackPopWriter(chunk(), chunk().currentLine(), iterationBase).write();

    // continue: position = position + 1
    for (const auto pc : loop.continueJumps) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    OpLocalVariableWriter(chunk(), line, position).write();
    OpConstantWriter(chunk(), line, createConstant(static_cast<ikiint64_t>(1), unused)).write();
    OpBinaryWriter(chunk(), line, OpBinaryOperatorType::Plus).write();
    OpLocalVariableSetWriter(chunk(), line, position).write();
    OpPopWriter(chunk(), line).write();
    OpGotoWriter(chunk(), line, pcCondition).write();

    OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcExit);

    if (stmt.elseBranch()) {
        compile(stmt.elseBranch());
    }

    for (const auto pc : loop.breakJumps) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }
}

bool Compiler::compilingGenerator() const
{
    return m_currentDeclaration && function()->type() == Function::Type::Function &&
           m_currentDeclaration->isGenerator() && function()->returnType().isGenerator();
}

void Compiler::compileForGenerator(const ForStmt& stmt, const Type& type, ikisize_t generator)
{
    // T43: in a finally block that closes the generator (compileWithFinally()), so that a `break`, a `return` or an error
    // that leaves the loop runs the `finally` blocks of the generator function; at the end it has ended already:
    //   [position = 0]                     for (i, x in g)
    //   condition: g.HasNext; GotoIfFalse exit
    //   [i = position;] x = g.Next; body; StackPop; continue: [position += 1;] Goto condition
    //   exit: else branch
    const auto line = stmt.iterable()->line();
    const auto span = stmt.iterable()->span();
    const auto hidden = [&](const char* name) {
        const auto token = std::make_shared<Token>(
            Token::TokenType::IDENTIFIER, line, stmt.iterable()->column(), span.start, Variant(RawString(name)), span);
        if (auto* symbol = define(Symbol::Kind::Variable, token, std::nullopt, m_env->stackSize() - 1)) {
            symbol->used = true;
            symbol->reassigned = true;
        }

        return m_env->stackSize() - 1;
    };
    const auto loopBody = [&] {
        GarbageObjectsListType unused;
        const auto start = m_env->stackSize();
        std::optional<ikisize_t> position;

        if (stmt.variables().size() == 2) {
            OpConstantWriter(chunk(), line, createConstant(static_cast<ikiint64_t>(0), unused)).write();
            m_env->incStack(chunk());
            position = hidden("$position");
        }

        const auto pcCondition = chunk().codeSize();
        OpLocalVariableWriter(chunk(), line, generator).write();
        // T39: with one variable, its value replaces the generator (ForNext); with two, the position first.
        const auto pcExit = chunk().codeSize();

        if (position) {
            OpGeneratorWriter(chunk(), line, GeneratorOperation::HasNext).withSpan(span).write();
            OpGotoIfFalseWriter(chunk(), line, 0).write();
        }
        else {
            OpGeneratorWriter(chunk(), line, GeneratorOperation::ForNext).withSpan(span).write();
        }

        // The variables of the iteration, in a scope of their own (closures keep the values of their iteration).
        const auto iterationBase = m_env->stackSize();
        const auto loopEnv = m_env;
        m_env = std::make_shared<Environment>(loopEnv);

        if (m_recorder) {
            m_recorder->scope(m_env, SemanticRecorder::ScopeKind::Block, stmt.span());
        }

        std::size_t variableIndex = 0;
        const auto defineVariable = [&](const std::shared_ptr<Token>& name, const Type& variableType) {
            m_env->incStack(chunk());
            const auto& pattern = stmt.patterns()[variableIndex++];
            auto* symbol = define(Symbol::Kind::Variable, name, variableType, m_env->stackSize() - 1);

            if (symbol) {
                symbol->reassigned = true;
                symbol->used = symbol->used || pattern.has_value();
            }

            if (pattern) {
                declarePattern(*pattern, variableType, pattern->span, Symbol::Kind::Variable, [](Symbol& s) {
                    s.reassigned = true;
                });
            }
        };

        if (position) {
            OpLocalVariableWriter(chunk(), line, *position).write();
            defineVariable(stmt.variables()[0], Type(VariableType::Int));
            OpLocalVariableWriter(chunk(), line, generator).write();
            OpGeneratorWriter(chunk(), line, GeneratorOperation::Next).withSpan(span).write();
        }

        defineVariable(stmt.variables().back(), type.element());

        m_loops.push_back(LoopContext{iterationBase, -1, {}, {}, stmt.label()});

        try {
            compile(stmt.body());
        } catch (...) {
            m_loops.pop_back();
            endScope(loopEnv);
            throw;
        }

        const auto loop = popLoop();
        warnUnused(*m_env);
        endScope(loopEnv);
        OpStackPopWriter(chunk(), chunk().currentLine(), iterationBase).write();

        for (const auto pc : loop.continueJumps) {
            OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
        }

        if (position) {
            OpLocalVariableWriter(chunk(), line, *position).write();
            OpConstantWriter(chunk(), line, createConstant(static_cast<ikiint64_t>(1), unused)).write();
            OpBinaryWriter(chunk(), line, OpBinaryOperatorType::Plus).write();
            OpLocalVariableSetWriter(chunk(), line, *position).write();
            OpPopWriter(chunk(), line).write();
        }

        OpGotoWriter(chunk(), line, pcCondition).write();

        if (position) {
            OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize())
                .writeOnlyCodeAt(pcExit + static_cast<ikisize_t>(sizeof(OpGeneratorMapper)));
        }
        else {
            OpGeneratorWriter(chunk(), line, GeneratorOperation::ForNext, chunk().codeSize())
                .writeOnlyOperandAt(pcExit);
        }

        if (stmt.elseBranch()) {
            compile(stmt.elseBranch());
        }

        for (const auto pc : loop.breakJumps) {
            OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
        }

        if (m_env->stackSize() != start) {
            OpStackPopWriter(chunk(), chunk().currentLine(), start).write();
            m_env->decStack(chunk(), m_env->stackSize() - start);
        }
    };
    compileWithFinally(line, stmt.span(), nullptr, loopBody, [&] {
        OpLocalVariableWriter(chunk(), line, generator).write();
        OpGeneratorWriter(chunk(), line, GeneratorOperation::Close).withSpan(span).write();
        OpPopWriter(chunk(), line).write();
    });
}

Variant Compiler::visit(const YieldStmt& stmt)
{
    // T43.
    const auto* declaration = function()->type() == Function::Type::Function ? m_currentDeclaration : nullptr;
    const auto& returnType = function()->returnType();
    const auto at = stmt.keyword() ? stmt.keyword()->span() : stmt.span();
    const auto line = stmt.line();
    const bool generator = declaration && returnType.isGenerator();

    if (!generator && !(declaration && returnType.isUnresolved())) {
        auto diagnostic = Diagnostic::error(
            "E0406",
            declaration ? "`yield` in a function that does not return a generator" : "`yield` outside of a function");
        diagnostic.primary = Label::at(
            at,
            declaration ? "the function does not return a `generator<T>`" : "only a generator function gives values");
        if (declaration && declaration->returnTypeSpan()) {
            diagnostic.secondary.push_back(
                Label::at(*declaration->returnTypeSpan(), "the return type is " + semantic::quoted(returnType)));
        }

        diagnostic.help.push_back(
            declaration ? "declare the return type of the generator: `: generator<int>` for the values of type `int`"
                        : "put the code in a generator function: `fun values() : generator<int> { yield 1; }`");
        report(std::move(diagnostic));
    }

    for (const auto& context : m_tries) {
        if (context.kind == TryContext::Kind::FinallyBlock && context.keyword) {
            auto diagnostic = Diagnostic::error("E0409", "`yield` in a `finally` block");
            diagnostic.primary = Label::at(at, "the generator cannot stop here");
            diagnostic.secondary.push_back(Label::at(context.keyword->span(), "the `finally` block starts here"));
            diagnostic.notes.push_back(
                "a generator that is closed while it waits at a `yield` runs its `finally` blocks, which must end");
            report(std::move(diagnostic));
            break;
        }
    }

    if (stmt.isDelegation()) {
        // `yield* values;`: the loop made by the parser.
        if (stmt.loop()) {
            compile(stmt.loop());
        }

        return Variant();
    }

    const auto element = generator ? std::optional(returnType.element()) : std::nullopt;
    const auto valueType = compile(stmt.value(), element);

    if (element && valueType && !isAssignable(*element, *valueType)) {
        auto diagnostic =
            semantic::mismatchedTypes("E0407", semantic::labelOn(*stmt.value(), stmt.keyword()), *element, *valueType);
        if (declaration->returnTypeSpan()) {
            diagnostic.secondary.push_back(
                Label::at(*declaration->returnTypeSpan(),
                          "expected " + semantic::quoted(*element) + " because of the return type"));
        }

        report(std::move(diagnostic));
    }

    // Closed while it waits here, the generator runs the `finally` blocks around (as a `return;`); without them it just
    // ends.
    const bool finallyAround = std::any_of(m_tries.begin(), m_tries.end(), [](const TryContext& context) {
        return context.kind == TryContext::Kind::Finally;
    });
    const auto pcYield = chunk().codeSize();
    OpGeneratorWriter(chunk(), line, GeneratorOperation::Yield).withSpan(stmt.value()->span()).write();
    m_env->decStack(chunk());

    if (finallyAround) {
        const auto pcOver = chunk().codeSize();
        OpGotoWriter(chunk(), line, 0).write();
        OpGeneratorWriter(chunk(), line, GeneratorOperation::Yield, chunk().codeSize()).writeOnlyOperandAt(pcYield);
        OpConstantWriter(chunk(), line, createConstant()).write();
        m_env->incStack(chunk());
        emitReturn(line, "`yield`", at);
        m_env->decStack(chunk());
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcOver);
    }

    return Variant();
}

Variant Compiler::visit(const PanicStmt& stmt)
{
    // T42: a string (a new error E0513) or an error (raised again).
    const auto& type = compile(stmt.value());
    const Type expected = Type::unionOf({Type(VariableType::String), Type(VariableType::Error)});

    if (type && !isAssignable(expected, *type)) {
        auto diagnostic =
            semantic::mismatchedTypes("E0321", semantic::labelOn(*stmt.value(), stmt.keyword()), expected, *type);
        diagnostic.message = "`panic` needs a string or an error, found " + semantic::quoted(*type);
        diagnostic.help.push_back("give it a message: `panic(\"...\")`");
        report(std::move(diagnostic));
    }

    OpErrorWriter(chunk(), stmt.line(), ErrorOperation::Panic).withSpan(stmt.span()).write();
    m_env->decStack(chunk());
    return Variant();
}

Variant Compiler::visit(const TryStmt& stmt)
{
    if (!stmt.finallyBody()) {
        compileTryCatch(stmt);
        return Variant();
    }

    compileWithFinally(
        stmt.line(),
        stmt.span(),
        stmt.finallyKeyword(),
        [&] {
            if (stmt.catchBody()) {
                compileTryCatch(stmt);
            }
            else {
                compile(stmt.body());
            }
        },
        [&] { compile(stmt.finallyBody()); });
    return Variant();
}

void Compiler::compileWithFinally(ikisize_t line,
                                  const Span& span,
                                  const std::shared_ptr<Token>& finallyKeyword,
                                  const std::function<void()>& body,
                                  const std::function<void()>& finallyBlock)
{
    // T42: with a finally block, every way out of the body (and of the catch) goes through the finally block:
    //   Constant 0; Constant none          the hidden slots h (the code of the way out) and h + 1 (its value)
    //   TryBegin handler                   (at height h + 2)
    //   body (and catch)                   a way out: its code and value in the slots, TryEnd, Goto finally
    //   TryEnd; Goto finally
    // handler:                             the error: code 1, value the error
    //   LocalVariableSet h + 1; Pop; Constant 1; LocalVariableSet h; Pop
    // finally:
    //   the finally block
    //   for each way out: if the code matches, go on with it (Panic of the error, return, break/continue)
    //   StackPop h                          the end of the body: on after the statement
    // T43: also the `for` loops over a generator, whose finally block closes it.
    const auto h = m_env->stackSize();
    GarbageObjectsListType unused;
    OpConstantWriter(chunk(), line, createConstant(static_cast<ikiint64_t>(FINALLY_EXIT_NORMAL), unused)).write();
    OpConstantWriter(chunk(), line, createConstant()).write();
    m_env->incStack(chunk(), 2);

    const auto pcTryBegin = chunk().codeSize();
    OpTryBeginWriter(chunk(), line, 0).write();
    m_tries.push_back(TryContext{TryContext::Kind::Finally, h, m_loops.size(), nullptr, {}, {}});

    try {
        body();
    } catch (...) {
        m_tries.pop_back();
        throw;
    }

    auto block = std::move(m_tries.back());
    m_tries.pop_back();
    OpTryEndWriter(chunk(), line).write();
    block.jumps.push_back(chunk().codeSize());
    OpGotoWriter(chunk(), line, 0).write();

    // The handler.
    OpTryBeginWriter(chunk(), line, chunk().codeSize()).writeOnlyCodeAt(pcTryBegin);
    OpLocalVariableSetWriter(chunk(), line, h + 1).write();
    OpPopWriter(chunk(), line).write();
    OpConstantWriter(chunk(), line, createConstant(static_cast<ikiint64_t>(FINALLY_EXIT_ERROR), unused)).write();
    OpLocalVariableSetWriter(chunk(), line, h).write();
    OpPopWriter(chunk(), line).write();

    // The finally block.
    for (const auto pc : block.jumps) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    m_tries.push_back(TryContext{TryContext::Kind::FinallyBlock, h, m_loops.size(), finallyKeyword, {}, {}});

    try {
        finallyBlock();
    } catch (...) {
        m_tries.pop_back();
        throw;
    }

    m_tries.pop_back();

    // Then the way out that was leaving.
    const auto finallyLine = chunk().currentLine();
    auto exits = block.exits;
    exits.insert(exits.begin(), TryContext::Exit{FINALLY_EXIT_ERROR, false, false, 0});

    for (const auto& exit : exits) {
        OpLocalVariableWriter(chunk(), finallyLine, h).write();
        OpConstantWriter(chunk(), finallyLine, createConstant(static_cast<ikiint64_t>(exit.code), unused)).write();
        OpBinaryWriter(chunk(), finallyLine, OpBinaryOperatorType::EqualEqual).write();
        const auto pcNext = chunk().codeSize();
        OpGotoIfFalseWriter(chunk(), finallyLine, 0).write();

        if (exit.code == FINALLY_EXIT_ERROR) {
            OpLocalVariableWriter(chunk(), finallyLine, h + 1).write();
            OpErrorWriter(chunk(), finallyLine, ErrorOperation::Panic).write();
        }
        else if (exit.isReturn) {
            OpLocalVariableWriter(chunk(), finallyLine, h + 1).write();
            m_env->incStack(chunk());
            emitReturn(finallyLine, "`return`", span);
            m_env->decStack(chunk());
        }
        else {
            emitLoopExit(exit.loop, exit.isBreak, finallyLine, span);
        }

        OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcNext);
    }

    OpStackPopWriter(chunk(), finallyLine, h).write();
    m_env->decStack(chunk(), 2);
}

void Compiler::compileTryCatch(const TryStmt& stmt)
{
    // T42:
    //   TryBegin handler                   (at height h)
    //   body
    //   TryEnd; Goto end
    // handler:                             the error at slot h: the variable of the catch
    //   catch block
    //   StackPop h
    // end:
    const auto line = stmt.line();
    const auto h = m_env->stackSize();
    const auto pcTryBegin = chunk().codeSize();
    OpTryBeginWriter(chunk(), line, 0).write();
    m_tries.push_back(TryContext{TryContext::Kind::Catch, h, m_loops.size(), nullptr, {}, {}});

    try {
        compile(stmt.body());
    } catch (...) {
        m_tries.pop_back();
        throw;
    }

    m_tries.pop_back();
    OpTryEndWriter(chunk(), line).write();
    const auto pcEnd = chunk().codeSize();
    OpGotoWriter(chunk(), line, 0).write();

    OpTryBeginWriter(chunk(), line, chunk().codeSize()).writeOnlyCodeAt(pcTryBegin);
    const auto previous = m_env;
    m_env = std::make_shared<Environment>(m_env);

    try {
        if (m_recorder) {
            m_recorder->scope(m_env, SemanticRecorder::ScopeKind::Block, stmt.catchBody()->span());
        }

        m_env->incStack(chunk());

        if (stmt.catchName()) {
            std::ignore = define(Symbol::Kind::Variable, stmt.catchName(), Type(VariableType::Error), h);
        }

        compile(stmt.catchBody());
        warnUnused(*m_env);
        OpStackPopWriter(chunk(), chunk().currentLine(), h).write();
    } catch (...) {
        endScope(previous);
        throw;
    }

    endScope(previous);
    OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pcEnd);
}
