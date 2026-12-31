// U06: ikizama-gui-bench, the benchmark of the GUI (docs/performance.md). It runs programs written in Ikizama (scenarios/)
// headless through the whole stack, the VM and its bindings, the items and their layout on the VM thread, the scene graph,
// the batcher and the GPU on the main thread, and prints what a frame costs on each side, the draw calls, the
// allocations of a frame and the memory; then the start of an application and a window that waits (no frames, no
// processor time).
//
//     ikizama-gui-bench                      every scenario, 120 frames after 10 of warm-up
//     ikizama-gui-bench scroll texts         some of them
//     ikizama-gui-bench --quick              a few frames of each (the CI: that it runs, never how fast)
//
// The numbers mean something only in a Release build.
#include "allocationcounter.h"

#include "module/libraries.h"
#include "module/scriptlogic.h"
#include "platform/processinfo.h"
#include "window/application.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/driver/driver.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace ikizama::gui;
namespace json = ikizama::core::common::json;
namespace driver = ikizama::core::driver;

namespace {

using Clock = std::chrono::steady_clock;

struct Settings
{
    int frames = 120;
    int warmup = 10;
    float scale = 1;
    bool gpu = true;
    bool waitForGpu = true;
    // The seconds a window waits in the measure of the idle window, and the starts of a process measured.
    double idleSeconds = 1;
    int starts = 5;
    bool details = false;
    std::string json;
    std::filesystem::path scenarios = IKIZAMA_GUI_BENCH_SCENARIOS;
    std::filesystem::path examples = IKIZAMA_GUI_BENCH_EXAMPLES;
    std::filesystem::path runner = IKIZAMA_GUI_BENCH_RUNNER;
    std::vector<std::string> only;
};

struct Scenario
{
    std::string_view name;
    std::string_view file;
    std::string_view description;
};

// The scenarios of the frames.
constexpr Scenario Scenarios[] = {
    {"boxes", "boxes.iki", "10,000 rounded rectangles with a border; one changes its color each frame"},
    {"texts", "texts.iki", "10,000 short texts; one changes each frame"},
    {"scroll", "scroll.iki", "20,000 cells (a rectangle and a text), about half visible, scrolled each frame"},
    {"list", "list.ikui", "a ListView of 100,000 rows, scrolled each frame by more than a row"},
    {"list-pages", "list-pages.ikui", "the same, another page each frame (its scroll bar dragged)"},
    {"table", "table.ikui", "a TableView of 100,000 sorted rows and six columns, scrolled each frame"},
    {"tree", "tree.ikui", "a TreeView of 110,100 rows, scrolled each frame; a folder closes and opens"},
    {"animate", "animate.ikui", "10,000 rectangles moved each frame by bindings on one property"},
    {"animations", "animations.ikui", "10,000 rectangles moved by native animations, on the render thread"},
    {"animations-vm", "animations-vm.ikui", "the same animations observed by bindings: on the VM thread"},
    {"images", "images.iki", "2,000 icons, 400 images, 24 layers with effects; an icon and the layers change"},
};

double milliseconds(std::uint64_t nanoseconds)
{
    return double(nanoseconds) / 1e6;
}

double milliseconds(Clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

// The median of the values (0 without any).
template <typename T, typename Function>
double median(const std::vector<T>& values, Function value)
{
    if (values.empty()) {
        return 0;
    }

    std::vector<double> numbers;
    numbers.reserve(values.size());

    for (const T& entry : values) {
        numbers.push_back(double(value(entry)));
    }

    std::sort(numbers.begin(), numbers.end());
    const std::size_t middle = numbers.size() / 2;
    return numbers.size() % 2 == 1 ? numbers[middle] : (numbers[middle - 1] + numbers[middle]) / 2;
}

template <typename T, typename Function>
double percentile95(const std::vector<T>& values, Function value)
{
    if (values.empty()) {
        return 0;
    }

    std::vector<double> numbers;

    for (const T& entry : values) {
        numbers.push_back(double(value(entry)));
    }

    std::sort(numbers.begin(), numbers.end());
    return numbers[std::min(numbers.size() - 1, numbers.size() * 95 / 100)];
}

template <typename T, typename Function>
double mean(const std::vector<T>& values, Function value)
{
    if (values.empty()) {
        return 0;
    }

    double sum = 0;

    for (const T& entry : values) {
        sum += double(value(entry));
    }

    return sum / double(values.size());
}

// A script with the memory of its VM read before it goes.
class BenchLogic final : public ScriptLogic
{
public:
    using ScriptLogic::ScriptLogic;

    void stop(VmThread& thread) override
    {
        vmMemory = thread.vm().memoryInUse();
        ScriptLogic::stop(thread);
    }

    std::size_t vmMemory = 0;
};

// An application of a program, with the messages it logs.
struct Run
{
    std::unique_ptr<GuiLibraryLoader> libraries;
    BenchLogic* logic = nullptr;
    std::unique_ptr<Application> application;
    std::vector<std::string> errors;
};

std::unique_ptr<Run> makeRun(const std::filesystem::path& program, ApplicationOptions options)
{
    auto run = std::make_unique<Run>();
    ScriptOptions script;
    script.path = program;
    Run* raw = run.get();
    script.onError = [raw](const ikizama::embed::Error& error) {
        raw->errors.push_back(error.message);
    };
    auto logic = std::make_unique<BenchLogic>(std::move(script));
    run->logic = logic.get();
    run->libraries = std::make_unique<GuiLibraryLoader>(driver::librarySearchPath({}, program), &logic->natives());
    options.vm.natives = &logic->natives();
    options.vm.libraries = run->libraries.get();
    options.log = [raw](LogLevel level, std::string_view message) {
        if (level == LogLevel::Error) {
            raw->errors.emplace_back(message);
        }
    };
    run->application = std::make_unique<Application>(std::move(options), std::move(logic));
    return run;
}

bool reportErrors(const Run& run, std::string_view name)
{
    for (const std::string& error : run.errors) {
        std::cerr << "ikizama-gui-bench: " << name << ": " << error << "\n";
    }

    return run.errors.empty();
}

struct FrameResult
{
    std::string name;
    std::string description;
    std::size_t items = 0;
    // From the application made to its first frame drawn (the program compiled, its top level, the first frame).
    double start = 0;
    FrameProfile first;
    // The frames measured, and the time of each iteration of the main loop (headless the two threads one after the
    // other: VM, then main thread and GPU).
    std::vector<FrameProfile> frames;
    std::vector<double> iterations;
    std::uint64_t memory = 0;
    std::size_t vmMemory = 0;
};

std::optional<FrameResult> runScenario(const Scenario& scenario, const Settings& settings, const std::string& gpu)
{
    FrameResult result;
    result.name = scenario.name;
    result.description = scenario.description;
    std::vector<FrameProfile> profiles;
    ApplicationOptions options;
    options.headless = true;
    options.headlessScale = settings.scale;
    options.gpu = settings.gpu;
    options.fonts.systemFonts = false;
    options.frames = std::uint64_t(settings.warmup + settings.frames + 1);
    options.profile.onFrame = [&profiles](const FrameProfile& profile) {
        profiles.push_back(profile);
    };
    options.profile.allocations = &benchmarks::threadAllocations;
    options.profile.waitForGpu = settings.waitForGpu;
    profiles.reserve(std::size_t(settings.warmup + settings.frames + 2));
    result.iterations.reserve(std::size_t(settings.frames + 1));

    const std::uint64_t memoryBefore = platform::residentMemory();
    const auto start = Clock::now();
    auto run = makeRun(settings.scenarios / scenario.file, std::move(options));
    std::string error;

    if (!run->application->start(error)) {
        std::cerr << "ikizama-gui-bench: " << scenario.name << ": " << error << "\n";
        return std::nullopt;
    }

    if (!gpu.empty() && run->application->gpuDescription().empty() && settings.gpu) {
        std::cerr << "ikizama-gui-bench: " << scenario.name << ": no GPU device\n";
    }

    while (profiles.empty() && run->application->iterate()) {
    }

    result.start = milliseconds(Clock::now() - start);

    for (;;) {
        const auto before = Clock::now();
        const bool going = run->application->iterate();

        if (int(profiles.size()) > settings.warmup + 1) {
            result.iterations.push_back(milliseconds(Clock::now() - before));
        }

        if (!going) {
            break;
        }
    }

    result.memory = platform::residentMemory() - std::min(memoryBefore, platform::residentMemory());

    for (const WindowId id : run->application->windowIds()) {
        if (const Window* window = run->application->window(id); window != nullptr) {
            result.items += window->sceneGraph().nodeCount();
        }
    }

    run->application->shutdown();
    result.vmMemory = run->logic->vmMemory;

    if (!reportErrors(*run, scenario.name) || profiles.empty()) {
        return std::nullopt;
    }

    result.first = profiles.front();

    if (int(profiles.size()) > settings.warmup + 1) {
        result.frames.assign(profiles.begin() + settings.warmup + 1, profiles.end());
    }

    return result;
}

// The start of an application: in this process, headless and with a window of the system (the first one in the
// process, then the others: the libraries of the system loaded); and the process of the runner, as a user starts it.
struct StartTimes
{
    // The video of SDL initialized (with a window: the windowing system, its decorations).
    double video = 0;
    // Application::start(): the GPU device, the renderer, the windows, the VM thread started.
    double start = 0;
    // Then to the first frame drawn: the program compiled and run (on the VM thread), the frame built, drawn and
    // finished by the GPU.
    double frame = 0;
    // Parts of the first frame: built by the VM thread, drawn by the main thread, finished by the GPU.
    double build = 0;
    double draw = 0;
    double gpu = 0;
    // Not in the total: Application::shutdown() (the VM thread, the windows, the GPU device) and the video quit.
    double end = 0;

    [[nodiscard]] double total() const
    {
        return video + start + frame;
    }
};

struct StartResult
{
    StartTimes headless;
    std::optional<StartTimes> firstWindow;
    std::optional<StartTimes> window;
    // U06: a real application, the gallery of the controls (its library loaded, a page of controls).
    std::optional<StartTimes> gallery;
    std::optional<double> process;
    std::optional<double> processHeadless;
};

// The times from nothing to the first frame drawn (the GPU waited for), or nothing.
std::optional<StartTimes> timeStart(const std::filesystem::path& program, bool headless, const Settings& settings)
{
    StartTimes times;
    bool drawn = false;
    ApplicationOptions options;
    options.headless = headless;
    options.gpu = settings.gpu;
    options.headlessScale = settings.scale;
    options.fonts.systemFonts = !headless;
    options.profile.onFrame = [&drawn, &times](const FrameProfile& profile) {
        if (!drawn) {
            times.build += milliseconds(profile.vm.total());
            times.draw += milliseconds(profile.main.total());
            times.gpu += milliseconds(profile.main.gpu);
        }

        drawn = drawn || profile.render.windows > 0;
    };
    options.profile.waitForGpu = true;
    auto start = Clock::now();
    // Headless the application starts the video itself, with the offscreen driver.
    const bool video = !headless && SDL_InitSubSystem(SDL_INIT_VIDEO);

    if (!headless && !video) {
        return std::nullopt;
    }

    times.video = milliseconds(Clock::now() - start);
    start = Clock::now();
    auto run = makeRun(program, std::move(options));
    std::string error;
    const bool started = run->application->start(error);
    times.start = milliseconds(Clock::now() - start);
    start = Clock::now();
    const auto limit = start + std::chrono::seconds(10);

    while (started && !drawn && !run->application->done() && Clock::now() < limit) {
        SDL_Event event;

        while (!headless && SDL_PollEvent(&event)) {
            run->application->handleEvent(event);
        }

        run->application->iterate();

        if (!headless && !drawn) {
            SDL_WaitEventTimeout(nullptr, 1);
        }

        // Without a GPU nothing is drawn: the first frame built is the start.
        drawn = drawn || (!run->application->hasGpu() && run->application->statistics().framesBuilt > 0);
    }

    times.frame = milliseconds(Clock::now() - start);
    start = Clock::now();
    run->application->shutdown();

    if (video) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }

    times.end = milliseconds(Clock::now() - start);

    if (!started || !reportErrors(*run, program.filename().string()) || !drawn) {
        return std::nullopt;
    }

    return times;
}

// The medians of the parts.
StartTimes medianTimes(const std::vector<StartTimes>& runs)
{
    return {median(runs, [](const StartTimes& t) { return t.video; }),
            median(runs, [](const StartTimes& t) { return t.start; }),
            median(runs, [](const StartTimes& t) { return t.frame; }),
            median(runs, [](const StartTimes& t) { return t.build; }),
            median(runs, [](const StartTimes& t) { return t.draw; }),
            median(runs, [](const StartTimes& t) { return t.gpu; }),
            median(runs, [](const StartTimes& t) { return t.end; })};
}

// The command quoted for std::system (cmd.exe takes the quotes around the whole line away).
std::string commandLine(const std::vector<std::string>& arguments)
{
    std::string line;

    for (const std::string& argument : arguments) {
        if (!line.empty()) {
            line += ' ';
        }

        line += '"' + argument + '"';
    }
#ifdef _WIN32
    line = '"' + line + "\" >NUL 2>&1";
#else
    line += " >/dev/null 2>&1";
#endif
    return line;
}

// The median milliseconds of the runs of a process, or nothing when it fails.
std::optional<double> timeProcess(const std::vector<std::string>& arguments, int runs)
{
    const std::string line = commandLine(arguments);
    std::vector<double> times;

    for (int index = 0; index < runs; ++index) {
        const auto start = Clock::now();

        if (std::system(line.c_str()) != 0) {
            return std::nullopt;
        }

        times.push_back(milliseconds(Clock::now() - start));
    }

    return median(times, [](double time) { return time; });
}

StartResult measureStart(const Settings& settings)
{
    StartResult result;
    const auto empty = settings.scenarios / "empty.iki";
    std::vector<StartTimes> windowed;

    for (int index = 0; index <= settings.starts; ++index) {
        const auto times = timeStart(empty, false, settings);

        if (!times) {
            break;
        }

        if (index == 0) {
            result.firstWindow = times;
        }
        else {
            windowed.push_back(*times);
        }
    }

    if (!windowed.empty()) {
        result.window = medianTimes(windowed);
    }

    std::vector<StartTimes> headless;

    for (int index = 0; index < settings.starts; ++index) {
        if (const auto times = timeStart(empty, true, settings)) {
            headless.push_back(*times);
        }
    }

    result.headless = medianTimes(headless);
    std::vector<StartTimes> gallery;

    for (int index = 0; index < settings.starts; ++index) {
        if (const auto times = timeStart(settings.examples / "gallery.ikui", false, settings)) {
            gallery.push_back(*times);
        }
    }

    if (!gallery.empty()) {
        result.gallery = medianTimes(gallery);
    }

    std::error_code ignored;

    if (!settings.runner.empty() && std::filesystem::exists(settings.runner, ignored)) {
        const std::string runner = settings.runner.string();
        result.process = timeProcess({runner, "--frames", "1", empty.string()}, settings.starts);
        result.processHeadless = timeProcess({runner, "--headless", "--frames", "1", empty.string()}, settings.starts);
    }

    return result;
}

// A window of the system that waits: after its first frames, nothing should be built, drawn, or computed.
struct IdleResult
{
    std::string program;
    double seconds = 0;
    std::uint64_t ticks = 0;
    std::uint64_t framesBuilt = 0;
    std::uint64_t framesDrawn = 0;
    // The processor time of the process while it waited.
    double processor = 0;
};

std::optional<IdleResult> measureIdle(const Settings& settings)
{
    IdleResult result;
    const auto program = settings.examples / "gallery.ikui";
    result.program = "gallery.ikui";
    result.seconds = settings.idleSeconds;
    ApplicationOptions options;
    options.gpu = settings.gpu;
    auto run = makeRun(program, std::move(options));
    std::string error;

    if (!run->application->start(error)) {
        return std::nullopt;
    }

    Application& application = *run->application;
    // The loop of the main callbacks: wait for an event (as long as the measure lasts: an application that waits gets
    // none), handle the ones that came, iterate.
    const auto loop = [&application](double seconds) {
        const auto end = Clock::now() + std::chrono::duration<double>(seconds);

        while (Clock::now() < end && !application.done()) {
            SDL_Event event;
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(end - Clock::now()).count();

            if (SDL_WaitEventTimeout(&event, Sint32(std::max<long long>(left, 1)))) {
                application.handleEvent(event);

                while (SDL_PollEvent(&event)) {
                    application.handleEvent(event);
                }
            }

            application.iterate();
        }
    };
    // Its first frames (a while in a build that checks everything), then a moment to settle.
    const auto limit = Clock::now() + std::chrono::seconds(30);

    while (application.statistics().framesDrawn == 0 && !application.done() && Clock::now() < limit) {
        loop(0.05);
    }

    loop(0.3);
    const auto before = application.statistics();
    const auto processor = platform::processorTime();
    loop(settings.idleSeconds);
    result.processor = std::chrono::duration<double, std::milli>(platform::processorTime() - processor).count();
    const auto after = application.statistics();
    const bool drew = before.framesDrawn > 0;
    result.ticks = after.ticks - before.ticks;
    result.framesBuilt = after.framesBuilt - before.framesBuilt;
    result.framesDrawn = after.framesDrawn - before.framesDrawn;
    application.shutdown();

    if (!reportErrors(*run, result.program) || !drew) {
        return std::nullopt;
    }

    return result;
}

std::string format(double value, int decimals = 2)
{
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
    return buffer;
}

std::string pad(std::string text, std::size_t width, bool right = true)
{
    if (text.size() < width) {
        text = right ? std::string(width - text.size(), ' ') + text : text + std::string(width - text.size(), ' ');
    }

    return text;
}

void printFrames(const std::vector<FrameResult>& results, const Settings& settings)
{
    std::cout << "\nFrames (median ms of " << settings.frames << " frames after " << settings.warmup
              << " of warm-up; allocations: mean per frame)\n\n";
    std::cout << pad("scenario", 14, false) << pad("items", 8) << pad("start", 9) << pad("VM", 8) << pad("main", 8)
              << pad("GPU", 8) << pad("frame", 8) << pad("p95", 8) << pad("draws", 7) << pad("instances", 11)
              << pad("allocs VM", 11) << pad("main", 6) << pad("memory", 9) << "\n";
    for (const FrameResult& result : results) {
        const auto& frames = result.frames;
        std::cout << pad(result.name, 14, false) << pad(std::to_string(result.items), 8)
                  << pad(format(result.start, 0), 9)
                  << pad(format(median(frames, [](const FrameProfile& p) { return milliseconds(p.vm.total()); })), 8)
                  << pad(format(median(frames, [](const FrameProfile& p) { return milliseconds(p.main.total()); })), 8)
                  << pad(format(median(frames, [](const FrameProfile& p) { return milliseconds(p.main.gpu); })), 8)
                  << pad(format(median(result.iterations, [](double time) { return time; })), 8)
                  << pad(format(percentile95(result.iterations, [](double time) { return time; })), 8)
                  << pad(format(median(frames, [](const FrameProfile& p) { return p.render.batches; }), 0), 7)
                  << pad(format(median(frames, [](const FrameProfile& p) { return p.render.instances; }), 0), 11)
                  << pad(format(mean(frames, [](const FrameProfile& p) { return p.vm.allocations; }), 1), 11)
                  << pad(format(mean(frames, [](const FrameProfile& p) { return p.main.allocations; }), 1), 6)
                  << pad(format(double(result.memory) / 1048576.0, 0) + " MB", 9) << "\n";
    }

    std::cout << "\n  start: from the application made to its first frame drawn (compiled, top level, first frame);\n"
                 "  VM, main: the processor time of the frame on each thread; GPU: the wait for the GPU to finish it;\n"
                 "  frame: an iteration of the headless loop (the two threads one after the other, and the GPU).\n";
    if (!settings.details) {
        return;
    }

    std::cout << "\nThe parts of a frame (median ms)\n\n";
    std::cout << pad("scenario", 14, false) << pad("timers", 8) << pad("anim", 8) << pad("bind", 8) << pad("layout", 8)
              << pad("scene", 8) << " |" << pad("receive", 8) << pad("flatten", 8) << pad("prepare", 8)
              << pad("record", 8) << pad("submit", 8) << " | first: VM, main, GPU\n";
    for (const FrameResult& result : results) {
        const auto& frames = result.frames;
        const auto part = [&frames](auto value) {
            return pad(format(median(frames, value)), 8);
        };
        std::cout << pad(result.name, 14, false)
                  << part([](const FrameProfile& p) { return milliseconds(p.vm.timers); })
                  << part([](const FrameProfile& p) { return milliseconds(p.vm.animations); })
                  << part([](const FrameProfile& p) { return milliseconds(p.vm.bindings); })
                  << part([](const FrameProfile& p) { return milliseconds(p.vm.layout); })
                  << part([](const FrameProfile& p) { return milliseconds(p.vm.scene); }) << " |"
                  << part([](const FrameProfile& p) { return milliseconds(p.main.receive); })
                  << part([](const FrameProfile& p) { return milliseconds(p.main.flatten); })
                  << part([](const FrameProfile& p) { return milliseconds(p.main.prepare); })
                  << part([](const FrameProfile& p) { return milliseconds(p.main.record); })
                  << part([](const FrameProfile& p) { return milliseconds(p.main.submit); }) << " | "
                  << format(milliseconds(result.first.vm.total())) << ", "
                  << format(milliseconds(result.first.main.total())) << ", "
                  << format(milliseconds(result.first.main.gpu)) << "\n";
    }
}

json::Value toJson(const FrameProfile& profile)
{
    return json::Value::makeObject({
        {"vm",
         json::Value::makeObject({
             {"timers", milliseconds(profile.vm.timers)},
             {"animations", milliseconds(profile.vm.animations)},
             {"bindings", milliseconds(profile.vm.bindings)},
             {"layout", milliseconds(profile.vm.layout)},
             {"scene", milliseconds(profile.vm.scene)},
             {"allocations", std::int64_t(profile.vm.allocations)},
         })},
        {"main",
         json::Value::makeObject({
             {"receive", milliseconds(profile.main.receive)},
             {"flatten", milliseconds(profile.main.flatten)},
             {"prepare", milliseconds(profile.main.prepare)},
             {"record", milliseconds(profile.main.record)},
             {"submit", milliseconds(profile.main.submit)},
             {"gpu", milliseconds(profile.main.gpu)},
             {"allocations", std::int64_t(profile.main.allocations)},
         })},
        {"render",
         json::Value::makeObject({
             {"instances", std::int64_t(profile.render.instances)},
             {"batches", std::int64_t(profile.render.batches)},
             {"steps", std::int64_t(profile.render.steps)},
             {"targets", std::int64_t(profile.render.targets)},
             {"atlasBytes", std::int64_t(profile.render.atlasBytes)},
             {"imageUploads", std::int64_t(profile.render.imageUploads)},
         })},
    });
}

// The medians of the frames as one profile.
FrameProfile medianProfile(const std::vector<FrameProfile>& frames)
{
    const auto m = [&frames](auto value) {
        return std::uint64_t(median(frames, value));
    };
    FrameProfile profile;
    profile.vm.timers = m([](const FrameProfile& p) { return p.vm.timers; });
    profile.vm.animations = m([](const FrameProfile& p) { return p.vm.animations; });
    profile.vm.bindings = m([](const FrameProfile& p) { return p.vm.bindings; });
    profile.vm.layout = m([](const FrameProfile& p) { return p.vm.layout; });
    profile.vm.scene = m([](const FrameProfile& p) { return p.vm.scene; });
    profile.vm.allocations = std::uint64_t(mean(frames, [](const FrameProfile& p) { return p.vm.allocations; }));
    profile.main.receive = m([](const FrameProfile& p) { return p.main.receive; });
    profile.main.flatten = m([](const FrameProfile& p) { return p.main.flatten; });
    profile.main.prepare = m([](const FrameProfile& p) { return p.main.prepare; });
    profile.main.record = m([](const FrameProfile& p) { return p.main.record; });
    profile.main.submit = m([](const FrameProfile& p) { return p.main.submit; });
    profile.main.gpu = m([](const FrameProfile& p) { return p.main.gpu; });
    profile.main.allocations = std::uint64_t(mean(frames, [](const FrameProfile& p) { return p.main.allocations; }));
    profile.render.instances = std::uint32_t(m([](const FrameProfile& p) { return p.render.instances; }));
    profile.render.batches = std::uint32_t(m([](const FrameProfile& p) { return p.render.batches; }));
    profile.render.steps = std::uint32_t(m([](const FrameProfile& p) { return p.render.steps; }));
    profile.render.targets = std::uint32_t(m([](const FrameProfile& p) { return p.render.targets; }));
    profile.render.atlasBytes = std::uint32_t(m([](const FrameProfile& p) { return p.render.atlasBytes; }));
    profile.render.imageUploads = std::uint32_t(m([](const FrameProfile& p) { return p.render.imageUploads; }));
    return profile;
}

int usage(int code)
{
    (code == 0 ? std::cout : std::cerr)
        << "usage: ikizama-gui-bench [options] [scenario...]\n\n"
           "Runs the scenarios of the GUI headless and prints what a frame costs (docs/performance.md); then the start\n"
           "of an application and a window that waits. The scenarios: boxes, texts, scroll, list, list-pages, table, tree,\n"
           "animate, animations, animations-vm, images (all by default); start and idle are the other two measures.\n\n"
           "  --frames <n>       frames measured after the warm-up (120)\n"
           "  --warmup <n>       frames of warm-up (10)\n"
           "  --scale <s>        pixels per logical unit (1)\n"
           "  --no-gpu           no GPU device: everything but the pixels\n"
           "  --no-gpu-wait      do not wait for the GPU at the end of each frame\n"
           "  --details          the parts of a frame on each thread\n"
           "  --quick            a few frames and starts (the CI: that it runs)\n"
           "  --offscreen        the windows of the offscreen video driver of SDL: none on the screen\n"
           "  --json <file>      the results as JSON too\n"
           "  --scenarios <dir>  the folder of the scenarios\n"
           "  --runner <path>    ikizama-gui, for the start of a process\n";
    return code;
}

} // namespace

int main(int argc, char** argv)
{
    Settings settings;

    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        const auto value = [&]() -> std::optional<std::string> {
            if (index + 1 >= argc) {
                std::cerr << "ikizama-gui-bench: " << argument << " needs a value\n";
                return std::nullopt;
            }

            return std::string(argv[++index]);
        };

        if (argument == "--help" || argument == "-h") {
            return usage(0);
        }

        if (argument == "--frames" || argument == "--warmup" || argument == "--scale" || argument == "--json" ||
            argument == "--scenarios" || argument == "--runner") {
            const auto text = value();

            if (!text) {
                return usage(2);
            }

            if (argument == "--frames") {
                settings.frames = std::max(1, std::atoi(text->c_str()));
            }
            else if (argument == "--warmup") {
                settings.warmup = std::max(0, std::atoi(text->c_str()));
            }
            else if (argument == "--scale") {
                settings.scale = std::max(0.25f, float(std::atof(text->c_str())));
            }
            else if (argument == "--json") {
                settings.json = *text;
            }
            else if (argument == "--scenarios") {
                settings.scenarios = *text;
            }
            else {
                settings.runner = *text;
            }
        }
        else if (argument == "--no-gpu") {
            settings.gpu = false;
        }
        else if (argument == "--no-gpu-wait") {
            settings.waitForGpu = false;
        }
        else if (argument == "--details") {
            settings.details = true;
        }
        else if (argument == "--offscreen") {
            // The windows of the offscreen driver of SDL, here and in the processes started: nothing on the screen.
            SDL_setenv_unsafe("SDL_VIDEO_DRIVER", "offscreen", 1);
        }
        else if (argument == "--quick") {
            settings.frames = 5;
            settings.warmup = 2;
            settings.idleSeconds = 0.2;
            settings.starts = 1;
        }
        else if (!argument.empty() && argument[0] == '-') {
            std::cerr << "ikizama-gui-bench: unknown option " << argument << "\n";
            return usage(2);
        }
        else {
            settings.only.emplace_back(argument);
        }
    }

    const auto wanted = [&settings](std::string_view name) {
        return settings.only.empty() ||
               std::find(settings.only.begin(), settings.only.end(), name) != settings.only.end();
    };

    for (const std::string& name : settings.only) {
        const bool known = name == "start" || name == "idle" ||
                           std::any_of(std::begin(Scenarios), std::end(Scenarios), [&name](const Scenario& scenario) {
                               return scenario.name == name;
                           });
        if (!known) {
            std::cerr << "ikizama-gui-bench: unknown scenario " << name << "\n";
            return usage(2);
        }
    }

    // The GPU of the machine, from an application that draws nothing.
    std::string gpu;
    {
        ApplicationOptions options;
        options.headless = true;
        options.gpu = settings.gpu;
        options.frames = 1;
        auto run = makeRun(settings.scenarios / "empty.iki", std::move(options));
        std::string error;

        if (run->application->start(error)) {
            gpu = run->application->gpuDescription();
        }

        run->application->shutdown();
    }
#ifdef NDEBUG
    const char* build = "Release";
#else
    const char* build = "Debug (the numbers mean little)";
#endif
    std::cout << "ikizama-gui-bench: " << build << ", GPU: " << (gpu.empty() ? "none" : gpu) << ", scale "
              << format(settings.scale, 2) << "\n";

    bool failed = false;
    std::vector<FrameResult> results;

    for (const Scenario& scenario : Scenarios) {
        if (!wanted(scenario.name)) {
            continue;
        }

        if (auto result = runScenario(scenario, settings, gpu)) {
            results.push_back(std::move(*result));
        }
        else {
            failed = true;
        }
    }

    if (!results.empty()) {
        printFrames(results, settings);
    }

    std::optional<StartResult> start;

    if (wanted("start")) {
        start = measureStart(settings);
        const auto line = [](std::string_view name, const std::optional<StartTimes>& times) {
            std::cout << "  " << pad(std::string(name), 26, false);

            if (!times) {
                std::cout << "no window here\n";
                return;
            }

            std::cout << pad(format(times->total(), 1), 7) << "   (video " << format(times->video, 1) << ", start "
                      << format(times->start, 1) << ", first frame " << format(times->frame, 1) << ": built "
                      << format(times->build, 1) << ", drawn " << format(times->draw, 1) << ", GPU "
                      << format(times->gpu, 1) << "; the end " << format(times->end, 1) << ")\n";
        };
        std::cout << "\nStart of an empty window (median ms, to its first frame finished by the GPU)\n\n";
        line("the first window", start->firstWindow);
        line("the next windows", start->window);
        line("headless", start->headless);
        line("the gallery (gallery.ikui)", start->gallery);
        std::cout << "  " << pad("the process ikizama-gui", 26, false)
                  << pad(start->process ? format(*start->process, 1) : std::string("no window here"), 7)
                  << "   (to its end; headless "
                  << (start->processHeadless ? format(*start->processHeadless, 1) : std::string("not run")) << ")\n";
    }

    std::optional<IdleResult> idle;

    if (wanted("idle")) {
        idle = measureIdle(settings);

        if (idle) {
            std::cout << "\nA window that waits (" << idle->program << ", " << format(idle->seconds, 1)
                      << " s after its first frames)\n\n"
                      << "  ticks " << idle->ticks << ", frames built " << idle->framesBuilt << ", drawn "
                      << idle->framesDrawn << ", processor time " << format(idle->processor, 1) << " ms\n";
        }
        else {
            std::cout << "\nA window that waits: no window here\n";
        }
    }

    if (!settings.json.empty()) {
        json::Value scenarios = json::Value::makeArray();

        for (const FrameResult& result : results) {
            scenarios.array().push_back(json::Value::makeObject({
                {"name", result.name},
                {"items", std::int64_t(result.items)},
                {"start", result.start},
                {"frame", median(result.iterations, [](double time) { return time; })},
                {"frame95", percentile95(result.iterations, [](double time) { return time; })},
                {"memory", std::int64_t(result.memory)},
                {"vmMemory", std::int64_t(result.vmMemory)},
                {"first", toJson(result.first)},
                {"median", toJson(medianProfile(result.frames))},
            }));
        }

        json::Value root = json::Value::makeObject({
            {"build", build},
            {"gpu", gpu},
            {"scale", double(settings.scale)},
            {"frames", settings.frames},
            {"warmup", settings.warmup},
            {"scenarios", std::move(scenarios)},
        });

        if (start) {
            const auto times = [](const StartTimes& t) {
                return json::Value::makeObject({{"video", t.video},
                                                {"start", t.start},
                                                {"frame", t.frame},
                                                {"build", t.build},
                                                {"draw", t.draw},
                                                {"gpu", t.gpu},
                                                {"end", t.end}});
            };
            json::Value value = json::Value::makeObject({{"headless", times(start->headless)}});

            if (start->firstWindow) {
                value.set("firstWindow", times(*start->firstWindow));
            }

            if (start->window) {
                value.set("window", times(*start->window));
            }

            if (start->gallery) {
                value.set("gallery", times(*start->gallery));
            }

            if (start->process) {
                value.set("process", *start->process);
            }

            if (start->processHeadless) {
                value.set("processHeadless", *start->processHeadless);
            }

            root.set("start", std::move(value));
        }

        if (idle) {
            root.set("idle",
                     json::Value::makeObject({
                         {"program", idle->program},
                         {"seconds", idle->seconds},
                         {"ticks", std::int64_t(idle->ticks)},
                         {"framesBuilt", std::int64_t(idle->framesBuilt)},
                         {"framesDrawn", std::int64_t(idle->framesDrawn)},
                         {"processor", idle->processor},
                     }));
        }

        std::ofstream out(settings.json, std::ios::binary);
        out << root.dump() << "\n";

        if (!out) {
            std::cerr << "ikizama-gui-bench: cannot write " << settings.json << "\n";
            failed = true;
        }
    }

    return failed ? 1 : 0;
}
