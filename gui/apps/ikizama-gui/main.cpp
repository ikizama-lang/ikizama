// ikizama-gui, the runner of the applications of the GUI (U11, docs/tools.md): the main callbacks of SDL drive the
// application on the main thread (DU5), the program runs on the VM thread. It runs a program written in Ikizama with
// the module ui (a .iki file compiled with its modules, or a .ikb file), is the debug adapter of those programs
// (`--dap`), writes the declarations of the module ui for the tools (`--write-natives`), runs the tests of the
// applications (`test`, U12), and without a program shows the demos of
// the library (demo.h, layoutdemo.h, inputdemo.h).
#define SDL_MAIN_USE_CALLBACKS
#include "demo.h"
#include "inputdemo.h"
#include "layoutdemo.h"
#include "module/debugrunner.h"
#include "module/frames.h"
#include "module/libraries.h"
#include "module/scriptlogic.h"
#include "platform/terminal.h"
#include "preview/preview.h"
#include "render/imagefile.h"
#include "testing/driverunner.h"
#include "testing/mcpserver.h"
#include "testing/recorder.h"
#include "testing/testrunner.h"
#include "window/application.h"
#include "window/commandline.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/nativedeclarations.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/lsp/protocol.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_messagebox.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace ikizama::gui;
namespace common = ikizama::core::common;
namespace driver = ikizama::core::driver;
namespace json = ikizama::core::common::json;

namespace {

// The state of the runner, between the callbacks.
struct Runner
{
    CommandLine commandLine;
    std::unique_ptr<GuiLibraryLoader> libraries;
    std::unique_ptr<Application> application;
    // --dap: the session, shared with the thread that reads the messages of the client.
    std::shared_ptr<DebugRunner> debug;
    std::thread reader;
    std::shared_ptr<std::atomic<bool>> readerDone = std::make_shared<std::atomic<bool>>(false);
    // The errors of the program, shown in a window of the system when nobody reads the terminal.
    bool errorWindow = false;
    std::mutex errorsMutex;
    std::string errors;
    std::mutex outputMutex;
    // --record: the recorder of the input, written at the end.
    std::unique_ptr<apptest::InputRecorder> recorder;
    // U37: --profile: a file could not be written.
    std::atomic<bool> profileFailed = false;
    // U32: --preview, and with --stdio the messages of the editor (the reader thread is `reader`).
    preview::PreviewLogic* preview = nullptr;
};

// The exit code of the process (the main callbacks return only success or failure).
int g_exitCode = 0;

void printError(const std::string& message)
{
    driver::printError(std::cerr, message, false);
}

// The errors collected so far, in a window (main thread).
void showErrors(Runner& runner)
{
    std::string text;
    {
        const std::lock_guard lock(runner.errorsMutex);
        text.swap(runner.errors);
    }

    if (!text.empty()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ikizama", text.c_str(), nullptr);
    }
}

// The messages of the application: the diagnostics of the program and the errors of its handlers on stderr as the tools
// print them, the problems of the runner with its name; nothing of the information (a GPU missing headless).
void log(Runner& runner, LogLevel level, std::string_view message)
{
    if (level == LogLevel::Info) {
        return;
    }

    std::string text(message);

    if (!text.empty() && text.back() != '\n') {
        text += '\n';
    }

    {
        const std::lock_guard lock(runner.outputMutex);
        std::cout.flush();
        std::cerr << text << std::flush;
    }

    if (level == LogLevel::Error && runner.errorWindow) {
        const std::lock_guard lock(runner.errorsMutex);
        runner.errors += text;
    }
}

int writeNatives(const std::string& file)
{
    common::NativeRegistry registry;
    ikizama::core::stdlib::addStandardLibrary(registry);
    const UiModule module(registry);
    const std::string text = common::writeNativeDeclarations(registry, {"ui"});

    if (file == "-") {
        std::cout << text;
        return std::cout ? driver::EXIT_OK : driver::EXIT_CANNOT_CREATE;
    }

    const auto path = driver::pathFromUtf8(file);

    if (path.has_parent_path()) {
        std::error_code ignored;
        std::filesystem::create_directories(path.parent_path(), ignored);
    }

    std::ofstream out(path, std::ios::binary);
    out << text;

    if (!out) {
        printError("cannot write '" + file + "'");
        return driver::EXIT_CANNOT_CREATE;
    }

    return driver::EXIT_OK;
}

int writeLibraries(const std::string& directory)
{
    const auto path = driver::pathFromUtf8(directory);
    std::error_code ignored;
    std::filesystem::create_directories(path, ignored);

    for (const EmbeddedLibrary& library : embeddedLibraries()) {
        const auto file = path / (std::string(library.name) + common::LIBRARY_EXTENSION);

        try {
            common::writeBytecodeFile(file, library.bytes);
        } catch (const std::runtime_error& error) {
            printError("cannot write '" + driver::pathToUtf8(file) + "': " + error.what());
            return driver::EXIT_CANNOT_CREATE;
        }
    }

    return driver::EXIT_OK;
}

// --dap: the session reads the messages of the client on a thread of its own; the application lives on this one.
// U29: the folder of the data: the one given, a temporary one headless (DU14: every run the same), else the one of the
// system for the name of the program, among those of the programs run by ikizama-gui.
DataFolderOptions dataFolderOptions(const CommandLine& options)
{
    DataFolderOptions data;
    data.folder = driver::pathFromUtf8(options.dataFolder);
    data.temporary = options.dataFolder.empty() && options.headless;
    data.organization = "Ikizama";
    return data;
}

SDL_AppResult startDebugAdapter(Runner& runner)
{
    common::platform::setBinaryStdio();

    // The queue of the events before the reader starts: SDL makes it only after SDL_AppInit(), and the wake-ups of the
    // messages that come before would be lost (a client that sends them all at once would wait forever).
    if (!SDL_InitSubSystem(SDL_INIT_EVENTS) || Application::wakeEventType() == 0) {
        printError(std::string("cannot register an event: ") + SDL_GetError());
        return SDL_APP_FAILURE;
    }

    // Before the program starts nothing happens but the messages of the client, which wake the loop.
    SDL_SetHint(SDL_HINT_MAIN_CALLBACK_RATE, "waitevent");
    DebugRunner::Options options;
    options.application.headless = runner.commandLine.headless;
    options.application.frames = runner.commandLine.frames;
    options.application.headlessScale = runner.commandLine.scale.value_or(1.0f);
    options.application.gpu = !runner.commandLine.headless;
    options.application.appearance = runner.commandLine.appearance;
    options.application.fonts.systemFonts = !runner.commandLine.headless || runner.commandLine.systemFonts;
    options.application.data = dataFolderOptions(runner.commandLine);
    options.libraryPaths = driver::librarySearchPath(runner.commandLine.libraryPaths);
    options.permissions = runner.commandLine.permissions;

    try {
        options.nativesFingerprint = driver::nativesFingerprint(driver::nativeDeclarationFiles({}));
    } catch (const std::runtime_error&) {
        // Only what tells apart the builds of the projects: they are compiled again.
    }

    options.onWake = [] {
        SDL_Event event{};
        event.type = Application::wakeEventType();
        SDL_PushEvent(&event);
    };
    runner.debug = std::make_shared<DebugRunner>(
        [](const json::Value& message) { ikizama::core::lsp::writeMessage(std::cout, message.dump()); },
        std::move(options));
    runner.reader = std::thread([debug = runner.debug, done = runner.readerDone] {
        while (!debug->finished()) {
            std::optional<std::string> body;

            try {
                body = ikizama::core::lsp::readMessage(std::cin);
            } catch (const std::exception& error) {
                std::cerr << "ikizama-gui: " << error.what() << "\n";
                continue;
            }

            if (!body) {
                // The client went away: the session stops the program.
                debug->clientGone();
                break;
            }

            try {
                debug->handle(json::parse(*body));
            } catch (const json::ParseError& error) {
                std::cerr << "ikizama-gui: " << error.what() << "\n";
            }
        }

        done->store(true);
    });
    return SDL_APP_CONTINUE;
}

// U32: the reports of the hot reload on stderr (the errors are over the windows too).
void printReload(Runner& runner, const ReloadReport& report)
{
    const std::lock_guard lock(runner.outputMutex);
    std::cout.flush();

    if (report.kind == ReloadReport::Kind::Failed) {
        std::cerr << report.errors;

        if (!report.errors.empty() && report.errors.back() != '\n') {
            std::cerr << '\n';
        }
    }

    std::cerr << report.summary() << '\n' << std::flush;
}

// U32: `--preview` (preview/preview.h); with --stdio the protocol of the editor on stdin and stdout, read by a thread
// started with the application (startPreviewReader()).
SDL_AppResult startPreview(Runner& runner, ApplicationOptions& options, std::unique_ptr<Logic>& logic)
{
    const CommandLine& commandLine = runner.commandLine;
    const auto path = driver::pathFromUtf8(commandLine.arguments.front());

    if (path.extension() == ".ikb") {
        printError("--preview needs the sources of the components, not a compiled program ('" +
                   commandLine.arguments.front() + "')");
        g_exitCode = driver::EXIT_USAGE;
        return SDL_APP_FAILURE;
    }

    preview::PreviewOptions previewOptions;
    previewOptions.path = path;
    previewOptions.name = commandLine.arguments.front();
    previewOptions.component = commandLine.component;
    previewOptions.design = commandLine.design;
    previewOptions.arguments.assign(commandLine.arguments.begin() + 1, commandLine.arguments.end());
    previewOptions.onReload = [&runner](const ReloadReport& report) {
        printReload(runner, report);
    };

    if (commandLine.stdio) {
        common::platform::setBinaryStdio();
        previewOptions.send = [&runner](const json::Value& message) {
            const std::lock_guard lock(runner.outputMutex);
            ikizama::core::lsp::writeMessage(std::cout, message.dump());
        };
        // stdout is the protocol's: what the program prints goes to stderr.
        options.vm.onOutput = [&runner](std::string_view text) {
            const std::lock_guard lock(runner.outputMutex);
            std::cerr << text << std::flush;
        };
    }

    auto previewLogic = std::make_unique<preview::PreviewLogic>(std::move(previewOptions));
    runner.preview = previewLogic.get();
    runner.libraries = std::make_unique<GuiLibraryLoader>(driver::librarySearchPath(commandLine.libraryPaths, path),
                                                          &previewLogic->natives());
    options.vm.natives = &previewLogic->natives();
    options.vm.libraries = runner.libraries.get();
    options.vm.permissions = commandLine.permissions;
    options.gpu = !commandLine.headless || !commandLine.screenshot.empty();
    options.windows.clear();
    logic = std::move(previewLogic);
    return SDL_APP_CONTINUE;
}

// U32: the messages of the editor, until the end of its input, which ends the preview.
void startPreviewReader(Runner& runner)
{
    runner.reader = std::thread([&runner, done = runner.readerDone] {
        while (true) {
            std::optional<std::string> body;

            try {
                body = ikizama::core::lsp::readMessage(std::cin);
            } catch (const std::exception& error) {
                std::cerr << "ikizama-gui: " << error.what() << "\n";
                continue;
            }

            if (!body) {
                break;
            }

            try {
                runner.preview->receive(json::parse(*body));
            } catch (const json::ParseError& error) {
                std::cerr << "ikizama-gui: " << error.what() << "\n";
            }
        }

        done->store(true);
        // After the messages before it (also those that wait for the start of the preview).
        runner.preview->receive(json::Value::makeObject({{"jsonrpc", "2.0"}, {"method", "preview/quit"}}));
    });
}

// U37: the profile of the program and of its frames (`--profile`), written when the application ends; with --profile-live
// also while it runs, when the VM thread is about to wait: writing it is not work of a frame.
void recordProfile(Runner& runner, ApplicationOptions& options, ScriptOptions& script)
{
    const driver::ProfileArguments& arguments = runner.commandLine.profile;
    auto frames = std::make_shared<FrameRecorder>();
    options.profile.watch = frames;
    script.frames = frames;
    script.profile = arguments.vmOptions([frames] { return "\"frames\":" + framesJson(frames->take()); });

    if (!arguments.liveFile.empty()) {
        // Never by itself in the middle of the work.
        script.profile->progressInterval = std::chrono::hours(24 * 365);
        script.framesInterval = 0.5;
    }

    script.onProfile = [&runner, frames](const ikizama::embed::Profile& profile) {
        const std::lock_guard lock(runner.outputMutex);
        std::cout.flush();
        const FrameReport report = frames->report();
        std::cerr << framesText(report) << "\n";

        if (!driver::writeProfile(
                profile, runner.commandLine.profile, std::cerr, false, "\"frames\":" + framesJson(report))) {
            runner.profileFailed = true;
        }

        std::cerr << std::flush;
    };
}

SDL_AppResult startProgram(Runner& runner, ApplicationOptions& options, std::unique_ptr<Logic>& logic)
{
    const CommandLine& commandLine = runner.commandLine;
    const std::string& file = commandLine.arguments.front();
    const auto path = driver::pathFromUtf8(file);
    std::error_code error;

    if (!std::filesystem::is_regular_file(path, error)) {
        printError("cannot read '" + file +
                   "': " + (std::filesystem::exists(path, error) ? "not a file" : "no such file"));
        g_exitCode = driver::EXIT_NO_INPUT;
        return SDL_APP_FAILURE;
    }

    ScriptOptions script;
    script.path = path;
    script.arguments.assign(commandLine.arguments.begin() + 1, commandLine.arguments.end());

    if (commandLine.watch) {
        if (path.extension() == ".ikb") {
            printError("--watch needs the sources of the program, not a compiled one ('" + file + "')");
            g_exitCode = driver::EXIT_USAGE;
            return SDL_APP_FAILURE;
        }

        // U31: what each reload did, on the terminal (the errors are over the windows too).
        script.watch = true;
        script.onReload = [&runner](const ReloadReport& report) {
            printReload(runner, report);
        };
    }

    if (commandLine.dumpTree) {
        script.treeOptions.properties = commandLine.dumpTreeProperties;
        script.onTree = [&runner](WindowId /*window*/, const std::string& tree) {
            const std::lock_guard lock(runner.outputMutex);
            std::cout << tree << std::flush;
        };
    }

    if (!commandLine.record.empty()) {
        runner.recorder = std::make_unique<apptest::InputRecorder>(file, commandLine.record);
        script.beforeInput = [recorder = runner.recorder.get()](
                                 VmThread& thread, WindowId window, const InputEvent& input) {
            recorder->input(thread, window, input);
        };
        script.onEvent = [recorder = runner.recorder.get()](VmThread& thread, const Event& event) {
            recorder->event(thread, event);
        };
    }

    if (commandLine.preview) {
        return startPreview(runner, options, logic);
    }

    if (commandLine.profile.enabled()) {
        recordProfile(runner, options, script);
    }

    auto scriptLogic = std::make_unique<ScriptLogic>(std::move(script));
    runner.libraries = std::make_unique<GuiLibraryLoader>(driver::librarySearchPath(commandLine.libraryPaths, path),
                                                          &scriptLogic->natives());
    options.vm.natives = &scriptLogic->natives();
    options.vm.libraries = runner.libraries.get();
    options.vm.permissions = commandLine.permissions;
    // Headless the pixels are needed only for the screenshots.
    options.gpu = !commandLine.headless || !commandLine.screenshot.empty();
    options.windows.clear();
    logic = std::move(scriptLogic);
    return SDL_APP_CONTINUE;
}

// `ikizama-gui test ...` (U12, docs/testing.md): runs to its end here, with applications of its own.
int testCommand(std::span<const char* const> arguments)
{
    auto [options, error] = apptest::parseRunnerArguments(arguments);

    if (!error.empty()) {
        printError(error);
        std::cerr << "\n" << apptest::runnerUsage("ikizama-gui");
        return driver::EXIT_USAGE;
    }

    if (options.help) {
        std::cout << apptest::runnerUsage("ikizama-gui");
        return driver::EXIT_OK;
    }

    std::error_code ignored;

    if (!std::filesystem::exists(driver::pathFromUtf8(options.input), ignored)) {
        printError("cannot read '" + options.input + "': no such file or directory");
        return driver::EXIT_NO_INPUT;
    }

    options.bless =
        options.bless || common::platform::environmentVariable("IKIZAMA_BLESS") == std::optional<std::string>("1");
    return apptest::runTests(options);
}

// `ikizama-gui drive ...` (U12b, docs/testing.md): runs to its end here, with an application of its own.
int driveCommand(std::span<const char* const> arguments)
{
    auto [options, error] = apptest::parseDriveArguments(arguments);

    if (!error.empty()) {
        printError(error);
        std::cerr << "\n" << apptest::driveUsage("ikizama-gui");
        return driver::EXIT_USAGE;
    }

    if (options.help) {
        std::cout << apptest::driveUsage("ikizama-gui");
        return driver::EXIT_OK;
    }

    std::error_code ignored;

    if (!std::filesystem::is_regular_file(driver::pathFromUtf8(options.program), ignored)) {
        printError("cannot read '" + options.program + "': no such file");
        return driver::EXIT_NO_INPUT;
    }

    const int exitCode = apptest::runDrive(options, std::cin, std::cout, std::cerr);
    // When the application ends first (`quit`, a program that does not compile), the reader of stdin still waits for a
    // line, holding the lock of stdin that the exit would take: the process ends without waiting for it.
    std::cout.flush();
    std::cerr.flush();
    std::_Exit(exitCode);
}

// `ikizama-gui mcp ...` (U12b): the server of the Model Context Protocol, until the client closes its input.
int mcpCommand(std::span<const char* const> arguments)
{
    auto [options, error] = apptest::parseMcpArguments(arguments);

    if (!error.empty()) {
        printError(error);
        std::cerr << "\n" << apptest::mcpUsage("ikizama-gui");
        return driver::EXIT_USAGE;
    }

    if (options.help) {
        std::cout << apptest::mcpUsage("ikizama-gui");
        return driver::EXIT_OK;
    }

    // One message per line, the same bytes on every system.
    common::platform::setBinaryStdio();
    return apptest::runMcp(options, std::cin, std::cout, std::cerr);
}

// --screenshot: the last frame of each window open, headless (main thread, before the application shuts down).
bool writeScreenshots(Runner& runner)
{
    const std::string& file = runner.commandLine.screenshot;
    auto ids = runner.application->windowIds();
    std::erase_if(ids, [&](WindowId id) { return runner.application->window(id)->isPopup(); });

    if (ids.empty()) {
        printError("no screenshot: no window is open at the end");
        return false;
    }

    if (!runner.application->hasGpu()) {
        printError("no screenshot: no GPU device");
        return false;
    }

    const auto path = driver::pathFromUtf8(file);

    for (std::size_t index = 0; index < ids.size(); ++index) {
        auto target = path;

        if (index > 0) {
            target = path.parent_path() /
                     driver::pathFromUtf8(driver::pathToUtf8(path.stem()) + "-" + std::to_string(index + 1) +
                                          driver::pathToUtf8(path.extension()));
        }

        std::string error;

        if (!writePng(runner.application->readPixels(ids[index]), driver::pathToUtf8(target), error)) {
            printError("cannot write '" + driver::pathToUtf8(target) + "': " + error);
            return false;
        }
    }

    return true;
}

} // namespace

SDL_AppResult SDL_AppInit(void** appState, int argc, char* argv[])
{
    const std::vector<std::string> utf8 = common::platform::commandLineArguments(argc, argv);
    std::vector<const char*> pointers;

    for (std::size_t index = 1; index < utf8.size(); ++index) {
        pointers.push_back(utf8[index].c_str());
    }

    if (!pointers.empty() && std::string_view(pointers.front()) == "test") {
        g_exitCode = testCommand(std::span(pointers).subspan(1));
        return g_exitCode == 0 ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }

    if (!pointers.empty() && std::string_view(pointers.front()) == "mcp") {
        g_exitCode = mcpCommand(std::span(pointers).subspan(1));
        return g_exitCode == 0 ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }

    if (!pointers.empty() && std::string_view(pointers.front()) == "drive") {
        g_exitCode = driveCommand(std::span(pointers).subspan(1));
        return g_exitCode == 0 ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }

    auto [commandLine, error] = parseCommandLine(pointers);

    if (!error.empty()) {
        printError(error);
        std::cerr << "\n" << commandLineUsage("ikizama-gui");
        g_exitCode = driver::EXIT_USAGE;
        return SDL_APP_FAILURE;
    }

    if (commandLine.help) {
        std::cout << commandLineUsage("ikizama-gui");
        return SDL_APP_SUCCESS;
    }

    if (commandLine.version) {
        std::cout << driver::versionText("ikizama-gui") << "\n";
        return SDL_APP_SUCCESS;
    }

    if (!commandLine.writeNatives.empty()) {
        g_exitCode = writeNatives(commandLine.writeNatives);
        return g_exitCode == 0 ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }

    if (!commandLine.writeLibraries.empty()) {
        g_exitCode = writeLibraries(commandLine.writeLibraries);
        return g_exitCode == 0 ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
    }

    auto runner = std::make_unique<Runner>();
    runner->commandLine = std::move(commandLine);
    const CommandLine& options = runner->commandLine;

    if (options.dap) {
        const SDL_AppResult result = startDebugAdapter(*runner);
        *appState = runner.release();
        return result;
    }

    // U32: the preview of an editor tells its errors to the editor (stderr, `preview/reloaded`), never in a window.
    runner->errorWindow = options.errorWindow == CommandLine::ErrorWindow::Always ||
                          (options.errorWindow == CommandLine::ErrorWindow::Auto && !options.headless &&
                           !platform::hasTerminal() && !(options.preview && options.stdio));

    // U27: the name of the application for the system (the notifications, the tray): the one of the program.
    if (!options.arguments.empty()) {
        const auto stem = driver::pathFromUtf8(options.arguments.front()).stem().u8string();
        SDL_SetAppMetadataProperty(SDL_PROP_APP_METADATA_NAME_STRING, std::string(stem.begin(), stem.end()).c_str());
    }

    ApplicationOptions application;
    application.headless = options.headless;
    application.frames = options.frames;
    application.headlessScale = options.scale.value_or(1.0f);
    application.appearance = options.appearance;
    // Headless is for the tests and the tools (DU14): the same trees and pixels on every machine, with the embedded
    // fonts only, unless they are asked.
    application.fonts.systemFonts = !options.headless || options.systemFonts;
    application.data = dataFolderOptions(options);
    application.log = [state = runner.get()](LogLevel level, std::string_view message) {
        log(*state, level, message);
    };

    for (int index = 0; index < options.windows; ++index) {
        WindowOptions window;
        window.title = "Ikizama GUI " + std::to_string(index + 1);
        window.width = options.width.value_or(640.0f);
        window.height = options.height.value_or(400.0f);
        application.windows.push_back(window);
    }

    std::unique_ptr<Logic> logic;

    if (!options.arguments.empty()) {
        if (const SDL_AppResult result = startProgram(*runner, application, logic); result != SDL_APP_CONTINUE) {
            return result;
        }
    }
    else if (options.demo == "layout") {
        logic = std::make_unique<LayoutDemoLogic>(options.animate, options.rightToLeft);
    }
    else if (options.demo == "input") {
        logic = std::make_unique<InputDemoLogic>(options.animate);
    }
    else {
        logic = std::make_unique<DemoLogic>(options.animate);
    }

    runner->application = std::make_unique<Application>(std::move(application), std::move(logic));
    std::string startError;

    if (!runner->application->start(startError)) {
        printError(startError);

        if (runner->errorWindow) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ikizama", startError.c_str(), nullptr);
        }

        g_exitCode = 1;
        *appState = runner.release();
        return SDL_APP_FAILURE;
    }

    if (runner->preview != nullptr && runner->commandLine.stdio) {
        startPreviewReader(*runner);
    }

    *appState = runner.release();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appState)
{
    auto& runner = *static_cast<Runner*>(appState);

    if (runner.debug) {
        return runner.debug->iterate() ? SDL_APP_CONTINUE : SDL_APP_SUCCESS;
    }

    showErrors(runner);

    if (runner.application->iterate()) {
        return SDL_APP_CONTINUE;
    }

    g_exitCode = runner.application->exitCode();

    if (!runner.commandLine.screenshot.empty() && g_exitCode == 0 && !writeScreenshots(runner)) {
        g_exitCode = driver::EXIT_CANNOT_CREATE;
    }

    return g_exitCode == 0 ? SDL_APP_SUCCESS : SDL_APP_FAILURE;
}

SDL_AppResult SDL_AppEvent(void* appState, SDL_Event* event)
{
    // Also called on the threads that push events (the VM thread, the reader of --dap, the timers of SDL), on those
    // threads: their wake-up events only wake the loop, and nothing else of the runner is touched there.
    if (event->type == Application::wakeEventType()) {
        return SDL_APP_CONTINUE;
    }

    auto& runner = *static_cast<Runner*>(appState);

    if (runner.debug) {
        runner.debug->handleEvent(*event);
    }
    else if (runner.application) {
        runner.application->handleEvent(*event);
    }

    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appState, SDL_AppResult /*result*/)
{
    if (appState != nullptr) {
        auto* runner = static_cast<Runner*>(appState);

        if (runner->reader.joinable()) {
            // The reader ends with the session; one that waits for a client that never closes is left behind (with its
            // share of the session).
            if (runner->readerDone->load()) {
                runner->reader.join();
            }
            else {
                runner->reader.detach();
            }
        }

        // Stops the program if it still runs.
        runner->debug.reset();

        if (runner->application) {
            // The trees of --dump-tree are written while the VM thread stops.
            runner->application->shutdown();
        }

        if (runner->recorder) {
            std::ofstream file(driver::pathFromUtf8(runner->commandLine.record), std::ios::binary);
            file << runner->recorder->text();

            if (!file) {
                printError("cannot write '" + runner->commandLine.record + "'");
                g_exitCode = driver::EXIT_CANNOT_CREATE;
            }
        }

        if (runner->profileFailed) {
            g_exitCode = driver::EXIT_CANNOT_CREATE;
        }

        showErrors(*runner);
        delete runner;
    }

    std::cout.flush();

    if (g_exitCode != 0) {
        // The main callbacks give the process only 0 or 1.
        SDL_Quit();
        std::exit(g_exitCode);
    }
}
