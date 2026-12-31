#pragma once

// T53: the debugger of the embedding API (ikizama/debugger.h), for its files.

#include <ikizama/debugger.h>

#include "internal.h"

#include <ikizama/core/common/variant.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/vm/debughooks.h>
#include <ikizama/core/vm/linker.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <system_error>
#include <unordered_map>

namespace ikizama::embed {

using namespace ::ikizama::core;
using namespace ::ikizama::core::common;

using DebugFrame = vm::VirtualMachine::DebugFrame;

// The offset of a breakpoint at the end of a function (its closing brace): it stops when the function returns.
constexpr ikisize_t END_OF_FUNCTION = -1;

// The variable of the value that a function returns, when a step stops at its end.
constexpr const char* RETURN_VALUE_NAME = "(return value)";

// -----------------------------------------------------------------------------------------------------------------
// Debugger::Impl
// -----------------------------------------------------------------------------------------------------------------

struct Debugger::Impl : vm::DebugHooks
{
    Impl(Debugger& owner, Vm& vm) : owner(owner), vm(vm), machine(*vm.m_state->machine)
    {
    }

    // The breakpoints of a file, as set; resolved against the program (under the mutex).
    struct BreakpointState
    {
        int id = 0;
        SourceBreakpoint spec;
        Breakpoint result;
        // The statements where it is: function and offset (END_OF_FUNCTION: at its end, when it returns).
        std::vector<std::pair<const Function*, ikisize_t>> locations;
        std::optional<std::pair<std::string, std::int64_t>> hitCondition;
        std::int64_t hits = 0;
    };
    struct FileBreakpoints
    {
        std::string file;
        std::vector<BreakpointState> breakpoints;
    };

    // A reference of variables(): a scope of a frame, or a value with children.
    struct Reference
    {
        enum class Kind {
            Locals,
            Captured,
            Globals,
            Value
        };
        Kind kind = Kind::Value;
        int frame = 0;
        Constant value = createConstant();
        Type type;
    };

    // Hooks.
    void onStatement(vm::VirtualMachine& vm) override;
    void onError(vm::VirtualMachine& vm, const vm::VirtualMachineException& error, bool caught) override;
    void onReturn(vm::VirtualMachine& vm, const Constant& value) override;

    // The program known to the debugger: the one of setProgram(), or the one that the VM runs.
    const Program* currentProgram() const;

    // The compiled libraries that the program imports (linked as Vm::run() links them: the same functions, the loader
    // keeps them), with the paths of their sources (empty when unknown: a library without its source root).
    struct LibrarySources
    {
        std::shared_ptr<Function> script;
        // Its first file id in the VM (DebugFrame::fileOffset): the files of the program, then of each library.
        std::int32_t fileOffset = 0;
        std::vector<std::filesystem::path> paths;
    };
    std::shared_ptr<const std::vector<LibrarySources>> libraries() const;
    // The text of a source file of a library (cached), for the columns of its places; nullptr if it cannot be read.
    const SourceFile* librarySource(const std::filesystem::path& path) const;
    mutable std::mutex librariesMutex;
    mutable const Function* librariesOf = nullptr;
    mutable std::shared_ptr<const std::vector<LibrarySources>> linkedLibraries;
    mutable std::map<std::filesystem::path, std::optional<SourceFile>> librarySources;
    // The breakpoints resolved again (on the thread of the VM) when they or the program changed.
    void refreshLocations();
    // Resolves a breakpoint of a file of the program (under the mutex).
    void resolve(const std::string& file, BreakpointState& breakpoint) const;
    // The program stops: onStop, then the way it goes on.
    void stop(Stop stop);
    // The ids of the breakpoints at a place of the innermost frame that stop the program there.
    std::vector<int> hitBreakpoints(const Function* function, ikisize_t offset);
    // Whether a breakpoint whose location is reached stops (its condition, its hits; a logpoint logs).
    bool hit(BreakpointState& breakpoint, int frame);

    // The text of a statement where a frame is, for the file of its location. atEnd: the end of its function instead
    // (its last instruction: the closing brace of its body).
    Location locationOf(const DebugFrame& frame, bool innermost, bool atEnd = false) const;
    std::string fileName(std::int32_t fileId) const;

    // A value as a variable (with a reference for its children).
    Variable describe(const std::string& name, const Constant& value, const Type& type) const;
    // The text of a value: `[1, 2, 3]`, `{"a": 1}`, `Point {x: 1, y: 2}` (a container inside another: `[…]`); at most
    // about MAX_VALUE_TEXT bytes.
    void preview(std::string& text, const Constant& value, bool nested) const;
    std::vector<Variable> children(const Reference& reference) const;
    int addReference(Reference reference) const;

    // An expression compiled at a statement of a function: a function made there, in the program compiled again.
    struct CompiledExpression
    {
        std::shared_ptr<Function> script;
        // Every function of it, with the one that encloses it.
        std::vector<std::pair<std::shared_ptr<Function>, const Function*>> functions;
        std::shared_ptr<Function> lambda;
        const Function* enclosing = nullptr;
    };
    Result<std::shared_ptr<const CompiledExpression>> compileExpression(
        const std::string& expression, const Function& function, const Function::DebugInfo::Statement* statement) const;

    // Compiles and runs an expression in a frame: its value and type.
    Result<std::pair<Constant, Type>> evaluateValue(const std::string& expression, int frame);

    Debugger& owner;
    Vm& vm;
    vm::VirtualMachine& machine;
    std::optional<Program> program;

    mutable std::mutex mutex;
    std::vector<FileBreakpoints> files;
    int nextId = 1;
    std::atomic<bool> breakpointsChanged{false};
    std::atomic<bool> pauseRequested{false};
    std::atomic<ErrorFilter> errorFilter{ErrorFilter::Uncaught};

    // On the thread of the VM: the breakpoints by place, and the script they were resolved for.
    std::map<std::pair<const Function*, ikisize_t>, std::vector<std::pair<std::size_t, std::size_t>>> locations;
    const Function* resolvedFor = nullptr;
    // T53b: the reloads of the VM (Vm::State::reloads) when the breakpoints were resolved, and when setProgram() was
    // called; a frame restarted while stopped (the depth of its frame: the program goes to its first statement), and a
    // step to it.
    std::uint64_t resolvedReloads = 0;
    std::uint64_t programReloads = 0;
    std::optional<std::size_t> restartDepth;
    bool restarting = false;

    // Stepping: what to wait for, and the depth of the frames where it started.
    enum class Step {
        None,
        In,
        Over,
        Out
    };
    Step step = Step::None;
    std::size_t stepDepth = 0;
    // A statement ran since the debugger was attached (pause() before: Entry).
    bool started = false;

    // While stopped.
    bool stopped = false;
    // Stopped at the end of the function of the innermost frame, which returns this value (on top of its frame; none
    // for a function without a value, an initializer).
    bool atEnd = false;
    std::optional<Constant> returnValue;
    // Mutable: made again after Vm::reload() (syncFrames()).
    mutable std::vector<DebugFrame> frames;
    mutable std::uint64_t framesReloads = 0;
    // T53b: while stopped, a reload changed the functions of the frames (the old code is another function): the frames
    // are read again, the references of variables() are gone.
    void syncFrames() const
    {
        if (stopped && framesReloads != vm.m_state->reloads) {
            framesReloads = vm.m_state->reloads;
            frames = machine.debugFrames();
            references.clear();
        }
    }
    mutable std::vector<Reference> references;
    // The values of the evaluations (pinned: roots of the GC until the program goes on).
    std::vector<ikiobject*> pinned;
    // T86: the expressions compiled, by place (a condition is evaluated at each hit); forgotten when the program changes.
    std::map<std::tuple<const Function*, ikisize_t, std::string>, std::shared_ptr<const CompiledExpression>>
        expressions;

    // T86: the traced calls (traceCalls()): the ones being run, by the depth of their frame. A call is seen at its first
    // statement; one that an error dropped, at the next statement of a caller.
    struct ActiveCall
    {
        std::size_t depth = 0;
        const Function* function = nullptr;
        bool traced = false;
    };
    bool tracing = false;
    std::vector<std::string> tracedFunctions;
    std::vector<ActiveCall> calls;
    void enterCall();
    void leaveCall(const Constant* value);
    // The calls whose frame is gone.
    void dropCalls(std::size_t depth);
    [[nodiscard]] bool isTraced(const Function& function) const;
};

std::string toUtf8(const UnicodeString& text);

Error usageError(std::string message);

bool sameFile(const std::string& a, const std::string& b);

void collectFunctions(const std::shared_ptr<Function>& function,
                      const Function* parent,
                      std::vector<std::pair<std::shared_ptr<Function>, const Function*>>& functions);

const Function::DebugInfo::Statement* statementAt(const Function& function, ikisize_t offset);

std::string frameName(const Function& function);

std::string simpleName(const Function& function);

bool isHidden(const Function& function);

} // namespace ikizama::embed
