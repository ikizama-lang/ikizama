#include "embedding/app.h"

#include "module/libraries.h"
#include "module/scriptlogic.h"
#include "window/application.h"

#include <ikizama/core/driver/driver.h>

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>
// Only for the callbacks: the `main` is the one of the application (without this the header defines one, on Windows).
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>

#include <utility>

namespace ikizama::gui {

namespace {

// The application that run() starts, for the first callback of SDL.
thread_local App* g_starting = nullptr;

SDL_AppResult appInit(void** state, int /*argc*/, char** /*argv*/)
{
    App& app = *g_starting;
    *state = &app;
    std::string error;

    if (!app.start(error)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", error.c_str());
        return SDL_APP_FAILURE;
    }

    return SDL_APP_CONTINUE;
}

SDL_AppResult appIterate(void* state)
{
    return static_cast<App*>(state)->iterate() ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
}

SDL_AppResult appEvent(void* state, SDL_Event* event)
{
    // Also called on the threads that push events (the VM thread, the timers of SDL): their wake-up events only wake the
    // loop.
    if (event->type == Application::wakeEventType()) {
        return SDL_APP_CONTINUE;
    }

    static_cast<App*>(state)->handleEvent(*event);
    return SDL_APP_CONTINUE;
}

void appQuit(void* state, SDL_AppResult /*result*/)
{
    if (state != nullptr) {
        static_cast<App*>(state)->shutdown();
    }
}

} // namespace

App::App(AppOptions options) : m_options(std::move(options)), m_natives(std::make_shared<Natives>())
{
}

App::~App()
{
    shutdown();
}

bool App::start(std::string& error)
{
    if (m_application) {
        error = "the application has started already";
        return false;
    }

    ScriptOptions script;
    script.path = m_options.program;
    script.source = m_options.source;
    script.name = m_options.name;
    script.arguments = m_options.arguments;
    script.onError = m_options.onError;
    script.onTree = m_options.onTree;
    script.treeOptions = m_options.treeOptions;
    script.watch = m_options.watch;
    script.watchInterval = m_options.watchInterval;
    script.onReload = m_options.onReload;
    script.natives = m_natives;
    auto logic = std::make_unique<ScriptLogic>(std::move(script));
    m_libraries = std::make_unique<GuiLibraryLoader>(
        core::driver::librarySearchPath(m_options.libraryPaths, m_options.program), &m_natives->registry());
    ApplicationOptions options = m_options.application;
    options.vm.natives = &m_natives->registry();
    options.vm.libraries = m_libraries.get();
    // The program opens its windows.
    options.windows.clear();
    m_application = std::make_unique<Application>(std::move(options), std::move(logic));

    if (!m_application->start(error)) {
        const std::lock_guard lock(m_postMutex);
        m_startError = 1;
        m_posted.clear();
        return false;
    }

    // Not locked while it starts: the program may post from the VM thread.
    const std::lock_guard lock(m_postMutex);
    m_started = true;

    for (auto& function : m_posted) {
        m_application->postCall(std::move(function));
    }

    m_posted.clear();
    return true;
}

bool App::iterate()
{
    return m_application && m_application->iterate();
}

void App::handleEvent(const SDL_Event& event)
{
    if (m_application) {
        m_application->handleEvent(event);
    }
}

void App::shutdown()
{
    if (m_application) {
        m_application->shutdown();
    }
}

int App::run()
{
    g_starting = this;
    SDL_SetMainReady();
    SDL_EnterAppMainCallbacks(0, nullptr, appInit, appIterate, appEvent, appQuit);
    g_starting = nullptr;
    return exitCode();
}

bool App::done() const
{
    return m_startError != 0 || (m_application && m_application->done());
}

int App::exitCode() const
{
    if (m_startError != 0) {
        return m_startError;
    }

    return m_application ? m_application->exitCode() : 0;
}

void App::post(std::function<void(VmThread&)> function)
{
    const std::lock_guard lock(m_postMutex);

    if (m_started) {
        m_application->postCall(std::move(function));
    }
    else if (m_startError == 0) {
        m_posted.push_back(std::move(function));
    }
}

void App::requestQuit()
{
    const std::lock_guard lock(m_postMutex);

    if (m_started) {
        m_application->requestQuit();
    }
}

} // namespace ikizama::gui
