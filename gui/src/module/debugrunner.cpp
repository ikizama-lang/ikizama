#include "module/debugrunner.h"

#include "module/libraries.h"

#include <ikizama/core/stdlib/stdlib.h>

#include <chrono>
#include <string>
#include <thread>
#include <utility>
#include <variant>

namespace ikizama::gui {

namespace {

namespace json = core::common::json;

core::common::NativeRegistry& withStandardLibrary(core::common::NativeRegistry& registry)
{
    core::stdlib::addStandardLibrary(registry);
    return registry;
}

// The logic of the application of the program: its VM is the session's; the program function runs the top level with
// the debugger, then the events (Session::Options::afterTopLevel), then reports the end to the client.
class ProgramLogic final : public Logic
{
public:
    ProgramLogic(UiModule& module, embed::Vm* vm, std::function<void()> program)
        : m_module(module)
        , m_vm(vm)
        , m_program(std::move(program))
    {
    }

    void start(VmThread& thread) override
    {
        if (m_vm != nullptr) {
            m_module.attach(*m_vm, &thread);
        }

        m_program();

        if (!thread.stopped()) {
            thread.quit(0);
        }
    }

    void event(VmThread& /*thread*/, const Event& event) override
    {
        if (const auto* closed = std::get_if<events::WindowClosed>(&event); closed != nullptr) {
            m_module.windowClosed(closed->window);
        }
    }

    void closeRequested(VmThread& thread, WindowId window) override
    {
        // U29: its `onCloseRequested` may keep it open (a text not saved), as in ScriptLogic.
        if (!m_module.closeRequested(window)) {
            return;
        }

        m_module.windowClosed(window);
        thread.closeWindow(window);
    }

    void stop(VmThread& /*thread*/) override
    {
        m_module.detach();
    }

private:
    UiModule& m_module;
    embed::Vm* m_vm;
    std::function<void()> m_program;
};

} // namespace

DebugRunner::DebugRunner(dap::Session::Send send, Options options)
    : m_options(std::move(options))
    , m_send(std::move(send))
    , m_module(withStandardLibrary(m_registry))
{
    dap::Session::Options session;
    session.libraryPaths = m_options.libraryPaths;
    session.permissions = m_options.permissions;
    session.natives = &m_registry;
    session.nativesFingerprint = m_options.nativesFingerprint;
    session.libraries = [this](std::vector<std::filesystem::path> directories) {
        return std::make_unique<GuiLibraryLoader>(std::move(directories), &m_registry);
    };
    session.prepare = [this](embed::Vm& vm) {
        m_vm.store(&vm);
    };
    session.run = [this](std::function<void()> program) {
        {
            const std::lock_guard lock(m_mutex);
            m_program = std::move(program);
        }
        wake();
    };
    session.afterTopLevel = [this] {
        VmThread* thread = m_module.thread();

        if (thread != nullptr && !thread->stopped() && !m_module.windows().empty()) {
            thread->runEventLoop();
        }
    };
    session.stop = [this] {
        {
            const std::lock_guard lock(m_mutex);
            m_quit = true;

            if (m_application) {
                m_application->requestQuit();
            }
        }
        wake();
    };
    m_session = std::make_unique<dap::Session>(
        [this](const json::Value& message) {
            if (!m_clientGone.load()) {
                m_send(message);
            }
        },
        std::move(session));
}

DebugRunner::~DebugRunner()
{
    // The session stops the program and waits for its end, which needs the application to go on: it goes on here. Then
    // the application goes, and last the session with the VM: its items leave the reactive graph of the application, on
    // this thread too.
    std::atomic<bool> ended{false};
    std::thread ending([this, &ended] {
        clientGone();
        ended.store(true);
    });

    while (!ended.load()) {
        iterate();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    ending.join();

    if (m_application) {
        m_application->shutdown();
        m_application.reset();
    }

    m_session.reset();
}

void DebugRunner::handle(const json::Value& message)
{
    m_session->handle(message);
    wake();
}

void DebugRunner::clientGone()
{
    m_clientGone.store(true);
    m_session->handle(json::Value::makeObject(
        {{"type", "request"}, {"seq", 0}, {"command", "disconnect"}, {"arguments", json::Value::makeObject()}}));
    wake();
}

bool DebugRunner::finished() const
{
    return m_session->finished();
}

void DebugRunner::waitQuiet() const
{
    m_session->waitQuiet();
}

bool DebugRunner::iterate()
{
    std::function<void()> program;
    {
        const std::lock_guard lock(m_mutex);
        program = std::exchange(m_program, nullptr);
    }

    if (program) {
        ApplicationOptions options = m_options.application;
        options.vm.natives = &m_registry;
        options.windows.clear();
        auto application =
            std::make_unique<Application>(std::move(options), std::make_unique<ProgramLogic>(m_module, m_vm, program));
        std::string error;

        if (!application->start(error)) {
            // The session waits for the end of the program: it runs without windows (ui::Window fails).
            m_send(json::Value::makeObject(
                {{"type", "event"},
                 {"seq", 0},
                 {"event", "output"},
                 {"body",
                  json::Value::makeObject({{"category", "stderr"}, {"output", "ikizama-gui: " + error + "\n"}})}}));
            application.reset();

            if (embed::Vm* vm = m_vm.load(); vm != nullptr) {
                m_module.attach(*vm, nullptr);
            }

            program();
            m_module.detach();
        }
        else {
            const std::lock_guard lock(m_mutex);
            m_application = std::move(application);

            // Also asked while the application started.
            if (m_quit) {
                m_application->requestQuit();
            }
        }
    }

    if (m_application) {
        if (!m_application->iterate()) {
            std::unique_ptr<Application> done;
            {
                const std::lock_guard lock(m_mutex);
                done = std::move(m_application);
            }
            done->shutdown();
        }

        return true;
    }

    return !m_session || !m_session->finished();
}

void DebugRunner::handleEvent(const SDL_Event& event)
{
    if (m_application) {
        m_application->handleEvent(event);
    }
}

void DebugRunner::wake() const
{
    if (m_options.onWake) {
        m_options.onWake();
    }
}

} // namespace ikizama::gui
