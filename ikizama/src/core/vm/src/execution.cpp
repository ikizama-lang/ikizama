// VirtualMachine: a program run, the calls (of the program, of the native functions, of the host), the limits, the roots of the collector.
#include <ikizama/core/vm/virtualmachine.h>

#include "vmsupport.h"

#include <thread>

#include <ikizama/core/common/bytecodeverifier.h>
#include <ikizama/core/common/bytes.h>

#include <cstddef>
#include <cstring>
#include <span>
#include <cmath>
#include <iostream>
#include <thread>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

namespace {

// T69: whether a value of this type can be an `error` (the result of a native function that can fail).
bool canReturnError(const Type& type)
{
    for (const auto& member : type.members()) {
        if (member.kind() == VariableType::Error) {
            return true;
        }
    }

    return false;
}

} // namespace

void VirtualMachine::hold(std::span<const Constant> values)
{
    m_held.insert(m_held.end(), values.begin(), values.end());
}

VirtualMachine::VirtualMachine() : VirtualMachine(std::cout)
{
}

VirtualMachine::VirtualMachine(std::ostream& out) : m_out(&out), m_err(&std::cerr), m_in(&std::cin)
{
    m_heap.setStressMode(Heap::stressOfEnvironment());
}

VirtualMachine::~VirtualMachine() = default;

std::ostream& VirtualMachine::out()
{
    return *m_out;
}

std::ostream& VirtualMachine::err()
{
    return *m_err;
}

std::istream* VirtualMachine::in()
{
    return m_in;
}

Variant VirtualMachine::interpret(const std::shared_ptr<Function>& function, const UnicodeString& file)
{
    return interpret(function, std::vector<UnicodeString>{file});
}

Variant VirtualMachine::interpret(const std::shared_ptr<Function>& function, const std::vector<UnicodeString>& files)
{
    // A program without compiled libraries (one that imports some fails to link: E0600).
    std::vector<std::string> names;

    for (const auto& file : files) {
        std::string name;
        file.toUTF8String(name);
        names.push_back(std::move(name));
    }

    auto program = link(function, names, nullptr);

    if (names.empty()) {
        // The name of the main file when there is no debug information.
        program.units.back().sourceNames.push_back("<input>");
    }

    return interpret(program);
}

Variant VirtualMachine::interpret(const LinkedProgram& program)
{
    // The files: the ones of the program (its file ids), then the ones of each library (their file ids moved).
    m_files.clear();
    m_fileOffsets.clear();

    for (const auto& name : program.program().sourceNames) {
        m_files.push_back(UnicodeString::fromUTF8(name));
    }

    m_file = m_files.empty() ? UnicodeString(u"<input>") : m_files.front();

    for (const auto& unit : program.units) {
        if (unit.name.empty()) {
            continue;
        }

        const auto offset = static_cast<std::int32_t>(m_files.size());

        for (const auto& name : unit.sourceNames) {
            m_files.push_back(UnicodeString::fromUTF8(name));
        }

        const auto addChunks = [&](const auto& self, const Function& function) -> void {
            m_fileOffsets[&function.chunk()] = offset;

            for (const auto& nested : function.chunk().functions()) {
                self(self, *nested);
            }
        };
        addChunks(addChunks, *unit.script);
    }

    // T93: the files in the same order, also for a profile that starts later.
    m_profileFiles.clear();
    const auto addFiles = [this](const LinkedProgram::Unit& unit) {
        for (std::size_t i = 0; i < unit.sourceNames.size(); ++i) {
            m_profileFiles.push_back({unit.sourceNames[i], i < unit.sourcePaths.size() ? unit.sourcePaths[i] : ""});
        }
    };
    addFiles(program.program());

    for (const auto& unit : program.units) {
        if (!unit.name.empty()) {
            addFiles(unit);
        }
    }

    if (m_profiler) {
        m_profiler->startProgram(m_profileFiles);
    }

    m_stack.clear();
    m_callFrames.clear();
    m_currentClosure = nullptr;
    m_openUpvalues.clear();
    m_highestOpenSlot = -1;
    m_handlers.clear();
    m_unitClosures.clear();
    m_steps = 0;
    restartDeterminism();

    // T38: the frames get the room of their maximum height, which the verifier computes: the code that the compiler
    // gives without verifying it is verified here (once).
    for (const auto& unit : program.units) {
        if (unit.script->maxStackHeight() == Function::UNKNOWN_STACK_HEIGHT) {
            BytecodeVerifier().verify(*unit.script);
        }
    }

    // T53: the functions of an earlier program may be gone (their addresses reused).
    m_statementMarks.clear();
    m_reportedError = nullptr;
    checkNotCollecting(m_heap, "VirtualMachine::interpret()");
    m_heap.references().setThread(std::this_thread::get_id());
    profileStart();
    ++m_runDepth;

    try {
        std::vector<ikisize_t> bases;
        Constant result = createConstant();

        for (const auto& unit : program.units) {
            bases.push_back(static_cast<ikisize_t>(m_stack.size()));
            m_program = unit.script;
            m_function = unit.script.get();
            m_ip = m_function->chunk().code();
            m_chunk = &unit.script->chunk();
            m_stackBase = bases.back();
            // T53: the top-level variables of the program, for a debugger (the script of the last unit).
            m_programBase = m_stackBase;
            reserveFrame(*m_function, m_stackBase);
            m_currentClosure = nullptr;

            if (!unit.bindings.empty()) {
                // The script of a unit that imports names: a closure whose upvalues are the variables of its
                // libraries, which stay on the stack below it.
                auto* closure = m_heap.allocate<Closure>(unit.script);
                m_unitClosures.push_back(closure);

                for (const auto& binding : unit.bindings) {
                    const auto slot = bases.at(binding.unit) + binding.slot;
                    const auto end = binding.unit + 1 < bases.size() ? bases[binding.unit + 1] : bases.back();

                    if (binding.slot < 0 || slot >= end) {
                        throw corruptedBinary("an imported name refers to a slot that the library does not have");
                    }

                    closure->upvalues().push_back(captureUpvalue(slot));
                }

                m_currentClosure = closure;
            }

            result = run(0);
        }

        m_globalBase = bases.back();
        --m_runDepth;
        profileStop();
        return Variant::fromConstant(result);
    } catch (...) {
        --m_runDepth;
        profileStop();
        // T42: the handlers of the program that stopped (a later call() must not find them).
        m_handlers.clear();
        // T43: and its generators that were running.
        abandonFrames(0);
        throw;
    }
}

Constant VirtualMachine::run(std::size_t stopDepth)
{
    // T53b: the frames of this run, which a hook may restart.
    struct RestoreStopDepth
    {
        std::size_t& depth;
        std::size_t saved;
        ~RestoreStopDepth()
        {
            depth = saved;
        }
    } restoreStopDepth{m_runStopDepth, std::exchange(m_runStopDepth, stopDepth)};

    // T42: a runtime error caught by a handler goes on at the handler.
    for (;;) {
        try {
            // T53: the loop with the hooks only with a debugger.
            if (m_debugHooks && !m_inDebugHook) [[unlikely]] {
                return dispatch<Loop::Debug>(stopDepth);
            }

            // T93.
            if (m_profiler) [[unlikely]] {
                return dispatch<Loop::Profile>(stopDepth);
            }

            return dispatch<Loop::Ordinary>(stopDepth);
        } catch (const VirtualMachineException& exception) {
            // T53: the debugger sees the error before the frames unwind (once: the same exception crosses the runs of
            // the native functions that called back into the program).
            // T44b: not os::exit, which only ends the program.
            if (m_debugHooks && !m_inDebugHook && m_reportedError != &exception && !exception.exitCode()) [[unlikely]] {
                m_reportedError = &exception;
                const bool caught = exception.isCatchable() && !m_handlers.empty();
                m_inDebugHook = true;

                try {
                    m_debugHooks->onError(*this, exception, caught);
                } catch (...) {
                    m_inDebugHook = false;
                    throw;
                }

                m_inDebugHook = false;

                if (std::exchange(m_frameRestarted, false)) {
                    // T53b: the hook restarted a frame: the error is gone, the program goes on there.
                    m_reportedError = nullptr;
                    continue;
                }
            }

            if (!catchError(exception)) {
                // T93: the frames are still there.
                profileEnd();

                if (m_runDepth == 1) {
                    profileMemoryEnd();
                }

                throw;
            }

            m_reportedError = nullptr;
        }
    }
}

void VirtualMachine::countLimitedStep()
{
    // Every loop iteration goes through a backward jump and every recursion through a call: counting them is enough
    // to stop any program that runs too long.
    if (m_determinism) {
        m_determinism->step();
    }

    if (m_stepLimit != 0 && ++m_steps > m_stepLimit) {
        throw error("E0504",
                    stringFormat(u"step limit exceeded: more than {0,number,#} loop iterations and calls",
                                 {static_cast<ikiint64_t>(m_stepLimit)}));
    }

    // T45: interrupt() from another thread.
    if (m_interrupted.load(std::memory_order_relaxed) && m_interrupted.exchange(false)) {
        const std::chrono::milliseconds exceeded(m_exceededTime.load());
        throw error("E0507",
                    exceeded.count() > 0 ? UnicodeString::fromUTF8(timeLimitMessage(exceeded))
                                         : UnicodeString("interrupted by the host"));
    }
}

std::string VirtualMachine::timeLimitMessage(std::chrono::milliseconds timeLimit)
{
    auto seconds = std::to_string(timeLimit.count() / 1000);

    if (const auto rest = timeLimit.count() % 1000; rest != 0) {
        const auto digits = std::to_string(1000 + rest).substr(1);
        seconds += "." + digits.substr(0, digits.find_last_not_of('0') + 1);
    }

    return "time limit exceeded: the program ran for more than " + seconds + (seconds == "1" ? " second" : " seconds");
}

void VirtualMachine::countSteps(std::size_t count)
{
    countStep();

    for (std::size_t i = 1; m_countSteps && i < count; ++i) {
        countLimitedStep();
    }
}

Constant VirtualMachine::callNative(const NativeFunction* native, ikisize_t newBase, ikisize_t argCount)
{
    if (argCount != static_cast<ikisize_t>(native->type.parameters().size())) {
        throw error("E0503",
                    stringFormat(u"function `{0}` expects {1,number,#} argument(s) but got {2,number,#}",
                                 {UnicodeString::fromUTF8(native->qualifiedName()),
                                  static_cast<ikisize_t>(native->type.parameters().size()),
                                  argCount}));
    }

    // The verifier does not check the types: a native function must not read a value of another type. T39: an int or a
    // real is only read (its bits, as the typed instructions do: a value of another type gives a wrong number, never a
    // crash), a bool and a string are tested by their kind, the other types in depth.
    const auto& parameters = native->type.parameters();

    for (ikisize_t i = 0; i < argCount; ++i) {
        const auto& argument = m_stack[newBase + i];
        const auto& parameter = parameters[static_cast<std::size_t>(i)];
        bool valid = true;

        switch (parameter.kind()) {
            case VariableType::Int:
            case VariableType::Real:
                break;
            case VariableType::Bool:
                valid = argument.p.data.type == ConstantType::IkiBool;
                break;
            case VariableType::String:
                valid = argument.p.data.type == ConstantType::IkiObject && argument.p.data.as.ikiObject &&
                        argument.p.data.as.ikiObject->type() == IkiObjectType::RawString;
                break;
            case VariableType::Bytes:
                valid = argument.p.data.type == ConstantType::IkiObject && argument.p.data.as.ikiObject &&
                        argument.p.data.as.ikiObject->type() == IkiObjectType::Bytes;
                break;
            default:
                // T78c: the instance of `super.init(...)` gets its data from it.
                valid = (i == 0 && native->constructsBase) ? hasType(argument, parameter, false)
                                                           : isArgumentOfType(argument, parameter);
                break;
        }

        if (!valid) [[unlikely]] {
            // T78c: an instance of a class of the program given to the host before its `super.init(...)` made its data
            // (the compiler never uses `this` before it).
            const auto& data = argument.p.data;

            if (data.type == ConstantType::IkiObject && data.as.ikiObject &&
                data.as.ikiObject->type() == IkiObjectType::Instance &&
                static_cast<const Instance*>(data.as.ikiObject)->klass()->hostClass() && !hostInstanceOf(argument)) {
                throw corruptedBinary(
                    UnicodeString::fromUTF8("an instance given to `" + native->qualifiedName() +
                                            "` before its `super.init(...)` made its part of the host"));
            }

            throw corruptedBinary(UnicodeString::fromUTF8("an argument of `" + native->qualifiedName() +
                                                          "` is not of the type of the parameter"));
        }
    }

    countStep();

    // T69: the permission of a whole kind that the function declares.
    if (native->permission && !m_permissions.allowsAll(*native->permission)) [[unlikely]] {
        const auto permission = Permission::any(*native->permission);

        if (!canReturnError(native->type.returnType())) {
            throw error("E0518", UnicodeString::fromUTF8(permission.deniedMessage()), native);
        }

        return makeError(error("E0518", UnicodeString::fromUTF8(permission.deniedMessage()), native));
    }

    // T78a: a method or an accessor of a class of the host called on an instance of a subclass runs the subclass's
    // redefinition (the compiler names the function of the class of the static type).
    // T78c: also on an instance of a class of the program that extends a class of the host (its part of the host).
    if (native->ofClass && argCount > 0) {
        if (const auto* receiver = hostInstanceOf(m_stack[newBase])) {
            const auto* klass = receiver->klass();

            if (klass != native->ofClass) [[unlikely]] {
                native = klass->implementationFor(*native);
            }
        }
    }

    // A copy: the function may call back into the VM (T45), which may grow the stack. T39: on the C++ stack for the
    // usual number of arguments (an allocation per call before).
    constexpr std::size_t INLINE_ARGUMENTS = 8;
    alignas(Constant) std::byte inlineArguments[INLINE_ARGUMENTS * sizeof(Constant)];
    std::vector<Constant> manyArguments;
    std::span<const Constant> arguments;
    const auto* first = m_stack.data() + newBase;

    if (static_cast<std::size_t>(argCount) <= INLINE_ARGUMENTS) {
        // One value at a time (a memcpy of a variable size is a slow `rep movs` for these few bytes).
        for (ikisize_t i = 0; i < argCount; ++i) {
            std::memcpy(inlineArguments + static_cast<std::size_t>(i) * sizeof(Constant), first + i, sizeof(Constant));
        }

        arguments = std::span<const Constant>(reinterpret_cast<const Constant*>(inlineArguments),
                                              static_cast<std::size_t>(argCount));
    }
    else {
        manyArguments.assign(first, first + argCount);
        arguments = manyArguments;
    }

    const bool wasInNative = std::exchange(m_inNative, true);
    struct Restore
    {
        bool& flag;
        bool value;
        ~Restore()
        {
            flag = value;
        }
    } restore{m_inNative, wasInNative};
    const HeldByNative held(*this);

    try {
        return native->implementation(*this, arguments);
    } catch (const NativeError& e) {
        throw error(e.code().c_str(), UnicodeString::fromUTF8(e.message()), native);
    } catch (const ProgramExit& e) {
        // T44b: os::exit, a runtime error that nothing catches.
        auto exit =
            error("E0519", UnicodeString::fromUTF8("the program exited with code " + std::to_string(e.code())), native);
        exit.setExitCode(e.code());
        throw exit;
    } catch (const VirtualMachineException&) {
        // A runtime error of a function of the program that the host called back (T45).
        throw;
    } catch (const VirtualMachineCorruptedBinaryException&) {
        throw;
    } catch (const std::exception& e) {
        // T45: any other failure of the host is a runtime error of the program, never an exception through the VM.
        throw error("E0508", UnicodeString::fromUTF8(std::string("error in the host: ") + e.what()), native);
    }
}

Constant VirtualMachine::call(const Constant& callee, std::span<const Constant> arguments)
{
    if (!m_program) {
        throw std::logic_error("VirtualMachine::call() before a program ran");
    }

    checkNotCollecting(m_heap, "VirtualMachine::call()");
    // The state of the code that is running (a native function calling back) or of the program that ran.
    const auto savedIp = m_ip;
    auto* const savedChunk = m_chunk;
    const auto savedFunction = m_function;
    const auto savedStackBase = m_stackBase;
    auto* const savedClosure = m_currentClosure;
    const auto savedDefaults = m_defaults;
    const auto savedStackSize = static_cast<ikisize_t>(m_stack.size());
    const auto savedFrames = m_callFrames.size();
    const auto savedHandlers = m_handlers.size();
    const bool fromHost = m_runDepth == 0;
    // T34c.
    const bool fromInstruction = std::exchange(m_instructionCall, false) && !fromHost;
    checkNativeStack();
    const bool savedInNative = std::exchange(m_inNative, false);

    if (fromHost) {
        // T79: the thread of the handles of the host.
        m_heap.references().setThread(std::this_thread::get_id());
        // The step limit counts each call of the host.
        m_steps = 0;
        m_reportedError = nullptr;
    }

    if (m_profiler) [[unlikely]] {
        profileCallStart(fromHost);
    }

    const auto restoreRegisters = [&] {
        m_inNative = savedInNative;
        m_ip = savedIp;
        m_chunk = savedChunk;
        m_function = savedFunction;
        m_stackBase = savedStackBase;
        m_currentClosure = savedClosure;
        m_defaults = savedDefaults;
    };

    m_stack.push_back(callee);
    m_stack.append(arguments.data(), arguments.data() + arguments.size());
    ikisize_t argCount = static_cast<ikisize_t>(arguments.size());
    const ikisize_t newBase = savedStackSize + 1;

    ++m_runDepth;

    try {
        expandBoundMethod(newBase, argCount);
        // T78c.
        redirectToOverride(newBase, argCount);
        Constant result = createConstant();

        if (const auto* native = nativeFunctionOf(m_stack[newBase - 1]); native) {
            // T93.
            std::optional<ProfileScope> profiled;

            if (m_profiler) [[unlikely]] {
                m_onlyNative = fromHost;
                profiled.emplace(*this, native);
            }

            result = callNative(native, newBase, argCount);
            profiled.reset();
            m_onlyNative = false;
            m_stack.erase(m_stack.begin() + savedStackSize, m_stack.end());
        }
        else {
            enterClosure(m_stack[newBase - 1], newBase, argCount, nullptr, fromHost ? nullptr : savedIp);
            m_callFrames.back().fromInstruction = fromInstruction;
            result = run(savedFrames);
            // The Return of the called function removed it and its arguments.
        }

        --m_runDepth;
        restoreRegisters();

        if (m_profiler) [[unlikely]] {
            profileCallEnd(fromHost);
        }

        return result;
    } catch (...) {
        --m_runDepth;
        m_onlyNative = false;
        // Whatever the call left behind is dropped: the caller goes on (or reports the error) as before the call.
        closeUpvalues(savedStackSize);
        m_stack.erase(m_stack.begin() + savedStackSize, m_stack.end());
        abandonFrames(savedFrames);
        m_callFrames.resize(savedFrames);
        m_handlers.resize(savedHandlers);
        restoreRegisters();

        if (m_profiler) {
            profileCallEnd(fromHost);
        }

        throw;
    }
}

const Constant& VirtualMachine::global(ikisize_t slot) const
{
    const auto index = static_cast<std::size_t>(m_globalBase) + static_cast<std::size_t>(slot);

    if (slot < 0 || index >= m_stack.size()) {
        throw std::out_of_range("no global variable at slot " + std::to_string(slot));
    }

    return m_stack[index];
}

void VirtualMachine::setGlobal(ikisize_t slot, const Constant& value)
{
    const auto index = static_cast<std::size_t>(m_globalBase) + static_cast<std::size_t>(slot);

    if (slot < 0 || index >= m_stack.size()) {
        throw std::out_of_range("no global variable at slot " + std::to_string(slot));
    }

    m_stack[index] = value;
}

void VirtualMachine::pin(ikiobject* object)
{
    if (object) {
        ++m_pins[object];
    }
}

void VirtualMachine::unpin(ikiobject* object)
{
    if (const auto it = m_pins.find(object); it != m_pins.end() && --it->second == 0) {
        m_pins.erase(it);
    }
}

std::size_t VirtualMachine::collectGarbage()
{
    checkNotCollecting(m_heap, "VirtualMachine::collectGarbage()");
    return m_heap.collect([this] { markRoots(); });
}

void VirtualMachine::markRoots()
{
    // Roots: the value stack (locals, temporaries, the closures being called), the open upvalues, the closures
    // of the active frames. A return value in transit is never exposed to a collection: Return does not
    // allocate.
    for (const auto& value : m_stack) {
        m_heap.mark(value);
    }

    for (auto* upvalue : m_openUpvalues) {
        m_heap.mark(upvalue);
    }

    m_heap.mark(m_currentClosure);

    for (auto* closure : m_unitClosures) {
        m_heap.mark(closure);
    }

    for (const auto& frame : m_callFrames) {
        m_heap.mark(frame.prevClosure);
    }

    // T45: the values that the host holds.
    for (const auto& [object, count] : m_pins) {
        m_heap.mark(object);
    }

    // T64: the values of the variants without data.
    for (const auto& [key, object] : m_unitVariants) {
        m_heap.mark(object);
    }

    for (const auto& [key, object] : m_taggedUnitVariants) {
        m_heap.mark(object);
    }

    // T44h: the values being printed.
    for (auto* object : m_printing) {
        m_heap.mark(object);
    }

    for (const auto& value : m_held) {
        m_heap.mark(value);
    }
}
