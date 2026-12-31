// T32a: the code of `match`, as a statement and as an expression.
//
// The matched value is in a slot; an arm tries its alternatives in order, each one a list of tests on parts of the value
// (`LocalVariable slot; Tuple Get i...; TypeTest Is t` or `...; Constant c; Binary ==`, then `GotoIfFalse`); the
// alternative that matches pushes the parts that the names of the arm take (their slots follow the value), then the
// guard is tested and the body or value runs. An arm whose tests or guard fail jumps to the next arm, with the stack as
// before it.
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/component.h>

#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/core/compiler/narrowing.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>

#include <algorithm>
#include <cassert>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

// T66: how `_` can be put before a name of a pattern.
Symbol::Underscore underscoreOf(const MatchPattern& pattern, const Token* name)
{
    using Underscore = Symbol::Underscore;

    if (pattern.kind == MatchPattern::Kind::Alternatives) {
        return Underscore::Several;
    }

    if (std::any_of(pattern.fieldNames.begin(), pattern.fieldNames.end(), [name](const auto& field) {
            return field.get() == name;
        })) {
        return Underscore::Field;
    }

    for (const auto& element : pattern.elements) {
        if (const auto inside = underscoreOf(element, name); inside != Underscore::Name) {
            return inside;
        }
    }

    return Underscore::Name;
}

} // namespace

std::vector<ikisize_t> Compiler::emitArmEntry(const MatchArm& arm, ikisize_t slot, ikisize_t line)
{
    const auto& analysis = arm.analysis();
    const auto names = static_cast<ikisize_t>(analysis.names.size());
    std::vector<ikisize_t> toNext;
    std::vector<ikisize_t> toBound;

    for (std::size_t a = 0; a < analysis.alternatives.size(); ++a) {
        const auto& alternative = analysis.alternatives[a];
        std::vector<ikisize_t> fails;

        for (const auto& test : alternative.tests) {
            emitElement(slot, test.path, line);

            if (test.kind == MatchTest::Kind::Type) {
                OpTypeTestWriter(chunk(),
                                 line,
                                 TypeTestOperation::Is,
                                 Variant(test.type.signature()).toConstant(chunk().constantObjects()))
                    .write();
            }
            else {
                OpConstantWriter(chunk(), line, test.value.toConstant(chunk().constantObjects())).write();
                m_env->incStack(chunk());

                // T32b: the value of an enum carries its enum.
                if (test.type.isEnum()) {
                    emitEnumTag(test.type, line);
                }

                OpBinaryWriter(chunk(), line, OpBinaryOperatorType::EqualEqual).write();
                m_env->decStack(chunk());
            }

            fails.push_back(chunk().codeSize());
            OpGotoIfFalseWriter(chunk(), line, 0).write();
            m_env->decStack(chunk());
        }

        for (const auto& path : alternative.namePaths) {
            emitElement(slot, path, line);
        }

        if (a + 1 < analysis.alternatives.size()) {
            // The next alternative starts from the stack before the names.
            toBound.push_back(chunk().codeSize());
            OpGotoWriter(chunk(), line, 0).write();
            m_env->decStack(chunk(), names);

            for (const auto pc : fails) {
                OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
            }
        }
        else {
            toNext.insert(toNext.end(), fails.begin(), fails.end());
        }
    }

    for (const auto pc : toBound) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    return toNext;
}

void Compiler::emitNoArmMatched(const std::vector<ikisize_t>& toNext, bool reached, ikisize_t line)
{
    if (toNext.empty() && !reached) {
        return;
    }

    for (const auto pc : toNext) {
        OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    // Only a value of a type that the compiler did not know of (the analysis covers every value of the type).
    OpConstantWriter(
        chunk(),
        line,
        Variant(RawString("no arm of the `match` matches the value")).toConstant(chunk().constantObjects()))
        .write();
    m_env->incStack(chunk());
    OpErrorWriter(chunk(), line, ErrorOperation::Panic).write();
    m_env->decStack(chunk());
}

Variant Compiler::visit(const ComponentStmt& stmt)
{
    // Turned into a class before the compilation (flattenNamespaces()).
    throw InternalCompilerError("code generation", "a component inside a block", stmt.name());
}

Variant Compiler::visit(const MatchStmt& stmt)
{
    const auto line = stmt.keyword()->line();
    const auto subjectType = compile(stmt.subject());
    const auto slot = m_env->stackSize() - 1;

    ExpressionAnalyzer analyzer(m_env, m_currentContext, *m_diagnostics, &m_classes, m_recorder);
    analyzer.setEnums(&m_enums);
    analyzer.setDeprecations(&m_deprecations);
    prepareAnalyzer(analyzer);
    std::ignore = analyzer.analyzeMatchPatterns(
        stmt.arms(), subjectType, *stmt.subject(), *stmt.keyword(), stmt.closingBrace().get());

    // Every arm starts from the narrowings before the `match`; after it, the names assigned in it are forgotten.
    // A guard that is false removes the names and goes on to the next arm (the code that follows).
    const auto saved = m_narrowings;
    const auto enclosing = m_env;
    std::vector<ikisize_t> toEnd;
    std::vector<ikisize_t> toNext;
    bool guarded = false;

    try {
        for (const auto& arm : stmt.arms()) {
            for (const auto pc : toNext) {
                OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
            }

            m_narrowings = saved;
            m_narrowings.push_back(analyzer.armNarrowing(*stmt.subject(), arm));

            m_env = std::make_shared<Environment>(enclosing);

            if (m_recorder) {
                m_recorder->scope(m_env, SemanticRecorder::ScopeKind::Block, arm.span);
            }

            toNext = emitArmEntry(arm, slot, line);
            const auto& analysis = arm.analysis();

            for (std::size_t i = 0; i < analysis.names.size(); ++i) {
                if (auto* symbol = define(Symbol::Kind::Constant,
                                          analysis.names[i],
                                          analysis.nameTypes[i],
                                          slot + 1 + static_cast<ikisize_t>(i))) {
                    symbol->underscore = underscoreOf(arm.pattern, analysis.names[i].get());
                }
            }

            const bool hasNames = !analysis.names.empty();
            std::optional<ikisize_t> guardFails;

            if (arm.guard) {
                compile(arm.guard);
                checkGuard(*arm.guard);
                const auto facts = conditionFacts(*arm.guard);
                guardFails = chunk().codeSize();
                OpGotoIfFalseWriter(chunk(), arm.guard->line(), 0).write();
                m_env->decStack(chunk());
                m_narrowings.push_back(facts.whenTrue);
            }

            compile(arm.body);

            if (!analysis.failed) {
                warnUnused(*m_env);
            }

            if (hasNames) {
                OpStackPopWriter(chunk(), chunk().currentLine(), slot + 1).write();
            }

            endScope(enclosing);
            toEnd.push_back(chunk().codeSize());
            OpGotoWriter(chunk(), line, 0).write();
            guarded = guardFails.has_value();

            if (guardFails) {
                OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(*guardFails);

                if (hasNames) {
                    OpStackPopWriter(chunk(), line, slot + 1).write();
                }
            }
        }
    } catch (...) {
        endScope(enclosing);
        m_narrowings = saved;
        throw;
    }

    m_narrowings = saved;
    emitNoArmMatched(toNext, guarded || stmt.arms().empty(), line);

    for (const auto pc : toEnd) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    // The value.
    OpPopWriter(chunk(), line).write();
    m_env->decStack(chunk());
    forgetNarrowings(assignedNames(stmt));
    return Variant();
}

void Compiler::checkGuard(const Expr& guard)
{
    // An expression with the Error type was already reported.
    const auto& type = guard.analyzedType();

    if (!type) {
        return;
    }

    if (type->kind() == VariableType::Bool) {
        warnCondition(guard, false, nullptr);
        return;
    }

    auto diagnostic = Diagnostic::error("E0301", "the guard must be of type `bool`, found " + semantic::quoted(*type));
    diagnostic.primary = Label::at(guard.span(), "expected `bool`, found " + semantic::quoted(*type));
    semantic::addTruthinessHelp(diagnostic, *type);
    report(std::move(diagnostic));
}

std::shared_ptr<const Environment> Compiler::enterArmScope(const MatchArm& arm)
{
    auto& entry = m_armScopes[&arm];

    // Made once per arm (the same expression compiled again in another scope, a default value: made again).
    if (!entry.scope || entry.scope->enclosing() != m_env) {
        entry.scope = std::make_shared<Environment>(m_env);
        entry.names.clear();

        if (m_recorder) {
            m_recorder->scope(entry.scope, SemanticRecorder::ScopeKind::Block, arm.span);
        }

        const auto& analysis = arm.analysis();

        for (std::size_t i = 0; i < analysis.names.size(); ++i) {
            const auto placeholder = ARM_SLOT_PLACEHOLDER + static_cast<ikisize_t>(m_armNames.size());
            auto* symbol =
                entry.scope->define(Symbol::Kind::Constant, analysis.names[i], analysis.nameTypes[i], placeholder)
                    .symbol;
            assert(symbol);
            m_armNames.push_back(symbol);
            entry.names.push_back(symbol);
            symbol->underscore = underscoreOf(arm.pattern, analysis.names[i].get());
        }
    }

    m_armScopesEntered.push_back(m_env);
    m_env = entry.scope;
    return entry.scope;
}

void Compiler::leaveArmScope()
{
    assert(!m_armScopesEntered.empty());
    m_env = m_armScopesEntered.back();
    m_armScopesEntered.pop_back();
}

Variant Compiler::visit(const MatchExpr& expr)
{
    // The value in its slot, which receives the value of the arm that matches.
    const auto line = expr.keyword()->line();
    emit(expr.subject());
    const auto slot = m_env->stackSize() - 1;
    const auto enclosing = m_env;
    std::vector<ikisize_t> toEnd;
    std::vector<ikisize_t> toNext;
    bool guarded = false;

    try {
        for (const auto& arm : expr.arms()) {
            for (const auto pc : toNext) {
                OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
            }

            const auto it = m_armScopes.find(&arm);

            if (it == m_armScopes.end() || it->second.scope->enclosing() != enclosing) {
                throw InternalCompilerError(
                    "code generation", "the scope of an arm of a `match` was not made", expr.keyword());
            }

            const auto& entry = it->second;
            m_env = entry.scope;
            toNext = emitArmEntry(arm, slot, line);

            // The slots of the names, now known (the analysis gave them placeholders).
            for (std::size_t i = 0; i < entry.names.size(); ++i) {
                entry.names[i]->stackIndex = slot + 1 + static_cast<ikisize_t>(i);
            }

            const auto names = static_cast<ikisize_t>(entry.names.size());
            std::optional<ikisize_t> guardFails;

            if (arm.guard) {
                emit(arm.guard);
                guardFails = chunk().codeSize();
                OpGotoIfFalseWriter(chunk(), arm.guard->line(), 0).write();
                m_env->decStack(chunk());
            }

            emit(arm.value);
            warnUnused(*m_env);
            // The value in the slot of the matched value, the names removed.
            OpLocalVariableSetWriter(chunk(), line, slot).write();
            OpStackPopWriter(chunk(), line, slot + 1).write();
            m_env->decStack(chunk(), names + 1);
            endScope(enclosing);
            toEnd.push_back(chunk().codeSize());
            OpGotoWriter(chunk(), line, 0).write();
            guarded = guardFails.has_value();

            if (guardFails) {
                OpGotoIfFalseWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(*guardFails);

                if (names > 0) {
                    OpStackPopWriter(chunk(), line, slot + 1).write();
                }
            }
        }
    } catch (...) {
        endScope(enclosing);
        throw;
    }

    emitNoArmMatched(toNext, guarded || expr.arms().empty(), line);

    for (const auto pc : toEnd) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    return Variant();
}
