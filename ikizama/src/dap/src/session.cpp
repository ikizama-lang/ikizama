#include <ikizama/dap/session.h>

#include <ikizama/core/common/library.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/driver/exitcodes.h>
#include <ikizama/core/driver/limits.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/debugger.h>
#include <ikizama/embed.h>
#include <ikizama/project/builder.h>
#include <ikizama/project/sources.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <iomanip>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>

namespace ikizama {
namespace dap {

namespace json = ::ikizama::core::common::json;
namespace common = ::ikizama::core::common;
using embed::Debugger;

namespace {

// The program runs on one thread.
constexpr int THREAD_ID = 1;

// An error of a request: its message goes to the client.
struct RequestError
{
    std::string message;
};

// The requests answered while the program is stopped, on its thread.
bool needsStoppedProgram(const std::string& command)
{
    return command == "stackTrace" || command == "scopes" || command == "variables" || command == "evaluate" ||
           command == "setVariable" || command == "exceptionInfo" || command == "continue" || command == "next" ||
           command == "stepIn" || command == "stepOut" || command == "restartFrame" || command == "applyChanges" ||
           command == "memory";
}

std::optional<Debugger::Resume> resumeOf(const std::string& command)
{
    if (command == "continue") {
        return Debugger::Resume::Continue;
    }

    if (command == "next") {
        return Debugger::Resume::StepOver;
    }

    if (command == "stepIn") {
        return Debugger::Resume::StepIn;
    }

    if (command == "stepOut") {
        return Debugger::Resume::StepOut;
    }

    return std::nullopt;
}

const char* reasonName(Debugger::StopReason reason)
{
    switch (reason) {
        case Debugger::StopReason::Entry:
            return "entry";
        case Debugger::StopReason::Breakpoint:
            return "breakpoint";
        case Debugger::StopReason::Step:
            return "step";
        case Debugger::StopReason::Pause:
            return "pause";
        case Debugger::StopReason::Error:
            return "exception";
        case Debugger::StopReason::Restart:
            return "restart";
    }

    return "step";
}

std::filesystem::path pathOf(const std::string& text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::string textOf(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

// T85: the limits of a `launch`: numbers, the memory also as the option of the command line ("64M").
core::driver::RunLimits limitsOf(const json::Value& arguments)
{
    core::driver::RunLimits limits;
    // The text of a number as the options take it (at most three decimals).
    const auto text = [&](const char* name) {
        const auto& value = arguments[name];

        if (value.isString()) {
            return value.asString();
        }

        const auto number = value.asDouble();
        std::ostringstream out;
        out << std::fixed << std::setprecision(number == std::floor(number) ? 0 : 3) << number;
        return out.str();
    };

    try {
        if (!arguments["maxSteps"].isNull()) {
            core::driver::setMaxSteps(limits, text("maxSteps"));
        }

        if (!arguments["maxMemory"].isNull()) {
            core::driver::setMaxMemory(limits, text("maxMemory"));
        }

        if (!arguments["timeout"].isNull()) {
            core::driver::setTimeout(limits, text("timeout"));
        }
    } catch (const core::driver::UsageError& error) {
        throw RequestError{std::string("launch: ") + error.what()};
    }

    return limits;
}

json::Value variableJson(const Debugger::Variable& variable)
{
    return json::Value::makeObject({{"name", variable.name},
                                    {"value", variable.value},
                                    {"type", variable.type},
                                    {"variablesReference", variable.reference}});
}

} // namespace

class Session::Impl
{
public:
    Impl(Send send, Options options) : m_send(std::move(send)), m_options(std::move(options))
    {
    }

    ~Impl()
    {
        stopProgram();
    }

    void handle(const json::Value& message);
    [[nodiscard]] bool finished() const
    {
        const std::lock_guard lock(m_mutex);
        return m_finished;
    }
    void waitQuiet() const
    {
        std::unique_lock lock(m_mutex);
        m_changed.wait(lock, [&] { return m_queue.empty() && !m_busy && m_state != State::Running; });
    }

private:
    enum class State {
        NotStarted,
        Running,
        Stopped,
        Ended
    };

    void send(json::Value message);
    void respond(const json::Value& request, json::Value body = nullptr);
    void respondError(const json::Value& request, const std::string& message);
    void event(const std::string& name, json::Value body = nullptr);
    void output(const std::string& category, const std::string& text);

    // On the thread of handle().
    void dispatch(const json::Value& request);
    json::Value initialize(const json::Value& arguments);
    void launch(const json::Value& request);
    // T77c: the project of a `target`: its libraries built, their loader and the main file of the target.
    std::filesystem::path prepareTarget(const json::Value& arguments,
                                        const common::NativeRegistry* natives,
                                        std::vector<std::filesystem::path> libraryPaths);
    json::Value setBreakpoints(const json::Value& arguments);
    // Responds to configurationDone, then runs the program.
    void startProgram(const json::Value& request);
    void stopProgram();

    // On the thread of the program.
    void run();
    // T94: the profile of the memory (`"memory": true`).
    void startMemory();
    void endMemory();
    Debugger::Resume stopped(const Debugger::Stop& stop);
    // The response of a request while the program is stopped; the way it goes on for the ones that resume it.
    std::optional<Debugger::Resume> answerStopped(const json::Value& request);
    json::Value stackTrace(const json::Value& arguments);
    json::Value evaluate(const json::Value& arguments);
    // T53b: the program compiled again from its files replaces the running one (Vm::reload()).
    json::Value applyChanges();

    // DAP lines and columns start at 1 unless the client says otherwise.
    [[nodiscard]] int clientLine(int line) const
    {
        return line - (m_linesStartAt1 ? 0 : 1);
    }
    [[nodiscard]] int clientColumn(int column) const
    {
        return column - (m_columnsStartAt1 ? 0 : 1);
    }
    [[nodiscard]] json::Value sourceJson(const Debugger::Location& location) const;

    Send m_send;
    Options m_options;
    std::mutex m_sendMutex;
    std::int64_t m_sequence = 0;

    bool m_initialized = false;
    bool m_linesStartAt1 = true;
    bool m_columnsStartAt1 = true;
    bool m_stopOnEntry = false;
    bool m_memory = false;

    // T77c: of the target debugged: before the loader, which refers to it.
    std::unique_ptr<const project::Project> m_project;
    std::unique_ptr<common::LibraryLoader> m_libraries;
    std::unique_ptr<embed::Vm> m_vm;
    std::unique_ptr<Debugger> m_debugger;
    std::optional<embed::Program> m_program;
    // T85: the `timeout` of the launch, paused while the program is stopped. After the VM, which it interrupts.
    std::unique_ptr<core::driver::Watchdog> m_watchdog;
    std::filesystem::path m_programPath;
    // The evaluations of the debugger compile the program on this thread: not the small stack that macOS gives to a
    // std::thread.
    std::optional<common::platform::Thread> m_runner;

    mutable std::mutex m_mutex;
    mutable std::condition_variable m_changed;
    State m_state = State::NotStarted;
    // The requests for the stopped program, and whether one is being answered.
    std::deque<json::Value> m_queue;
    bool m_busy = false;
    bool m_terminating = false;
    bool m_finished = false;
    std::optional<Debugger::Stop> m_stop;
};

void Session::Impl::send(json::Value message)
{
    const std::lock_guard lock(m_sendMutex);
    message.set("seq", ++m_sequence);
    m_send(message);
}

void Session::Impl::respond(const json::Value& request, json::Value body)
{
    auto message = json::Value::makeObject({{"type", "response"},
                                            {"request_seq", request["seq"].asInteger()},
                                            {"success", true},
                                            {"command", request["command"].asString()}});
    if (!body.isNull()) {
        message.set("body", std::move(body));
    }

    send(std::move(message));
}

void Session::Impl::respondError(const json::Value& request, const std::string& text)
{
    send(json::Value::makeObject(
        {{"type", "response"},
         {"request_seq", request["seq"].asInteger()},
         {"success", false},
         {"command", request["command"].asString()},
         {"message", text},
         {"body",
          json::Value::makeObject(
              {{"error", json::Value::makeObject({{"id", 1}, {"format", text}, {"showUser", false}})}})}}));
}

void Session::Impl::event(const std::string& name, json::Value body)
{
    auto message = json::Value::makeObject({{"type", "event"}, {"event", name}});

    if (!body.isNull()) {
        message.set("body", std::move(body));
    }

    send(std::move(message));
}

void Session::Impl::output(const std::string& category, const std::string& text)
{
    event("output", json::Value::makeObject({{"category", category}, {"output", text}}));
}

void Session::Impl::handle(const json::Value& message)
{
    if (message["type"].asString() != "request" || !message["command"].isString()) {
        return; // a response or an event of the client: none is expected
    }

    const auto& command = message["command"].asString();

    try {
        if (needsStoppedProgram(command)) {
            {
                const std::lock_guard lock(m_mutex);

                if (m_state == State::Stopped && !m_terminating) {
                    m_queue.push_back(message);
                    m_changed.notify_all();
                    return;
                }
            }

            if (command == "evaluate") {
                throw RequestError{"the program must be paused to evaluate an expression"};
            }

            if (command == "applyChanges") {
                throw RequestError{"pause the program to apply the changes"};
            }

            throw RequestError{"the program is not paused"};
        }

        dispatch(message);
    } catch (const RequestError& error) {
        respondError(message, error.message);
    } catch (const std::exception& error) {
        respondError(message, std::string("internal error: ") + error.what());
    }
}

void Session::Impl::dispatch(const json::Value& request)
{
    const auto& command = request["command"].asString();
    const auto& arguments = request["arguments"];

    if (command == "initialize") {
        respond(request, initialize(arguments));
        return;
    }

    if (!m_initialized) {
        throw RequestError{"the adapter is not initialized"};
    }

    if (command == "launch") {
        launch(request);
    }
    else if (command == "attach") {
        throw RequestError{"ikizama-dap only launches programs"};
    }
    else if (command == "setBreakpoints") {
        respond(request, setBreakpoints(arguments));
    }
    else if (command == "setExceptionBreakpoints") {
        if (!m_debugger) {
            throw RequestError{"no program is launched"};
        }

        auto filter = Debugger::ErrorFilter::None;

        for (const auto& name : arguments["filters"].asArray()) {
            if (name.asString() == "all") {
                filter = Debugger::ErrorFilter::All;
            }
            else if (name.asString() == "uncaught" && filter == Debugger::ErrorFilter::None) {
                filter = Debugger::ErrorFilter::Uncaught;
            }
        }

        m_debugger->setErrorFilter(filter);
        respond(request);
    }
    else if (command == "configurationDone") {
        if (!m_program) {
            throw RequestError{"no program is launched"};
        }

        startProgram(request);
    }
    else if (command == "threads") {
        respond(request,
                json::Value::makeObject(
                    {{"threads",
                      json::Value::makeArray({json::Value::makeObject({{"id", THREAD_ID}, {"name", "main"}})})}}));
    }
    else if (command == "pause") {
        if (!m_debugger) {
            throw RequestError{"no program is launched"};
        }

        respond(request);
        m_debugger->pause();
    }
    else if (command == "terminate") {
        stopProgram();
        respond(request);
    }
    else if (command == "disconnect") {
        stopProgram();
        respond(request);
        const std::lock_guard lock(m_mutex);
        m_finished = true;
    }
    else {
        throw RequestError{"unknown request " + command};
    }
}

json::Value Session::Impl::initialize(const json::Value& arguments)
{
    if (m_initialized) {
        throw RequestError{"the adapter is already initialized"};
    }

    m_initialized = true;
    m_linesStartAt1 = arguments["linesStartAt1"].asBool(true);
    m_columnsStartAt1 = arguments["columnsStartAt1"].asBool(true);
    return json::Value::makeObject(
        {{"supportsConfigurationDoneRequest", true},
         {"supportsConditionalBreakpoints", true},
         {"supportsHitConditionalBreakpoints", true},
         {"supportsLogPoints", true},
         {"supportsEvaluateForHovers", true},
         {"supportsSetVariable", true},
         {"supportsExceptionInfoRequest", true},
         {"supportsTerminateRequest", true},
         {"supportsRestartFrame", true},
         {"exceptionBreakpointFilters",
          json::Value::makeArray(
              {json::Value::makeObject({{"filter", "uncaught"},
                                        {"label", "Uncaught errors"},
                                        {"description", "Stop at the runtime errors that no `try` catches"},
                                        {"default", true}}),
               json::Value::makeObject({{"filter", "all"},
                                        {"label", "All errors"},
                                        {"description", "Stop at every runtime error, also the ones a `try` catches"},
                                        {"default", false}})})}});
}

void Session::Impl::launch(const json::Value& request)
{
    if (m_vm) {
        throw RequestError{"a program is already launched"};
    }

    const auto& arguments = request["arguments"];
    const auto& program = arguments["program"].asString();
    const auto isTarget = arguments["target"].isString();

    if (program.empty() && !isTarget) {
        throw RequestError{
            "launch: the program to debug is missing (\"program\": the path of a .iki file, or "
            "\"target\": an executable of a project)"};
    }

    if (!program.empty() && isTarget) {
        throw RequestError{"launch: either a \"program\" or a \"target\", not both"};
    }

    m_stopOnEntry = arguments["stopOnEntry"].asBool(false);

    auto libraryPaths = m_options.libraryPaths;

    if (arguments["libPaths"].isArray()) {
        std::vector<std::filesystem::path> paths;

        for (const auto& path : arguments["libPaths"].asArray()) {
            paths.push_back(pathOf(path.asString()));
        }

        libraryPaths.insert(libraryPaths.begin(), paths.begin(), paths.end());
    }

    const auto* natives = m_options.natives ? m_options.natives : &core::stdlib::standardLibrary();

    if (isTarget) {
        m_programPath = prepareTarget(arguments, natives, std::move(libraryPaths));
    }
    else {
        m_programPath = pathOf(program);
        // The directory of the program first (driver::librarySearchPath()).
        libraryPaths.insert(libraryPaths.begin(), core::driver::programDirectory(m_programPath));
        m_libraries = m_options.libraries
                          ? m_options.libraries(std::move(libraryPaths))
                          : std::make_unique<common::FileLibraryLoader>(std::move(libraryPaths), natives);
    }

    embed::Options options;
    options.permissions = m_options.permissions;

    if (arguments["permissions"].isArray()) {
        for (const auto& option : arguments["permissions"].asArray()) {
            try {
                if (!options.permissions.parseOption(option.asString())) {
                    throw std::invalid_argument("unknown option " + option.asString());
                }
            } catch (const std::invalid_argument& error) {
                throw RequestError{std::string("launch: permissions: ") + error.what()};
            }
        }
    }

    // T71.
    if (arguments["deterministic"].asBool(false)) {
        auto& deterministic = options.deterministic.emplace();

        try {
            if (arguments["now"].isString()) {
                core::driver::setDeterministicNow(deterministic, arguments["now"].asString());
            }

            if (arguments["seed"].isNumber()) {
                core::driver::setDeterministicSeed(deterministic, std::to_string(arguments["seed"].asInteger(0)));
            }
        } catch (const core::driver::UsageError& error) {
            throw RequestError{std::string("launch: ") + error.what()};
        }
    }

    // T44b: the arguments of the program (os::args()).
    if (arguments["args"].isArray()) {
        for (const auto& argument : arguments["args"].asArray()) {
            if (!argument.isString()) {
                throw RequestError{"launch: args: the arguments of the program are strings"};
            }

            options.arguments.push_back(argument.asString());
        }
    }

    const auto limits = limitsOf(arguments);
    options.stepLimit = limits.steps;
    options.memoryLimit = limits.memory;

    options.natives = natives;
    options.libraries = m_libraries.get();
    options.compilerOptions = m_options.compilerOptions;

    for (const auto* category : {"stdout", "stderr"}) {
        auto& callback = std::string_view(category) == "stdout" ? options.onOutput : options.onErrorOutput;
        callback = [this, category](std::string_view text) {
            {
                const std::lock_guard lock(m_mutex);

                if (m_terminating) {
                    return;
                }
            }
            output(category, std::string(text));
        };
    }

    m_vm = std::make_unique<embed::Vm>(std::move(options));

    if (m_options.prepare) {
        m_options.prepare(*m_vm);
    }

    auto compiled = m_vm->compileFile(m_programPath);

    if (!compiled) {
        output("stderr", compiled.error().text);
        m_vm.reset();
        throw RequestError{compiled.error().kind == embed::Error::Kind::Compile ? "the program has errors"
                                                                                : compiled.error().message};
    }

    m_program = std::move(compiled.value());
    m_memory = arguments["memory"].asBool(false);
    m_watchdog =
        std::make_unique<core::driver::Watchdog>(limits.time, [this, time = limits.time] { m_vm->interrupt(time); });
    m_debugger = std::make_unique<Debugger>(*m_vm);
    m_debugger->setProgram(*m_program);
    m_debugger->setErrorFilter(Debugger::ErrorFilter::Uncaught);
    m_debugger->onStop = [this](const Debugger::Stop& stop) {
        return stopped(stop);
    };
    m_debugger->onLog = [this](std::string_view message) {
        output("console", std::string(message));
    };
    respond(request);
    // The client sends the breakpoints now, then configurationDone.
    event("initialized");
}

std::filesystem::path Session::Impl::prepareTarget(const json::Value& arguments,
                                                   const common::NativeRegistry* natives,
                                                   std::vector<std::filesystem::path> libraryPaths)
{
    const auto& name = arguments["target"].asString();
    std::error_code error;
    auto file = pathOf(arguments["project"].asString());

    if (file.empty()) {
        file = project::findProjectFile(std::filesystem::current_path(error));

        if (file.empty()) {
            throw RequestError{std::string("launch: no `") + project::PROJECT_FILE +
                               "` in the current folder or above it (\"project\": its folder)"};
        }
    }
    else if (std::filesystem::is_directory(file, error)) {
        file /= project::PROJECT_FILE;
    }

    if (!std::filesystem::is_regular_file(file, error)) {
        throw RequestError{"launch: no project file '" + textOf(file) + "'"};
    }

    try {
        project::LoadOptions load;
        load.onDownload = [this](const std::string& what) {
            output("console", what + "\n");
        };
        auto loaded = project::loadProject(file, load);

        if (!loaded) {
            output("stderr", loaded.error().text);
            throw RequestError{"the project file has errors"};
        }

        m_project = std::make_unique<const project::Project>(std::move(loaded).value());
        project::writeLock(*m_project);
    } catch (const std::runtime_error& failure) {
        throw RequestError{failure.what()};
    }

    const auto target = m_project->find(name);

    if (!target || m_project->targets[*target].kind != project::Target::Kind::Executable) {
        std::string executables;

        for (const auto& other : m_project->targets) {
            if (other.kind == project::Target::Kind::Executable) {
                executables += (executables.empty() ? "`" : ", `") + other.name + "`";
            }
        }

        throw RequestError{"launch: `" + name + "` is not an executable of the project" +
                           (executables.empty() ? " (it has none)" : " (it has " + executables + ")")};
    }

    project::Environment environment;
    environment.natives = natives;
    environment.nativesFingerprint = m_options.nativesFingerprint;
    environment.libraryDirectories = std::move(libraryPaths);
    environment.libraries = m_options.libraries;

    // The program itself is compiled by the session, from its sources.
    project::BuildOptions build;
    build.compilerOptions = m_options.compilerOptions;
    const auto code = project::build(
        *m_project, m_project->librariesOf(*target), environment, build, [&](const project::TargetResult& result) {
            if (!result.diagnostics.empty()) {
                output("stderr", result.diagnostics);
            }

            if (result.status == project::TargetResult::Status::Built) {
                output("console", "built " + project::Project::outputOf(m_project->targets[result.target]) + "\n");
            }
        });

    if (code != 0) {
        throw RequestError{"the libraries of `" + name + "` were not built"};
    }

    m_libraries = std::make_unique<project::TargetLibraries>(*m_project, *target, environment);
    return project::sourcePath(m_project->targets[*target], 0);
}

json::Value Session::Impl::setBreakpoints(const json::Value& arguments)
{
    if (!m_debugger) {
        throw RequestError{"no program is launched"};
    }

    const auto& source = arguments["source"];
    const auto& path = source["path"].asString();
    std::vector<Debugger::SourceBreakpoint> wanted;

    for (const auto& item : arguments["breakpoints"].asArray()) {
        Debugger::SourceBreakpoint breakpoint;
        breakpoint.line = static_cast<int>(item["line"].asInteger()) + (m_linesStartAt1 ? 0 : 1);
        breakpoint.condition = item["condition"].asString();
        breakpoint.hitCondition = item["hitCondition"].asString();
        breakpoint.logMessage = item["logMessage"].asString();
        wanted.push_back(std::move(breakpoint));
    }

    auto list = json::Value::makeArray();

    for (const auto& breakpoint : m_debugger->setBreakpoints(path, wanted)) {
        auto item = json::Value::makeObject({{"id", breakpoint.id}, {"verified", breakpoint.verified}});

        if (breakpoint.verified) {
            item.set("line", clientLine(breakpoint.line));
            item.set("source", json::Value::makeObject({{"path", path}}));
        }

        if (!breakpoint.message.empty()) {
            item.set("message", breakpoint.message);
        }

        list.push(std::move(item));
    }

    return json::Value::makeObject({{"breakpoints", std::move(list)}});
}

void Session::Impl::startProgram(const json::Value& request)
{
    {
        const std::lock_guard lock(m_mutex);

        if (m_state != State::NotStarted || m_terminating) {
            throw RequestError{"the program has already started"};
        }

        m_state = State::Running;
    }
    respond(request);

    if (m_stopOnEntry) {
        m_debugger->pause();
    }

    if (m_options.run) {
        // T80: on the thread of the host.
        m_options.run([this] { run(); });
    }
    else {
        m_runner.emplace([this] { run(); });
    }
}

void Session::Impl::stopProgram()
{
    // Interrupted before it resumes: it stops at its next call or loop iteration (E0507), what it prints meanwhile
    // is dropped. Terminating is set first: the program reads it when the interrupt stops it (else it would report the
    // interrupt as an error and stop on it in the debugger).
    bool running = false;
    {
        const std::lock_guard lock(m_mutex);
        m_terminating = true;
        running = m_state == State::Running;
    }

    if (m_vm) {
        m_vm->interrupt();
    }

    m_changed.notify_all();

    if (m_options.stop) {
        // U11: the event loop of the host around the program.
        m_options.stop();
    }

    if (running && m_options.afterInterrupt) {
        m_options.afterInterrupt();
    }

    if (m_runner) {
        m_runner->join();
    }
    else if (m_options.run) {
        // T80: the program runs on a thread of the host: wait for its end (when it started).
        std::unique_lock lock(m_mutex);
        m_changed.wait(lock, [this] { return m_state == State::NotStarted || m_state == State::Ended; });
    }
}

void Session::Impl::startMemory()
{
    // T94: the memory while the program runs, in events (`ikizama/memory`) with what was recorded since the one before.
    embed::ProfileOptions options;
    options.time = false;
    options.memoryInterval = embed::ProfileOptions::DEFAULT_MEMORY_INTERVAL;
    options.onProgress = [this](const embed::Profile& profile, std::span<const embed::MemoryProfile::Point> recent) {
        event("ikizama/memory", json::parse(embed::progressLine(profile, recent)));
    };
    m_vm->startProfile(options);
}

void Session::Impl::endMemory()
{
    const auto profile = m_vm->stopProfile();
    {
        const std::lock_guard lock(m_mutex);

        if (m_terminating) {
            return;
        }
    }
    event("ikizama/memory", json::Value::makeObject({{"profile", json::parse(embed::memoryJson(profile))}}));
}

void Session::Impl::run()
{
    if (m_memory) {
        startMemory();
    }

    m_watchdog->start();
    auto result = m_vm->run(*m_program);
    m_watchdog->stop();

    if (result && m_options.afterTopLevel) {
        // U11: the events of the program of a runner of the host (its handlers stop at the breakpoints too).
        m_options.afterTopLevel();
    }

    if (m_memory) {
        endMemory();
    }

    bool terminating = false;
    {
        const std::lock_guard lock(m_mutex);
        terminating = m_terminating;
    }
    int exitCode = core::driver::EXIT_OK;

    if (!result && result.error().kind == embed::Error::Kind::Exit) {
        // T44b: os::exit.
        exitCode = result.error().exitCode;
    }
    else if (!result) {
        // T85: a limit, but not the interruption of a `terminate`.
        exitCode = !terminating && core::driver::isLimitError(result.error().code) ? core::driver::EXIT_LIMIT_EXCEEDED
                                                                                   : core::driver::EXIT_RUNTIME_ERROR;

        if (!terminating) {
            output("stderr", result.error().text);
        }
    }

    event("exited", json::Value::makeObject({{"exitCode", exitCode}}));
    event("terminated");
    const std::lock_guard lock(m_mutex);
    m_state = State::Ended;
    m_changed.notify_all();
}

Debugger::Resume Session::Impl::stopped(const Debugger::Stop& stop)
{
    // T85: the time does not pass for a stopped program.
    struct PausedTime
    {
        core::driver::Watchdog& watchdog;
        explicit PausedTime(core::driver::Watchdog& running) : watchdog(running)
        {
            watchdog.pause();
        }
        ~PausedTime()
        {
            watchdog.resume();
        }
    };
    const PausedTime pausedTime(*m_watchdog);

    {
        const std::lock_guard lock(m_mutex);

        if (m_terminating) {
            return Debugger::Resume::Continue;
        }

        m_stop = stop;
    }
    auto body = json::Value::makeObject(
        {{"reason", reasonName(stop.reason)}, {"threadId", THREAD_ID}, {"allThreadsStopped", true}});
    if (!stop.breakpoints.empty()) {
        auto ids = json::Value::makeArray();

        for (const auto id : stop.breakpoints) {
            ids.push(id);
        }

        body.set("hitBreakpointIds", std::move(ids));
    }

    if (stop.error) {
        body.set("description", "Paused on error");
        body.set("text", stop.error->message);
    }

    {
        // The state changes before the event: the client asks about the stopped program as soon as it knows (busy
        // until the event is sent).
        const std::lock_guard lock(m_mutex);
        m_state = State::Stopped;
        m_busy = true;
    }
    event("stopped", std::move(body));

    while (true) {
        json::Value request;
        {
            std::unique_lock lock(m_mutex);
            m_busy = false;
            m_changed.notify_all();
            m_changed.wait(lock, [&] { return !m_queue.empty() || m_terminating; });

            if (m_terminating) {
                m_queue.clear();
                m_state = State::Running;
                return Debugger::Resume::Continue;
            }

            request = std::move(m_queue.front());
            m_queue.pop_front();
            m_busy = true;
        }
        std::optional<Debugger::Resume> resume;

        try {
            resume = answerStopped(request);
        } catch (const RequestError& error) {
            respondError(request, error.message);
        } catch (const std::exception& error) {
            respondError(request, std::string("internal error: ") + error.what());
        }

        if (resume) {
            std::deque<json::Value> late;
            {
                const std::lock_guard lock(m_mutex);
                late.swap(m_queue);
                m_busy = false;
                m_state = State::Running;
                m_stop.reset();
            }

            // Requests that came after the one that resumed the program.
            for (const auto& request : late) {
                respondError(request, "the program is not paused");
            }

            return *resume;
        }
    }
}

std::optional<Debugger::Resume> Session::Impl::answerStopped(const json::Value& request)
{
    const auto& command = request["command"].asString();
    const auto& arguments = request["arguments"];

    if (const auto resume = resumeOf(command)) {
        {
            // Running before the response: a request that follows it is refused.
            const std::lock_guard lock(m_mutex);
            m_state = State::Running;
        }
        respond(request,
                command == "continue" ? json::Value::makeObject({{"allThreadsContinued", true}}) : json::Value());
        return resume;
    }

    if (command == "restartFrame") {
        // T53b: the frame starts again when the program goes on; it stops at its first statement (reason `restart`).
        if (const auto error = m_debugger->restartFrame(static_cast<int>(arguments["frameId"].asInteger()))) {
            throw RequestError{error->message};
        }

        {
            const std::lock_guard lock(m_mutex);
            m_state = State::Running;
        }
        respond(request);
        return Debugger::Resume::Continue;
    }

    if (command == "applyChanges") {
        respond(request, applyChanges());
        // The frames changed (the ones that run old code).
        event("invalidated", json::Value::makeObject({{"areas", json::Value::makeArray({"stacks"})}}));
    }
    else if (command == "memory") {
        // T94: the objects in use now.
        auto types = json::Value::makeArray();

        for (const auto& type : m_vm->memoryByType()) {
            types.push(json::Value::makeObject({{"type", type.type},
                                                {"objects", static_cast<std::int64_t>(type.objects)},
                                                {"bytes", static_cast<std::int64_t>(type.bytes)}}));
        }

        respond(request, json::Value::makeObject({{"types", std::move(types)}}));
    }
    else if (command == "stackTrace") {
        respond(request, stackTrace(arguments));
    }
    else if (command == "scopes") {
        auto list = json::Value::makeArray();

        for (const auto& scope : m_debugger->scopes(static_cast<int>(arguments["frameId"].asInteger()))) {
            auto item = json::Value::makeObject(
                {{"name", scope.name}, {"variablesReference", scope.reference}, {"expensive", false}});
            if (scope.name == "Locals") {
                item.set("presentationHint", "locals");
            }

            list.push(std::move(item));
        }

        respond(request, json::Value::makeObject({{"scopes", std::move(list)}}));
    }
    else if (command == "variables") {
        const auto variables = m_debugger->variables(static_cast<int>(arguments["variablesReference"].asInteger()));
        const auto start = std::min<std::size_t>(
            static_cast<std::size_t>(std::max<std::int64_t>(0, arguments["start"].asInteger())), variables.size());
        auto count = variables.size() - start;

        if (arguments["count"].asInteger() > 0) {
            count = std::min<std::size_t>(count, static_cast<std::size_t>(arguments["count"].asInteger()));
        }

        auto list = json::Value::makeArray();

        for (std::size_t i = start; i < start + count; ++i) {
            list.push(variableJson(variables[i]));
        }

        respond(request, json::Value::makeObject({{"variables", std::move(list)}}));
    }
    else if (command == "evaluate") {
        respond(request, evaluate(arguments));
    }
    else if (command == "setVariable") {
        auto result = m_debugger->setVariable(static_cast<int>(arguments["variablesReference"].asInteger()),
                                              arguments["name"].asString(),
                                              arguments["value"].asString());
        if (!result) {
            throw RequestError{result.error().message};
        }

        const auto& variable = result.value();
        respond(request,
                json::Value::makeObject(
                    {{"value", variable.value}, {"type", variable.type}, {"variablesReference", variable.reference}}));
    }
    else if (command == "exceptionInfo") {
        std::optional<Debugger::Stop> stop;
        {
            const std::lock_guard lock(m_mutex);
            stop = m_stop;
        }

        if (!stop || !stop->error) {
            throw RequestError{"the program is not paused at an error"};
        }

        const auto& error = *stop->error;
        respond(request,
                json::Value::makeObject(
                    {{"exceptionId", error.code},
                     {"description", error.message},
                     {"breakMode", stop->caught ? "always" : "unhandled"},
                     {"details", json::Value::makeObject({{"message", error.message}, {"stackTrace", error.text}})}}));
    }

    return std::nullopt;
}

json::Value Session::Impl::sourceJson(const Debugger::Location& location) const
{
    const auto path = location.path.empty() ? pathOf(location.file) : location.path;
    return json::Value::makeObject({{"name", textOf(path.filename())}, {"path", textOf(path)}});
}

json::Value Session::Impl::stackTrace(const json::Value& arguments)
{
    const auto frames = m_debugger->frames();
    const auto start = std::min<std::size_t>(
        static_cast<std::size_t>(std::max<std::int64_t>(0, arguments["startFrame"].asInteger())), frames.size());
    auto count = frames.size() - start;

    if (arguments["levels"].asInteger() > 0) {
        count = std::min<std::size_t>(count, static_cast<std::size_t>(arguments["levels"].asInteger()));
    }

    auto list = json::Value::makeArray();

    for (std::size_t i = start; i < start + count; ++i) {
        const auto& frame = frames[i];
        // T53b: a frame that runs the code its function had before the changes.
        auto item = json::Value::makeObject(
            {{"id", frame.id}, {"name", frame.oldCode ? frame.name + " (old code)" : frame.name}});
        item.set("canRestart", frame.canRestart);
        const auto& location = frame.location;

        if (location.line > 0 && !location.file.empty()) {
            item.set("source", sourceJson(location));
            item.set("line", clientLine(location.line));
            item.set("column", clientColumn(location.column));
            item.set("endLine", clientLine(location.endLine));
            item.set("endColumn", clientColumn(location.endColumn));
        }
        else {
            item.set("line", 0);
            item.set("column", 0);
            item.set("presentationHint", "subtle");
        }

        list.push(std::move(item));
    }

    return json::Value::makeObject({{"stackFrames", std::move(list)}, {"totalFrames", frames.size()}});
}

json::Value Session::Impl::evaluate(const json::Value& arguments)
{
    const auto frame = arguments["frameId"].isNumber() ? static_cast<int>(arguments["frameId"].asInteger()) : 0;
    auto result = m_debugger->evaluate(arguments["expression"].asString(), frame);

    if (!result) {
        throw RequestError{result.error().message};
    }

    const auto& variable = result.value();
    return json::Value::makeObject(
        {{"result", variable.value}, {"type", variable.type}, {"variablesReference", variable.reference}});
}

json::Value Session::Impl::applyChanges()
{
    auto compiled = m_vm->compileFile(m_programPath);

    if (!compiled) {
        output("stderr", compiled.error().text);
        throw RequestError{compiled.error().kind == embed::Error::Kind::Compile
                               ? "the changes were not applied: the program has errors"
                               : compiled.error().message};
    }

    auto program = std::move(compiled.value());
    auto reloaded = m_vm->reload(program);

    if (!reloaded) {
        output("stderr", reloaded.error().text);
        throw RequestError{reloaded.error().message};
    }

    m_program = std::move(program);
    m_debugger->setProgram(*m_program);
    const auto& result = reloaded.value();
    std::string message;

    if (result.changed.empty() && result.added.empty()) {
        message = "No change to apply.\n";
    }
    else {
        message = "Applied the changes";

        for (std::size_t i = 0; i < result.changed.size(); ++i) {
            message += (i == 0 ? ": " : ", ") + result.changed[i];
        }

        message += ".\n";
    }

    if (result.oldFrames > 0) {
        message += std::to_string(result.oldFrames) + (result.oldFrames == 1 ? " frame runs" : " frames run") +
                   " the old code until it returns: restart it (Restart Frame) to run the new code.\n";
    }

    output("console", message);
    const auto names = [](const std::vector<std::string>& list) {
        auto array = json::Value::makeArray();

        for (const auto& name : list) {
            array.push(name);
        }

        return array;
    };
    return json::Value::makeObject({{"changed", names(result.changed)},
                                    {"added", names(result.added)},
                                    {"oldFrames", static_cast<std::int64_t>(result.oldFrames)}});
}

Session::Session(Send send) : Session(std::move(send), Options())
{
}

Session::Session(Send send, Options options) : m_impl(std::make_unique<Impl>(std::move(send), std::move(options)))
{
}

Session::~Session() = default;

void Session::handle(const json::Value& message)
{
    m_impl->handle(message);
}

bool Session::finished() const
{
    return m_impl->finished();
}

void Session::waitQuiet() const
{
    m_impl->waitQuiet();
}

} // namespace dap
} // namespace ikizama
