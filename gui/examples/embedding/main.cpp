// The example of an application in C++ with its interface written in Ikizama (U30, gui/docs/embedding.md): the module
// `meters` (meters.h: items drawn in C++ and with SDL_GPU, a model of the application) and the interface that uses it,
// dashboard.ikui, run by ikizama::gui::App.
//
//     gui-embedding-example dashboard.ikui                   a window; a sensor of the application adds a reading
//                                                            every second
//     gui-embedding-example --headless --frames 10 --dump-tree [--screenshot file.png] dashboard.ikui
//     gui-embedding-example --watch dashboard.ikui           the interface follows the changes of its file
#include "meters.h"

#include <ikizama/gui.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

constexpr const char* Usage =
    "usage: gui-embedding-example [--headless] [--frames <n>] [--dump-tree] [--screenshot <file.png>] [--watch] "
    "<dashboard.ikui>\n";

// The sensors of the application: a new reading, named and measured here in C++.
example::Reading measure(int index)
{
    static constexpr const char* Names[] = {"Kitchen", "Garden", "Attic", "Cellar"};
    return {Names[index % 4], 18.0 + double((index * 37) % 90) / 10.0};
}

// Headless: the frames run here (no loop of SDL), then the image of the window is written.
int runHeadless(ikizama::gui::App& app, const std::string& screenshot)
{
    std::string error;

    if (!app.start(error)) {
        std::cerr << "error: " << error << "\n";
        return 1;
    }

    while (app.iterate()) {
    }

    int code = app.exitCode();

    if (code == 0 && !screenshot.empty()) {
        ikizama::gui::Application& application = *app.application();
        const auto windows = application.windowIds();

        if (windows.empty() || !application.hasGpu()) {
            std::cerr << "error: no screenshot (no window, or no GPU device)\n";
            code = 1;
        }
        else if (!ikizama::gui::writePng(application.readPixels(windows.front()), screenshot, error)) {
            std::cerr << "error: " << error << "\n";
            code = 1;
        }
    }

    app.shutdown();
    return code;
}

} // namespace

int main(int argc, char* argv[])
{
    ikizama::gui::AppOptions options;
    bool headless = false;
    bool dumpTree = false;
    std::string screenshot;
    std::uint64_t frames = 10;
    const std::vector<std::string> args(argv + 1, argv + argc);

    for (std::size_t index = 0; index < args.size(); ++index) {
        const std::string& arg = args[index];

        if (arg == "--headless") {
            headless = true;
        }
        else if (arg == "--frames" && index + 1 < args.size()) {
            frames = std::stoull(args[++index]);
        }
        else if (arg == "--dump-tree") {
            dumpTree = true;
        }
        else if (arg == "--screenshot" && index + 1 < args.size()) {
            screenshot = args[++index];
        }
        else if (arg == "--watch") {
            options.watch = true;
        }
        else if (!arg.starts_with("--") && options.program.empty()) {
            options.program = arg;
        }
        else {
            std::cerr << Usage;
            return 64;
        }
    }

    if (options.program.empty()) {
        std::cerr << Usage;
        return 64;
    }

    if (headless) {
        // As ikizama-gui --headless: virtual time, the fonts embedded, the pixels only for a screenshot.
        options.application.headless = true;
        options.application.frames = frames;
        options.application.gpu = !screenshot.empty();
        options.application.fonts.systemFonts = false;
    }

    if (dumpTree) {
        options.onTree = [](ikizama::gui::WindowId, const std::string& tree) {
            std::cout << tree << std::flush;
        };
    }

    options.application.log = [](ikizama::gui::LogLevel level, std::string_view message) {
        if (level != ikizama::gui::LogLevel::Info) {
            std::cerr << message << (message.ends_with('\n') ? "" : "\n") << std::flush;
        }
    };

    ikizama::gui::App app(std::move(options));
    const auto readings = example::addMeters(app.natives());

    // The first readings, given to the model on the VM thread once the interface runs.
    for (int index = 0; index < 4; ++index) {
        app.post([readings, index](ikizama::gui::VmThread&) { readings->add(measure(index)); });
    }

    if (headless) {
        return runHeadless(app, screenshot);
    }

    // A sensor on a thread of its own: its readings go to the VM thread through post().
    std::mutex mutex;
    std::condition_variable stopped;
    bool stop = false;
    std::thread sensor([&] {
        std::unique_lock lock(mutex);

        for (int index = 4; !stopped.wait_for(lock, std::chrono::seconds(1), [&] { return stop; }); ++index) {
            app.post([readings, index](ikizama::gui::VmThread&) { readings->add(measure(index)); });
        }
    });
    const int code = app.run();
    {
        const std::lock_guard lock(mutex);
        stop = true;
    }
    stopped.notify_one();
    sensor.join();
    return code;
}
