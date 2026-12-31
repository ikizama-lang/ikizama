#pragma once

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/compiler/compileroptions.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

namespace ikizama {
namespace embed {
class Vm;
} // namespace embed
namespace dap {

// T53: the debug adapter of Ikizama (docs/tools.md), without its input and output: handle() receives the messages of
// the client (Debug Adapter Protocol requests) and the responses and the events go to the Send function. Built on the
// debugger of the embedding API (ikizama/debugger.h).
//
// T77c: `launch` takes a `program`, or a `target`: an executable of a project (docs/projects.md), the one of the folder
// or file `project` or of the current folder; the libraries that it uses are built first.
//
// `launch` compiles the program, `configurationDone` runs it on a thread of the session. When it stops, that thread
// answers the requests about the stopped program (stackTrace, scopes, variables, evaluate, setVariable,
// exceptionInfo) and the ones that resume it (continue, next, stepIn, stepOut); the other requests are answered by
// handle(). Send is called from both threads, never at the same time.
class Session
{
public:
    using Send = std::function<void(const ::ikizama::core::common::json::Value&)>;

    struct Options
    {
        // Where the compiled libraries (.ikl) are found.
        std::vector<std::filesystem::path> libraryPaths;
        // The warnings (`-W`/`-A` of the command line).
        ::ikizama::core::compiler::CompilerOptions compilerOptions;
        // For the tests: called by `terminate` and `disconnect` when a running program (not paused) has been told to
        // stop, before waiting for it (the tests wait there until the program has reacted, to check that it never takes the stop
        // for an error).
        std::function<void()> afterInterrupt;
        // T80: the native modules that the program can import (the ones of the application that runs it, when the
        // session is the debug adapter of a runner of the host, `ikizama-gui --dap`); nullptr: the standard library.
        // Must outlive the session.
        const ::ikizama::core::common::NativeRegistry* natives = nullptr;
        // T80: how the program runs. `configurationDone` calls it with the function that runs the program (and reports
        // its end to the client); the host calls that function once, on the thread it chooses (its main thread, for
        // example), and may do its own work before and after it. The session waits for it to return when it stops the
        // program (`terminate`, `disconnect`, the destructor). The messages must then go on being handled (handle())
        // by another thread while the program runs: a stopped program waits for them. Empty: a thread of the session
        // runs it.
        std::function<void(std::function<void()> program)> run;
        // U11: called by `launch` with the VM made for the program, before the program is compiled: the host attaches
        // to it the natives that need their VM (the module ui of `ikizama-gui --dap`). On the thread of handle().
        std::function<void(::ikizama::embed::Vm&)> prepare;
        // U11: called on the thread of the program after its top level has run without an error, before its end is
        // reported: a runner of the host handles there the events of the program (the handlers of the windows of an
        // application, which are debugged like the top level), until the application quits or stop is called.
        std::function<void()> afterTopLevel;
        // U11: called by `terminate`, `disconnect` and the destructor when the program has to stop, after it has been
        // interrupted and before the session waits for it: the host ends the work it does around the program (the event
        // loop of afterTopLevel). On the thread of handle().
        std::function<void()> stop;
        // T69: what the program may access (the disk, the environment, ...): nothing by default. The `permissions` of
        // the launch request (the options of the command line, `["--allow-read=data", "--allow-env"]`) are added.
        ::ikizama::core::common::Permissions permissions;
        // U20: how a host that has libraries of its own (the controls of `ikizama-gui`) finds them, given all the
        // directories (also the ones of the launch request). Empty: only the files of the directories.
        std::function<std::unique_ptr<::ikizama::core::common::LibraryLoader>(std::vector<std::filesystem::path>)>
            libraries;
        // T77c: of the declarations of `natives` (driver::nativesFingerprint()), for the builds of the projects.
        std::string nativesFingerprint;
    };

    explicit Session(Send send);
    Session(Send send, Options options);
    // Stops the program if it still runs.
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // One message of the client. Never throws: an error becomes the error response of the request.
    void handle(const ::ikizama::core::common::json::Value& message);

    // After `disconnect`: the adapter ends.
    [[nodiscard]] bool finished() const;

    // Waits until the program is stopped (and its requests are answered), has ended or has not started (the tests
    // call it after every message, so the order of the messages is always the same).
    void waitQuiet() const;

    class Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

} // namespace dap
} // namespace ikizama
