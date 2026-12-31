#pragma once

// The debugger of the embedding API (T53): breakpoints (also conditional, with a count of hits, and logpoints), pause,
// steps into, over and out of the functions, the frames of the program with their variables, and the evaluation of
// expressions in a frame. The debug adapter ikizama-dap is built on it; an application debugs its scripts with it.
//
//     ikizama::embed::Vm vm;
//     auto program = vm.compileFile("game.iki");
//     ikizama::embed::Debugger debugger(vm);
//     debugger.setProgram(program.value());
//     debugger.setBreakpoints("game.iki", {{12}});
//     debugger.onStop = [&](const Debugger::Stop& stop) {
//         for (const auto& frame : debugger.frames()) { ... }       // the program waits meanwhile
//         return Debugger::Resume::StepOver;
//     };
//     vm.run(program.value());
//
// The program stops on the thread that runs it: onStop is called there and the program goes on when it returns. While
// it is stopped (in onStop) frames(), scopes(), variables() and evaluate() describe it; their ids are valid until onStop
// returns. setBreakpoints(), setErrorFilter() and pause() can be called from any thread. Guide: docs/embedding.md.
//
// A debugger costs nothing when there is none: the VM runs another loop of its interpreter while a debugger is attached
// (VirtualMachine::setDebugHooks()). The evaluation compiles the expression in the program at the place of the frame,
// so it needs the sources (a program compiled by the Vm, not loaded from a .ikb file).

#include <ikizama/embed.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace embed {

class Debugger
{
public:
    // Attached to the VM until it is destroyed; the VM must outlive it.
    explicit Debugger(Vm& vm);
    ~Debugger();
    Debugger(const Debugger&) = delete;
    Debugger& operator=(const Debugger&) = delete;

    // The program that the VM runs or will run (for the breakpoints and the evaluation); Vm::run() sets it too.
    void setProgram(const Program& program);

    // A place in the sources: the name of the file (as in the program: the main file, then the modules), lines and
    // columns 1-based (columns in characters), the end excluded. Line 0: unknown (a function without debug information).
    struct Location
    {
        std::string file;
        // The path of the file, when the program was compiled from files (empty otherwise).
        std::filesystem::path path;
        int line = 0;
        int column = 0;
        int endLine = 0;
        int endColumn = 0;
    };

    struct Variable
    {
        std::string name;
        // As the debug console shows it (a string with its quotes).
        std::string value;
        std::string type;
        // For variables(): its elements or fields; 0 when it has none.
        int reference = 0;
        // The number of its children (a list, a map), when known.
        int count = 0;
    };

    // Why the program stopped.
    enum class StopReason {
        // pause() before the program started: at its first statement.
        Entry,
        Breakpoint,
        Step,
        Pause,
        // A runtime error (setErrorFilter()), before it unwinds.
        Error,
        // T53b: at the first statement of a frame started again (restartFrame()).
        Restart
    };
    struct Stop
    {
        StopReason reason = StopReason::Step;
        // The ids of the breakpoints hit (Breakpoint); the error, with its stack trace (Error).
        std::vector<int> breakpoints;
        std::optional<embed::Error> error;
        // Error: whether a `try` of the program will catch it.
        bool caught = false;
        // Step: the function of the innermost frame returns this value. A step (in or over) that would leave a function
        // with a return type stops first at its end, before its frame is removed; the value is the first variable of its
        // `Locals`, `(return value)`.
        std::optional<Variable> returnValue;
    };
    // How the program goes on.
    enum class Resume {
        Continue,
        // To the next statement, also in a function that is called.
        StepIn,
        // To the next statement of this function or of a caller (the calls run without stopping).
        StepOver,
        // To the next statement of a caller.
        StepOut
    };
    // Stopped at the end of a function (Stop::returnValue), every step goes on to the next statement of the caller, or
    // into a function that it calls (StepIn).
    // Called on the thread of the VM when the program stops; it goes on when the function returns. Without it the
    // program does not stop.
    std::function<Resume(const Stop&)> onStop;
    // The message of a logpoint that was hit (the program does not stop).
    std::function<void(std::string_view message)> onLog;

    struct SourceBreakpoint
    {
        int line = 0;
        // Stop only when this expression (a bool) is true.
        std::string condition;
        // Stop at the nth hit: `5`, `>= 5`, `> 5`, `== 5`, `% 5` (every 5th).
        std::string hitCondition;
        // A logpoint: instead of stopping, the message (an interpolated string: `x is {x}`) goes to onLog.
        std::string logMessage;
    };
    struct Breakpoint
    {
        int id = 0;
        // On a statement of the program (the first one at the line or after it), at line.
        bool verified = false;
        int line = 0;
        // Why it is not verified, or the error of its condition or hit condition.
        std::string message;
    };
    // Replaces the breakpoints of a file (its name in the program, or a path of the same file). Thread-safe.
    std::vector<Breakpoint> setBreakpoints(const std::string& file, const std::vector<SourceBreakpoint>& breakpoints);

    // T86: whether an expression can be evaluated at a breakpoint of setBreakpoints(), without running anything: why not
    // (it does not compile there, no sources), empty when it can. condition: it must be a condition of the breakpoint.
    [[nodiscard]] std::optional<Error> checkExpression(int breakpoint,
                                                       const std::string& expression,
                                                       bool condition = false) const;
    // T86: whether a file is one of the program or of the compiled libraries that it imports, as setBreakpoints() looks
    // for it; and the names of the functions of the program whose calls can be traced (as Frame::name).
    [[nodiscard]] bool hasFile(const std::string& file) const;
    [[nodiscard]] std::vector<std::string> functions() const;

    // T86: a call of a function of the program.
    struct Call
    {
        // As Frame::name.
        std::string name;
        // Where it was called (line 0 when it is not known).
        Location location;
        // onCall: its parameters, `this` too, with the default values.
        std::vector<Variable> arguments;
        // onReturn: the value, when the function has one; failed: a runtime error went through it.
        std::optional<Variable> returnValue;
        bool failed = false;
    };
    // The calls of these functions, or of every function when there is none, are given to onCall, before the first
    // statement of the function, and to onReturn. The program does not stop; the references of the variables are not
    // valid. Not the functions of the libraries in C++, nor the generators.
    void traceCalls(std::vector<std::string> functions);
    std::function<void(const Call&)> onCall;
    std::function<void(const Call&)> onReturn;

    // Which runtime errors stop the program (default: the ones that no `try` catches). Thread-safe.
    enum class ErrorFilter {
        None,
        Uncaught,
        All
    };
    void setErrorFilter(ErrorFilter filter);

    // The program stops at its next statement (before a run: at its first one, StopReason::Entry). Thread-safe.
    void pause();

    // While the program is stopped.

    struct Frame
    {
        // 0 for the innermost frame.
        int id = 0;
        // The function (`area`, `Point::length`, `<lambda>`, `<script>`).
        std::string name;
        Location location;
        // T53b: it runs the code that its function had before Vm::reload() gave it new code (its location is in that
        // code, its variables are the old ones, nothing can be evaluated there): restartFrame() runs the new code.
        bool oldCode = false;
        // T53b: restartFrame() can start it again.
        bool canRestart = false;
    };
    [[nodiscard]] std::vector<Frame> frames() const;

    // A group of variables of a frame: `Locals`, `Captured` (the variables of the enclosing functions it uses) and
    // `Globals` (the top-level variables of the program).
    struct Scope
    {
        std::string name;
        int reference = 0;
    };
    [[nodiscard]] std::vector<Scope> scopes(int frame) const;

    // The variables of a scope, or the elements, entries or fields of a value.
    [[nodiscard]] std::vector<Variable> variables(int reference) const;

    // Evaluates an expression (or an assignment: `x = 3`) in a frame, with the names visible there. Errors: of the
    // compilation (Compile), of the run (Runtime), or Usage (no sources, a frame where nothing can be evaluated).
    Result<Variable> evaluate(const std::string& expression, int frame = 0);

    // Assigns a variable of a scope of a frame (`value` an expression, evaluated there).
    Result<Variable> setVariable(int reference, const std::string& name, const std::string& value);

    // T53b: starts a frame again from the start of its function (with its new code after Vm::reload()), with the
    // current values of its parameters; the frames above it are removed (their `finally` blocks do not run). When onStop
    // returns, whatever it returns, the program runs to the first statement of the function and stops there
    // (StopReason::Restart). Not the script, a generator, nor a frame below a native function that called the program
    // (Frame::canRestart). Empty on success.
    std::optional<Error> restartFrame(int frame);

    struct Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

} // namespace embed
} // namespace ikizama
