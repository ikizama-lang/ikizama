// VirtualMachine: the loop of the instructions (T38) and what it calls on its fast paths, together: the compiler inlines
// them. The rest is in the files next to this one.
#include <ikizama/core/vm/virtualmachine.h>

#include "arithmetic.h"
#include "vmsupport.h"

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/opmapper.h>
#include <ikizama/core/common/constantoperation.h>

#include <algorithm>
#include <cstddef>
#include <iostream>
#include <type_traits>

// T40: a function of the rare paths, kept out of the hot functions that call it.
#if defined(_MSC_VER)
#define IKIZAMA_COLD __declspec(noinline)
#else
#define IKIZAMA_COLD __attribute__((noinline, cold))
#endif

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

// 2: every instruction and the stack written to std::cout.
#define IKIZAMA_VM_DEBUG 0

#if IKIZAMA_VM_DEBUG >= 2
#define IKIZAMA_VM_DEBUG_LEVEL_2
#endif

// The dispatch of GCC and Clang uses computed gotos (labels as values), an extension reported by -Wpedantic.
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif

template <VirtualMachine::Loop Kind>
Constant VirtualMachine::dispatch(std::size_t stopDepth)
{
    constexpr bool Debug = Kind == Loop::Debug;
    constexpr bool Profiling = Kind == Loop::Profile;
    // T38: threaded dispatch: every handler ends by jumping to the handler of the next instruction (DISPATCH), with no
    // loop around them. GCC and Clang: a table of label addresses; MSVC: a switch at the end of every handler.
#if defined(__GNUC__) || defined(__clang__)
    static const void* const dispatchTable[] = {
        &&do_interpretReturn,
        &&do_interpretConstant,
        &&do_interpretUnary,
        &&do_interpretBinary,
        &&do_interpretLocalVariable,
        &&do_interpretLocalVariableSet,
        &&do_interpretStackPop,
        &&do_interpretGoto,
        &&do_interpretGotoIfFalse,
        &&do_interpretCall,
        &&do_interpretClosure,
        &&do_interpretUpvalueVariable,
        &&do_interpretUpvalueVariableSet,
        &&do_interpretPop,
        &&do_interpretGotoIfFalseNoPop,
        &&do_interpretCloseUpvalues,
        &&do_interpretNewInstance,
        &&do_interpretGetField,
        &&do_interpretSetField,
        &&do_interpretBindMethod,
        &&do_interpretNewList,
        &&do_interpretNewMap,
        &&do_interpretContainer,
        &&do_interpretFormat,
        &&do_interpretEnum,
        &&do_interpretTypeTest,
        &&do_interpretTryBegin,
        &&do_interpretTryEnd,
        &&do_interpretError,
        &&do_interpretNewClass,
        &&do_interpretMethod,
        &&do_interpretCallWithDefaults,
        &&do_interpretGotoIfArgument,
        &&do_interpretTuple,
        &&do_interpretVariant,
        &&do_interpretDerive,
        &&do_interpretGenerator,
        &&do_interpretConcat,
        &&do_interpretForRange,
        &&do_interpretBinaryInt,
        &&do_interpretBinaryReal,
        &&do_interpretBinaryIntConstant,
        &&do_interpretBinaryRealConstant,
        &&do_interpretUnaryInt,
        &&do_interpretUnaryReal,
        &&do_interpretJumpIfNotInt,
        &&do_interpretJumpIfNotReal,
        &&do_interpretLocalVariableStore,
        &&do_interpretIncrementLocal,
    };
    static_assert(std::size(dispatchTable) == static_cast<std::size_t>(OpCode::IncrementLocal) + 1);
// T93: with a profile the table is read again at every instruction: when a sample is due the thread of the profiler puts
// in its place one that sends every instruction to do_profileSample. No test in the loop, and a sample at the very
// instruction that is running: a short function without loops nor calls is seen too.
#define IKIZAMA_DISPATCH()                                                                       \
    do {                                                                                         \
        if constexpr (Profiling) {                                                               \
            goto* m_profileTable.load(std::memory_order_relaxed)[static_cast<std::size_t>(*ip)]; \
        }                                                                                        \
        else {                                                                                   \
            goto* dispatchTable[static_cast<std::size_t>(*ip)];                                  \
        }                                                                                        \
    } while (false)

    if constexpr (Profiling) {
        auto& sampling = m_profiler->samplingTable();

        if (sampling.front() != &&do_profileSample) {
            sampling.fill(&&do_profileSample);
        }

        m_ordinaryTable = dispatchTable;
        m_profileTable.store(m_sampleDue.load(std::memory_order_relaxed) ? sampling.data() : dispatchTable,
                             std::memory_order_relaxed);
        m_profiler->sampleThrough(m_profileTable);
    }
#else
#define IKIZAMA_DISPATCH()                           \
    switch (static_cast<OpCode>(*ip)) {              \
        case OpCode::Return:                         \
            goto do_interpretReturn;                 \
        case OpCode::Constant:                       \
            goto do_interpretConstant;               \
        case OpCode::Unary:                          \
            goto do_interpretUnary;                  \
        case OpCode::Binary:                         \
            goto do_interpretBinary;                 \
        case OpCode::LocalVariable:                  \
            goto do_interpretLocalVariable;          \
        case OpCode::LocalVariableSet:               \
            goto do_interpretLocalVariableSet;       \
        case OpCode::StackPop:                       \
            goto do_interpretStackPop;               \
        case OpCode::Goto:                           \
            goto do_interpretGoto;                   \
        case OpCode::GotoIfFalse:                    \
            goto do_interpretGotoIfFalse;            \
        case OpCode::Call:                           \
            goto do_interpretCall;                   \
        case OpCode::Closure:                        \
            goto do_interpretClosure;                \
        case OpCode::UpvalueVariable:                \
            goto do_interpretUpvalueVariable;        \
        case OpCode::UpvalueVariableSet:             \
            goto do_interpretUpvalueVariableSet;     \
        case OpCode::Pop:                            \
            goto do_interpretPop;                    \
        case OpCode::GotoIfFalseNoPop:               \
            goto do_interpretGotoIfFalseNoPop;       \
        case OpCode::CloseUpvalues:                  \
            goto do_interpretCloseUpvalues;          \
        case OpCode::NewInstance:                    \
            goto do_interpretNewInstance;            \
        case OpCode::GetField:                       \
            goto do_interpretGetField;               \
        case OpCode::SetField:                       \
            goto do_interpretSetField;               \
        case OpCode::BindMethod:                     \
            goto do_interpretBindMethod;             \
        case OpCode::NewList:                        \
            goto do_interpretNewList;                \
        case OpCode::NewMap:                         \
            goto do_interpretNewMap;                 \
        case OpCode::Container:                      \
            goto do_interpretContainer;              \
        case OpCode::Format:                         \
            goto do_interpretFormat;                 \
        case OpCode::Enum:                           \
            goto do_interpretEnum;                   \
        case OpCode::TypeTest:                       \
            goto do_interpretTypeTest;               \
        case OpCode::TryBegin:                       \
            goto do_interpretTryBegin;               \
        case OpCode::TryEnd:                         \
            goto do_interpretTryEnd;                 \
        case OpCode::Error:                          \
            goto do_interpretError;                  \
        case OpCode::NewClass:                       \
            goto do_interpretNewClass;               \
        case OpCode::Method:                         \
            goto do_interpretMethod;                 \
        case OpCode::CallWithDefaults:               \
            goto do_interpretCallWithDefaults;       \
        case OpCode::GotoIfArgument:                 \
            goto do_interpretGotoIfArgument;         \
        case OpCode::Tuple:                          \
            goto do_interpretTuple;                  \
        case OpCode::Variant:                        \
            goto do_interpretVariant;                \
        case OpCode::Derive:                         \
            goto do_interpretDerive;                 \
        case OpCode::Generator:                      \
            goto do_interpretGenerator;              \
        case OpCode::Concat:                         \
            goto do_interpretConcat;                 \
        case OpCode::ForRange:                       \
            goto do_interpretForRange;               \
        case OpCode::BinaryInt:                      \
            goto do_interpretBinaryInt;              \
        case OpCode::BinaryReal:                     \
            goto do_interpretBinaryReal;             \
        case OpCode::BinaryIntConstant:              \
            goto do_interpretBinaryIntConstant;      \
        case OpCode::BinaryRealConstant:             \
            goto do_interpretBinaryRealConstant;     \
        case OpCode::UnaryInt:                       \
            goto do_interpretUnaryInt;               \
        case OpCode::UnaryReal:                      \
            goto do_interpretUnaryReal;              \
        case OpCode::JumpIfNotInt:                   \
            goto do_interpretJumpIfNotInt;           \
        case OpCode::JumpIfNotReal:                  \
            goto do_interpretJumpIfNotReal;          \
        case OpCode::LocalVariableStore:             \
            goto do_interpretLocalVariableStore;     \
        case OpCode::IncrementLocal:                 \
            goto do_interpretIncrementLocal;         \
        default:                                     \
            SYNC();                                  \
            throw corruptedBinary("unknown opcode"); \
    }
#endif

    // T38: the registers of the loop: the instruction pointer, the top of the stack (one past the last value; the
    // frame has the room of its maximum height, so the hot instructions push without checking), the first slot of the
    // frame and the constants of its chunk. SYNC writes them back before anything else can read the state of the VM
    // (a helper, a runtime error, a collection), RELOAD reads them again after anything that may change it (a call, a
    // return, a push that grows the stack).
    const ikibyte_t* ip = nullptr;
    Constant* sp = nullptr;
    Constant* base = nullptr;
    const Constant* constants = nullptr;
    // T39: the first byte of the code of the chunk, for the jumps.
    const ikibyte_t* code = nullptr;
    // T53: with a debugger, the marks of the statements of the running function (statementMarks()).
    const Function* marksOf = nullptr;
    const std::uint8_t* marks = nullptr;
    // T53b: the marks are made again after a function got new code or a frame was restarted.
    std::uint64_t marksGeneration = 0;
#define SYNC()              \
    do {                    \
        m_ip = ip;          \
        m_stack.setTop(sp); \
    } while (false)
#define RELOAD_MARKS()                                                          \
    do {                                                                        \
        if constexpr (Debug) {                                                  \
            if (marksOf != m_function || marksGeneration != m_codeGeneration) { \
                marksOf = m_function;                                           \
                marksGeneration = m_codeGeneration;                             \
                marks = statementMarks(*m_function);                            \
            }                                                                   \
        }                                                                       \
    } while (false)
// T93: every call measured: after anything that may have pushed or popped a frame.
#define PROFILE_CALLS()                                                                                            \
    do {                                                                                                           \
        if constexpr (Profiling) {                                                                                 \
            if (m_profileCalls && (m_profiledFrames != m_callFrames.size() || m_profiledFunction != m_function)) { \
                profileCalls();                                                                                    \
            }                                                                                                      \
        }                                                                                                          \
    } while (false)
#define RELOAD()                             \
    do {                                     \
        ip = m_ip;                           \
        sp = m_stack.top();                  \
        base = m_stack.data() + m_stackBase; \
        constants = m_chunk->constants();    \
        code = m_chunk->code();              \
        RELOAD_MARKS();                      \
        PROFILE_CALLS();                     \
    } while (false)
#define OPERAND(Mapper, field) IKIZAMA_OPERAND(Mapper, field, ip)

// T93: without the tables of labels, a test at every instruction.
#if defined(__GNUC__) || defined(__clang__)
#define PROFILE_SAMPLE() static_cast<void>(0)
#else
#define PROFILE_SAMPLE()                                                    \
    do {                                                                    \
        if constexpr (Profiling) {                                          \
            if (m_sampleDue.load(std::memory_order_relaxed)) [[unlikely]] { \
                SYNC();                                                     \
                profileSample();                                            \
            }                                                               \
        }                                                                   \
    } while (false)
#endif

#ifdef IKIZAMA_VM_DEBUG_LEVEL_2
#define DISPATCH()          \
    do {                    \
        SYNC();             \
        traceInstruction(); \
        IKIZAMA_DISPATCH(); \
    } while (false)
    const auto traceInstruction = [this] {
        std::cout << "IP: " << (m_ip - m_chunk->code()) << " OP: " << magic_enum::enum_name(static_cast<OpCode>(*m_ip))
                  << " STACK:" << std::endl;
        for (const auto& c : m_stack) {
            std::cout << "    '" << Variant::fromConstant(c).toString() << "'" << std::endl;
        }
    };
#else
// T53: with a debugger, its hook at the first instruction of a statement (the hook may run code of the program).
#define DISPATCH()                               \
    do {                                         \
        if constexpr (Debug) {                   \
            if (marks[ip - code]) [[unlikely]] { \
                SYNC();                          \
                debugStatement();                \
                RELOAD();                        \
            }                                    \
        }                                        \
        PROFILE_SAMPLE();                        \
        IKIZAMA_DISPATCH();                      \
    } while (false)
#endif
// The instruction is done: the next one follows it.
#define NEXT(Mapper)          \
    do {                      \
        ip += sizeof(Mapper); \
        DISPATCH();           \
    } while (false)

    // A jump; a backward one is a step of a loop (step limit, interrupt()), which may stop the program here. Macros,
    // not lambdas: a lambda that captures the registers by reference keeps them in memory.
#define JUMP(pc)                           \
    do {                                   \
        const auto* target_ = code + (pc); \
        if (target_ <= ip) {               \
            SYNC();                        \
            countStep();                   \
        }                                  \
        ip = target_;                      \
        DISPATCH();                        \
    } while (false)
    // The verifier does not check the types: a condition that is not a bool comes from a corrupted file.
#define CHECK_CONDITION(value)                                           \
    do {                                                                 \
        if ((value).p.data.type != ConstantType::IkiBool) [[unlikely]] { \
            SYNC();                                                      \
            throw corruptedBinary("the condition is not a bool");        \
        }                                                                \
    } while (false)

    RELOAD();
    DISPATCH();

#if defined(__GNUC__) || defined(__clang__)
do_profileSample:
    __attribute__((unused));

    if constexpr (Profiling) {
        m_profileTable.store(dispatchTable, std::memory_order_relaxed);

        // Not when a native function or an operation of a container has already taken it.
        if (m_sampleDue.load(std::memory_order_relaxed)) {
            SYNC();
            profileSample();
        }

        goto* dispatchTable[static_cast<std::size_t>(*ip)];
    }
#endif

do_interpretReturn: {
    if constexpr (Profiling) {
        // T93: back to the host.
        if (m_callFrames.size() == stopDepth || !m_callFrames.back().returnIp) {
            SYNC();
            profileEnd();
        }
    }

    if constexpr (Debug) {
        // T53: a function returns (not the script, not a generator that ends): the value on top of its frame.
        if (m_callFrames.size() > stopDepth && !m_callFrames.back().generator) {
            SYNC();
            const bool restarted = debugReturn(sp > base ? sp[-1] : createConstant());
            RELOAD();

            if (restarted) {
                // T53b: a frame restarted by the hook: no return, the program goes on there.
                IKIZAMA_DISPATCH();
            }
        }
    }

    // T38: the common return: from a function called by an instruction of the program, with no upvalue to close.
    if (m_callFrames.size() > stopDepth) {
        const CallFrame& frame = m_callFrames.back();

        if (frame.returnIp && !frame.generator && m_highestOpenSlot < frame.stackBase) {
            const auto value = sp > base ? sp[-1] : createConstant();
            // The value in the callee slot.
            sp = base;
            sp[-1] = value;
            ip = frame.returnIp;
            m_chunk = frame.chunk;
            m_function = frame.function;
            m_stackBase = frame.prevStackBase;
            m_currentClosure = frame.prevClosure;
            m_defaults = frame.prevDefaults;
            m_callFrames.pop_back();
            base = m_stack.data() + m_stackBase;
            constants = m_chunk->constants();
            code = m_chunk->code();
            RELOAD_MARKS();
            PROFILE_CALLS();
            DISPATCH();
        }
    }

    SYNC();
    m_ip += sizeof(OpReturnMapper);

    if (m_callFrames.size() > stopDepth) {
        // A function returns: its value replaces its frame (and the callee below it), the caller goes on.
        const CallFrame& frame = m_callFrames.back();
        // A function called by the host (T45, call()): its value goes back to the host.
        const bool calledByHost = frame.returnIp == nullptr;

        Constant returnValue = createConstant();

        if (static_cast<ikisize_t>(m_stack.size()) > frame.stackBase) {
            returnValue = m_stack.back();
        }

        // Close any upvalues that captured slots in the frame being torn down.
        if (m_highestOpenSlot >= frame.stackBase) {
            closeUpvalues(frame.stackBase);
        }

        m_stack.truncate(static_cast<std::size_t>(frame.stackBase) - 1);

        if (frame.generator) [[unlikely]] {
            // T43: a generator function ended: the instruction that resumed it runs again.
            finishGenerator(*frame.generator);
        }
        else {
            // The callee slot of the frame: never above the capacity.
            m_stack.push_back(returnValue);
        }

        m_ip = frame.returnIp;
        m_chunk = frame.chunk;
        m_function = frame.function;
        m_stackBase = frame.prevStackBase;
        m_currentClosure = frame.prevClosure;
        m_defaults = frame.prevDefaults;
        m_callFrames.pop_back();

        if (calledByHost) {
            m_stack.pop_back();
            return returnValue;
        }

        RELOAD();
        DISPATCH();
    }

    // The script (or the function that the host called) returns.
    Constant ret = createConstant();

    if (!m_stack.empty()) {
        ret = m_stack.back();
        m_stack.pop_back();
    }

    return ret;
}

do_interpretConstant:
    *sp++ = constants[OPERAND(OpConstantMapper, index)];
    NEXT(OpConstantMapper);

do_interpretLocalVariable:
    *sp++ = base[OPERAND(OpLocalVariableMapper, stackIndex)];
    NEXT(OpLocalVariableMapper);

do_interpretLocalVariableSet:
    base[OPERAND(OpLocalVariableSetMapper, stackIndex)] = sp[-1];
    NEXT(OpLocalVariableSetMapper);

do_interpretPop:
    --sp;
    NEXT(OpPopMapper);

do_interpretStackPop: {
    const auto index = OPERAND(OpStackPopMapper, stackIndex);

    if (m_highestOpenSlot >= m_stackBase + index) {
        SYNC();
        closeUpvalues(m_stackBase + index);
    }

    sp = base + index;
    NEXT(OpStackPopMapper);
}

do_interpretCloseUpvalues:
    if (m_highestOpenSlot >= m_stackBase + OPERAND(OpCloseUpvaluesMapper, stackIndex)) {
        SYNC();
        closeUpvalues(m_stackBase + OPERAND(OpCloseUpvaluesMapper, stackIndex));
    }

    NEXT(OpCloseUpvaluesMapper);

do_interpretGoto:
    JUMP(OPERAND(OpGotoMapper, pc));

do_interpretGotoIfFalse:
    --sp;
    CHECK_CONDITION(*sp);

    if (!sp->p.data.as.ikiBool) {
        JUMP(OPERAND(OpGotoIfFalseMapper, pc));
    }

    NEXT(OpGotoIfFalseMapper);

do_interpretGotoIfFalseNoPop:
    CHECK_CONDITION(sp[-1]);

    if (!sp[-1].p.data.as.ikiBool) {
        JUMP(OPERAND(OpGotoIfFalseNoPopMapper, pc));
    }

    NEXT(OpGotoIfFalseNoPopMapper);

do_interpretGotoIfArgument:
    // The verifier checked that the parameter is one of the first 32 of the function.
    if ((m_defaults & (std::uint32_t{1} << OPERAND(OpGotoIfArgumentMapper, parameter))) == 0) {
        JUMP(OPERAND(OpGotoIfArgumentMapper, pc));
    }

    NEXT(OpGotoIfArgumentMapper);

do_interpretForRange: {
    // The slots of the iteration go (as with StackPop), the value done is counted, and the next one, if any, becomes
    // the variable of the next iteration. The verifier does not check the types: a corrupted file gives other values,
    // read as ints and replaced by ints (nothing is dereferenced, nothing overflows: the arithmetic wraps).
    const auto slot = OPERAND(OpForRangeMapper, stackIndex);

    if (m_highestOpenSlot >= m_stackBase + slot + 3) [[unlikely]] {
        SYNC();
        closeUpvalues(m_stackBase + slot + 3);
    }

    Constant* const range = base + slot;
    sp = range + 3;
    const auto left = static_cast<std::uint64_t>(range[1].p.data.as.ikiInt64) - 1;
    setInt(range[1], static_cast<ikiint64_t>(left));

    if (static_cast<ikiint64_t>(left) > 0) {
        setInt(range[0],
               static_cast<ikiint64_t>(static_cast<std::uint64_t>(range[0].p.data.as.ikiInt64) +
                                       static_cast<std::uint64_t>(range[2].p.data.as.ikiInt64)));
        *sp++ = range[0];
        JUMP(OPERAND(OpForRangeMapper, pc));
    }

    NEXT(OpForRangeMapper);
}

do_interpretBinaryInt:
    // T39: an error goes through Binary (the same layout), which reports it.
    if (intBinary(sp[-2], sp[-1], OPERAND(OpTypedBinaryMapper, oper))) [[likely]] {
        --sp;
        NEXT(OpTypedBinaryMapper);
    }

    goto do_interpretBinary;

do_interpretBinaryReal:
    if (realBinary(sp[-2], sp[-1], OPERAND(OpTypedBinaryMapper, oper))) [[likely]] {
        --sp;
        NEXT(OpTypedBinaryMapper);
    }

    goto do_interpretBinary;

do_interpretBinaryIntConstant:
    if (intBinary(
            sp[-1], constants[OPERAND(OpTypedBinaryConstantMapper, index)], OPERAND(OpTypedBinaryConstantMapper, oper)))
        [[likely]] {
        NEXT(OpTypedBinaryConstantMapper);
    }

    goto binaryConstantSlow;

do_interpretBinaryRealConstant:
    if (realBinary(
            sp[-1], constants[OPERAND(OpTypedBinaryConstantMapper, index)], OPERAND(OpTypedBinaryConstantMapper, oper)))
        [[likely]] {
        NEXT(OpTypedBinaryConstantMapper);
    }

    goto binaryConstantSlow;

binaryConstantSlow:
    SYNC();
    {
        const auto result = binaryResult(OPERAND(OpTypedBinaryConstantMapper, oper),
                                         m_stack.back(),
                                         constants[OPERAND(OpTypedBinaryConstantMapper, index)]);
        m_stack.back() = result;
    }
    m_ip += sizeof(OpTypedBinaryConstantMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretUnaryInt:
    // T39: an error goes through Unary (the same layout), which reports it.
    if (OPERAND(OpTypedUnaryMapper, oper) == OpUnaryOperatorType::Tilde) {
        setInt(sp[-1], ~sp[-1].p.data.as.ikiInt64);
        NEXT(OpTypedUnaryMapper);
    }

    if (sp[-1].p.data.as.ikiInt64 != constantoperation::checked::MIN) [[likely]] {
        setInt(sp[-1], -sp[-1].p.data.as.ikiInt64);
        NEXT(OpTypedUnaryMapper);
    }

    goto do_interpretUnary;

do_interpretUnaryReal:
    setReal(sp[-1], -sp[-1].p.data.as.ikiReal64);
    NEXT(OpTypedUnaryMapper);

do_interpretJumpIfNotInt:
    sp -= 2;

    // The tags of two values of the same enum are equal.
    if (!compareInts(sp[0].p.data.as.ikiInt64, sp[1].p.data.as.ikiInt64, OPERAND(OpJumpIfNotMapper, oper))) {
        JUMP(OPERAND(OpJumpIfNotMapper, pc));
    }

    NEXT(OpJumpIfNotMapper);

do_interpretJumpIfNotReal:
    sp -= 2;

    if (!compareReals(sp[0].p.data.as.ikiReal64, sp[1].p.data.as.ikiReal64, OPERAND(OpJumpIfNotMapper, oper))) {
        JUMP(OPERAND(OpJumpIfNotMapper, pc));
    }

    NEXT(OpJumpIfNotMapper);

do_interpretLocalVariableStore:
    base[OPERAND(OpLocalVariableStoreMapper, stackIndex)] = *--sp;
    NEXT(OpLocalVariableStoreMapper);

do_interpretIncrementLocal: {
    auto& value = base[OPERAND(OpIncrementLocalMapper, stackIndex)];
    const ikiint64_t amount = OPERAND(OpIncrementLocalMapper, amount);

    if (ikiint64_t r; constantoperation::checked::add(value.p.data.as.ikiInt64, amount, r)) [[likely]] {
        setInt(value, r);
        NEXT(OpIncrementLocalMapper);
    }

    // The error of `i + amount` or `i - -amount` (as written), or the general result of a value of a corrupted file.
    SYNC();
    {
        const auto slot = static_cast<std::size_t>(m_stackBase + OPERAND(OpIncrementLocalMapper, stackIndex));
        const auto result = amount >= 0
                                ? binaryResult(OpBinaryOperatorType::Plus, m_stack.data()[slot], intValue(amount))
                                : binaryResult(OpBinaryOperatorType::Minus, m_stack.data()[slot], intValue(-amount));
        m_stack.data()[slot] = result;
    }
    m_ip += sizeof(OpIncrementLocalMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();
}

do_interpretUnary: {
    const auto oper = OPERAND(OpUnaryMapper, oper);

    // T38: the numbers and the bools, in place.
    if (fastUnary(sp[-1], oper)) {
        NEXT(OpUnaryMapper);
    }

    SYNC();
    {
        const auto value = m_stack.back();
        Constant result = createConstant();

        if (oper == OpUnaryOperatorType::Minus && isClassInstance(value)) {
            // T34d: `-x` of a `'T : negate`, an instance: its `negate`.
            result = callOperator(value, nullptr, 5);
        }
        else {
            RawString errorStr;
            constantoperation::unaryOperator(result, value, oper, m_heap.objects(), errorStr);

            if (!errorStr.empty()) {
                throw error(arithmeticErrorCode(errorStr), UnicodeString::fromUTF8(errorStr));
            }
        }

        m_stack.back() = result;
    }
    m_ip += sizeof(OpUnaryMapper);
    // Collections run only between instructions, when every live value is reachable from the roots.
    collectIfNeeded();
    RELOAD();
    DISPATCH();
}

do_interpretBinary: {
    const auto oper = OPERAND(OpBinaryMapper, oper);

    // T38: two ints or two reals, the common operators, in place of the left operand.
    if (fastBinary(sp[-2], sp[-1], oper)) {
        --sp;
        NEXT(OpBinaryMapper);
    }

    SYNC();
    binaryOperation(oper);
    m_ip += sizeof(OpBinaryMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();
}

do_interpretCall:
    SYNC();
    {
        // T38: the call of a closure first (no bound method to expand, no native function).
        const auto argCount = OPERAND(OpCallMapper, argCount);
        const auto& callee = sp[-argCount - 1];

        if (callee.p.data.type == ConstantType::IkiObject && callee.p.data.as.ikiObject &&
            callee.p.data.as.ikiObject->type() == IkiObjectType::Closure) {
            enterClosure(callee,
                         static_cast<ikisize_t>(sp - m_stack.data()) - argCount,
                         argCount,
                         ip + sizeof(OpCallMapper),
                         nullptr);
            RELOAD();
            DISPATCH();
        }
    }
    {
        ikisize_t argCount = OPERAND(OpCallMapper, argCount);
        const ikisize_t newBase = static_cast<ikisize_t>(m_stack.size()) - argCount;

        // T34a: a bound method calls its method with the instance as the first argument.
        expandBoundMethod(newBase, argCount);
        // T78c.
        redirectToOverride(newBase, argCount);

        const auto callee = m_stack[static_cast<std::size_t>(newBase) - 1];

        if (const auto* native = nativeFunctionOf(callee); native) {
            // T27: a function implemented in C++ runs without a frame of its own.
            std::conditional_t<Profiling || Debug, ProfileScope, NoProfile> profiled(*this, native);
            const auto result = callNative(native, newBase, argCount);
            profiled.end();
            m_stack.truncate(static_cast<std::size_t>(newBase) - 1);
            m_stack.push_back(result);
            m_ip += sizeof(OpCallMapper);
            collectIfNeeded();
        }
        else {
            enterClosure(callee, newBase, argCount, m_ip + sizeof(OpCallMapper), nullptr);
        }
    }
    RELOAD();
    DISPATCH();

do_interpretCallWithDefaults:
    SYNC();
    {
        // T63: a call of a function of the program (never a native one: the compiler gives their default values)
        // with some arguments left to their default values.
        ikisize_t argCount = OPERAND(OpCallWithDefaultsMapper, argCount);
        const ikisize_t newBase = static_cast<ikisize_t>(m_stack.size()) - argCount;
        auto defaults = static_cast<std::uint32_t>(OPERAND(OpCallWithDefaultsMapper, defaults));
        const auto before = argCount;
        expandBoundMethod(newBase, argCount);

        if (argCount != before) {
            defaults <<= 1;
        }

        const auto callee = m_stack[static_cast<std::size_t>(newBase) - 1];

        if (nativeFunctionOf(callee)) {
            throw corruptedBinary("default values for a native function");
        }

        enterClosure(callee, newBase, argCount, m_ip + sizeof(OpCallWithDefaultsMapper), nullptr, defaults);
    }
    RELOAD();
    DISPATCH();

do_interpretClosure:
    SYNC();
    {
        const auto& fn = *constants[OPERAND(OpClosureMapper, index)].p.data.as.ikiObject->toFunctionPtr();
        auto* closure = m_heap.allocate<Closure>(fn);

        for (const auto& desc : fn->upvalues()) {
            if (desc.isLocal) {
                closure->upvalues().push_back(captureUpvalue(m_stackBase + desc.index));
            }
            else {
                closure->upvalues().push_back(m_currentClosure->upvalues()[desc.index]);
            }
        }

        m_stack.push_back(objectConstant(closure));
    }
    m_ip += sizeof(OpClosureMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretUpvalueVariable: {
    const auto* upvalue = m_currentClosure->upvalues()[OPERAND(OpUpvalueVariableMapper, upvalueIndex)];

    if (upvalue->isClosed()) {
        *sp++ = upvalue->closedValue();
    }
    else if (auto* generator = upvalue->parkedIn()) [[unlikely]] {
        // T43: a variable of a suspended generator.
        SYNC();
        *sp++ = generator->frame.at(static_cast<std::size_t>(upvalue->stackIndex()));
    }
    else {
        // Its slot, below the top unless the file is corrupted (as openSlot() checks).
        const auto slot = static_cast<std::size_t>(upvalue->stackIndex());

        if (slot >= static_cast<std::size_t>(sp - m_stack.data())) [[unlikely]] {
            SYNC();
            throw corruptedBinary("an upvalue refers to a stack slot that was removed");
        }

        const auto value = m_stack.data()[slot];
        *sp++ = value;
    }

    NEXT(OpUpvalueVariableMapper);
}

do_interpretUpvalueVariableSet: {
    auto* upvalue = m_currentClosure->upvalues()[OPERAND(OpUpvalueVariableSetMapper, upvalueIndex)];
    const auto& value = sp[-1];

    if (upvalue->isClosed()) {
        upvalue->setClosedValue(value);
        m_heap.barrier(upvalue);
    }
    else if (auto* generator = upvalue->parkedIn()) [[unlikely]] {
        SYNC();
        generator->frame.at(static_cast<std::size_t>(upvalue->stackIndex())) = value;
        m_heap.barrier(generator);
    }
    else {
        const auto slot = static_cast<std::size_t>(upvalue->stackIndex());

        if (slot >= static_cast<std::size_t>(sp - m_stack.data())) [[unlikely]] {
            SYNC();
            throw corruptedBinary("an upvalue refers to a stack slot that was removed");
        }

        m_stack.data()[slot] = value;
    }

    NEXT(OpUpvalueVariableSetMapper);
}

do_interpretMethod: {
    const auto index = OPERAND(OpMethodMapper, index);
    const auto receiver = sp[-1];

    if (receiver.p.data.type != ConstantType::IkiObject || !receiver.p.data.as.ikiObject ||
        receiver.p.data.as.ikiObject->type() != IkiObjectType::Instance) [[unlikely]] {
        SYNC();
        throw corruptedBinary("a method of a value that is not an instance");
    }

    const auto& methods = static_cast<const Instance*>(receiver.p.data.as.ikiObject)->classObject()->methods();

    if (index < 0 || static_cast<std::size_t>(index) >= methods.size()) [[unlikely]] {
        SYNC();
        throw corruptedBinary("a method index out of range");
    }

    sp[-1] = methods[static_cast<std::size_t>(index)];
    *sp++ = receiver;
    NEXT(OpMethodMapper);
}

do_interpretGetField: {
    const auto index = OPERAND(OpGetFieldMapper, index);
    SYNC();
    sp[-1] = instanceWithField(sp[-1], index)->fields()[static_cast<std::size_t>(index)];
    NEXT(OpGetFieldMapper);
}

do_interpretSetField: {
    const auto index = OPERAND(OpSetFieldMapper, index);
    SYNC();
    const auto value = sp[-1];
    auto* instance = instanceWithField(sp[-2], index);
    instance->fields()[static_cast<std::size_t>(index)] = value;
    m_heap.barrier(instance);
    --sp;
    sp[-1] = value;
    NEXT(OpSetFieldMapper);
}

do_interpretNewInstance:
    SYNC();
    {
        const auto& klass = m_stack.back();

        // The verifier does not check the types: a corrupted file may make an instance of something else.
        if (klass.p.data.type != ConstantType::IkiObject || !klass.p.data.as.ikiObject ||
            klass.p.data.as.ikiObject->type() != IkiObjectType::ClassObject) {
            throw corruptedBinary("an instance of a value that is not a class");
        }

        m_stack.back() =
            objectConstant(m_heap.adopt(Instance::create(static_cast<const ClassObject*>(klass.p.data.as.ikiObject))));
    }
    m_ip += sizeof(OpNewInstanceMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretNewClass:
    SYNC();
    {
        // The verifier checked that the constant is a class, and that the stack holds its methods.
        const auto* descriptor =
            static_cast<const ClassDescriptor*>(constants[OPERAND(OpNewClassMapper, index)].p.data.as.ikiObject);
        auto* const first = m_stack.end() - static_cast<std::ptrdiff_t>(descriptor->methods().size());
        auto* klass = m_heap.allocate<ClassObject>(descriptor, std::vector<Constant>(first, m_stack.end()));
        m_stack.erase(first, m_stack.end());
        m_stack.push_back(objectConstant(klass));
    }
    m_ip += sizeof(OpNewClassMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretBindMethod:
    SYNC();
    {
        const auto receiver = m_stack.back();
        const auto method = *(m_stack.end() - 2);
        const auto bound = objectConstant(m_heap.allocate<BoundMethod>(method, receiver));
        m_stack.pop_back();
        m_stack.back() = bound;
    }
    m_ip += sizeof(OpBindMethodMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretTuple: {
    const auto operation = OPERAND(OpTupleMapper, operation);
    const auto operand = OPERAND(OpTupleMapper, operand);
    SYNC();

    if (operation == TupleOperation::New) {
        // The verifier checked the stack height.
        auto* const first = m_stack.end() - operand;
        auto* tuple = m_heap.allocate<TupleObject>(std::vector<Constant>(first, m_stack.end()));
        m_stack.erase(first, m_stack.end());
        m_stack.push_back(objectConstant(tuple));
        m_ip += sizeof(OpTupleMapper);
        collectIfNeeded();
        RELOAD();
        DISPATCH();
    }

    const auto& value = sp[-1];

    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject ||
        value.p.data.as.ikiObject->type() != IkiObjectType::Tuple) {
        throw corruptedBinary("an element of a value that is not a tuple");
    }

    const auto& items = static_cast<const TupleObject*>(value.p.data.as.ikiObject)->items();

    if (static_cast<std::size_t>(operand) >= items.size()) {
        throw corruptedBinary("an element out of the tuple");
    }

    sp[-1] = items[static_cast<std::size_t>(operand)];
    NEXT(OpTupleMapper);
}

do_interpretVariant:
    SYNC();
    variantOperation(OPERAND(OpVariantMapper, operation),
                     OPERAND(OpVariantMapper, variant),
                     constants[OPERAND(OpVariantMapper, index)]);
    m_ip += sizeof(OpVariantMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretDerive:
    SYNC();
    deriveOperation(OPERAND(OpDeriveMapper, operation), OPERAND(OpDeriveMapper, fields));
    m_ip += sizeof(OpDeriveMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretGenerator: {
    SYNC();
    const auto step = generatorOperation(OPERAND(OpGeneratorMapper, operation), OPERAND(OpGeneratorMapper, operand));

    if (step == GeneratorStep::Host) {
        // Start in a function called by the host: the generator goes back to it.
        const auto result = m_stack.back();
        m_stack.pop_back();
        return result;
    }

    if (step == GeneratorStep::Next) {
        m_ip += sizeof(OpGeneratorMapper);
        collectIfNeeded();
    }

    RELOAD();
    DISPATCH();
}

do_interpretConcat:
    SYNC();
    concat(static_cast<std::size_t>(OPERAND(OpConcatMapper, count)));
    m_ip += sizeof(OpConcatMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretNewList:
    SYNC();
    {
        auto* const first = m_stack.end() - OPERAND(OpNewListMapper, count);
        auto* list = m_heap.allocate<ListObject>(std::vector<Constant>(first, m_stack.end()));
        m_stack.erase(first, m_stack.end());
        m_stack.push_back(objectConstant(list));
    }
    m_ip += sizeof(OpNewListMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretNewMap:
    SYNC();
    {
        const auto first = m_stack.size() - 2 * static_cast<std::size_t>(OPERAND(OpNewMapMapper, count));
        auto* map = m_heap.allocate<MapObject>();
        const auto c = objectConstant(map);
        // T34c: on the stack while the keys are hashed (`hash` and `equals` of a class may run and collect).
        m_stack.push_back(c);

        for (auto i = first; i + 1 < m_stack.size() - 1; i += 2) {
            const auto key = m_stack[i];
            checkKey(key);
            mapSet(*map, key, m_stack[i + 1]);
        }

        // T47: its entries, counted after the allocation of the empty map.
        m_heap.grew(map->memorySize() - sizeof(MapObject), map);
        m_stack.truncate(first);
        m_stack.push_back(c);
    }
    m_ip += sizeof(OpNewMapMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretContainer:
    SYNC();
    containerOperation(OPERAND(OpContainerMapper, operation));

    if constexpr (Profiling) {
        if (m_sampleDue.load(std::memory_order_relaxed)) [[unlikely]] {
            profileContainer();
        }
    }

    // T94.
    if constexpr (Profiling || Debug) {
        if (m_heap.sampleDue()) [[unlikely]] {
            profileMemory(true, false);
        }
    }

    m_ip += sizeof(OpContainerMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretFormat:
    SYNC();
    format(constants[OPERAND(OpFormatMapper, index)]);
    m_ip += sizeof(OpFormatMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretEnum:
    SYNC();
    enumOperation(OPERAND(OpEnumMapper, operation), constants[OPERAND(OpEnumMapper, index)]);
    m_ip += sizeof(OpEnumMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretTypeTest:
    SYNC();
    typeTest(OPERAND(OpTypeTestMapper, operation), constants[OPERAND(OpTypeTestMapper, index)]);
    m_ip += sizeof(OpTypeTestMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();

do_interpretTryBegin:
    m_handlers.push_back(Handler{m_chunk->code() + OPERAND(OpTryBeginMapper, pc),
                                 m_callFrames.size(),
                                 static_cast<std::size_t>(sp - m_stack.data()),
                                 m_runDepth});
    NEXT(OpTryBeginMapper);

do_interpretTryEnd:
    // The verifier checked that the function registered it.
    m_handlers.pop_back();
    NEXT(OpTryEndMapper);

do_interpretError:
    SYNC();
    errorOperation(OPERAND(OpErrorMapper, operation));
    m_ip += sizeof(OpErrorMapper);
    collectIfNeeded();
    RELOAD();
    DISPATCH();
}

#undef CHECK_CONDITION
#undef JUMP
#undef OPERAND
#undef RELOAD
#undef RELOAD_MARKS
#undef PROFILE_CALLS
#undef PROFILE_SAMPLE
#undef SYNC
#undef NEXT
#undef DISPATCH
#undef IKIZAMA_DISPATCH

// Of run() (execution.cpp).
template Constant VirtualMachine::dispatch<VirtualMachine::Loop::Ordinary>(std::size_t stopDepth);
template Constant VirtualMachine::dispatch<VirtualMachine::Loop::Debug>(std::size_t stopDepth);
template Constant VirtualMachine::dispatch<VirtualMachine::Loop::Profile>(std::size_t stopDepth);

void VirtualMachine::binaryOperation(OpBinaryOperatorType oper)
{
    // The operands stay on the stack (roots) until the result is known.
    const auto result = binaryResult(oper, *(m_stack.end() - 2), m_stack.back());
    m_stack.pop_back();
    m_stack.back() = result;
}

Constant VirtualMachine::binaryResult(OpBinaryOperatorType oper, Constant a, Constant b)
{
    Constant result = createConstant();
    RawString errorStr;
    const bool comparison = oper == OpBinaryOperatorType::EqualEqual || oper == OpBinaryOperatorType::BangEqual ||
                            oper == OpBinaryOperatorType::Less || oper == OpBinaryOperatorType::LessEqual ||
                            oper == OpBinaryOperatorType::Greater || oper == OpBinaryOperatorType::GreaterEqual;
    const auto operatorIndex = arithmeticOperatorIndex(oper);

    if (operatorIndex && isClassInstance(a)) {
        // T34d: `'T + 'T` with instances: the method of the operator from the class of the left one.
        result = callOperator(a, &b, *operatorIndex);
    }
    else if (comparison && (hasContracts(b) || hasContracts(a))) {
        // T34c: the instances of classes (and the tuples, which may hold some) through their methods.
        const bool value = oper == OpBinaryOperatorType::EqualEqual  ? equalValues(a, b)
                           : oper == OpBinaryOperatorType::BangEqual ? !equalValues(a, b)
                                                                     : orderedValues(a, b, oper);
        result = createConstant(static_cast<ikibool_t>(value), m_heap.objects());
    }
    else {
        constantoperation::binaryOperator(result, a, b, oper, m_heap.objects(), errorStr);
    }

    if (!errorStr.empty()) {
        throw error(arithmeticErrorCode(errorStr), UnicodeString::fromUTF8(errorStr));
    }

    return result;
}

void VirtualMachine::collectIfNeeded()
{
    // The steps of the collector run only between instructions, when every live value is reachable from the roots.
    if (!m_heap.shouldStep()) {
        return;
    }

    if (m_profiler) [[unlikely]] {
        // T94: the instruction that allocated is the one before.
        if (m_heap.sampleDue()) {
            profileMemory(true, true);
        }

        if (!m_heap.stepDue()) {
            return;
        }
    }

    const auto roots = [this] {
        markRoots();
    };

    if (m_profiler) [[unlikely]] {
        const ProfileScope scope(*this, nullptr);
        m_heap.step(roots);
    }
    else {
        m_heap.step(roots);
    }

    // T47: above the limit, everything unreachable goes before the error (a cycle in progress keeps the garbage made
    // since it started).
    if (m_memoryLimit != 0 && m_heap.bytes() > m_memoryLimit &&
        (m_heap.collect(roots), m_heap.bytes() > m_memoryLimit)) {
        throw error("E0506",
                    stringFormat(u"memory limit exceeded: more than {0,number,#} bytes in use",
                                 {static_cast<ikiint64_t>(m_memoryLimit)}));
    }
}

void VirtualMachine::expandBoundMethod(ikisize_t newBase, ikisize_t& argCount)
{
    const auto& callee = m_stack[newBase - 1];

    if (callee.p.data.type != ConstantType::IkiObject || !callee.p.data.as.ikiObject ||
        callee.p.data.as.ikiObject->type() != IkiObjectType::BoundMethod) {
        return;
    }

    const auto* bound = static_cast<const BoundMethod*>(callee.p.data.as.ikiObject);
    const auto method = bound->method();
    const auto receiver = bound->receiver();
    m_stack[newBase - 1] = method;
    m_stack.insert(m_stack.begin() + newBase, receiver);
    ++argCount;
}

void VirtualMachine::enterClosure(const Constant& callee,
                                  ikisize_t newBase,
                                  ikisize_t argCount,
                                  const ikibyte_t* returnIp,
                                  const ikibyte_t* hostCallIp,
                                  std::uint32_t defaults)
{
    if (callee.p.data.type != ConstantType::IkiObject || !callee.p.data.as.ikiObject ||
        callee.p.data.as.ikiObject->type() != IkiObjectType::Closure) [[unlikely]] {
        throwCallError(nullptr, argCount);
    }

    auto* closure = callee.p.data.as.ikiObject->toClosure();
    const auto& fn = closure->function();

    // The compiler checks the arity statically; bytecode loaded from a file (T18) may not respect it.
    if (argCount != fn->arity()) [[unlikely]] {
        throwCallError(fn.get(), argCount);
    }

    countStep();

    if (m_callFrames.size() >= m_maxCallDepth) [[unlikely]] {
        throwCallError(fn.get(), -1);
    }

    // T40: the fields written in place: a frame built aside and copied was read back with wider loads than the stores
    // that wrote it (store forwarding failed on every call).
    auto& frame = m_callFrames.emplace_back();
    frame.returnIp = returnIp;
    frame.chunk = m_chunk;
    frame.function = m_function;
    frame.stackBase = newBase;
    frame.prevStackBase = m_stackBase;
    frame.prevClosure = m_currentClosure;
    frame.hostCallIp = hostCallIp;
    frame.prevDefaults = m_defaults;
    frame.callSize = static_cast<std::uint8_t>(defaults != 0 ? sizeof(OpCallWithDefaultsMapper) : sizeof(OpCallMapper));

    reserveFrame(*fn, newBase);
    m_defaults = defaults;
    m_currentClosure = closure;
    m_stackBase = newBase;
    m_function = fn.get();
    m_chunk = &fn->chunk();
    m_ip = fn->chunk().code();
}

// T40: out of enterClosure(), whose frame would otherwise hold the room of the messages (and a stack protector).
IKIZAMA_COLD void VirtualMachine::throwCallError(const Function* function, ikisize_t argCount) const
{
    if (!function) {
        throw error("E0503", "attempt to call a non-function value");
    }

    if (argCount >= 0) {
        throw error("E0503",
                    stringFormat(u"function `{0}` expects {1,number,#} argument(s) but got {2,number,#}",
                                 {UnicodeString::fromUTF8(function->name()), function->arity(), argCount}));
    }

    throw error("E0502",
                stringFormat(u"stack overflow: more than {0,number,#} nested calls (calling `{1}`)",
                             {static_cast<ikisize_t>(m_maxCallDepth), UnicodeString::fromUTF8(function->name())}));
}

void VirtualMachine::reserveFrame(const Function& function, ikisize_t base)
{
    const auto height = function.maxStackHeight();

    if (height == Function::UNKNOWN_STACK_HEIGHT) [[unlikely]] {
        // Every function of a verified script was verified with it.
        throw corruptedBinary("a function that was not verified");
    }

    m_stack.reserve(static_cast<std::size_t>(base) + static_cast<std::size_t>(height));
}

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

Upvalue* VirtualMachine::captureUpvalue(ikisize_t stackIndex)
{
    for (auto* upvalue : m_openUpvalues) {
        if (upvalue->stackIndex() == stackIndex) {
            return upvalue;
        }
    }

    auto* upvalue = m_heap.allocate<Upvalue>(stackIndex);
    m_openUpvalues.push_back(upvalue);
    m_highestOpenSlot = std::max(m_highestOpenSlot, stackIndex);
    return upvalue;
}

void VirtualMachine::updateHighestOpenSlot()
{
    m_highestOpenSlot = -1;

    for (const auto* upvalue : m_openUpvalues) {
        m_highestOpenSlot = std::max(m_highestOpenSlot, upvalue->stackIndex());
    }
}

void VirtualMachine::closeUpvalues(ikisize_t fromIndex)
{
    for (auto it = m_openUpvalues.begin(); it != m_openUpvalues.end();) {
        Upvalue* upvalue = *it;

        if (upvalue->stackIndex() >= fromIndex) {
            upvalue->close(m_stack[openSlot(upvalue)]);
            m_heap.barrier(upvalue);
            it = m_openUpvalues.erase(it);
        }
        else {
            ++it;
        }
    }

    updateHighestOpenSlot();
}

Instance* VirtualMachine::instanceWithField(const Constant& value, ikisize_t index) const
{
    // The verifier does not check the types: a corrupted file may read a field of something else.
    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject ||
        value.p.data.as.ikiObject->type() != IkiObjectType::Instance) {
        throw corruptedBinary("a field of a value that is not an instance");
    }

    auto* instance = static_cast<Instance*>(value.p.data.as.ikiObject);

    if (index < 0 || static_cast<std::size_t>(index) >= instance->fields().size()) {
        throw corruptedBinary("a field index out of range");
    }

    return instance;
}

bool VirtualMachine::isTrue(const Constant& condition) const
{
    // The verifier does not check the types: a condition that is not a bool comes from a corrupted file.
    if (condition.p.data.type != ConstantType::IkiBool) {
        throw corruptedBinary("the condition is not a bool");
    }

    return condition.p.data.as.ikiBool;
}

std::size_t VirtualMachine::openSlot(const Upvalue* upvalue) const
{
    // Verified code never removes a captured slot without closing its upvalues first (StackPop, CloseUpvalues,
    // Return), but the verifier does not track which slots are captured: a file built by hand could.
    const auto slot = static_cast<std::size_t>(upvalue->stackIndex());

    if (slot >= m_stack.size()) {
        throw corruptedBinary("an upvalue refers to a stack slot that was removed");
    }

    return slot;
}

// T34c: the constraints of the classes at run time.
