#pragma once

#include <ikizama/core/vm/debughooks.h>
#include <ikizama/core/vm/heap.h>
#include <ikizama/core/vm/linker.h>
#include <ikizama/core/vm/profile.h>
#include <ikizama/core/vm/valuestack.h>
#include <ikizama/core/vm/virtualmachineexception.h>
#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/determinism.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/enums.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <span>
#include <unordered_map>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace vm {

class Profiler;

class VirtualMachine : public ::ikizama::core::common::NativeContext
{
public:
    // Output of io::print/io::println (T27) goes to std::cout.
    VirtualMachine();
    // Output of io::print/io::println goes to the given stream, which must outlive the VM.
    explicit VirtualMachine(std::ostream& out);
    ~VirtualMachine() override;

    // Runs a script. file is the name used in runtime errors and stack traces. The VM runs only verified code (T19):
    // a program read by BytecodeReader, which runs BytecodeVerifier, or the output of the compiler, which is verified
    // here when it was not (T38: the verifier computes the room of each frame on the stack).
    ::ikizama::core::common::Variant interpret(
        const std::shared_ptr<::ikizama::core::common::Function>& function,
        const ::ikizama::core::common::UnicodeString& file = ::ikizama::core::common::UnicodeString(u"<input>"));
    // A program made of several source files (modules, T26): files[i] is the name of the file with id i in the
    // spans, used by the stack traces; files[0] is the main file.
    ::ikizama::core::common::Variant interpret(const std::shared_ptr<::ikizama::core::common::Function>& function,
                                               const std::vector<::ikizama::core::common::UnicodeString>& files);
    // T28: a program linked to its compiled libraries (link()): each library runs once, in order, and its top-level
    // variables stay alive (the names imported from it refer to them); then the program. The source files of the
    // libraries follow the ones of the program in the stack traces.
    ::ikizama::core::common::Variant interpret(const LinkedProgram& program);

    // Maximum number of nested calls; a deeper call stops the program with a "stack overflow" runtime error.
    static constexpr std::size_t DEFAULT_MAX_CALL_DEPTH = 10000;

    void setMaxCallDepth(std::size_t depth)
    {
        m_maxCallDepth = depth;
    }

    [[nodiscard]] std::size_t maxCallDepth() const
    {
        return m_maxCallDepth;
    }

    // Maximum number of loop iterations and calls (backward jumps and Call instructions) of a run; a program that
    // goes further stops with a "step limit exceeded" runtime error (E0504). 0, the default, means no limit. A guard
    // for programs that may never end (fuzz tests of corrupted files, untrusted scripts).
    void setStepLimit(std::uint64_t limit)
    {
        m_stepLimit = limit;
        m_countSteps = limit != 0 || m_determinism.has_value();
    }

    // T69: what the programs may access outside the VM (the disk, the environment, the network, other processes),
    // checked by the native functions; none by default.
    void setPermissions(::ikizama::core::common::Permissions permissions)
    {
        m_permissions = std::move(permissions);
    }

    [[nodiscard]] const ::ikizama::core::common::Permissions& permissions() const override
    {
        return m_permissions;
    }

    // T71: a deterministic run (determinism.h), or an ordinary one with nullopt, the default. Every interpret() starts from
    // these options again; the calls of the host after it go on from where the program is.
    void setDeterministic(const std::optional<::ikizama::core::common::DeterministicOptions>& options)
    {
        m_deterministicOptions = options;
        restartDeterminism();
    }
    void countSteps(std::size_t count) override;
    [[nodiscard]] ::ikizama::core::common::Determinism* determinism() override
    {
        return m_determinism ? &*m_determinism : nullptr;
    }

    // T44b: where io::eprint/io::eprintln write (std::cerr by default); the stream must outlive the VM.
    void setErrorOutput(std::ostream& err)
    {
        m_err = &err;
    }

    // T44b: what io::readLine/io::readAll read (std::cin by default); nullptr: no input (it ends at once). The stream
    // must outlive the VM.
    void setInput(std::istream* in)
    {
        m_in = in;
    }

    // T44b: the arguments of the program (os::args()), without the name of the program.
    void setArguments(std::vector<std::string> arguments)
    {
        m_arguments = std::move(arguments);
    }
    // T44f: the snapshots of test::snapshot (the test runner's; nullptr: none). Must outlive their use.
    void setSnapshots(::ikizama::core::common::Snapshots* snapshots)
    {
        m_snapshots = snapshots;
    }
    [[nodiscard]] ::ikizama::core::common::Snapshots* snapshots() override
    {
        return m_snapshots;
    }

    [[nodiscard]] const std::vector<std::string>& arguments() const override
    {
        return m_arguments;
    }

    // T93: records where the programs spend their time (T94: and their memory), from the next run or call of the host on (a
    // function that is running goes on without it), until stopProfile(). A profile in progress is dropped.
    void startProfile(const ProfileOptions& options = {});
    // What was recorded, empty when no profile was started. From the thread of the VM, also from a native function.
    Profile stopProfile();
    [[nodiscard]] bool profiling() const
    {
        return m_profiler != nullptr;
    }
    // T94: what was recorded so far, nullptr without a profile. On the thread of the VM.
    [[nodiscard]] const Profile* profile() const;
    // T94: while the program is stopped (by the debugger) its time does not pass.
    void pauseProfile();
    void unpauseProfile();
    // U37: for an application whose event loop runs inside a call of the program (`ui::run()`), which only waits: it says
    // when it waits and when it stops, so that its own work between the calls of the program is of `(application)`.
    void profileApplication(bool waited);
    // U37: the time on the clock of the profile; ProfileOptions::onProgress called now.
    [[nodiscard]] std::chrono::microseconds profileTime() const;
    void profileProgress();
    // U37: the function of a function value (nullptr: something else, or a native one), and where it is.
    [[nodiscard]] static const ::ikizama::core::common::Function* functionOf(
        const ::ikizama::core::common::Constant& value);
    [[nodiscard]] std::optional<FunctionPlace> placeOf(const ::ikizama::core::common::Constant& value) const;
    // T94: the objects in use by type, the ones that take the most memory first: after a whole collection.
    [[nodiscard]] std::vector<TypeMemory> memoryByType();

    // GC stress mode (tests): T47: a step of the incremental collector after every allocating instruction, with the
    // colors checked in Debug builds (finds missing write barriers and roots).
    void setGcStressMode(bool enabled)
    {
        m_heap.setStressMode(enabled ? Heap::Stress::Incremental : Heap::Stress::Off);
    }

    // T47: also a whole collection after every allocating instruction (Heap::Stress::Full).
    void setGcStressMode(Heap::Stress mode)
    {
        m_heap.setStressMode(mode);
    }

    // Number of objects allocated at run time and not freed yet.
    [[nodiscard]] std::size_t heapSize() const
    {
        return m_heap.size();
    }

    // Runs a full collection now (T47: the cycle in progress is finished first); returns the number of freed objects.
    std::size_t collectGarbage();

    // T47: what the garbage collector did (cycles, steps, the longest pause).
    [[nodiscard]] const Heap::Statistics& gcStatistics() const
    {
        return m_heap.statistics();
    }

    // T45: calls a function value (a closure, a native function, a bound method) of the program that ran last, from
    // the host or from a native function that the program called (re-entrant). Returns its value; a runtime error is
    // thrown (VirtualMachineException) after the VM is restored to the state before the call, so the program can be
    // called again. The step limit counts each call from the host on its own.
    ::ikizama::core::common::Constant call(const ::ikizama::core::common::Constant& callee,
                                           std::span<const ::ikizama::core::common::Constant> arguments);

    // T45: the slots of the top-level variables of the program that ran (the exports of the script, Function::exports());
    // std::out_of_range for a slot that does not exist.
    [[nodiscard]] const ::ikizama::core::common::Constant& global(ikisize_t slot) const;
    void setGlobal(ikisize_t slot, const ::ikizama::core::common::Constant& value);
    // T32b: a value given by the host for a parameter or a variable of this type: an int for an enum (or a union whose
    // only int is an enum, `Color?`) is tagged with its enum, as the values made by the program.
    [[nodiscard]] ::ikizama::core::common::Constant fromHost(const ::ikizama::core::common::Constant& value,
                                                             const ::ikizama::core::common::Type& type);

    // T45: an object held by the host stays alive (a root of the GC) until it is unpinned as many times.
    void pin(::ikizama::core::common::ikiobject* object);
    void unpin(::ikizama::core::common::ikiobject* object);

    // T79: the handles of the host to the values of this VM (TracedValue, WeakValue). The thread that starts a run or a
    // call from the host becomes the thread of the handles.
    [[nodiscard]] ::ikizama::core::common::HostReferences& hostReferences() override
    {
        return m_heap.references();
    }
    // T79: whether a collection is running (the finalizers of the host run inside it): the VM cannot be called, nor
    // allocate.
    [[nodiscard]] bool collecting() const
    {
        return m_heap.collecting();
    }

    // T45: approximate bytes of the objects allocated at run time; above the limit (0: none) the VM collects everything
    // and, still above it, raises a "memory limit exceeded" runtime error (E0506; T47: a `catch` can handle it).
    void setMemoryLimit(std::size_t bytes)
    {
        m_memoryLimit = bytes;
        m_heap.setByteLimit(bytes);
    }

    [[nodiscard]] std::size_t memoryInUse() const
    {
        return m_heap.bytes();
    }

    // T45: thread-safe: the running program stops at its next loop iteration or call with an "interrupted" runtime
    // error (E0507). Without a running program, the next one stops at once.
    void interrupt() noexcept
    {
        interrupt(std::chrono::milliseconds(0));
    }

    // T85: the same, because the program ran for longer than timeLimit (which the host measures): the error says so.
    void interrupt(std::chrono::milliseconds timeLimit) noexcept
    {
        m_exceededTime.store(timeLimit.count());
        m_interrupted.store(true);
    }

    // T85: thread-safe: an interruption that no code has met yet is forgotten (the run it was for has ended).
    void cancelInterrupt() noexcept
    {
        m_interrupted.store(false);
    }

    // T85: the message of the error of a run that took longer than timeLimit.
    [[nodiscard]] static std::string timeLimitMessage(std::chrono::milliseconds timeLimit);

    // Number of values left on the stack (debug/test aid: a balanced program leaves only its top-level locals).
    [[nodiscard]] std::size_t stackSize() const
    {
        return m_stack.size();
    }

    // T53: a debugger (nullptr: none). Set before a run or a call from the host (the loop of the interpreter that
    // calls the hooks is chosen when the code starts running), or by a hook. Must outlive its use.
    void setDebugHooks(DebugHooks* hooks)
    {
        m_debugHooks = hooks;
    }
    [[nodiscard]] DebugHooks* debugHooks() const
    {
        return m_debugHooks;
    }

    // T53: a frame of the running program, for a debugger (read in a hook, while the program waits).
    struct DebugFrame
    {
        const ::ikizama::core::common::Function* function = nullptr;
        // The instruction that runs (the innermost frame) or that called the frame above (the others).
        ikisize_t offset = 0;
        // The stack index of slot 0 of the frame, and the number of its slots (its locals and temporaries).
        ikisize_t base = 0;
        ikisize_t height = 0;
        // The closure that runs (its upvalues); nullptr for a script without imports.
        ::ikizama::core::common::Closure* closure = nullptr;
        // Added to the file ids of the spans of the function (the files of a library follow the program's).
        std::int32_t fileOffset = 0;
    };
    // The frames of the program, innermost first, down to the script or to a function called by the host; T86: at most
    // the first ones (a hook that runs at every statement does not need the whole stack).
    [[nodiscard]] std::vector<DebugFrame> debugFrames(
        std::size_t limit = std::numeric_limits<std::size_t>::max()) const;
    // A slot of a frame (slot < height).
    [[nodiscard]] const ::ikizama::core::common::Constant& debugSlot(const DebugFrame& frame, ikisize_t slot) const;
    void setDebugSlot(const DebugFrame& frame, ikisize_t slot, const ::ikizama::core::common::Constant& value);
    // The value of an upvalue of the closure of a frame.
    [[nodiscard]] ::ikizama::core::common::Constant debugUpvalue(const DebugFrame& frame, ikisize_t index) const;
    // The stack index of slot 0 of the script of the program (its top-level variables): the program that runs or ran.
    [[nodiscard]] ikisize_t programBase() const
    {
        return m_programBase;
    }
    // T53b: whether the program runs (a hook, a native function: the frames are there).
    [[nodiscard]] bool isRunning() const
    {
        return m_runDepth > 0;
    }
    // The number of call frames (the depth of the innermost frame).
    [[nodiscard]] std::size_t callDepth() const
    {
        return m_callFrames.size();
    }
    // The source files of the program, by file id (interpret()).
    [[nodiscard]] const std::vector<::ikizama::core::common::UnicodeString>& files() const
    {
        return m_files;
    }

    // T53: calls a function made for a frame (a debugger evaluating an expression there) with no arguments: its
    // closure captures, for each of its upvalues, a slot of the frame, an upvalue of the closure of the frame or a slot
    // of the stack (a top-level variable), as the Closure instruction of a function nested there would. Verified first;
    // a runtime error is thrown as by call().
    struct Capture
    {
        enum class Kind {
            Slot,
            Upvalue,
            Stack
        };
        Kind kind = Kind::Slot;
        ikisize_t index = 0;
    };
    ::ikizama::core::common::Constant debugCall(const DebugFrame& frame,
                                                const std::shared_ptr<::ikizama::core::common::Function>& function,
                                                std::span<const Capture> captures);

    // T53b: edit and continue. Each function gets the code of its replacement (verified, compiled with the same
    // signature and captures: the embedding API checks it): the closures, the classes and the host call the new code
    // from their next call, while the frames that run the function (and its generators already started) go on with the
    // old code, kept by the VM. With sameCode, the code of the replacement is the same and only its positions (lines,
    // spans, debug information) are taken: the frames run the new function. Called between runs or by a hook.
    struct Replacement
    {
        std::shared_ptr<::ikizama::core::common::Function> function;
        std::shared_ptr<::ikizama::core::common::Function> replacement;
        bool sameCode = false;
    };
    void replaceCode(std::span<const Replacement> replacements);
    // The function whose old code a frame runs after replaceCode() (DebugFrame::function), or nullptr.
    [[nodiscard]] const ::ikizama::core::common::Function* replacedBy(
        const ::ikizama::core::common::Function* function) const;

    // T53b: restarts a frame (debugFrames() index) from the start of its function, with the new code of its function
    // if it was replaced and with the current values of its parameters (an assignment to a parameter is kept); the frames
    // above it are removed (their upvalues closed, their generators ended, their `finally` blocks not run). Only from a
    // hook; the program goes on at the first instruction of the function. Why it cannot be done, or empty.
    [[nodiscard]] std::string canRestartFrame(std::size_t frame) const;
    std::string restartFrame(std::size_t frame);

private:
    struct CallFrame
    {
        // nullptr for a function called by the host (T45, call()): its Return goes back to the host.
        const ikibyte_t* returnIp;
        ::ikizama::core::common::Chunk* chunk;
        // T38: not owned: the closure in the callee slot of the frame (or the program) keeps it alive.
        const ::ikizama::core::common::Function* function;
        ikisize_t stackBase;
        ikisize_t prevStackBase;
        ::ikizama::core::common::Closure* prevClosure;
        // For a function called by the host from a native function: the Call instruction that was running (stack
        // traces); nullptr when the host called with nothing running.
        const ikibyte_t* hostCallIp;
        // T63: m_defaults of the caller; the size of the call instruction before returnIp (Call or CallWithDefaults).
        std::uint32_t prevDefaults = 0;
        std::uint8_t callSize = 0;
        // T34c: called by an instruction (a method of a contract, called by `==`, Format, ...) at hostCallIp, not by the
        // host: no `<host>` frame in the stack traces.
        bool fromInstruction = false;
        // T43: the frame of a generator function resumed by the instruction at returnIp (HasNext, Next or Close, which
        // runs again when the frame yields or returns: callSize 0); nullptr for a call.
        ::ikizama::core::common::GeneratorObject* generator = nullptr;
    };

    // T42: a handler of runtime errors registered by TryBegin.
    struct Handler
    {
        // The first instruction of the handler.
        const ikibyte_t* ip;
        // The number of call frames, the stack height (absolute) and the nested run when it was registered.
        std::size_t frames;
        std::size_t stackHeight;
        std::size_t runDepth;
    };

    // Runs until the Return of the script or, when stopDepth frames remain, of a function called by the host; T42: the
    // runtime errors that a handler catches go on at the handler.
    ::ikizama::core::common::Constant run(std::size_t stopDepth);
    // The dispatch loop of run(), until its Return or a runtime error. T53: Debug, the loop that calls the debug hooks
    // at the start of the statements. T93: Profile, the one that records a profile: an instance of its own, so that the
    // ordinary one does not even test whether there is one.
    enum class Loop {
        Ordinary,
        Debug,
        Profile
    };
    template <Loop Kind>
    ::ikizama::core::common::Constant dispatch(std::size_t stopDepth);
    // T53: the marks of the instructions where a statement starts (1), by offset, of a function (made once).
    const std::uint8_t* statementMarks(const ::ikizama::core::common::Function& function);
    // T53: the hook at a statement (the registers written back).
    void debugStatement();
    // The hook at the return of a function (the registers written back). T53b: true when the hook restarted a frame (the
    // program goes on at m_ip, the return is not done).
    bool debugReturn(const ::ikizama::core::common::Constant& value);
    // The Binary instruction, but for the fast path of the numbers (T38): the operands on top of the stack.
    void binaryOperation(::ikizama::core::common::OpBinaryOperatorType oper);
    // Its result for two values (copies: the operators of the classes may grow the stack; the caller keeps the operands
    // reachable by the collector). T39: the slow paths of the typed instructions with a constant operand.
    ::ikizama::core::common::Constant binaryResult(::ikizama::core::common::OpBinaryOperatorType oper,
                                                   ::ikizama::core::common::Constant a,
                                                   ::ikizama::core::common::Constant b);
    // T42: a runtime error that the innermost handler of this run catches: the frames and values above it are dropped
    // and the handler starts with the error on the stack. False when no handler of this run catches it.
    bool catchError(const VirtualMachineException& exception);
    // T42: an `error` value for a runtime error.
    ::ikizama::core::common::Constant makeError(const VirtualMachineException& exception);
    // T42: the Error instruction.
    void errorOperation(::ikizama::core::common::ErrorOperation operation);
    // T43: the Generator instruction. Next: the instruction is done (the next one follows); Jumped: m_ip was set (a frame
    // pushed or popped); Host: Start returned the generator to the host (on top of the stack).
    enum class GeneratorStep {
        Next,
        Jumped,
        Host
    };
    GeneratorStep generatorOperation(::ikizama::core::common::GeneratorOperation operation, ikisize_t operand);
    // T43: the generator in a value (a corrupted file may give another one).
    ::ikizama::core::common::GeneratorObject& generatorOf(const ::ikizama::core::common::Constant& value) const;
    // T43: makes the generator have a value or end: true when it has (hasValue) or has ended; false when the frame of a
    // generator function was pushed to get there (the instruction runs again when it yields or returns).
    bool advanceGenerator(::ikizama::core::common::GeneratorObject& generator);
    // T43: ends the generator: true when it has ended; false when its frame was pushed to run its `finally` blocks.
    bool closeGenerator(::ikizama::core::common::GeneratorObject& generator);
    // T43: pushes the frame of a suspended generator function and goes on at ip.
    void resumeGenerator(::ikizama::core::common::GeneratorObject& generator, const ikibyte_t* ip);
    // T43: the slots, the handlers and the open upvalues of the running frame (its base) go into the generator.
    void saveGeneratorFrame(::ikizama::core::common::GeneratorObject& generator);
    // T43: the generator has ended: what it kept is released, its parked upvalues closed with their values.
    void finishGenerator(::ikizama::core::common::GeneratorObject& generator);
    // T43: the frames from index `from` up are dropped by a runtime error: their generators have ended.
    void abandonFrames(std::size_t from);
    // T43: calls the function of `map` or `filter` with a value (the generator is running meanwhile).
    ::ikizama::core::common::Constant callForGenerator(::ikizama::core::common::GeneratorObject& generator,
                                                       const ::ikizama::core::common::Constant& value);
    // T82: the next value of a generator of the host (Kind::Native), its errors as the ones of a native function.
    void nextNativeValue(::ikizama::core::common::GeneratorObject& generator);
    // A loop iteration or a call: the step limit and interrupt() (T45), checked only when one of them is set.
    // Always inline (T53): with the two instances of the loop GCC stopped inlining it into them (a call at every
    // backward jump).
#if defined(__GNUC__) || defined(__clang__)
    [[gnu::always_inline]]
#elif defined(_MSC_VER)
    __forceinline
#endif
    void countStep()
    {
        if (m_countSteps || m_interrupted.load(std::memory_order_relaxed)) [[unlikely]] {
            countLimitedStep();
        }
    }
    void countLimitedStep();
    // T71: from the options, as at the start of a run.
    void restartDeterminism()
    {
        m_determinism.reset();

        if (m_deterministicOptions) {
            m_determinism.emplace(*m_deterministicOptions);
        }

        m_countSteps = m_stepLimit != 0 || m_determinism.has_value();
    }
    // T93: the stack that is running, outermost first, into Profiler::stack(). inside: the running instruction has not
    // ended (an operation of a container, the end of a native function); extra: a function above all, or NONE.
    // back: m_ip is already after the instruction that is running.
    void profileStack(bool inside, std::uint32_t extra, bool back = false);
    // T94: a sample of the memory is due (Heap::sampleDue()); objects: the ones among which it is shared.
    void profileMemory(bool inside, bool back, std::span<::ikizama::core::common::ikiobject* const> objects = {});
    void profileMemoryEnd();
    // The type of an object for the profile: `string`, `Point`, `list<int>` (by its first elements).
    [[nodiscard]] std::string memoryTypeOf(const ::ikizama::core::common::ikiobject* object) const;
    // A sample is due (the Profile loop), before the instruction at m_ip.
    void profileSample();
    // After an operation of a container, whose instruction is still at m_ip.
    void profileContainer();
    // A run ends: the time up to here belongs to what is running, when what comes next is not at work.
    void profileEnd();
    // A run of the host starts and ends; call() starts and ends.
    void profileStart();
    void profileStop();
    void profileCallStart(bool fromHost);
    void profileCallEnd(bool fromHost);
    // Every call (ProfileOptions::calls): the frames changed.
    void profileCalls();
    // Whether the native function that is running, the innermost one, waits (`ui::run()`).
    [[nodiscard]] bool profileWaiting() const;
    // A native function, or a step of the garbage collector (native nullptr), while it runs.
    class ProfileScope;
    struct NoProfile;
    // A collection when the heap asks for it, then the memory limit.
    void collectIfNeeded();
    // T47: the roots of the GC (Heap::step(), Heap::collect()).
    void markRoots();
    // A bound method at newBase - 1 becomes its method with the instance as first argument.
    void expandBoundMethod(ikisize_t newBase, ikisize_t& argCount);
    // T78c: an overridable method of a class of the host at newBase - 1 called on an instance of a class of the program
    // that overrides it becomes the override.
    void redirectToOverride(ikisize_t newBase, ikisize_t argCount);
    // T78c: the function of the table of the class of an instance of the program for a method with this name, or
    // nullptr.
    [[nodiscard]] static const ::ikizama::core::common::Constant* overrideOf(
        const ::ikizama::core::common::Instance& instance, const ::ikizama::core::common::RawString& name);
    // Checks and calls a native function with the arguments at newBase (left on the stack).
    ::ikizama::core::common::Constant callNative(const ::ikizama::core::common::NativeFunction* native,
                                                 ikisize_t newBase,
                                                 ikisize_t argCount);
    // T38: room on the stack for the frame of a function at base (its maximum height).
    void reserveFrame(const ::ikizama::core::common::Function& function, ikisize_t base);
    // Pushes the frame of a closure called with the arguments at newBase and jumps to its code.
    // T63: defaults, the parameters left to their default values (CallWithDefaults).
    void enterClosure(const ::ikizama::core::common::Constant& callee,
                      ikisize_t newBase,
                      ikisize_t argCount,
                      const ikibyte_t* returnIp,
                      const ikibyte_t* hostCallIp,
                      std::uint32_t defaults = 0);

    // The NativeContext of the native functions (T27).
    std::ostream& out() override;
    std::ostream& err() override;
    std::istream* in() override;
    ::ikizama::core::common::Constant makeString(::ikizama::core::common::RawString value) override;
    ::ikizama::core::common::Constant makeBytes(::ikizama::core::common::RawString value) override;
    ::ikizama::core::common::Constant makeError(const ::ikizama::core::common::RawString& code,
                                                const ::ikizama::core::common::RawString& message) override;
    ::ikizama::core::common::Constant makeList(std::vector<::ikizama::core::common::Constant> items) override;
    ::ikizama::core::common::Constant makeGenerator(
        std::function<std::optional<::ikizama::core::common::Constant>(::ikizama::core::common::NativeContext&)> next)
        override;
    ::ikizama::core::common::Constant makeMap(
        std::vector<std::pair<::ikizama::core::common::Constant, ::ikizama::core::common::Constant>> entries) override;
    ::ikizama::core::common::Constant makeEnumValue(const ::ikizama::core::common::EnumDescriptor& descriptor,
                                                    ikiint64_t value) override;
    ::ikizama::core::common::Constant makeObject(const ::ikizama::core::common::Constant& classObject,
                                                 std::vector<::ikizama::core::common::Constant> fields) override;
    ::ikizama::core::common::Constant makeEnum(const ::ikizama::core::common::NativeEnum& enumeration,
                                               ikiint64_t value) override;
    ::ikizama::core::common::Constant makeInstance(const ::ikizama::core::common::NativeClass& klass,
                                                   std::shared_ptr<void> data) override;
    ::ikizama::core::common::Variant printableValue(const ::ikizama::core::common::Constant& value) override;
    bool lessThan(const ::ikizama::core::common::Constant& a, const ::ikizama::core::common::Constant& b) override;
    ::ikizama::core::common::RawString inspect(const ::ikizama::core::common::Constant& value) override;
    [[nodiscard]] ::ikizama::core::common::RawString stackTrace() const override;
    ::ikizama::core::common::Constant callFunction(const ::ikizama::core::common::Constant& function,
                                                   std::span<const ::ikizama::core::common::Constant> arguments,
                                                   const ::ikizama::core::common::Type& result) override;
    void hold(std::span<const ::ikizama::core::common::Constant> values) override;
    ::ikizama::core::common::Constant callMethod(const ::ikizama::core::common::Constant& instance,
                                                 const ::ikizama::core::common::RawString& name,
                                                 std::span<const ::ikizama::core::common::Constant> arguments) override;
    ::ikizama::core::common::Constant constructBase(
        const ::ikizama::core::common::NativeFunction& constructor,
        const ::ikizama::core::common::Constant& instance,
        std::span<const ::ikizama::core::common::Constant> arguments) override;

    // T34c: the constraints of the classes at run time: the methods of their contracts (ClassContracts, the ones of a
    // class of the host by name) called through call(). The values compared stay on the stack (roots) meanwhile.
    // Whether the value is an instance or a tuple (which may hold some): its comparisons may call methods.
    [[nodiscard]] static bool hasContracts(const ::ikizama::core::common::Constant& value);
    // T34d: the operators of the classes for a type parameter (`'T + 'T`): the index of an arithmetic operator in
    // ClassContracts::operators, whether a value is an instance (of the program or of the host), the call of the method
    // of the operator (operand: nullptr for `negate`).
    [[nodiscard]] static std::optional<std::size_t> arithmeticOperatorIndex(
        ::ikizama::core::common::OpBinaryOperatorType op);
    [[nodiscard]] static bool isClassInstance(const ::ikizama::core::common::Constant& value);
    ::ikizama::core::common::Constant callOperator(const ::ikizama::core::common::Constant& instance,
                                                   const ::ikizama::core::common::Constant* operand,
                                                   std::size_t index);
    // `==`: `equals` for the instances of an `equatable` class (else the identity), element by element for tuples.
    // The error E0502 when the C++ stack is about to end (platform::stackNearlyExhausted()): called by whatever calls itself
    // as deep as the values or the program go.
    void checkNativeStack() const;
    // What crosses the C++ code that calls itself is thrown again out of the `catch`: `catch (...) { ...; keepFailure(); }`,
    // then throwFailure(). With MSVC the stack below a `catch` is free only at its end: a `throw;` in it at each level of a
    // recursion, on the way out of a stack that is nearly full, would need more stack than there is.
    void keepFailure();
    [[noreturn]] void throwFailure();
    bool equalValues(const ::ikizama::core::common::Constant& a, const ::ikizama::core::common::Constant& b);
    // `<`, `<=`, `>`, `>=`: `compare` for the instances, the first different element of the tuples.
    bool orderedValues(const ::ikizama::core::common::Constant& a,
                       const ::ikizama::core::common::Constant& b,
                       ::ikizama::core::common::OpBinaryOperatorType op);
    // The keys of the maps: their hash (`hash` of the instances) and equality (`equals`; the tags of the enums ignored).
    std::uint64_t keyHash(const ::ikizama::core::common::Constant& key);
    bool equalKeys(const ::ikizama::core::common::Constant& a, const ::ikizama::core::common::Constant& b);
    // The position of a key in a map (-1 when it is not there); adds a key or changes its value; removes a key.
    std::ptrdiff_t mapFind(const ::ikizama::core::common::MapObject& map, const ::ikizama::core::common::Constant& key);
    void mapSet(::ikizama::core::common::MapObject& map,
                const ::ikizama::core::common::Constant& key,
                const ::ikizama::core::common::Constant& value);
    bool mapRemove(::ikizama::core::common::MapObject& map, const ::ikizama::core::common::Constant& key);
    // The method of a contract of an instance: index in the table of its class, or hostMethod for a class of the host;
    // the arguments after the instance. An empty result when the instance has no such method.
    std::optional<::ikizama::core::common::Constant> callContract(
        const ::ikizama::core::common::Constant& instance,
        std::int32_t index,
        const char* hostMethod,
        std::span<const ::ikizama::core::common::Constant> arguments);
    // The Derive instruction.
    void deriveOperation(::ikizama::core::common::DeriveOperation operation, ikisize_t fields);
    // T35a: the operations of the lists and maps (Container instruction), and their checks.
    // T32: the TypeTest instruction.
    void typeTest(::ikizama::core::common::TypeTestOperation operation,
                  const ::ikizama::core::common::Constant& typeConstant);
    // T31: the Enum instruction.
    void enumOperation(::ikizama::core::common::EnumOperation operation,
                       const ::ikizama::core::common::Constant& descriptorConstant);
    // T64: the Variant instruction.
    void variantOperation(::ikizama::core::common::VariantOperation operation,
                          ikisize_t variant,
                          const ::ikizama::core::common::Constant& descriptorConstant);
    // T64: the descriptor of an enum (parsed once).
    const ::ikizama::core::common::EnumDescriptor& descriptorOf(const ::ikizama::core::common::Constant& constant);
    // T44a: the Format instruction.
    void format(const ::ikizama::core::common::Constant& specConstant);
    // T40: the errors of enterClosure(): a callee that is not a function (function nullptr), a wrong number of arguments
    // (argCount >= 0), too many nested calls (argCount -1).
    [[noreturn]] void throwCallError(const ::ikizama::core::common::Function* function, ikisize_t argCount) const;
    // T40: the Concat instruction.
    void concat(std::size_t count);
    void containerOperation(::ikizama::core::common::ContainerOperation operation);
    // T44e: the Sort, SortWith (argument: the function) and SortByKeys (argument: the list of the keys) operations.
    void sortList(::ikizama::core::common::ListObject& list,
                  ::ikizama::core::common::ContainerOperation operation,
                  const ::ikizama::core::common::Constant& argument);
    void checkKey(const ::ikizama::core::common::Constant& key) const;
    ::ikizama::core::common::ikiobject* containerOf(const ::ikizama::core::common::Constant& value) const;
    // The instance of GetField/SetField, checked (a corrupted file may use another value or index).
    ::ikizama::core::common::Instance* instanceWithField(const ::ikizama::core::common::Constant& value,
                                                         ikisize_t index) const;

    // A runtime error at the current instruction; native: the native function that failed there (the innermost frame
    // of the stack trace).
    VirtualMachineException error(const char* code,
                                  const ::ikizama::core::common::UnicodeString& message,
                                  const ::ikizama::core::common::NativeFunction* native = nullptr) const;
    VirtualMachineCorruptedBinaryException corruptedBinary(const ::ikizama::core::common::UnicodeString& message) const;

    // Returns an upvalue referring to the given absolute stack slot, reusing an existing open
    // upvalue for that slot so closures created in the same scope share the variable.
    ::ikizama::core::common::Upvalue* captureUpvalue(ikisize_t stackIndex);
    // T38: m_highestOpenSlot after a change of m_openUpvalues.
    void updateHighestOpenSlot();
    // Closes (moves the stack value into) every open upvalue at or above fromIndex.
    void closeUpvalues(ikisize_t fromIndex);
    // Whether a value has the given type. exact (T32b, `is` and `typeof`): by the tags of the enums and of the lists,
    // maps and functions; else by the kind of the value only (the arguments of a native function: a corrupted file
    // may pass others).
    [[nodiscard]] bool hasType(const ::ikizama::core::common::Constant& value,
                               const ::ikizama::core::common::Type& type,
                               bool exact) const;
    // The arguments of a native function (T27): hasType() also on the elements of the lists, maps and tuples, which a
    // native function reads as the declared type (a corrupted file may put values of another type in a container).
    [[nodiscard]] bool isArgumentOfType(const ::ikizama::core::common::Constant& value,
                                        const ::ikizama::core::common::Type& type) const;
    // T32b: the tag of an enum (1 + its index in m_enumTags), and of a type (1 + its index in m_typeTags).
    std::uint32_t enumTag(const ::ikizama::core::common::EnumDescriptor& descriptor);
    // T32b: TypeTest Tag (T62: also the elements of a tuple).
    void tagValue(::ikizama::core::common::Constant& value, const ::ikizama::core::common::Type& type);
    std::uint32_t typeTag(const ::ikizama::core::common::Type& type);
    // T35b: whether an instance has the type arguments of `type` (a class with type arguments, of the instance or of one
    // of its base classes), as its type tag and its class tell them (true when they tell nothing).
    [[nodiscard]] bool hasTypeArguments(const ::ikizama::core::common::Instance& instance,
                                        const ::ikizama::core::common::Type& type) const;
    // T78b: of an instance of a class of the host (its class tells its type parameters and its bases).
    [[nodiscard]] bool hasTypeArguments(const ::ikizama::core::common::HostInstance& instance,
                                        const ::ikizama::core::common::Type& type) const;
    // The class of an object (its unique name, its own type, its base classes by name and as types) seen as one of its
    // classes, matched with its type tag and with the type tested.
    [[nodiscard]] bool hasTypeArguments(std::uint32_t typeTag,
                                        const ::ikizama::core::common::RawString& id,
                                        const ::ikizama::core::common::Type& self,
                                        const std::vector<::ikizama::core::common::RawString>& ancestors,
                                        const std::vector<::ikizama::core::common::Type>& ancestorTypes,
                                        const ::ikizama::core::common::Type& type) const;
    // T35b: of a class: the type parameters of its own type (`Box<'T>`) and its base classes with their type
    // arguments (ClassDescriptor::ancestorTypes()), parsed once.
    struct ClassGenerics
    {
        ::ikizama::core::common::Type self;
        std::vector<::ikizama::core::common::Type> ancestors;
    };
    const ClassGenerics& classGenerics(const ::ikizama::core::common::ClassDescriptor& descriptor) const;
    // T32b: the text of a value as print writes it, a tagged int by the name of its enum value. T34c: an instance of a
    // `printable` class by its `toString`.
    [[nodiscard]] ::ikizama::core::common::Variant printable(const ::ikizama::core::common::Constant& value);
    // T44h: adds the text of a value as inspect() writes it.
    void inspect(::ikizama::core::common::RawString& text, const ::ikizama::core::common::Constant& value);
    // T34c: the `toString` of an instance, nullopt when its class is not `printable`.
    [[nodiscard]] std::optional<::ikizama::core::common::RawString> instanceText(
        const ::ikizama::core::common::Constant& value);
    // T44h: whether the object is not to be written: it is inside itself, or too deep.
    class Printing;
    class Held;
    class HeldByNative;
    [[nodiscard]] bool isPrinting(const ::ikizama::core::common::ikiobject* object) const;
    static constexpr std::size_t MAX_PRINTED_DEPTH = 500;
    static constexpr std::size_t MAX_PRINTED_BYTES = std::size_t{1} << 28;
    // The value of a condition (GotoIfFalse, GotoIfFalseNoPop).
    [[nodiscard]] bool isTrue(const ::ikizama::core::common::Constant& condition) const;
    // The stack slot of an open upvalue.
    [[nodiscard]] std::size_t openSlot(const ::ikizama::core::common::Upvalue* upvalue) const;

    std::ostream* m_out;
    // T44b.
    std::ostream* m_err;
    std::istream* m_in;
    std::vector<std::string> m_arguments;
    ::ikizama::core::common::Snapshots* m_snapshots = nullptr;
    // The script of the program that ran last (kept alive for call()), and the function that is running (T38: not
    // owned, like the functions of the frames).
    std::shared_ptr<::ikizama::core::common::Function> m_program;
    const ::ikizama::core::common::Function* m_function = nullptr;
    ::ikizama::core::common::UnicodeString m_file;
    std::vector<::ikizama::core::common::UnicodeString> m_files;
    const ikibyte_t* m_ip = nullptr;
    // T38: written back by the interpreter loop (which keeps the instruction pointer and the top of the stack in local
    // variables) before anything that reads them: a helper, a runtime error, a collection.
    ValueStack m_stack;
    ::ikizama::core::common::Chunk* m_chunk;
    ikisize_t m_stackBase = 0;
    // T63: the parameters of the running function left to their default values by its call (bit i: parameter i), read
    // by GotoIfArgument.
    std::uint32_t m_defaults = 0;
    std::vector<CallFrame> m_callFrames;
    ::ikizama::core::common::Closure* m_currentClosure = nullptr;
    std::vector<::ikizama::core::common::Upvalue*> m_openUpvalues;
    // T38: the highest stack slot of an open upvalue (-1: none), so that a return or the end of a block knows without
    // a search whether it has upvalues to close.
    ikisize_t m_highestOpenSlot = -1;
    // T42: the handlers of runtime errors, innermost last.
    std::vector<Handler> m_handlers;
    std::size_t m_maxCallDepth = DEFAULT_MAX_CALL_DEPTH;
    std::uint64_t m_stepLimit = 0;
    ::ikizama::core::common::Permissions m_permissions;
    std::uint64_t m_steps = 0;
    // T71.
    std::optional<::ikizama::core::common::DeterministicOptions> m_deterministicOptions;
    std::optional<::ikizama::core::common::Determinism> m_determinism;
    // Whether countStep() has something to count: the step limit or the time of a deterministic run.
    bool m_countSteps = false;
    // Nested runs: interpret() and call() from the host or from native functions (T45).
    std::size_t m_runDepth = 0;
    // T34c: a native function is running (not an instruction), and the next call() is made by an instruction.
    bool m_inNative = false;
    bool m_instructionCall = false;
    // T78c: the instance of a class of the program whose `super.init(...)` runs the constructor of its class of the
    // host: the makeInstance() of that class gives it its data (made, once).
    struct BaseConstruction
    {
        ::ikizama::core::common::Constant instance;
        const ::ikizama::core::common::NativeClass* klass = nullptr;
        bool made = false;
    };
    BaseConstruction* m_baseConstruction = nullptr;
    std::unordered_map<::ikizama::core::common::ikiobject*, std::size_t> m_pins;
    // T44h: the objects being written, outermost first.
    std::vector<::ikizama::core::common::ikiobject*> m_printing;
    std::size_t m_memoryLimit = 0;
    std::atomic<bool> m_interrupted{false};
    // T85: with m_interrupted: the time limit that the run exceeded, in milliseconds; 0: another reason of the host.
    std::atomic<std::int64_t> m_exceededTime{0};
    // T28: the closures of the scripts of the program and of its libraries (roots), the first slot of the program
    // (after the variables of the libraries) and the first file id of the chunks of each library.
    std::vector<::ikizama::core::common::Closure*> m_unitClosures;
    ikisize_t m_globalBase = 0;
    std::unordered_map<const ::ikizama::core::common::Chunk*, std::int32_t> m_fileOffsets;
    std::vector<Profile::File> m_profileFiles;
    // T53: the debugger, the marks of the statements of the functions, the running hook (not called again meanwhile), the
    // base of the script of the program.
    DebugHooks* m_debugHooks = nullptr;
    std::unordered_map<const ::ikizama::core::common::Function*, std::vector<std::uint8_t>> m_statementMarks;
    bool m_inDebugHook = false;
    std::exception_ptr m_failure;
    ikisize_t m_programBase = 0;
    // T53b: the old code of the functions given new code, by the function that runs it (kept for the life of the VM: the
    // frames, the generators and the descriptors of the classes refer to it), with the function that replaced it; the
    // first call frame of the innermost run (its frames can be restarted); a frame was restarted by the hook that runs.
    struct Retired
    {
        std::shared_ptr<::ikizama::core::common::Function> code;
        const ::ikizama::core::common::Function* function = nullptr;
    };
    std::unordered_map<const ::ikizama::core::common::Function*, Retired> m_retired;
    std::size_t m_runStopDepth = 0;
    bool m_frameRestarted = false;
    // T53b: changed by replaceCode() and restartFrame(): the loop of the debugger takes the marks of the statements again.
    std::uint64_t m_codeGeneration = 0;
    // Declared last: destroyed first, while nothing else refers to its objects any more.
    Heap m_heap;
    // T32: the parsed types of the TypeTest instructions, by their constant.
    std::unordered_map<const ::ikizama::core::common::ikiobject*, ::ikizama::core::common::Type> m_testedTypes;
    // T31: the parsed enum descriptors, by their constant.
    std::unordered_map<const ::ikizama::core::common::ikiobject*, ::ikizama::core::common::EnumDescriptor>
        m_enumDescriptors;
    // T32b: the enums and the types of the tags, and their indices by unique name / structural text.
    std::vector<::ikizama::core::common::EnumDescriptor> m_enumTags;
    std::unordered_map<::ikizama::core::common::RawString, std::uint32_t> m_enumTagIndex;
    std::vector<::ikizama::core::common::Type> m_typeTags;
    std::unordered_map<::ikizama::core::common::RawString, std::uint32_t> m_typeTagIndex;
    // T64: the values of the variants without data, made once (roots of the collections), by enum tag and variant.
    std::map<std::pair<std::uint32_t, ikisize_t>, ::ikizama::core::common::ikiobject*> m_unitVariants;
    // T35b: the copies of the values of the variants without data with a type tag (`Option<int>::None`), by value and
    // tag (roots of the collections).
    std::map<std::pair<const ::ikizama::core::common::ikiobject*, std::uint32_t>, ::ikizama::core::common::ikiobject*>
        m_taggedUnitVariants;
    mutable std::unordered_map<const ::ikizama::core::common::ClassDescriptor*, ClassGenerics> m_classGenerics;
    // T93: the profiler. Last: the members that the ordinary loop reads stay near each other.
    // Set by the thread of the recorder once every interval, read by the Profile loop.
    std::atomic<bool> m_sampleDue{false};
    // The table of the handlers that the Profile loop reads at every instruction (GCC and Clang), and the ordinary one.
    std::atomic<const void* const*> m_profileTable{nullptr};
    const void* const* m_ordinaryTable = nullptr;
    // The recorder, nullptr without a profile.
    std::unique_ptr<Profiler> m_profiler;
    // ProfileOptions::calls, and the frames that the recorder knows.
    bool m_profileCalls = false;
    std::size_t m_profiledFrames = 0;
    const ::ikizama::core::common::Function* m_profiledFunction = nullptr;
    // Changed by startProfile() and stopProfile(): a ProfileScope that began before does not end in another profile.
    std::uint64_t m_profileNumber = 0;
    // A native function called by the host, with no code of the program below it.
    bool m_onlyNative = false;
    // T91: values that a function of the machine still needs after it has run code of the program (Held). Last too, as the profiler.
    std::vector<::ikizama::core::common::Constant> m_held;
};

} // namespace vm
} // namespace core
} // namespace ikizama
