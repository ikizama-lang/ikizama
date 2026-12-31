// T44e: the code of the collection functions of the containers (`xs.map(f)`, `xs.sorted()`, ...) and of `range`.
//
// The methods that take a function are loops written here, in the code of the caller: the container, its version and
// a position in hidden slots, the element at each position (`KeyAt`, like `for (x in xs)`), the function called by an
// ordinary `Call`. So a runtime error in the function has the usual stack trace, the step limit and the debugger see
// every call, and no native code runs the program. The others are one or a few operations of the Container instruction
// (`sorted()` is a copy sorted in place).
#include <ikizama/core/compiler/compiler.h>

#include <ikizama/core/common/opwriter.h>
#include <ikizama/core/compiler/internalerror.h>

#include "codewriter.h"

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using ::ikizama::core::compiler::detail::CodeWriter;

ikisize_t Compiler::emitRangeArguments(const CallExpr& expr)
{
    // The arguments in the order in which they are written; when named or with the step left out, copies of them in the
    // order of the parameters (start, end, step) on top.
    CodeWriter code(chunk(), *m_env, expr.paren()->line(), expr.span());
    const auto first = code.height();

    for (const auto& argument : *expr.arguments()) {
        emit(argument);
    }

    const auto& binding = expr.parameterArguments();

    if (binding.empty()) {
        return first;
    }

    for (std::size_t p = 0; p < 3; ++p) {
        if (p < binding.size() && binding[p] != CallExpr::NO_ARGUMENT) {
            code.local(first + static_cast<ikisize_t>(binding[p]));
        }
        else {
            code.integer(1);
        }
    }

    return code.height() - 3;
}

void Compiler::compileCollectionCall(const CallExpr& expr)
{
    using Op = ContainerOperation;
    using C = CollectionMethod;
    CodeWriter code(chunk(), *m_env, expr.paren()->line(), expr.span());
    const auto base = code.height();
    const auto* variable = dynamic_cast<const VariableExpr*>(expr.callee().get());

    if (variable && variable->isRange()) {
        const auto start = emitRangeArguments(expr);

        if (m_rangeLoop == &expr) {
            // `for (i in range(...))`: the loop counts (compileForIn()).
            m_rangeOperands = start;
            return;
        }

        code.local(start);
        code.local(start + 1);
        code.local(start + 2);
        code.container(Op::Range);
        code.result(base);
        return;
    }

    const auto& get = static_cast<const GetExpr&>(*expr.callee());
    const auto& type = *get.object()->analyzedType();
    const auto method = get.member().collection;
    // The container, then the arguments as written.
    emit(get.object());
    const auto container = base;

    for (const auto& argument : *expr.arguments()) {
        emit(argument);
    }

    const auto& binding = expr.parameterArguments();
    // The slot of the argument of a parameter, -1 when left out.
    const auto argument = [&](std::size_t parameter) -> std::optional<ikisize_t> {
        if (binding.empty()) {
            if (parameter < expr.arguments()->size()) {
                return container + 1 + static_cast<ikisize_t>(parameter);
            }

            return std::nullopt;
        }

        if (parameter < binding.size() && binding[parameter] != CallExpr::NO_ARGUMENT) {
            return container + 1 + static_cast<ikisize_t>(binding[parameter]);
        }

        return std::nullopt;
    };
    const auto function = [&](std::size_t parameter) {
        const auto slot = argument(parameter);

        if (!slot) {
            throw InternalCompilerError("code generation", "a collection function without its function", get.name());
        }

        return *slot;
    };

    // The loop over the elements of the container in `slot`: body(element, position) with the element on top; it
    // leaves the stack as it found it. exits: jumps out of the loop (the element popped first).
    std::vector<ikisize_t> exits;
    const auto loop = [&](ikisize_t over, const std::function<void(ikisize_t, ikisize_t)>& body) {
        if (type.kind() == VariableType::Generator && over == container) {
            // T82: while (g.hasNext()) body(g.next()); there is no position.
            const auto condition = code.here();
            code.local(over);
            code.generator(GeneratorOperation::HasNext);
            const auto done = code.jumpIfFalse();
            code.local(over);
            code.generator(GeneratorOperation::Next);
            body(code.top(), -1);
            code.pop();
            code.jump(condition);
            code.landJumpIfFalse(done);

            for (const auto pc : exits) {
                code.landJump(pc);
            }

            exits.clear();
            return;
        }

        code.local(over);
        code.container(Op::Version);
        const auto version = code.top();
        code.integer(0);
        const auto position = code.top();
        const auto condition = code.here();
        // The function may change the container (E0511, as in a `for` loop): asked before the length, or the loop would
        // end in silence when what is left is shorter than the position (T91).
        code.local(over);
        code.local(version);
        code.container(Op::CheckVersion);
        code.local(position);
        code.local(over);
        code.container(Op::Length);
        code.binary(OpBinaryOperatorType::Less);
        const auto done = code.jumpIfFalse();
        code.local(over);
        code.local(position);
        code.container(Op::KeyAt);
        const auto element = code.top();
        body(element, position);
        code.pop();
        code.increment(position);
        code.jump(condition);
        code.landJumpIfFalse(done);

        for (const auto pc : exits) {
            code.landJump(pc);
        }

        exits.clear();
        code.popTo(version);
    };
    // A loop that stops at the first element for which the function answers `stopWhen`: the slot `result` takes the
    // value pushed by `value(element, position)`.
    const auto search =
        [&](ikisize_t over, ikisize_t result, bool stopWhen, const std::function<void(ikisize_t, ikisize_t)>& value) {
            loop(over, [&](ikisize_t element, ikisize_t position) {
                code.local(function(0));
                code.local(element);
                code.call(1);

                if (!stopWhen) {
                    code.negate();
                }

                const auto skip = code.jumpIfFalse();
                const auto height = code.height();
                value(element, position);
                code.set(result);
                code.popTo(element);
                exits.push_back(code.jumpForward());
                code.setHeight(height);
                code.landJumpIfFalse(skip);
            });
        };
    // The keys of the elements of the list in `over` (`sortBy`): a new list on top.
    const auto keys = [&](ikisize_t over) {
        code.list();
        const auto made = code.top();
        loop(over, [&](ikisize_t element, ikisize_t) {
            code.local(made);
            code.local(function(0));
            code.local(element);
            code.call(1);
            code.container(Op::Push);
            code.pop();
        });
        return made;
    };
    // T82: the answer of the function of the method for the element in a slot.
    const auto apply = [&](ikisize_t element) {
        code.local(function(0));
        code.local(element);
        code.call(1);
    };
    // Sorted in place: the list in `slot`.
    const auto sort = [&](ikisize_t slot) {
        code.local(slot);

        if (const auto compare = argument(0)) {
            code.local(*compare);
            code.container(Op::SortWith);
        }
        else {
            code.container(Op::Sort);
        }
    };

    switch (method) {
        case C::None:
            throw InternalCompilerError(
                "code generation", "a container method that is not a collection function", get.name());
        case C::Sort:
            sort(container);
            break;
        case C::Sorted: {
            code.local(container);
            code.container(Op::ToList);
            const auto copy = code.top();
            sort(copy);
            code.pop();
            code.local(copy);
            break;
        }
        case C::SortBy:
        case C::SortedBy: {
            auto list = container;

            if (method == C::SortedBy) {
                code.local(container);
                code.container(Op::ToList);
                list = code.top();
            }

            const auto made = keys(list);
            code.local(list);
            code.local(made);
            code.container(Op::SortByKeys);

            if (method == C::SortedBy) {
                code.pop();
                code.local(list);
            }

            break;
        }
        case C::Reversed: {
            code.local(container);
            code.container(Op::ToList);
            const auto copy = code.top();
            code.local(copy);
            code.container(Op::Reverse);
            code.pop();
            code.local(copy);

            if (type.kind() == VariableType::Deque) {
                code.container(Op::ToDeque);
            }

            break;
        }
        case C::Slice:
            code.local(container);
            code.local(function(0));

            if (const auto end = argument(1)) {
                code.local(*end);
            }
            else {
                code.local(container);
                code.container(Op::Length);
            }

            code.container(Op::Slice);
            break;
        case C::Sum: {
            code.local(container);
            GarbageObjectsListType unused;

            if (type.element().kind() == VariableType::Real) {
                code.constant(createConstant(static_cast<ikireal64_t>(0.0), unused));
            }
            else {
                code.integer(0);
            }

            code.container(Op::Sum);
            break;
        }
        case C::SortedKeys: {
            code.local(container);
            code.container(Op::Keys);
            const auto list = code.top();
            code.local(list);
            code.container(Op::Sort);
            code.pop();
            code.local(list);
            break;
        }
        case C::Map:
        case C::Filter: {
            code.list();
            const auto made = code.top();
            loop(container, [&](ikisize_t element, ikisize_t) {
                if (method == C::Map) {
                    code.local(made);
                    code.local(function(0));
                    code.local(element);
                    code.call(1);
                    code.container(Op::Push);
                    code.pop();
                    return;
                }

                code.local(function(0));
                code.local(element);
                code.call(1);
                const auto skip = code.jumpIfFalse();
                code.local(made);
                code.local(element);
                code.container(Op::Push);
                code.pop();
                code.landJumpIfFalse(skip);
            });
            code.local(made);

            if (method == C::Filter && type.kind() == VariableType::Set) {
                code.container(Op::ToSet);
            }
            else if (method == C::Filter && type.kind() == VariableType::Deque) {
                code.container(Op::ToDeque);
            }

            break;
        }
        case C::Reduce: {
            const auto initial = function(0);
            code.local(initial);
            const auto total = code.top();
            loop(container, [&](ikisize_t element, ikisize_t) {
                code.local(function(1));
                code.local(total);
                code.local(element);
                code.call(2);
                code.set(total);
                code.pop();
            });
            code.local(total);
            break;
        }
        case C::Count: {
            code.integer(0);
            const auto count = code.top();
            loop(container, [&](ikisize_t element, ikisize_t) {
                code.local(function(0));
                code.local(element);
                code.call(1);
                const auto skip = code.jumpIfFalse();
                code.increment(count);
                code.landJumpIfFalse(skip);
            });
            code.local(count);
            break;
        }
        case C::Any:
        case C::All: {
            // any: false until a true answer; all: true until a false one.
            const bool any = method == C::Any;
            code.boolean(!any);
            const auto result = code.top();
            search(container, result, any, [&](ikisize_t, ikisize_t) { code.boolean(any); });
            code.local(result);
            break;
        }
        case C::Find:
        case C::FindIndex: {
            if (method == C::Find) {
                code.none();
            }
            else {
                code.integer(-1);
            }

            const auto result = code.top();
            search(container, result, true, [&](ikisize_t element, ikisize_t position) {
                code.local(method == C::Find ? element : position);
            });
            code.local(result);
            break;
        }
        // T43: the methods of the generators.
        case C::HasNext:
        case C::Next:
        case C::Close:
            code.local(container);
            code.generator(method == C::HasNext ? GeneratorOperation::HasNext
                           : method == C::Next  ? GeneratorOperation::Next
                                                : GeneratorOperation::Close);
            break;
        case C::GeneratorMap:
        case C::GeneratorFilter:
        case C::Take:
        case C::GeneratorDrop:
        case C::GeneratorTakeWhile:
            code.local(container);
            code.local(function(0));
            code.generator(method == C::GeneratorMap      ? GeneratorOperation::Map
                           : method == C::GeneratorFilter ? GeneratorOperation::Filter
                           : method == C::Take            ? GeneratorOperation::Take
                           : method == C::GeneratorDrop   ? GeneratorOperation::Drop
                                                          : GeneratorOperation::TakeWhile);
            break;
        case C::GeneratorToList: {
            // while (g.hasNext()) list.push(g.next());
            code.list();
            const auto made = code.top();
            const auto condition = code.here();
            code.local(container);
            code.generator(GeneratorOperation::HasNext);
            const auto done = code.jumpIfFalse();
            code.local(made);
            code.local(container);
            code.generator(GeneratorOperation::Next);
            code.container(Op::Push);
            code.pop();
            code.jump(condition);
            code.landJumpIfFalse(done);
            code.local(made);
            break;
        }
        // T82.
        case C::IsEmpty:
            code.local(container);
            code.container(Op::Length);
            code.integer(0);
            code.binary(OpBinaryOperatorType::EqualEqual);
            break;
        case C::Windowed:
            code.local(container);
            code.local(function(0));

            if (const auto step = argument(1)) {
                code.local(*step);
            }
            else {
                code.integer(1);
            }

            code.container(Op::Windowed);
            break;
        case C::TakeWhile:
        case C::DropWhile: {
            // The position of the first element for which the function is false (all of them: the length).
            code.local(container);
            code.container(Op::Length);
            const auto end = code.top();
            search(container, end, false, [&](ikisize_t, ikisize_t position) { code.local(position); });
            code.local(container);
            code.local(end);
            code.container(method == C::TakeWhile ? Op::Take : Op::Drop);
            break;
        }
        case C::RemoveIf: {
            // The positions first: an error in the function leaves the container as it was.
            const bool isMap = type.kind() == VariableType::Map;
            code.local(container);
            code.container(Op::Version);
            const auto version = code.top();
            code.list();
            const auto positions = code.top();
            loop(container, [&](ikisize_t element, ikisize_t position) {
                code.local(function(0));
                code.local(element);

                if (isMap) {
                    code.local(container);
                    code.local(position);
                    code.container(Op::ValueAt);
                }

                code.call(isMap ? 2 : 1);
                const auto skip = code.jumpIfFalse();
                code.local(positions);
                code.local(position);
                code.container(Op::Push);
                code.pop();
                code.landJumpIfFalse(skip);
            });
            code.local(container);
            code.local(version);
            code.container(Op::CheckVersion);
            code.local(container);
            code.local(positions);
            code.container(Op::RemovePositions);
            break;
        }
        case C::FlatMap: {
            code.list();
            const auto made = code.top();
            loop(container, [&](ikisize_t element, ikisize_t) {
                code.local(made);
                apply(element);
                code.container(Op::AddAll);
                code.pop();
            });
            code.local(made);
            break;
        }
        case C::ToSet:
        case C::Distinct:
            code.local(container);

            if (type.kind() != VariableType::List) {
                code.container(Op::ToList);
            }

            code.container(Op::ToSet);

            if (method == C::Distinct) {
                code.container(Op::ToList);
            }

            break;
        case C::DistinctBy: {
            code.list();
            const auto made = code.top();
            code.list();
            code.container(Op::ToSet);
            const auto seen = code.top();
            loop(container, [&](ikisize_t element, ikisize_t) {
                code.local(seen);
                apply(element);
                code.container(Op::Add);
                const auto skip = code.jumpIfFalse();
                code.local(made);
                code.local(element);
                code.container(Op::Push);
                code.pop();
                code.landJumpIfFalse(skip);
            });
            code.local(made);
            break;
        }
        case C::GroupBy: {
            code.map();
            const auto made = code.top();
            loop(container, [&](ikisize_t element, ikisize_t) {
                code.local(made);
                apply(element);
                code.local(element);
                code.container(Op::GroupAdd);
                code.pop();
            });
            code.local(made);
            break;
        }
        case C::Partition: {
            code.list();
            const auto accepted = code.top();
            code.list();
            const auto others = code.top();
            loop(container, [&](ikisize_t element, ikisize_t) {
                const auto push = [&](ikisize_t list) {
                    code.local(list);
                    code.local(element);
                    code.container(Op::Push);
                    code.pop();
                };
                apply(element);
                const auto otherwise = code.jumpIfFalse();
                push(accepted);
                const auto done = code.jumpForward();
                code.landJumpIfFalse(otherwise);
                push(others);
                code.landJump(done);
            });
            code.local(accepted);
            code.local(others);
            code.tuple(2);
            break;
        }
        case C::MinBy:
        case C::MaxBy: {
            const auto made = keys(container);
            code.local(container);
            code.local(made);
            code.container(method == C::MinBy ? Op::MinBy : Op::MaxBy);
            break;
        }
        case C::SumBy: {
            if (expr.analyzedType()->kind() == VariableType::Real) {
                GarbageObjectsListType unused;
                code.constant(createConstant(static_cast<ikireal64_t>(0.0), unused));
            }
            else {
                code.integer(0);
            }

            const auto total = code.top();
            loop(container, [&](ikisize_t element, ikisize_t) {
                code.local(total);
                apply(element);
                code.binary(OpBinaryOperatorType::Plus);
                code.set(total);
                code.pop();
            });
            code.local(total);
            break;
        }
        case C::GetOrNone:
            code.local(container);
            code.local(function(0));
            code.none();
            code.container(Op::Get);
            break;
        case C::MapValues: {
            code.map();
            const auto made = code.top();
            loop(container, [&](ikisize_t key, ikisize_t position) {
                code.local(made);
                code.local(key);
                code.local(function(0));
                code.local(container);
                code.local(position);
                code.container(Op::ValueAt);
                code.call(1);
                code.container(Op::IndexSet);
                code.pop();
            });
            code.local(made);
            break;
        }
        case C::FilterEntries: {
            code.map();
            const auto made = code.top();
            loop(container, [&](ikisize_t key, ikisize_t position) {
                code.local(container);
                code.local(position);
                code.container(Op::ValueAt);
                const auto value = code.top();
                code.local(function(0));
                code.local(key);
                code.local(value);
                code.call(2);
                const auto skip = code.jumpIfFalse();
                code.local(made);
                code.local(key);
                code.local(value);
                code.container(Op::IndexSet);
                code.pop();
                code.landJumpIfFalse(skip);
                code.pop();
            });
            code.local(made);
            break;
        }
    }

    code.result(base);
}

void Compiler::compileForRange(const ForStmt& stmt, ikisize_t start)
{
    // The slots of the arguments become the ones of ForRange: the next value (the start), the number of the values left
    // (computed once: no overflow, whatever the step) and the step:
    //   count = RangeLength(start, end, step)
    //   if !(count > 0) goto exit
    //   push value
    //   body: i = <top>; <body>
    //   continue: ForRange (drops the iteration; count -= 1; if count > 0 { value += step; push value; goto body })
    // The value is not stepped past the last one (`range(0, math::MAX_INT)` does not overflow).
    const auto line = stmt.iterable()->line();

    if (start + 3 != m_env->stackSize()) {
        throw InternalCompilerError(
            "code generation", "the arguments of a range loop are not on top of the stack", stmt.variables()[0]);
    }

    CodeWriter code(chunk(), *m_env, line, stmt.iterable()->span());
    code.local(start);
    code.local(start + 1);
    code.local(start + 2);
    code.container(ContainerOperation::RangeLength);
    code.set(start + 1);
    code.pop();
    code.local(start + 1);
    code.integer(0);
    code.binary(OpBinaryOperatorType::Greater);
    const auto exitFirst = code.jumpIfFalse();
    code.local(start);
    m_env->decStack(chunk());

    // The variable of the iteration, in a scope of its own (closures keep the value of their iteration).
    const auto iterationBase = m_env->stackSize();
    const auto loopEnv = m_env;
    m_env = std::make_shared<Environment>(loopEnv);

    if (m_recorder) {
        m_recorder->scope(m_env, SemanticRecorder::ScopeKind::Block, stmt.span());
    }

    // The value pushed before the body (above, or by ForRange).
    const auto pcBody = chunk().codeSize();
    m_env->incStack(chunk());

    if (auto* symbol =
            define(Symbol::Kind::Variable, stmt.variables()[0], Type(VariableType::Int), m_env->stackSize() - 1)) {
        symbol->reassigned = true;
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

    // ForRange drops the iteration at the end of the body; `continue` drops it before its jump, so with one the end of
    // the body drops it too (the same height where they meet).
    if (!loop.continueJumps.empty()) {
        OpStackPopWriter(chunk(), chunk().currentLine(), iterationBase).write();
    }

    for (const auto pc : loop.continueJumps) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }

    OpForRangeWriter(chunk(), line, start, pcBody).write();
    CodeWriter next(chunk(), *m_env, line, stmt.iterable()->span());
    next.landJumpIfFalse(exitFirst);

    if (stmt.elseBranch()) {
        compile(stmt.elseBranch());
    }

    for (const auto pc : loop.breakJumps) {
        OpGotoWriter(chunk(), 0, chunk().codeSize()).writeOnlyCodeAt(pc);
    }
}
