#pragma once

// U30: an application in C++ whose interface is written in Ikizama (ikizama/gui.h, docs/embedding.md): the second way
// to start an application of the GUI (DU8), besides the runner ikizama-gui. The application gives its own native
// modules (functions, classes, items written in C++, models) next to the standard library and the module ui, then runs
// a program (`.iki`, `.ikui` or `.ikb`) as ikizama-gui would: its windows, its controls (`import controls;`, embedded),
// its events.
//
//     ikizama::gui::App app({.program = "main.ikui"});
//     addMyModules(app.natives());     // before start() or run()
//     return app.run();                // the loop of SDL until the application ends: its exit code
//
// or with the main callbacks of the application (SDL_MAIN_USE_CALLBACKS), which call start() in SDL_AppInit, iterate()
// in SDL_AppIterate, handleEvent() in SDL_AppEvent and shutdown() in SDL_AppQuit.
//
// The threads (DU5): the functions of App are called on the main thread, which draws; the program, its items and the
// natives of the application run on the VM thread. The C++ code of the application reaches them with post().
#include "items/treedump.h"
#include "module/hotreload.h"
#include "module/natives.h"
#include "window/options.h"
#include "window/vmthread.h"

#include <ikizama/embed.h>

#include <SDL3/SDL_events.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace ikizama::gui {

class Application;
class GuiLibraryLoader;
class ScriptLogic;

struct AppOptions
{
    // The program: a file with the modules it imports (a `.ikb` file is loaded), or, when program is empty, the source
    // (named name in the messages).
    std::filesystem::path program;
    std::string source;
    std::string name = "<input>";
    // os::args() of the program.
    std::vector<std::string> arguments;
    // Where its compiled libraries are found: these folders after the folder of the program, then IKIZAMA_PATH and
    // lib/ikizama of the installation; the controls of the GUI are embedded.
    std::vector<std::string> libraryPaths;
    // The application: headless, the frames, the fonts, the appearance, the log, the options of the VM (permissions,
    // limits, output: its natives and libraries are the App's). Its windows are made by the program.
    ApplicationOptions application;
    // The runtime errors of the handlers and of the timers (default: the log of the application).
    std::function<void(const embed::Error&)> onError;
    // The textual tree of each window when it goes (DU14), laid out first.
    std::function<void(WindowId, const std::string&)> onTree;
    TreeDumpOptions treeOptions;
    // U31: the hot reload: the files of a program compiled from its sources are watched and the changes applied to the
    // windows open; onReload has the report of each reload (default: the errors to the log).
    bool watch = false;
    double watchInterval = 0.2;
    std::function<void(const ReloadReport&)> onReload;
};

class App
{
public:
    explicit App(AppOptions options = {});
    ~App();

    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // The native modules of the VM: the standard library, ui, and those that the application adds before it starts.
    [[nodiscard]] Natives& natives()
    {
        return *m_natives;
    }
    [[nodiscard]] UiModule& ui()
    {
        return m_natives->ui();
    }

    // Starts the application (SDL, the GPU, the VM thread, which runs the program). False on failure (error set).
    bool start(std::string& error);
    // One turn of the main loop; false when the application is done (exitCode()).
    bool iterate();
    void handleEvent(const SDL_Event& event);
    // The VM thread stops, then the windows and the GPU go. Idempotent.
    void shutdown();
    // start(), the main loop of SDL until the application ends, shutdown(): the exit code (1 when it cannot start: the
    // reason goes to the log). Called once, on the main thread, as main() would.
    int run();

    [[nodiscard]] bool done() const;
    // The exit code of the program: 0, os::exit(code), or that of the tools for an error (1 compile, 2 runtime, ...).
    [[nodiscard]] int exitCode() const;

    // Any thread: runs the function on the VM thread, between two events (thread.vm() is the VM of the program), after
    // the top level of the program; before start() it waits for it.
    void post(std::function<void(VmThread&)> function);
    // Any thread: the application quits as if the user asked.
    void requestQuit();

    // The application, once started (nullptr before).
    [[nodiscard]] Application* application() const
    {
        return m_application.get();
    }

private:
    AppOptions m_options;
    std::shared_ptr<Natives> m_natives;
    std::unique_ptr<GuiLibraryLoader> m_libraries;
    std::unique_ptr<Application> m_application;
    int m_startError = 0;
    // What post() was given before the start, and the lock of the start.
    std::mutex m_postMutex;
    bool m_started = false;
    std::vector<std::function<void(VmThread&)>> m_posted;
};

} // namespace ikizama::gui
