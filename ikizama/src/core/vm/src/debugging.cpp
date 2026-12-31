// VirtualMachine: what the debugger asks (T53), the code replaced while it runs (T53b).
#include <ikizama/core/vm/virtualmachine.h>

#include "vmsupport.h"

#include <ikizama/core/common/bytecodeverifier.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <cmath>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

const std::uint8_t* VirtualMachine::statementMarks(const Function& function)
{
    auto& marks = m_statementMarks[&function];

    if (marks.size() != static_cast<std::size_t>(function.chunk().codeSize()) + 1) {
        marks.assign(static_cast<std::size_t>(function.chunk().codeSize()) + 1, 0);

        for (const auto& statement : function.debugInfo().statements) {
            if (statement.offset >= 0 && statement.offset < function.chunk().codeSize()) {
                marks[static_cast<std::size_t>(statement.offset)] = 1;
            }
        }
    }

    return marks.data();
}

void VirtualMachine::debugStatement()
{
    m_inDebugHook = true;

    try {
        m_debugHooks->onStatement(*this);

        // T53b: a restarted frame that starts with a statement: its hook (the loop goes on after it).
        while (std::exchange(m_frameRestarted, false) &&
               statementMarks(*m_function)[static_cast<std::size_t>(m_ip - m_chunk->code())]) {
            m_debugHooks->onStatement(*this);
        }
    } catch (...) {
        m_inDebugHook = false;
        m_frameRestarted = false;
        throw;
    }

    m_inDebugHook = false;
}

bool VirtualMachine::debugReturn(const Constant& value)
{
    m_inDebugHook = true;

    try {
        m_debugHooks->onReturn(*this, value);

        // T53b: a restarted frame that starts with a statement: its hook.
        if (m_frameRestarted && statementMarks(*m_function)[static_cast<std::size_t>(m_ip - m_chunk->code())]) {
            m_frameRestarted = false;
            m_debugHooks->onStatement(*this);

            while (std::exchange(m_frameRestarted, false) &&
                   statementMarks(*m_function)[static_cast<std::size_t>(m_ip - m_chunk->code())]) {
                m_debugHooks->onStatement(*this);
            }

            m_inDebugHook = false;
            return true;
        }
    } catch (...) {
        m_inDebugHook = false;
        m_frameRestarted = false;
        throw;
    }

    m_inDebugHook = false;
    return std::exchange(m_frameRestarted, false);
}

// T53: the debugger.

std::vector<VirtualMachine::DebugFrame> VirtualMachine::debugFrames(std::size_t limit) const
{
    std::vector<DebugFrame> frames;

    if (!m_function || !m_chunk || !m_ip) {
        return frames;
    }

    const auto fileOffsetOf = [this](const Chunk* chunk) {
        const auto it = m_fileOffsets.find(chunk);
        return it != m_fileOffsets.end() ? it->second : 0;
    };
    const auto top = static_cast<ikisize_t>(m_stack.size());
    frames.push_back(DebugFrame{m_function,
                                static_cast<ikisize_t>(m_ip - m_chunk->code()),
                                m_stackBase,
                                top - m_stackBase,
                                m_currentClosure,
                                fileOffsetOf(m_chunk)});
    // As the stack traces (error()): every caller at the instruction that called the frame above it.
    for (auto frame = m_callFrames.rbegin(); frame != m_callFrames.rend() && frames.size() < limit; ++frame) {
        const ikibyte_t* callIp = nullptr;

        if (frame->returnIp) {
            callIp = frame->returnIp - frame->callSize;
        }
        else if (frame->fromInstruction || frame->hostCallIp) {
            callIp = frame->hostCallIp;
        }
        else {
            // Called by the host with nothing running.
            break;
        }

        frames.push_back(DebugFrame{frame->function,
                                    static_cast<ikisize_t>(callIp - frame->chunk->code()),
                                    frame->prevStackBase,
                                    std::max<ikisize_t>(0, frame->stackBase - 1 - frame->prevStackBase),
                                    frame->prevClosure,
                                    fileOffsetOf(frame->chunk)});
    }

    return frames;
}

const Constant& VirtualMachine::debugSlot(const DebugFrame& frame, ikisize_t slot) const
{
    if (slot < 0 || slot >= frame.height || frame.base + slot >= static_cast<ikisize_t>(m_stack.size())) {
        throw std::out_of_range("no slot " + std::to_string(slot) + " in the frame");
    }

    return m_stack[static_cast<std::size_t>(frame.base + slot)];
}

void VirtualMachine::setDebugSlot(const DebugFrame& frame, ikisize_t slot, const Constant& value)
{
    std::ignore = debugSlot(frame, slot);
    m_stack[static_cast<std::size_t>(frame.base + slot)] = value;
}

Constant VirtualMachine::debugUpvalue(const DebugFrame& frame, ikisize_t index) const
{
    if (!frame.closure || index < 0 || index >= static_cast<ikisize_t>(frame.closure->upvalues().size())) {
        throw std::out_of_range("no upvalue " + std::to_string(index) + " in the frame");
    }

    const auto* upvalue = frame.closure->upvalues()[static_cast<std::size_t>(index)];

    if (upvalue->isClosed()) {
        return upvalue->closedValue();
    }

    if (const auto* generator = upvalue->parkedIn()) {
        return generator->frame.at(static_cast<std::size_t>(upvalue->stackIndex()));
    }

    const auto slot = static_cast<std::size_t>(upvalue->stackIndex());

    if (slot >= m_stack.size()) {
        throw std::out_of_range("an upvalue refers to a stack slot that was removed");
    }

    return m_stack[slot];
}

Constant VirtualMachine::debugCall(const DebugFrame& frame,
                                   const std::shared_ptr<Function>& function,
                                   std::span<const Capture> captures)
{
    if (function->maxStackHeight() == Function::UNKNOWN_STACK_HEIGHT) {
        BytecodeVerifier().verifyFunction(*function);
    }

    if (captures.size() != function->upvalues().size()) {
        throw std::logic_error("debugCall(): one capture per upvalue");
    }

    const auto saved = m_stack.size();

    // T71: an evaluation of the debugger does not change the time nor the random numbers of the program. T85: nor the
    // steps counted for its limit: the evaluation has the limit for itself.
    struct KeepState
    {
        std::optional<Determinism>& determinism;
        std::uint64_t& steps;
        std::optional<Determinism> savedDeterminism = determinism;
        std::uint64_t savedSteps = std::exchange(steps, 0);
        ~KeepState()
        {
            determinism = std::move(savedDeterminism);
            steps = savedSteps;
        }
    } keepState{m_determinism, m_steps};

    auto* closure = m_heap.allocate<Closure>(function);
    // On the stack (a root) while it is made and called.
    m_stack.push_back(objectConstant(closure));

    try {
        for (const auto& capture : captures) {
            switch (capture.kind) {
                case Capture::Kind::Slot:
                    if (capture.index < 0 || capture.index >= frame.height) {
                        throw std::out_of_range("no slot " + std::to_string(capture.index) + " in the frame");
                    }

                    closure->upvalues().push_back(captureUpvalue(frame.base + capture.index));
                    break;
                case Capture::Kind::Upvalue:
                    if (!frame.closure || capture.index < 0 ||
                        capture.index >= static_cast<ikisize_t>(frame.closure->upvalues().size())) {
                        throw std::out_of_range("no upvalue " + std::to_string(capture.index) + " in the frame");
                    }

                    closure->upvalues().push_back(frame.closure->upvalues()[static_cast<std::size_t>(capture.index)]);
                    break;
                case Capture::Kind::Stack:
                    if (capture.index < 0 || capture.index >= static_cast<ikisize_t>(saved)) {
                        throw std::out_of_range("no stack slot " + std::to_string(capture.index));
                    }

                    closure->upvalues().push_back(captureUpvalue(capture.index));
                    break;
            }
        }

        const auto callee = m_stack.back();
        auto result = call(callee, {});
        m_stack.truncate(saved);
        return result;
    } catch (...) {
        m_stack.truncate(saved);
        throw;
    }
}

// T53b: edit and continue.

void VirtualMachine::replaceCode(std::span<const Replacement> replacements)
{
    if (m_profiler) {
        m_profiler->forget();
    }

    for (const auto& r : replacements) {
        auto* function = r.function.get();

        if (r.sameCode) {
            function->takePositions(*r.replacement);

            // The marks again, in place (the loop may hold them): the statements start where they started.
            if (const auto it = m_statementMarks.find(function); it != m_statementMarks.end()) {
                std::fill(it->second.begin(), it->second.end(), std::uint8_t{0});

                for (const auto& statement : function->debugInfo().statements) {
                    if (statement.offset >= 0 && static_cast<std::size_t>(statement.offset) < it->second.size()) {
                        it->second[static_cast<std::size_t>(statement.offset)] = 1;
                    }
                }
            }

            continue;
        }

        auto old = function->exchangeCode(*r.replacement);
        const Function* code = old.get();
        m_retired[code] = Retired{old, function};
        ++m_codeGeneration;

        // The marks of the old code go with it (the loop may hold them).
        if (auto node = m_statementMarks.extract(function)) {
            node.key() = code;
            m_statementMarks.insert(std::move(node));
        }

        // The frames that run the function go on with the old code (the same buffers: their instruction pointers hold).
        if (m_function == function) {
            m_function = code;
            m_chunk = &old->chunk();
        }

        for (auto& frame : m_callFrames) {
            if (frame.function == function) {
                frame.function = code;
                frame.chunk = &old->chunk();
            }
        }

        // And its generators, suspended or running (T47: after the sweep in progress, if any: the list is compacted
        // while it sweeps, and the garbage it has not deleted yet may refer to objects already deleted).
        m_heap.finishSweep();

        for (auto* object : m_heap.objects()) {
            if (object->type() != IkiObjectType::Generator) {
                continue;
            }

            auto* generator = static_cast<GeneratorObject*>(object);

            if (generator->kind() == GeneratorObject::Kind::Frame && generator->state != GeneratorObject::State::Done &&
                !generator->code && generator->closure && generator->closure->function().get() == function) {
                generator->code = code;
            }
        }
    }
}

const Function* VirtualMachine::replacedBy(const Function* function) const
{
    const auto it = m_retired.find(function);
    return it != m_retired.end() ? it->second.function : nullptr;
}

std::string VirtualMachine::canRestartFrame(std::size_t frame) const
{
    if (!m_inDebugHook) {
        return "the program is not stopped";
    }

    // Frame j (0: the innermost) was entered by the call frame n - 1 - j; the script has none.
    const auto n = m_callFrames.size();

    if (frame >= n) {
        return "the script cannot be restarted";
    }

    const auto index = n - 1 - frame;

    if (index < m_runStopDepth) {
        return "a native function or the host called the frames above it: it cannot be restarted";
    }

    if (m_callFrames[index].generator) {
        return "a generator function cannot be restarted once it started";
    }

    return {};
}

std::string VirtualMachine::restartFrame(std::size_t frame)
{
    if (auto why = canRestartFrame(frame); !why.empty()) {
        return why;
    }

    const auto index = m_callFrames.size() - 1 - frame;
    const Function* function = frame == 0 ? m_function : m_callFrames[index + 1].function;
    auto* const closure = frame == 0 ? m_currentClosure : m_callFrames[index + 1].prevClosure;
    const auto defaults = frame == 0 ? m_defaults : m_callFrames[index + 1].prevDefaults;

    // The new code of a replaced function.
    if (const auto* replacement = replacedBy(function)) {
        function = replacement;
    }

    const auto base = m_callFrames[index].stackBase;
    // The frames above go (their generators end, their handlers too), and the handlers of the frame.
    abandonFrames(index + 1);
    m_callFrames.resize(index + 1);

    while (!m_handlers.empty() && m_handlers.back().runDepth == m_runDepth && m_handlers.back().frames > index) {
        m_handlers.pop_back();
    }

    // The values of the frame go but its parameters, the variables captured from it keep their values.
    closeUpvalues(base);
    m_stack.truncate(static_cast<std::size_t>(base) + static_cast<std::size_t>(function->arity()));
    reserveFrame(*function, base);
    m_function = function;
    // The VM never writes the chunks (m_chunk is not const for historical reasons).
    m_chunk = const_cast<Chunk*>(&function->chunk());
    m_ip = function->chunk().code();
    m_stackBase = base;
    m_currentClosure = closure;
    m_defaults = defaults;
    m_instructionCall = false;
    m_frameRestarted = true;
    ++m_codeGeneration;
    return {};
}
