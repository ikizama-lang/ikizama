#include "testing/testrunner.h"

#include "module/libraries.h"
#include "module/uimodule.h"
#include "testing/appdriver.h"
#include "testing/testsession.h"
#include "window/application.h"

#include <ikizama/core/common/library.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/embed.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>

namespace ikizama::gui::apptest {

namespace {

namespace common = core::common;
namespace driver = core::driver;
using ikizama::testing::FileReport;
using ikizama::testing::ProgramDiagnostics;
using ikizama::testing::TestRun;

// What a program of a test needs: the libraries and the module ui, and the file that is compiled.
struct Natives
{
    Natives() : module(withStandardLibrary(registry))
    {
    }

    static common::NativeRegistry& withStandardLibrary(common::NativeRegistry& registry)
    {
        core::stdlib::addStandardLibrary(registry);
        return registry;
    }

    common::NativeRegistry registry;
    UiModule module;
};

// What the tests of a file share.
struct TestedFile
{
    std::string name;
    std::string text;
    std::filesystem::path path;
    const RunnerOptions& options;
    bool colors = false;
    std::shared_ptr<embed::SnapshotFiles> snapshots;
};

std::string seconds(std::chrono::milliseconds time)
{
    const auto count = time.count();
    std::string text = std::to_string(count / 1000);

    if (count % 1000 != 0) {
        std::string decimals = std::to_string(count % 1000);
        decimals.insert(0, 3 - decimals.size(), '0');
        decimals.erase(decimals.find_last_not_of('0') + 1);
        text += "." + decimals;
    }

    return text + " s";
}

// Where the failures of the test leave their files: `<file without extension>.failures/<function>/`.
std::filesystem::path artifactsOf(const TestedFile& file, const embed::TestCase& test, std::string& shown)
{
    std::string folder;

    for (std::size_t index = 0; index < test.function.size(); ++index) {
        if (test.function.compare(index, 2, "::") == 0) {
            folder += '.';
            ++index;
        }
        else {
            folder += test.function[index];
        }
    }

    const auto failures = driver::pathFromUtf8(driver::pathToUtf8(file.path.stem()) + ".failures");
    const auto relative = file.path.parent_path() / failures / driver::pathFromUtf8(folder);
    const auto generic = relative.generic_u8string();
    shown = std::string(generic.begin(), generic.end()) + "/";
    return relative;
}

// What the thread of the VM leaves for the report.
struct Outcome
{
    std::optional<TestRun> run;
    // The program did not compile (it changed since it was listed), or its top level failed.
    std::optional<embed::Error> error;
    std::string programOutput;
    // The messages of the application.
    std::mutex logMutex;
    std::string log;
    std::atomic<bool> timedOut{false};
};

// The logic of the application of a test: the program and its test.
class TestLogic : public Logic
{
public:
    TestLogic(const TestedFile& file, embed::TestCase test, Outcome& outcome)
        : m_file(file)
        , m_test(std::move(test))
        , m_outcome(outcome)
        , m_libraries(driver::librarySearchPath(file.options.libraryPaths, file.path), &m_natives.registry)
    {
    }

    void configure(embed::Options& options)
    {
        options.natives = &m_natives.registry;
        options.libraries = &m_libraries;
        options.permissions = m_file.options.permissions;
        options.arguments = m_file.options.arguments;
        options.onOutput = [this](std::string_view text) {
            m_output += text;
        };
        options.onErrorOutput = options.onOutput;
    }

    void start(VmThread& thread) override
    {
        run(thread);
        thread.quit(0);
    }

    void event(VmThread& /*thread*/, const Event& event) override
    {
        if (const auto* closed = std::get_if<events::WindowClosed>(&event); closed != nullptr) {
            m_natives.module.windowClosed(closed->window);
        }
    }

    void closeRequested(VmThread& thread, WindowId window) override
    {
        // U29: its `onCloseRequested` may keep it open (a text not saved), as in ScriptLogic.
        if (!m_natives.module.closeRequested(window)) {
            return;
        }

        m_natives.module.windowClosed(window);
        thread.closeWindow(window);
    }

    void stop(VmThread& /*thread*/) override
    {
        m_natives.module.setTesting(nullptr);
        m_natives.module.detach();
        m_session.reset();
    }

private:
    void run(VmThread& thread)
    {
        embed::Vm& vm = thread.vm();
        UiModule& module = m_natives.module;
        module.attach(vm, &thread);
        module.setResourceFolderOf(m_file.path);
        TestSession::Options options;
        options.snapshots = m_file.snapshots;
        options.artifacts = artifactsOf(m_file, m_test, options.shownArtifacts);
        m_session = std::make_unique<TestSession>(thread, std::move(options));
        TestSession& session = *m_session;
        session.removeArtifacts();
        module.setTesting(&session);
        module.setOnError([&session](const embed::Error& error) { session.driver().reportError(error); });

        const core::compiler::FileModuleLoader loader;
        auto program = vm.compile(m_file.text, m_file.name, m_file.path, loader);

        if (!program.ok()) {
            m_outcome.error = program.error();
            return;
        }

        const ProgramDiagnostics diagnostics(program.value(), m_file.colors);
        embed::TestOptions tests;
        // U14: the application not as the test expects is a failure, as an assertion.
        tests.failureCodes = {"U0006"};
        tests.snapshots = m_file.snapshots;
        tests.filter = [this](const embed::TestCase& test) {
            return test.function == m_test.function;
        };
        tests.onStart = [&](const embed::TestCase&) {
            try {
                session.driver().start();
            } catch (const DriveError&) {
                // The application is ending: the first action of the test tells it.
            }

            m_outcome.programOutput = std::exchange(m_output, {});
        };
        tests.onResult = [&](const embed::TestResult& result) {
            finish(session, diagnostics, result);
        };
        const auto ran = vm.runTests(program.value(), tests);

        if (!ran.ok()) {
            m_outcome.error = ran.error();
        }
        else if (ran.value().error) {
            auto error = *ran.value().error;

            if (m_outcome.timedOut) {
                tellTimeout(error, "the top-level code of the program");
            }

            error.text = diagnostics.render(error);
            m_outcome.error = std::move(error);
            m_outcome.programOutput = std::exchange(m_output, {});
        }
    }

    void finish(TestSession& session, const ProgramDiagnostics& diagnostics, const embed::TestResult& result)
    {
        using Result = embed::TestResult::Outcome;
        TestRun run;
        run.result = result;

        if (auto pending = session.driver().takeError(); pending && run.result.outcome == Result::Passed) {
            // An error of the application after the last action of the test (in its last frame).
            embed::Error error;
            error.kind = embed::Error::Kind::Runtime;
            error.code = pending->code();
            error.message = pending->what();
            error.text = "error: " + error.message + "\n";
            run.result.outcome = Result::Error;
            run.result.error = std::move(error);
        }

        if (run.result.outcome != Result::Passed && m_outcome.timedOut && run.result.error) {
            run.result.outcome = Result::Error;
            tellTimeout(*run.result.error, "the test");
        }

        if (run.result.error) {
            run.errorText = diagnostics.render(*run.result.error);

            if (m_outcome.timedOut) {
                run.result.error->text = run.errorText;
            }

            run.errorPlace = diagnostics.place(*run.result.error);
        }

        run.output = std::exchange(m_output, {});

        if (run.result.outcome != Result::Passed) {
            std::string log;
            {
                const std::lock_guard lock(m_outcome.logMutex);
                log = m_outcome.log;
            }
            session.saveFailure(log);
        }

        run.artifacts = session.artifacts();
        run.notes = session.notes();
        m_outcome.run = std::move(run);
    }

    // The error of a program that the watchdog stopped.
    void tellTimeout(embed::Error& error, const std::string& what) const
    {
        error.message =
            what + " did not finish in " + seconds(m_file.options.timeout) + " (real time, `--timeout`): stopped here";
        if (!error.diagnostics.empty()) {
            error.diagnostics.front().message = error.message;
        }
    }

    const TestedFile& m_file;
    embed::TestCase m_test;
    Outcome& m_outcome;
    Natives m_natives;
    GuiLibraryLoader m_libraries;
    std::unique_ptr<TestSession> m_session;
    std::string m_output;
};

// Stops the program of a test that takes too long, from a thread of its own: again and again, since what runs after the
// one stopped (another handler) may not end either.
class Watchdog
{
public:
    Watchdog(Application& application, Outcome& outcome, std::chrono::milliseconds timeout)
        : m_thread([this, &application, &outcome, timeout] {
            std::unique_lock lock(m_mutex);
            auto wait = timeout;

            while (!m_wake.wait_for(lock, wait, [this] { return m_done; })) {
                outcome.timedOut = true;
                application.interrupt();
                wait = std::chrono::milliseconds(200);
            }
        })
    {
    }

    ~Watchdog()
    {
        {
            const std::lock_guard lock(m_mutex);
            m_done = true;
        }
        m_wake.notify_all();
        m_thread.join();
    }

    Watchdog(const Watchdog&) = delete;
    Watchdog& operator=(const Watchdog&) = delete;

private:
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_done = false;
    std::thread m_thread;
};

void runTest(const TestedFile& file, const embed::TestCase& test, Outcome& outcome)
{
    auto logic = std::make_unique<TestLogic>(file, test, outcome);
    ApplicationOptions options;
    applyTestProfile(options, file.options.scale);
    options.gpu = file.options.gpu;
    // The watchdog comes first.
    options.headlessFrameTimeout = file.options.timeout + std::chrono::seconds(30);
    options.log = [&outcome](LogLevel level, std::string_view message) {
        constexpr std::string_view Names[] = {"info", "warning", "error"};
        const std::lock_guard lock(outcome.logMutex);
        outcome.log += std::string(Names[std::size_t(level)]) + ": " + std::string(message);

        if (!outcome.log.ends_with('\n')) {
            outcome.log += '\n';
        }
    };
    logic->configure(options.vm);
    Application application(std::move(options), std::move(logic));
    std::string error;

    if (application.start(error)) {
        const Watchdog watchdog(application, outcome, file.options.timeout);

        while (application.iterate()) {
        }
    }

    application.shutdown();

    if (!outcome.run && !outcome.error) {
        embed::Error ended;
        ended.message = "the application ended before the test `" + test.function + "`";

        if (!error.empty()) {
            ended.message = "cannot start the application: " + error;
        }

        ended.text = "error: " + ended.message + "\n" + outcome.log;
        outcome.error = std::move(ended);
    }
}

bool parseNumber(const std::string& text, float& value)
{
    // Not std::from_chars (window/commandline.cpp).
    if (text.empty()) {
        return false;
    }

    char* end = nullptr;
    value = std::strtof(text.c_str(), &end);
    return end == text.c_str() + text.size();
}

} // namespace

FileReport testFile(const std::string& file, const RunnerOptions& options)
{
    TestedFile tested{
        .name = file, .text = {}, .path = driver::pathFromUtf8(file), .options = options, .snapshots = {}};
    tested.colors = !options.json && options.colors.value_or(driver::defaultColors());

    try {
        tested.text = driver::readTextFile(tested.path);
    } catch (const std::runtime_error& error) {
        return ikizama::testing::unreadableFile(file, error.what());
    }

    FileReport report;
    report.file = file;
    std::vector<embed::TestCase> tests;
    {
        // Compiled here for its diagnostics and its tests.
        Natives natives;
        const GuiLibraryLoader libraries(driver::librarySearchPath(options.libraryPaths, tested.path),
                                         &natives.registry);
        embed::Options vmOptions;
        vmOptions.natives = &natives.registry;
        vmOptions.libraries = &libraries;
        embed::Vm vm(std::move(vmOptions));
        const core::compiler::FileModuleLoader loader;
        const auto program = vm.compile(tested.text, file, tested.path, loader);

        if (!program.ok()) {
            return ikizama::testing::failedCompilation(file, program.error());
        }

        report.warnings = ProgramDiagnostics(program.value(), tested.colors).warnings();

        for (auto& test : program.value().tests()) {
            if (options.selection.selects(test)) {
                tests.push_back(std::move(test));
            }
            else {
                ++report.skipped;
            }
        }

        tested.snapshots = embed::SnapshotFiles::forProgram(program.value(), {}, options.bless);
    }

    if (options.list) {
        report.tests = std::move(tests);
        report.skipped = 0;
        return report;
    }

    if (tested.snapshots) {
        tested.snapshots->setUpdateCommand("ikizama-gui test --bless");
    }

    for (const embed::TestCase& test : tests) {
        Outcome outcome;
        runTest(tested, test, outcome);

        if (report.runs.empty()) {
            // The same for each test.
            report.programOutput = std::move(outcome.programOutput);
        }

        if (outcome.run) {
            report.runs.push_back(*std::move(outcome.run));
        }

        if (outcome.error) {
            // The other tests would not start either.
            report.error = std::move(outcome.error);
            return report;
        }
    }

    if (tested.snapshots && report.skipped == 0) {
        report.unusedSnapshots = tested.snapshots->unused({".png"});
    }

    return report;
}

int runTests(const RunnerOptions& options)
{
    const bool colors = options.colors.value_or(driver::defaultColors());
    std::vector<FileReport> reports;

    for (const auto& file : ikizama::testing::testFiles(options.input)) {
        reports.push_back(testFile(file, options));
    }

    return ikizama::testing::printReports(
        std::cout, std::cerr, reports, {options.input, options.json, options.list, colors});
}

RunnerCommandLine parseRunnerArguments(std::span<const char* const> arguments)
{
    RunnerCommandLine result;
    RunnerOptions& options = result.options;
    const auto fail = [&result](std::string message) {
        result.error = std::move(message);
        return result;
    };

    for (std::size_t index = 0; index < arguments.size(); ++index) {
        std::string argument = arguments[index];

        if (argument == "--") {
            options.arguments.assign(arguments.begin() + std::ptrdiff_t(index) + 1, arguments.end());
            break;
        }

        if (!argument.starts_with("-") || argument == "-") {
            if (!options.input.empty()) {
                return fail("only one file or directory can be given (the arguments of the program go after `--`)");
            }

            options.input = argument;
            continue;
        }

        if (argument.starts_with("--allow-")) {
            try {
                if (driver::parsePermissionOption(argument, options.permissions)) {
                    continue;
                }
            } catch (const std::exception& error) {
                return fail(error.what());
            }

            return fail("unknown option " + argument);
        }

        if (argument == "-h" || argument == "--help") {
            options.help = true;
            continue;
        }

        if (argument == "--list") {
            options.list = true;
            continue;
        }

        if (argument == "--bless") {
            options.bless = true;
            continue;
        }

        if (argument == "--no-gpu") {
            options.gpu = false;
            continue;
        }

        // The options with a value, also written `--option=value`.
        std::optional<std::string> value;

        if (const std::size_t equals = argument.find('='); equals != std::string::npos) {
            value = argument.substr(equals + 1);
            argument.resize(equals);
        }

        constexpr std::string_view WithValue[] = {
            "--only", "--filter", "--format", "--color", "--scale", "--timeout", "--lib-path"};
        if (std::find(std::begin(WithValue), std::end(WithValue), argument) == std::end(WithValue)) {
            return fail("unknown option " + std::string(arguments[index]));
        }

        if (!value) {
            if (index + 1 >= arguments.size()) {
                return fail(argument + " needs a value");
            }

            value = arguments[++index];
        }

        if (value->empty()) {
            return fail(argument + " needs a value");
        }

        if (argument == "--only") {
            options.selection.only.push_back(*value);
        }
        else if (argument == "--filter") {
            options.selection.filter = *value;
        }
        else if (argument == "--format") {
            if (*value != "text" && *value != "json") {
                return fail("--format needs text or json");
            }

            options.json = *value == "json";
        }
        else if (argument == "--color") {
            try {
                options.colors = driver::colorsFromOption(*value);
            } catch (const std::exception& error) {
                return fail(error.what());
            }
        }
        else if (argument == "--scale") {
            if (!parseNumber(*value, options.scale) || !(options.scale >= 0.25f && options.scale <= 8.0f)) {
                return fail("--scale needs a number from 0.25 to 8");
            }
        }
        else if (argument == "--timeout") {
            float time = 0;

            if (!parseNumber(*value, time) || !(time >= 0.1f && time <= 86400.0f)) {
                return fail("--timeout needs a number of seconds, at least 0.1");
            }

            options.timeout = std::chrono::milliseconds(std::int64_t(double(time) * 1000 + 0.5));
        }
        else {
            options.libraryPaths.push_back(*value);
        }
    }

    if (!options.help && options.input.empty()) {
        return fail("test needs a file or a directory");
    }

    return result;
}

std::string runnerUsage(const std::string& program)
{
    return "Usage: " + program +
           " test [options] <app.iki | directory> [-- arguments...]\n"
           "\n"
           "Runs the tests (`#[test]` functions) of an application, or of every file of a directory that has some. Each\n"
           "test has an application of its own, without windows of the system and with a virtual time: the program runs,\n"
           "then the test uses it with `ui::test`. A failed test leaves the tree, the screenshots and the log of its\n"
           "application in <file>.failures/<test>/.\n"
           "\n"
           "Options:\n"
           "  --list                 the tests, without running them\n"
           "  --only <function>      only the test of this function (repeatable)\n"
           "  --filter <text>        only the tests whose name has the text\n"
           "  --bless                write the snapshots that are new or different, texts and images (also\n"
           "                         IKIZAMA_BLESS=1)\n"
           "  --format <format>      the report: text (default) or json\n"
           "  --scale <s>            the scale of the windows (2: twice the pixels of the logical size)\n"
           "  --no-gpu               do not draw: the images are not compared, the rest of the tests is the same\n"
           "  --timeout <seconds>    how long a test may take, in real time (default 60)\n"
           "  --lib-path <dir>       look for the compiled libraries (.ikl) the programs import in <dir> (repeatable)\n"
           "  --color <when>         colors of the report: auto (default), always, never\n"
           "  -h, --help             print this help and exit\n"
           "\n" +
           driver::PERMISSION_OPTIONS_USAGE +
           "\n"
           "Exit codes: 0 every test passed, 1 a file does not compile, 2 a test failed or a program stopped before its\n"
           "tests, 64 wrong command line, 66 file not readable.\n";
}

} // namespace ikizama::gui::apptest
