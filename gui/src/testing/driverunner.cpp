#include "testing/driverunner.h"

#include "module/frames.h"
#include "module/hotreload.h"

#include "module/libraries.h"
#include "module/uimodule.h"
#include "testing/appdriver.h"
#include "window/application.h"
#include "window/vmthread.h"

#include <ikizama/core/common/library.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/driver/exitcodes.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/embed.h>
#include <ikizama/testing/testreport.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <istream>
#include <memory>
#include <ostream>
#include <thread>
#include <utility>
#include <variant>

namespace ikizama::gui::apptest {

namespace common = core::common;
namespace driver = core::driver;
namespace json = core::common::json;

struct DrivenApplication::Channel
{
    struct Command
    {
        std::optional<DriveRequest> request;
        std::string error;
        Reply reply;
    };

    // False when it is closed: the command is not taken.
    bool push(Command& command)
    {
        {
            const std::lock_guard lock(mutex);

            if (closed) {
                return false;
            }

            commands.push_back(std::move(command));
        }
        changed.notify_all();
        return true;
    }
    // Closes it and gives the commands that wait.
    std::deque<Command> drain()
    {
        const std::lock_guard lock(mutex);
        closed = true;
        return std::exchange(commands, {});
    }
    void close()
    {
        {
            const std::lock_guard lock(mutex);
            closed = true;
        }
        changed.notify_all();
    }
    // The next command; nullopt when there is none and no more will come.
    std::optional<Command> next()
    {
        std::unique_lock lock(mutex);
        changed.wait(lock, [this] { return !commands.empty() || closed; });

        if (commands.empty()) {
            return std::nullopt;
        }

        Command command = std::move(commands.front());
        commands.pop_front();
        return command;
    }

    std::mutex mutex;
    std::condition_variable changed;
    std::deque<Command> commands;
    bool closed = false;
};

namespace {

// The exit code of the tools for an error of the program (driver/exitcodes.h).
int exitCodeOf(const embed::Error& error)
{
    switch (error.kind) {
        case embed::Error::Kind::Compile:
            return driver::EXIT_COMPILE_ERROR;
        case embed::Error::Kind::Load:
            return driver::EXIT_INVALID_BYTECODE;
        case embed::Error::Kind::Link:
            return driver::EXIT_LINK_ERROR;
        case embed::Error::Kind::Exit:
            return error.exitCode;
        default:
            return driver::EXIT_RUNTIME_ERROR;
    }
}

std::vector<std::string> linesOf(const std::string& text)
{
    std::vector<std::string> lines;
    std::size_t start = 0;

    while (start < text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }

    return lines;
}

// Stops the script of a command that takes too long, from a thread of its own (again and again: what runs after the
// one stopped may not end either).
class Watchdog
{
public:
    Watchdog(VmThread& vm, std::chrono::milliseconds timeout)
        : m_timeout(timeout)
        , m_thread([this, &vm] {
            std::unique_lock lock(m_mutex);

            while (!m_done) {
                if (!m_armed) {
                    m_changed.wait(lock);
                    continue;
                }

                const auto generation = m_generation;
                const auto deadline = m_deadline;

                if (m_changed.wait_until(lock, deadline, [&] { return m_done || m_generation != generation; })) {
                    continue;
                }

                vm.interrupt();
                m_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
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
        m_changed.notify_all();
        m_thread.join();
    }
    Watchdog(const Watchdog&) = delete;
    Watchdog& operator=(const Watchdog&) = delete;

    void arm()
    {
        {
            const std::lock_guard lock(m_mutex);
            m_armed = true;
            ++m_generation;
            m_deadline = std::chrono::steady_clock::now() + m_timeout;
        }
        m_changed.notify_all();
    }
    void disarm()
    {
        {
            const std::lock_guard lock(m_mutex);
            m_armed = false;
            ++m_generation;
        }
        m_changed.notify_all();
    }

private:
    std::chrono::milliseconds m_timeout;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    bool m_done = false;
    bool m_armed = false;
    std::uint64_t m_generation = 0;
    std::chrono::steady_clock::time_point m_deadline;
    std::thread m_thread;
};

// The natives of the program: the standard library and the module ui.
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

// The messages of the application, before and while the session exists (any thread).
struct Messages
{
    void add(LogLevel level, std::string_view text)
    {
        const std::lock_guard lock(mutex);

        if (session != nullptr) {
            session->message(level, text);
        }
        else {
            early.emplace_back(level, std::string(text));
        }
    }
    void attach(DriveSession* attached)
    {
        const std::lock_guard lock(mutex);
        session = attached;

        if (session != nullptr) {
            for (const auto& [level, text] : early) {
                session->message(level, text);
            }

            early.clear();
        }
    }

    std::mutex mutex;
    DriveSession* session = nullptr;
    std::vector<std::pair<LogLevel, std::string>> early;
};

class DriveLogic : public Logic
{
public:
    DriveLogic(const DriveOptions& options,
               DrivenApplication::Channel& channel,
               DrivenApplication::Reply onStarted,
               Messages& messages,
               int& exitCode)
        : m_options(options)
        , m_channel(channel)
        , m_onStarted(std::move(onStarted))
        , m_messages(messages)
        , m_exitCode(exitCode)
        , m_path(driver::pathFromUtf8(options.program))
        , m_libraries(driver::librarySearchPath(options.libraryPaths, m_path), &m_natives.registry)
    {
    }

    // U37: the frames are always followed, for `frames`.
    [[nodiscard]] const std::shared_ptr<FrameRecorder>& frames() const
    {
        return m_frames;
    }

    void configure(embed::Options& options)
    {
        options.natives = &m_natives.registry;
        options.libraries = &m_libraries;
        options.permissions = m_options.permissions;
        options.arguments = m_options.arguments;
        options.onOutput = [this](std::string_view text) {
            if (m_session) {
                m_session->output(text);
            }
            else {
                m_early += text;
            }
        };
        options.onErrorOutput = options.onOutput;
    }

    void start(VmThread& thread) override
    {
        Watchdog watchdog(thread, m_options.timeout);
        m_exitCode = run(thread, watchdog);
        thread.quit(m_exitCode);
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
        m_reload.reset();
        m_messages.attach(nullptr);
        m_natives.module.setDriver(nullptr);
        m_natives.module.detach();
        m_session.reset();
    }

private:
    int run(VmThread& thread, Watchdog& watchdog)
    {
        embed::Vm& vm = thread.vm();
        UiModule& module = m_natives.module;
        module.setFrames(m_frames);
        module.attach(vm, &thread);
        module.setResourceFolderOf(m_path);
        m_session = std::make_unique<DriveSession>(thread);
        m_session->output(std::exchange(m_early, {}));
        m_session->setFrames(m_frames);
        m_messages.attach(m_session.get());
        module.setDriver(&m_session->driver());
        module.setOnError([this](const embed::Error& error) { m_session->driver().reportError(error); });

        const auto failed = [&](const embed::Error& error) {
            DriveResponse response;
            response.ok = false;
            response.code = error.code.empty() ? "U0008" : error.code;
            response.message = error.message;

            if (error.kind == embed::Error::Kind::Exit) {
                response.ok = true;
                response.message = "the program called `os::exit(" + std::to_string(error.exitCode) + ")`";
            }
            else {
                response.lines = linesOf(error.text);
            }

            response.output = m_session->takeOutput();
            response.exitCode = exitCodeOf(error);
            m_onStarted(response);
            return exitCodeOf(error);
        };

        watchdog.arm();
        std::optional<embed::Program> program;

        if (m_path.extension() == ".ikb") {
            auto loaded = vm.loadFile(m_path);

            if (!loaded.ok()) {
                return failed(loaded.error());
            }

            program = std::move(loaded.value());
        }
        else {
            std::string text;

            try {
                text = driver::readTextFile(m_path);
            } catch (const std::exception& error) {
                embed::Error unreadable;
                unreadable.kind = embed::Error::Kind::Load;
                unreadable.message = error.what();
                unreadable.text = std::string("error: ") + error.what() + "\n";
                failed(unreadable);
                return driver::EXIT_NO_INPUT;
            }

            // U31: the files it reads are remembered, for `reload` and --watch.
            m_reload = std::make_unique<HotReload>(
                module, thread, HotReload::Options{.path = m_path, .name = m_options.program, .loader = nullptr});
            auto compiled = m_reload->compile();

            if (!compiled.ok()) {
                return failed(compiled.error());
            }

            program = std::move(compiled.value());
            m_session->setReload([this] {
                auto report = m_reload->reload();

                if (report.kind == ReloadReport::Kind::None) {
                    report = m_reload->reload(true);
                }

                if (m_reload->confirmPending()) {
                    (void)m_reload->confirm();
                }

                return report;
            });
        }

        const std::string warnings = ikizama::testing::ProgramDiagnostics(*program, false).warnings();
        auto ran = module.run(*program);
        watchdog.disarm();
        vm.cancelInterrupt();

        if (!ran.ok()) {
            return failed(ran.error());
        }

        if (m_reload) {
            m_reload->started(*program);
        }

        module.setRecordingWrites(true);

        DriveResponse started = m_session->start();

        if (!warnings.empty()) {
            started.messages.insert(started.messages.begin(), warnings);
        }

        m_onStarted(started);

        if (started.exitCode) {
            return *started.exitCode;
        }

        while (auto command = m_channel.next()) {
            DriveResponse response;

            if (!command->request) {
                response.ok = false;
                response.code = "U0007";
                response.message = command->error;
            }
            else {
                watchdog.arm();
                // U31: the changes of the files first.
                ReloadReport report;

                if (m_options.watch && m_reload && command->request->command != "reload") {
                    report = m_reload->reload();

                    if (m_reload->confirmPending()) {
                        if (const auto confirmed = m_reload->confirm(); confirmed.kind != ReloadReport::Kind::None) {
                            report = confirmed;
                        }
                    }

                    if (report.kind != ReloadReport::Kind::None) {
                        m_session->driver().settle();
                    }
                }

                response = m_session->execute(*command->request);

                if (report.kind == ReloadReport::Kind::Failed) {
                    response.reload.push_back(report.errors);
                }

                if (report.kind != ReloadReport::Kind::None) {
                    response.reload.push_back(report.summary());
                }

                watchdog.disarm();
                // An interruption that no code of the program has met (a long time advanced) is not for the next command.
                vm.cancelInterrupt();
            }

            command->reply(response);

            if (response.exitCode) {
                return *response.exitCode;
            }
        }

        return m_session->driver().quitCode().value_or(0);
    }

    const DriveOptions& m_options;
    DrivenApplication::Channel& m_channel;
    DrivenApplication::Reply m_onStarted;
    Messages& m_messages;
    int& m_exitCode;
    std::filesystem::path m_path;
    Natives m_natives;
    GuiLibraryLoader m_libraries;
    std::unique_ptr<DriveSession> m_session;
    std::unique_ptr<HotReload> m_reload;
    std::string m_early;
    std::shared_ptr<FrameRecorder> m_frames = std::make_shared<FrameRecorder>();
};

std::string relativePath(const std::string& program, const std::string& testFile)
{
    const auto from = std::filesystem::absolute(driver::pathFromUtf8(testFile)).parent_path();
    const auto to = std::filesystem::absolute(driver::pathFromUtf8(program));
    std::error_code error;
    auto relative = std::filesystem::relative(to, from, error);

    if (error || relative.empty()) {
        relative = to;
    }

    const auto generic = relative.generic_u8string();
    return std::string(generic.begin(), generic.end());
}

} // namespace

DrivenApplication::DrivenApplication(DriveOptions options, Reply onStarted)
    : m_options(std::move(options))
    , m_onStarted(std::move(onStarted))
    , m_channel(std::make_shared<Channel>())
{
}

DrivenApplication::~DrivenApplication()
{
    close();
}

namespace {

// The answer to a command that comes after the end of the application.
DriveResponse ended()
{
    DriveResponse response;
    response.ok = false;
    response.code = "U0008";
    response.message = "the application has ended";
    return response;
}

} // namespace

void DrivenApplication::submit(std::optional<DriveRequest> request, std::string error, Reply reply)
{
    Channel::Command command{std::move(request), std::move(error), std::move(reply)};

    if (!m_channel->push(command)) {
        command.reply(ended());
    }
}

void DrivenApplication::close()
{
    m_channel->close();
}

int DrivenApplication::run()
{
    Messages messages;
    int exitCode = 0;
    auto logic = std::make_unique<DriveLogic>(m_options, *m_channel, m_onStarted, messages, exitCode);
    ApplicationOptions options;
    applyTestProfile(options, m_options.scale);
    options.fonts.systemFonts = m_options.systemFonts;
    options.gpu = m_options.gpu;
    // The application waits for its commands as long as they take to come.
    options.headlessFrameTimeout = std::chrono::milliseconds(0);
    options.log = [&messages](LogLevel level, std::string_view message) {
        messages.add(level, message);
    };
    // --window: the windows shown; closing one ends the session.
    options.headlessMirror = m_options.window;
    options.onMirrorClosed = [channel = m_channel] {
        channel->close();
    };
    logic->configure(options.vm);
    options.profile.watch = logic->frames();
    Application application(std::move(options), std::move(logic));
    std::string error;

    if (!application.start(error)) {
        DriveResponse response;
        response.ok = false;
        response.code = "U0008";
        response.message = "cannot start the application: " + error;
        response.exitCode = 1;
        m_onStarted(response);

        for (Channel::Command& command : m_channel->drain()) {
            command.reply(ended());
        }

        return 1;
    }

    while (application.iterate()) {
    }

    application.shutdown();

    for (Channel::Command& command : m_channel->drain()) {
        command.reply(ended());
    }

    return exitCode;
}

std::string testFromCommands(const std::vector<DriveRequest>& requests,
                             const std::string& program,
                             const std::string& testFile,
                             const std::string& commandLine)
{
    std::string body;

    for (const DriveRequest& request : requests) {
        if (const auto statement = driveStatement(request)) {
            for (const std::string& line : linesOf(*statement)) {
                body += "    " + line + "\n";
            }
        }
    }

    std::string stem = driver::pathToUtf8(driver::pathFromUtf8(testFile).stem());
    std::replace_if(
        stem.begin(), stem.end(), [](unsigned char c) { return std::isalnum(c) == 0 && c != '_' && c != '-'; }, '_');
    return "// Written by `" + commandLine + "`: the commands of the session as a test (docs/testing.md).\n" +
           "import ui;\nimport \"" + relativePath(program, testFile) + "\" as app;\n\n#[test]\nfun recorded() {\n" +
           body + "    ui::test::snapshotTree(\"" + stem + "\");\n}\n";
}

int runDrive(const DriveOptions& options, std::istream& in, std::ostream& out, std::ostream& err)
{
    const bool transcript = !options.script.empty();
    std::mutex outputMutex;
    std::vector<DriveRequest> done;
    bool failed = false;
    bool startFailed = false;
    const auto write = [&](const DriveResponse& response, const json::Value& id, const std::string& line) {
        const std::lock_guard lock(outputMutex);

        if (options.json) {
            out << formatDriveJson(response, id).dump() << "\n";
        }
        else {
            if (transcript && !line.empty()) {
                out << "> " << line << "\n";
            }

            out << formatDriveText(response);
        }

        out.flush();
    };
    DrivenApplication application(options, [&](const DriveResponse& response) {
        if (!response.ok) {
            startFailed = true;
            // The diagnostics as the tools print them.
            const std::lock_guard lock(outputMutex);

            for (const std::string& line : response.lines) {
                err << line << "\n";
            }

            err.flush();
        }

        DriveResponse shown = response;
        shown.lines.clear();

        if (response.ok) {
            shown.lines = response.lines;
        }

        write(shown, {}, {});
    });

    const auto submit = [&](const std::string& line) {
        std::string error;
        std::optional<DriveRequest> request;
        json::Value id;

        if (options.json && line.find_first_not_of(" \t\r") != std::string::npos &&
            line[line.find_first_not_of(" \t\r")] == '{') {
            try {
                const json::Value value = json::parse(line);

                if (const json::Value* member = value.find("id"); member != nullptr) {
                    id = *member;
                }

                request = parseDriveJson(value, error);
            } catch (const json::ParseError& parseError) {
                error = std::string("not JSON: ") + parseError.what();
            }
        }
        else {
            request = parseDriveLine(line, error);
        }

        if (request && request->command.empty()) {
            // A comment or an empty line: in the transcript as it is.
            if (transcript && !options.json) {
                const std::lock_guard lock(outputMutex);
                out << line << "\n";
            }

            return;
        }

        application.submit(request, error, [&, id, line, request](const DriveResponse& response) {
            if (response.ok && request) {
                done.push_back(*request);
            }

            failed = failed || !response.ok;
            write(response, id, line);
        });
    };

    std::thread reader;

    if (transcript) {
        std::ifstream file(driver::pathFromUtf8(options.script), std::ios::binary);

        if (!file) {
            err << "error: cannot read '" << options.script << "'\n";
            return driver::EXIT_NO_INPUT;
        }

        std::string line;

        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            submit(line);
        }

        application.close();
    }
    else {
        reader = std::thread([&] {
            std::string line;

            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }

                submit(line);
            }

            application.close();
        });
    }

    const int exitCode = application.run();
    application.close();

    if (reader.joinable()) {
        // The reader waits for a line that may never come: the process ends anyway.
        reader.detach();
    }

    if (startFailed) {
        return exitCode;
    }

    if (!options.toTest.empty()) {
        if (failed) {
            err << "error: no test written: a command failed\n";
            return driver::EXIT_RUNTIME_ERROR;
        }

        std::string commandLine =
            "ikizama-gui drive " + options.program + " --script " + options.script + " --to-test " + options.toTest;
        std::ofstream file(driver::pathFromUtf8(options.toTest), std::ios::binary);
        file << testFromCommands(done, options.program, options.toTest, commandLine);

        if (!file) {
            err << "error: cannot write '" << options.toTest << "'\n";
            return driver::EXIT_CANNOT_CREATE;
        }
    }

    if (exitCode != 0) {
        return exitCode;
    }

    return transcript && failed ? driver::EXIT_RUNTIME_ERROR : driver::EXIT_OK;
}

DriveCommandLine parseDriveArguments(std::span<const char* const> arguments)
{
    DriveCommandLine result;
    DriveOptions& options = result.options;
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
            if (!options.program.empty()) {
                return fail("only one program can be given (its arguments go after `--`)");
            }

            options.program = argument;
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

        if (argument == "--json") {
            options.json = true;
            continue;
        }

        if (argument == "--window") {
            options.window = true;
            continue;
        }

        if (argument == "--system-fonts") {
            options.systemFonts = true;
            continue;
        }

        if (argument == "--no-gpu") {
            options.gpu = false;
            continue;
        }

        if (argument == "--watch") {
            options.watch = true;
            continue;
        }

        std::optional<std::string> value;

        if (const std::size_t equals = argument.find('='); equals != std::string::npos) {
            value = argument.substr(equals + 1);
            argument.resize(equals);
        }

        constexpr std::string_view WithValue[] = {"--script", "--to-test", "--scale", "--timeout", "--lib-path"};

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

        char* end = nullptr;

        if (argument == "--script") {
            options.script = *value;
        }
        else if (argument == "--to-test") {
            options.toTest = *value;
        }
        else if (argument == "--scale") {
            options.scale = std::strtof(value->c_str(), &end);

            if (end != value->c_str() + value->size() || !(options.scale >= 0.25f && options.scale <= 8.0f)) {
                return fail("--scale needs a number from 0.25 to 8");
            }
        }
        else if (argument == "--timeout") {
            const float seconds = std::strtof(value->c_str(), &end);

            if (end != value->c_str() + value->size() || !(seconds >= 0.1f && seconds <= 86400.0f)) {
                return fail("--timeout needs a number of seconds, at least 0.1");
            }

            options.timeout = std::chrono::milliseconds(std::int64_t(double(seconds) * 1000 + 0.5));
        }
        else {
            options.libraryPaths.push_back(*value);
        }
    }

    if (options.help) {
        return result;
    }

    if (options.program.empty()) {
        return fail("drive needs a program");
    }

    if (!options.toTest.empty() && options.script.empty()) {
        return fail("--to-test writes the commands of a --script");
    }

    if (options.window && !options.gpu) {
        return fail("--window needs the GPU");
    }

    return result;
}

std::string driveUsage(const std::string& program)
{
    std::string commands;

    for (const DriveCommandHelp& help : driveCommands()) {
        commands += "  " + std::string(help.usage) + "\n      " + std::string(help.description) + "\n";
    }

    return "Usage: " + program +
           " drive [options] <app.iki | app.ikb> [-- arguments...]\n"
           "\n"
           "Runs the application without windows of the system and with a virtual time, driven by commands: a line at a\n"
           "time on stdin, an answer for each on stdout, which ends with an empty line. The time passes only when a\n"
           "command lets it, so a session gives the same answers every time.\n"
           "\n"
           "Options:\n"
           "  --script <file>        the commands of the file; prints the transcript (each command after `> `)\n"
           "  --to-test <file.iki>   with --script: writes its commands as a test of `ikizama-gui test`\n"
           "  --json                 answers as JSON lines; a command is a line of text or a JSON object\n"
           "  --window               shows the windows on the screen while they are driven\n"
           "  --scale <s>            the scale of the windows (2: twice the pixels of the logical size)\n"
           "  --no-gpu               no screenshots, as on a machine without a GPU\n"
           "  --watch                the files of the program are read again before each command: a change is applied\n"
           "                         (the answer tells how), the state of the application kept\n"
           "  --system-fonts         the fonts of the system too, not only the embedded one (the texts in other scripts; the\n"
           "                         result depends on the machine)\n"
           "  --timeout <seconds>    how long a command may take, in real time (default 60)\n"
           "  --lib-path <dir>       look for the compiled libraries (.ikl) the program imports in <dir> (repeatable)\n"
           "  -h, --help             print this help and exit\n"
           "\n" +
           driver::PERMISSION_OPTIONS_USAGE +
           "\n"
           "Commands (a selector names an item as in the tests: `button \"Save\"`, `#total`, `@12`):\n" +
           commands +
           "\n"
           "Exit codes: 0, or the code of the application when it quits by itself; 1 the program does not compile, 2 its\n"
           "top level failed or a command of a script failed, 64 wrong command line, 66 file not readable.\n";
}

} // namespace ikizama::gui::apptest
