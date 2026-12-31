#pragma once

// U11: `ikizama-gui --dap`, the debug adapter of the applications (T80): the session of the debugger of the language
// (dap::Session) runs the program of its `launch` request inside an application of the GUI, with the module ui. The
// messages of the client are handled by a thread of the caller (the reader of stdin); the application lives on the main
// thread, made when the client starts the program (`configurationDone`) and driven by iterate(); the program runs on its
// VM thread with the VM of the session (the debugger's): its top level, then its handlers and timers, which stop at the
// breakpoints like the top level. The session ends the program by quitting the application.
//
//     DebugRunner runner(send, options);                        // send: a message to the client
//     reader thread:  runner.handle(message) ... runner.clientGone() at the end of the input
//     main thread:    while (runner.iterate()) { wait for events }   (onWake wakes it)
#include "module/uimodule.h"
#include "window/application.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/permissions.h>
#include <ikizama/dap/session.h>

#include <SDL3/SDL_events.h>

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace ikizama::gui {

class DebugRunner
{
public:
    struct Options
    {
        // The options of the application made for the program (headless, the fonts, the log); the natives of its VM are
        // the runner's (the standard library and ui).
        ApplicationOptions application;
        // Where the compiled libraries are found (`--lib-path`), and what the program may access (`--allow-*`, added to
        // the `permissions` of the launch request).
        std::vector<std::filesystem::path> libraryPaths;
        core::common::Permissions permissions;
        // T77c: driver::nativesFingerprint() of the declarations of ui that the other tools read, when there are.
        std::string nativesFingerprint;
        // Any thread: the main thread has something to do (iterate()); the runner of SDL pushes an event.
        std::function<void()> onWake;
    };

    DebugRunner(dap::Session::Send send, Options options);
    // Stops the program if it still runs (the application quits), on the main thread.
    ~DebugRunner();

    DebugRunner(const DebugRunner&) = delete;
    DebugRunner& operator=(const DebugRunner&) = delete;

    // The thread of the client (never the main thread): one message, as dap::Session::handle().
    void handle(const core::common::json::Value& message);
    // The client went away (the end of its input): the program stops, nothing more is sent.
    void clientGone();
    // After `disconnect`, or once the client went away.
    [[nodiscard]] bool finished() const;
    // As dap::Session::waitQuiet() (the tests).
    void waitQuiet() const;

    // The main thread: makes the application when the program starts, iterates it, and shuts it down when it is done.
    // False when the session has finished and no application is left.
    bool iterate();
    void handleEvent(const SDL_Event& event);
    // The application of the program, while it lives (main thread).
    [[nodiscard]] Application* application() const
    {
        return m_application.get();
    }

private:
    void wake() const;

    Options m_options;
    dap::Session::Send m_send;
    core::common::NativeRegistry m_registry;
    UiModule m_module;
    // The VM of the session (dap::Session::Options::prepare), the program to run (Options::run).
    std::atomic<embed::Vm*> m_vm{nullptr};
    mutable std::mutex m_mutex;
    std::function<void()> m_program;
    bool m_quit = false;
    std::atomic<bool> m_clientGone{false};
    std::unique_ptr<Application> m_application;
    // Last: destroyed first (it stops the program, which uses the module and the registry).
    std::unique_ptr<dap::Session> m_session;
};

} // namespace ikizama::gui
