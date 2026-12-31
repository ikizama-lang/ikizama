// VirtualMachine: the generators (T43).
#include <ikizama/core/vm/virtualmachine.h>

#include "vmsupport.h"

#include <ikizama/core/common/opmapper.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <span>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

// T43: the generators.

GeneratorObject& VirtualMachine::generatorOf(const Constant& value) const
{
    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject ||
        value.p.data.as.ikiObject->type() != IkiObjectType::Generator) {
        throw corruptedBinary("a generator operation on a value that is not a generator");
    }

    return *static_cast<GeneratorObject*>(value.p.data.as.ikiObject);
}

VirtualMachine::GeneratorStep VirtualMachine::generatorOperation(GeneratorOperation operation, ikisize_t operand)
{
    using Op = GeneratorOperation;

    switch (operation) {
        case Op::Start: {
            // The frame of the call becomes a suspended generator, returned to the caller like a Return.
            if (m_callFrames.empty() || m_callFrames.back().generator || !m_currentClosure) {
                throw corruptedBinary("Start outside of the call of a function");
            }

            auto* generator = m_heap.allocate<GeneratorObject>(GeneratorObject::Kind::Frame);
            generator->closure = m_currentClosure;
            generator->ip = m_ip + sizeof(OpGeneratorMapper);

            if (m_function != m_currentClosure->function().get()) [[unlikely]] {
                // T53b: the old code of a function given new code meanwhile.
                generator->code = m_function;
            }

            saveGeneratorFrame(*generator);
            const auto frame = m_callFrames.back();
            m_stack.erase(m_stack.begin() + frame.stackBase - 1, m_stack.end());
            m_stack.push_back(objectConstant(generator));
            m_ip = frame.returnIp;
            m_chunk = frame.chunk;
            m_function = frame.function;
            m_stackBase = frame.prevStackBase;
            m_currentClosure = frame.prevClosure;
            m_defaults = frame.prevDefaults;
            m_callFrames.pop_back();
            return frame.returnIp ? GeneratorStep::Jumped : GeneratorStep::Host;
        }
        case Op::Yield: {
            // The value is kept, the frame saved and removed; the instruction that resumed it runs again.
            if (m_callFrames.empty() || !m_callFrames.back().generator) {
                throw corruptedBinary("Yield outside of the frame of a generator");
            }

            const auto frame = m_callFrames.back();
            auto& generator = *frame.generator;

            if (generator.closing) {
                // The compiler does not allow a `yield` in a `finally` block (E0409).
                throw corruptedBinary("a generator gave a value while it was being closed");
            }

            generator.value = m_stack.back();
            generator.hasValue = true;
            m_stack.pop_back();
            generator.ip = m_ip + sizeof(OpGeneratorMapper);
            generator.closeIp = operand != 0 ? m_chunk->code() + operand : nullptr;
            saveGeneratorFrame(generator);
            generator.state = GeneratorObject::State::Suspended;
            m_stack.erase(m_stack.begin() + frame.stackBase - 1, m_stack.end());
            m_ip = frame.returnIp;
            m_chunk = frame.chunk;
            m_function = frame.function;
            m_stackBase = frame.prevStackBase;
            m_currentClosure = frame.prevClosure;
            m_defaults = frame.prevDefaults;
            m_callFrames.pop_back();
            return GeneratorStep::Jumped;
        }
        case Op::HasNext: {
            auto& generator = generatorOf(m_stack.back());

            if (!advanceGenerator(generator)) {
                return GeneratorStep::Jumped;
            }

            m_stack.back() = createConstant(static_cast<ikibool_t>(generator.hasValue), m_heap.objects());
            return GeneratorStep::Next;
        }
        case Op::Next: {
            auto& generator = generatorOf(m_stack.back());

            if (!advanceGenerator(generator)) {
                return GeneratorStep::Jumped;
            }

            if (!generator.hasValue) {
                throw error("E0514", u"the generator has no more values");
            }

            m_stack.back() = generator.value;
            generator.hasValue = false;
            generator.value = createConstant();
            return GeneratorStep::Next;
        }
        case Op::ForNext: {
            // T39: HasNext, GotoIfFalse and Next in one.
            auto& generator = generatorOf(m_stack.back());

            if (!advanceGenerator(generator)) {
                return GeneratorStep::Jumped;
            }

            if (!generator.hasValue) {
                m_stack.pop_back();
                m_ip = m_chunk->code() + operand;
                return GeneratorStep::Jumped;
            }

            m_stack.back() = generator.value;
            generator.hasValue = false;
            generator.value = createConstant();
            return GeneratorStep::Next;
        }
        case Op::Close: {
            auto& generator = generatorOf(m_stack.back());

            if (!closeGenerator(generator)) {
                return GeneratorStep::Jumped;
            }

            m_stack.back() = createConstant();
            return GeneratorStep::Next;
        }
        case Op::Map:
        case Op::Filter:
        case Op::Take:
        case Op::Drop:
        case Op::TakeWhile: {
            auto& source = generatorOf(*(m_stack.end() - 2));
            const auto argument = m_stack.back();
            const bool counts = operation == Op::Take || operation == Op::Drop;
            // T82: `takeWhile` goes on until its function returns false.
            ikiint64_t remaining = 1;

            if (counts) {
                if (argument.p.data.type != ConstantType::IkiInt64) {
                    throw corruptedBinary("the count of `take` or `drop` is not an int");
                }

                remaining = argument.p.data.as.ikiInt64;

                if (remaining < 0) {
                    throw error("E0505",
                                stringFormat(operation == Op::Take ? u"take: the count {0,number,#} is negative"
                                                                   : u"drop: the count {0,number,#} is negative",
                                             {remaining}));
                }
            }

            auto* generator =
                m_heap.allocate<GeneratorObject>(operation == Op::Map      ? GeneratorObject::Kind::Map
                                                 : operation == Op::Filter ? GeneratorObject::Kind::Filter
                                                 : operation == Op::Take   ? GeneratorObject::Kind::Take
                                                 : operation == Op::Drop   ? GeneratorObject::Kind::Drop
                                                                           : GeneratorObject::Kind::TakeWhile);
            generator->source = &source;
            generator->remaining = remaining;

            if (!counts) {
                generator->function = argument;
            }

            m_stack.pop_back();
            m_stack.back() = objectConstant(generator);
            return GeneratorStep::Next;
        }
    }

    throw corruptedBinary("invalid generator operation");
}

bool VirtualMachine::advanceGenerator(GeneratorObject& generator)
{
    using Kind = GeneratorObject::Kind;

    for (;;) {
        if (generator.hasValue || generator.state == GeneratorObject::State::Done) {
            return true;
        }

        if (generator.state == GeneratorObject::State::Running) {
            throw error("E0515", u"the generator is already running: it cannot give its next value to itself");
        }

        if (generator.kind() == Kind::Frame) {
            resumeGenerator(generator, generator.ip);
            return false;
        }

        if (generator.kind() == Kind::Native) {
            nextNativeValue(generator);
            return true;
        }

        // T91: a chain of `filter`, `map`, ... as long as the program makes it.
        checkNativeStack();
        auto& source = *generator.source;

        if ((generator.kind() == Kind::Take || generator.kind() == Kind::TakeWhile) && generator.remaining <= 0) {
            // Its values are given: the source ends too.
            if (!closeGenerator(source)) {
                return false;
            }

            finishGenerator(generator);
            return true;
        }

        if (!advanceGenerator(source)) {
            return false;
        }

        if (!source.hasValue) {
            finishGenerator(generator);
            return true;
        }

        const auto value = source.value;
        source.hasValue = false;
        source.value = createConstant();

        switch (generator.kind()) {
            case Kind::Map:
                generator.value = callForGenerator(generator, value);
                generator.hasValue = true;
                m_heap.barrier(&generator);
                return true;
            case Kind::Filter: {
                const Held held(*this, value);

                if (isTrue(callForGenerator(generator, value))) {
                    generator.value = value;
                    generator.hasValue = true;
                    m_heap.barrier(&generator);
                    return true;
                }

                // The next value of the source.
                break;
            }
            case Kind::Take:
                --generator.remaining;
                generator.value = value;
                generator.hasValue = true;
                m_heap.barrier(&generator);
                return true;
            case Kind::Drop:
                if (generator.remaining > 0) {
                    --generator.remaining;
                    break;
                }

                generator.value = value;
                generator.hasValue = true;
                m_heap.barrier(&generator);
                return true;
            case Kind::TakeWhile: {
                const Held held(*this, value);

                if (isTrue(callForGenerator(generator, value))) {
                    generator.value = value;
                    generator.hasValue = true;
                    m_heap.barrier(&generator);
                    return true;
                }

                // It ends (above), and its source with it.
                generator.remaining = 0;
                break;
            }
            case Kind::Frame:
            case Kind::Native:
                break;
        }
    }
}

void VirtualMachine::nextNativeValue(GeneratorObject& generator)
{
    countStep();
    generator.state = GeneratorObject::State::Running;
    const bool wasInNative = std::exchange(m_inNative, true);
    const HeldByNative held(*this);

    try {
        const auto value = generator.next(*this);
        m_inNative = wasInNative;

        if (!value) {
            finishGenerator(generator);
            return;
        }

        generator.state = GeneratorObject::State::Suspended;
        generator.value = *value;
        generator.hasValue = true;
        m_heap.barrier(&generator);
        return;
    } catch (const NativeError& e) {
        m_inNative = wasInNative;
        finishGenerator(generator);
        throw error(e.code().c_str(), UnicodeString::fromUTF8(e.message()));
    } catch (const VirtualMachineException&) {
        // The step limit or an interruption (countSteps()).
        m_inNative = wasInNative;
        finishGenerator(generator);
        keepFailure();
    } catch (const std::exception& e) {
        m_inNative = wasInNative;
        finishGenerator(generator);
        throw error("E0508", UnicodeString::fromUTF8(std::string("error in the host: ") + e.what()));
    }

    throwFailure();
}

Constant VirtualMachine::callForGenerator(GeneratorObject& generator, const Constant& value)
{
    // The value is an argument of the call (on the stack, a root) from the start of call().
    generator.state = GeneratorObject::State::Running;

    try {
        m_instructionCall = !m_inNative;
        const auto result = call(generator.function, std::span(&value, 1));
        generator.state = GeneratorObject::State::Suspended;
        return result;
    } catch (...) {
        // A runtime error in the function ends the generator, as one in a generator function does.
        finishGenerator(generator);
        keepFailure();
    }

    throwFailure();
}

bool VirtualMachine::closeGenerator(GeneratorObject& generator)
{
    if (generator.state == GeneratorObject::State::Done) {
        return true;
    }

    if (generator.state == GeneratorObject::State::Running) {
        throw error("E0515", u"the generator is running: it cannot be closed by its own code");
    }

    generator.hasValue = false;
    generator.value = createConstant();

    if (generator.kind() == GeneratorObject::Kind::Frame) {
        if (generator.closeIp) {
            // Suspended inside `try` statements with a `finally`: the frame runs them, then returns.
            generator.closing = true;
            resumeGenerator(generator, generator.closeIp);
            return false;
        }
    }
    else if (generator.kind() != GeneratorObject::Kind::Native) {
        checkNativeStack();

        if (!closeGenerator(*generator.source)) {
            return false;
        }
    }

    finishGenerator(generator);
    return true;
}

void VirtualMachine::resumeGenerator(GeneratorObject& generator, const ikibyte_t* ip)
{
    countStep();
    // T53b: the old code of a function given new code after the generator started.
    const auto* function = generator.code ? generator.code : generator.closure->function().get();

    if (m_callFrames.size() >= m_maxCallDepth) {
        throw error("E0502",
                    stringFormat(u"stack overflow: more than {0,number,#} nested calls (resuming `{1}`)",
                                 {static_cast<ikisize_t>(m_maxCallDepth), UnicodeString::fromUTF8(function->name())}));
    }

    // The generator in the callee slot (a root while it runs), its slots above.
    Constant callee = createConstant();
    callee.p.data.type = ConstantType::IkiObject;
    callee.p.data.as.ikiObject = &generator;
    m_stack.push_back(callee);
    const auto base = static_cast<ikisize_t>(m_stack.size());
    m_stack.append(generator.frame.data(), generator.frame.data() + generator.frame.size());
    generator.frame.clear();

    for (auto* upvalue : generator.parked) {
        upvalue->unpark(base + upvalue->stackIndex());
        m_openUpvalues.push_back(upvalue);
        m_highestOpenSlot = std::max(m_highestOpenSlot, upvalue->stackIndex());
    }

    generator.parked.clear();

    // T40: written in place, like enterClosure().
    auto& frame = m_callFrames.emplace_back();
    frame.returnIp = m_ip;
    frame.chunk = m_chunk;
    frame.function = m_function;
    frame.stackBase = base;
    frame.prevStackBase = m_stackBase;
    frame.prevClosure = m_currentClosure;
    frame.prevDefaults = m_defaults;
    frame.generator = &generator;

    for (const auto& handler : generator.handlers) {
        m_handlers.push_back(
            Handler{handler.ip, m_callFrames.size(), static_cast<std::size_t>(base + handler.stackHeight), m_runDepth});
    }

    generator.handlers.clear();

    generator.state = GeneratorObject::State::Running;
    m_defaults = 0;
    m_currentClosure = generator.closure;
    m_stackBase = base;
    reserveFrame(*function, base);
    m_function = function;
    // The VM never writes the chunks (m_chunk is not const for historical reasons).
    m_chunk = const_cast<Chunk*>(&function->chunk());
    m_ip = ip;
}

void VirtualMachine::saveGeneratorFrame(GeneratorObject& generator)
{
    const auto base = m_stackBase;
    generator.frame.assign(m_stack.begin() + base, m_stack.end());
    // The handlers of the frame (the innermost last).
    generator.handlers.clear();
    std::size_t first = m_handlers.size();

    while (first > 0 && m_handlers[first - 1].frames == m_callFrames.size() &&
           m_handlers[first - 1].runDepth == m_runDepth) {
        --first;
    }

    for (auto i = first; i < m_handlers.size(); ++i) {
        generator.handlers.push_back(
            GeneratorObject::SavedHandler{m_handlers[i].ip, static_cast<ikisize_t>(m_handlers[i].stackHeight) - base});
    }

    m_handlers.resize(first);
    // The upvalues of its slots wait in the generator (T39: none when no open upvalue is in the frame).
    generator.parked.clear();
    // T47: its frame (and its value, written by Yield just before) went into the generator.
    m_heap.barrier(&generator);

    if (m_highestOpenSlot < base) {
        return;
    }

    for (auto it = m_openUpvalues.begin(); it != m_openUpvalues.end();) {
        if ((*it)->stackIndex() >= base) {
            (*it)->park(&generator, (*it)->stackIndex() - base);
            m_heap.barrier(*it);
            generator.parked.push_back(*it);
            it = m_openUpvalues.erase(it);
        }
        else {
            ++it;
        }
    }

    updateHighestOpenSlot();
}

void VirtualMachine::finishGenerator(GeneratorObject& generator)
{
    for (auto* upvalue : generator.parked) {
        const auto slot = static_cast<std::size_t>(upvalue->stackIndex());
        upvalue->close(slot < generator.frame.size() ? generator.frame[slot] : createConstant());
        m_heap.barrier(upvalue);
    }

    generator.parked.clear();
    generator.frame.clear();
    generator.frame.shrink_to_fit();
    generator.handlers.clear();
    generator.state = GeneratorObject::State::Done;
    generator.hasValue = false;
    generator.value = createConstant();
    generator.closing = false;
    generator.closeIp = nullptr;
    generator.function = createConstant();
    generator.source = nullptr;
    generator.next = nullptr;
}

void VirtualMachine::abandonFrames(std::size_t from)
{
    for (auto i = from; i < m_callFrames.size(); ++i) {
        if (auto* generator = m_callFrames[i].generator) {
            // Its slots are on the stack (their upvalues are closed by whoever drops them).
            finishGenerator(*generator);
        }
    }
}
