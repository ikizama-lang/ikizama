#include <ikizama/mcp/toolbox.h>

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/driver/driver.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace common = ::ikizama::core::common;
namespace driver = ::ikizama::core::driver;
namespace json = ::ikizama::core::common::json;
namespace platform = ::ikizama::core::common::platform;
using namespace ::ikizama::mcp;

namespace {

using Clock = std::chrono::steady_clock;

// How long a command may take besides the time of the program that it runs, before its process is ended: the compilation,
// and a native function that the limit of time does not reach (driver::Watchdog::GRACE).
constexpr std::chrono::seconds MARGIN{20};
// The commands that run no program.
constexpr std::chrono::seconds COMMAND_TIME{60};
// `test`, whose limit is for each test.
constexpr std::chrono::seconds TEST_TIME{600};
// What a command may write: beyond it the process is ended.
constexpr std::uintmax_t MOST_WRITTEN = std::uintmax_t{16} * 1024 * 1024;
// What an answer shows of each stream: its beginning and its end.
constexpr std::size_t SHOWN_BEGINNING = 20'000;
constexpr std::size_t SHOWN_END = 6'000;

struct Parameter
{
    enum class Type {
        String,
        Integer,
        Number,
        Boolean,
        // Of strings.
        List
    };
    std::string_view name;
    Type type = Type::String;
    std::string_view description;
    bool required = false;
    std::vector<std::string_view> choices;
};

// The arguments of a call do not fit the tool: told to the assistant, which can write them again.
class ArgumentError : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void writeFile(const std::filesystem::path& path, const std::string& text)
{
    std::ofstream(path, std::ios::binary) << text;
}

void replaceAll(std::string& text, const std::string& what, const std::string& with)
{
    for (std::size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + with.size())) {
        text.replace(at, what.size(), with);
    }
}

// A folder that only the user can read, removed at the end with what is in it.
class TemporaryFolder
{
public:
    TemporaryFolder()
    {
        const auto parent = std::filesystem::canonical(std::filesystem::temp_directory_path());

        for (int attempt = 0; attempt < 10; ++attempt) {
            std::uint64_t number = 0;

            if (!platform::randomBytes(&number, sizeof(number))) {
                number = static_cast<std::uint64_t>(Clock::now().time_since_epoch().count());
            }

            m_path = parent / ("ikizama-mcp-" + std::to_string(number));

            if (const auto error = platform::createNewFolder(m_path); !error) {
                return;
            }
            else if (error != std::errc::file_exists) {
                throw std::system_error(error, "cannot make a temporary folder");
            }
        }

        throw std::runtime_error("cannot make a temporary folder");
    }
    ~TemporaryFolder()
    {
        std::error_code ignored;
        std::filesystem::remove_all(m_path, ignored);
    }
    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const
    {
        return m_path;
    }

private:
    std::filesystem::path m_path;
};

// The end of a cut at most at this byte: after a line when there is one near, never inside a character.
std::size_t cutBefore(std::string_view text, std::size_t at)
{
    if (const auto line = text.rfind('\n', at - 1); line != std::string_view::npos && line + 1000 > at) {
        return line + 1;
    }

    while (at > 0 && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) {
        --at;
    }

    return at;
}

std::string shortened(std::string text)
{
    if (common::invalidUtf8(text)) {
        const auto valid = common::lossyUtf8(text);
        text.assign(valid.begin(), valid.end());
    }

    if (text.size() <= SHOWN_BEGINNING + SHOWN_END) {
        return text;
    }

    const auto beginning = cutBefore(text, SHOWN_BEGINNING);
    const auto end = cutBefore(text, text.size() - SHOWN_END);
    return text.substr(0, beginning) + "\n[... " + std::to_string(end - beginning) + " bytes left out ...]\n" +
           text.substr(end);
}

void endLine(std::string& text)
{
    if (!text.empty() && !text.ends_with('\n')) {
        text += '\n';
    }
}

// A call of a tool while it works.
struct Call
{
    const ToolboxOptions& options;
    const json::Value& arguments;
    const std::function<bool()>& cancelled;
    TemporaryFolder folder;

    [[nodiscard]] std::string text(std::string_view name) const
    {
        const auto* value = arguments.find(name);
        return value == nullptr ? std::string() : value->asString();
    }
    [[nodiscard]] bool has(std::string_view name) const
    {
        const auto* value = arguments.find(name);
        return value != nullptr && !value->isNull();
    }
    [[nodiscard]] bool flag(std::string_view name) const
    {
        return has(name) && arguments[name].asBool();
    }
    [[nodiscard]] std::vector<std::string> list(std::string_view name) const
    {
        std::vector<std::string> result;

        if (has(name)) {
            for (const auto& item : arguments[name].asArray()) {
                result.push_back(item.asString());
            }
        }

        return result;
    }
};

// What a command did.
struct Finished
{
    // Empty when it could not be started.
    std::optional<int> code;
    std::string output;
    std::string errors;
    // Why its process was ended, when it was.
    std::string ended;

    // A command line, a file or a tool that is wrong: not an answer about the program.
    [[nodiscard]] bool failed() const
    {
        return !code || *code == driver::EXIT_USAGE || *code == driver::EXIT_NO_INPUT ||
               *code == driver::EXIT_CANNOT_CREATE || *code == driver::EXIT_INTERNAL_ERROR;
    }
};

std::string seconds(std::chrono::milliseconds time)
{
    auto text = std::to_string(static_cast<double>(time.count()) / 1000);
    text.erase(text.find_last_not_of('0') + 1);
    return text.ends_with('.') ? text.substr(0, text.size() - 1) : text;
}

Finished run(const Call& call,
             std::vector<std::string> command,
             std::chrono::milliseconds time,
             const std::optional<std::string>& input = {})
{
    const auto& folder = call.folder.path();
    const auto output = folder / "output";
    const auto errors = folder / "errors";
    platform::ProcessOptions process;
    process.withoutVariables = {"IKIZAMA_BLESS"};
    std::string folders = driver::pathToUtf8(folder);

    for (const auto& granted : call.options.folders) {
        folders += platform::PATH_SEPARATOR + driver::pathToUtf8(granted);
    }

    process.variables = {{"NO_COLOR", "1"}, {"IKIZAMA_SOURCE_FOLDERS", folders}};

    if (input) {
        process.input = folder / "input";
        writeFile(process.input, *input);
    }

    Finished result;
    const auto deadline = Clock::now() + time;
    process.stop = [&] {
        if (call.cancelled && call.cancelled()) {
            result.ended = "it was cancelled";
        }
        else if (Clock::now() > deadline) {
            result.ended = "it did not end in " + seconds(time) + " seconds";
        }
        else {
            for (const auto& file : {output, errors}) {
                std::error_code ignored;

                if (const auto size = std::filesystem::file_size(file, ignored); !ignored && size > MOST_WRITTEN) {
                    result.ended = "it wrote more than " + std::to_string(MOST_WRITTEN / 1024 / 1024) + " MB";
                }
            }
        }

        return !result.ended.empty();
    };
    command.insert(command.begin(), driver::pathToUtf8(call.options.tool));
    result.code = platform::runProcess(command, output, errors, process);
    result.output = shortened(readFile(output));
    result.errors = shortened(readFile(errors));

    // The program given as text is in the temporary folder: its name alone, also where the text is JSON.
    for (auto* text : {&result.output, &result.errors}) {
        const auto prefix = driver::pathToUtf8(folder / "");
        replaceAll(*text, "\r\n", "\n");
        replaceAll(*text, prefix, "");
        replaceAll(*text, driver::pathToUtf8(folder.generic_u8string() + u8"/"), "");
        endLine(*text);
    }

    if (!result.code) {
        result.errors = "error: cannot run '" + driver::pathToUtf8(call.options.tool) + "'\n";
    }

    return result;
}

// Whether a path is inside the folders of the server (its links resolved).
bool isInside(const ToolboxOptions& options, const std::string& path)
{
    common::Permissions granted;

    for (const auto& folder : options.folders) {
        granted.allow(common::Permission::read(driver::pathToUtf8(folder)));
    }

    return granted.allows(common::Permission::read(path));
}

std::string checkedPath(const ToolboxOptions& options, const std::string& path)
{
    if (path.empty()) {
        throw ArgumentError("an empty path");
    }

    if (!isInside(options, path)) {
        std::string folders;

        for (const auto& folder : options.folders) {
            folders += (folders.empty() ? "`" : ", `") + driver::pathToUtf8(folder) + "`";
        }

        throw ArgumentError("`" + path + "` is outside of the folders of this server (" + folders +
                            "): they are chosen by who configures it, with `--folder`");
    }

    std::error_code ignored;

    if (!std::filesystem::exists(driver::pathFromUtf8(path), ignored)) {
        throw ArgumentError("cannot read '" + path + "': no such file");
    }

    // Never an option.
    return path.starts_with('-') ? "./" + path : path;
}

// The program of a call: `file`, or `code` written into the temporary folder.
std::string programOf(const Call& call, bool folderAllowed = false)
{
    if (call.has("file") == call.has("code")) {
        throw ArgumentError("give the program either as `file` or as `code`");
    }

    if (call.has("code")) {
        const auto path = call.folder.path() / (call.flag("components") ? "main.ikui" : "main.iki");
        writeFile(path, call.text("code"));
        return driver::pathToUtf8(path);
    }

    if (call.flag("components")) {
        throw ArgumentError("`components` is about `code`: a file says it with its extension");
    }

    const auto file = checkedPath(call.options, call.text("file"));
    std::error_code ignored;

    if (!folderAllowed && std::filesystem::is_directory(driver::pathFromUtf8(file), ignored)) {
        throw ArgumentError("`" + file + "` is a folder: give a file");
    }

    return file;
}

// A command with the options of every compilation.
std::vector<std::string> commandWith(const Call& call, std::vector<std::string> command)
{
    for (const auto& path : call.options.libraryPaths) {
        command.push_back("--lib-path=" + path);
    }

    for (const auto& path : call.options.natives) {
        command.push_back("--natives=" + path);
    }

    return command;
}

std::chrono::milliseconds timeLimit(const Call& call)
{
    const auto most = call.options.limits.time;

    if (!call.has("timeout")) {
        return most;
    }

    const auto time = std::chrono::milliseconds(
        static_cast<std::int64_t>(std::clamp(call.arguments["timeout"].asDouble(), 0.0, 1e6) * 1000));

    if (time.count() <= 0 || time > most) {
        throw ArgumentError("`timeout` is a number of seconds above 0 and at most " + seconds(most) +
                            ", the limit of this server");
    }

    return time;
}

// The permissions and the limits of a program, then the program and its arguments.
std::vector<std::string> runOptions(const Call& call, std::vector<std::string> command)
{
    command = commandWith(call, std::move(command));

    for (auto& option : call.options.permissions.options()) {
        command.push_back(std::move(option));
    }

    const auto& limits = call.options.limits;
    command.push_back("--timeout=" + seconds(timeLimit(call)));

    if (limits.memory != 0) {
        command.push_back("--max-memory=" + std::to_string(limits.memory));
    }

    if (limits.steps != 0) {
        command.push_back("--max-steps=" + std::to_string(limits.steps));
    }

    return command;
}

void addProgram(const Call& call, std::vector<std::string>& command, const std::string& program)
{
    command.push_back(program);

    if (const auto arguments = call.list("arguments"); !arguments.empty()) {
        command.emplace_back("--");
        command.insert(command.end(), arguments.begin(), arguments.end());
    }
}

// The answer about a program that ran: what it printed, then what the tool wrote on stderr, and how it ended.
ToolResult ranResult(const Finished& finished, std::string_view errorsTitle = "stderr")
{
    std::string text = finished.output;

    if (!finished.errors.empty()) {
        text += (text.empty() ? "[" : "\n[") + std::string(errorsTitle) + "]\n" + finished.errors;
    }

    if (text.empty()) {
        text = "(no output)\n";
    }

    if (!finished.ended.empty()) {
        text += "\n[the program was ended: " + finished.ended + "]\n";
    }
    else if (finished.code) {
        text += "\n[exit code " + std::to_string(*finished.code) + "]\n";
    }

    if (text.find("is not allowed: grant it with --allow-") != std::string::npos) {
        text +=
            "[the permissions are given by the user, with these options in the configuration of this server: no tool "
            "can grant them]\n";
    }

    return {std::move(text), finished.failed()};
}

// The answer of a command about a source: the two streams one after the other.
ToolResult plainResult(const Finished& finished, std::string_view whenEmpty)
{
    auto text = finished.output + finished.errors;

    if (!finished.ended.empty()) {
        return {text + "[the command was ended: " + finished.ended + "]\n", true};
    }

    if (text.empty()) {
        text = std::string(whenEmpty) + "\n";
    }

    return {std::move(text), finished.failed()};
}

ToolResult check(const Call& call)
{
    auto command = commandWith(call, {"check"});
    command.push_back(programOf(call));
    return plainResult(run(call, std::move(command), COMMAND_TIME), "no errors and no warnings");
}

ToolResult fix(const Call& call)
{
    const auto program = programOf(call);
    auto command = commandWith(call, {"check", call.flag("unsafe") ? "--fix-unsafe" : "--fix"});
    command.push_back(program);
    auto result = plainResult(run(call, std::move(command), COMMAND_TIME), "nothing to fix: no errors and no warnings");

    if (call.has("code") && !result.failed) {
        if (const auto fixed = readFile(driver::pathFromUtf8(program)); fixed != call.text("code")) {
            result.text += "\n[the code now]\n" + fixed;
        }
        else {
            result.text += "\n[the code has not changed]\n";
        }
    }

    return result;
}

ToolResult format(const Call& call)
{
    if (call.has("code") && !call.has("file")) {
        std::vector<std::string> command{"fmt"};

        if (call.flag("components")) {
            command.emplace_back("--components");
        }

        command.emplace_back("-");
        auto finished = run(call, std::move(command), COMMAND_TIME, call.text("code"));

        // The code as it is, whatever its length: half of it would be of no use.
        if (finished.code == driver::EXIT_OK) {
            return {readFile(call.folder.path() / "output"), false};
        }

        // Given back as it was, with the syntax errors.
        finished.output.clear();
        return plainResult(finished, "");
    }

    const auto file = programOf(call, true);
    const auto before = run(call, {"fmt", "--check", file}, COMMAND_TIME);

    if (before.code == driver::EXIT_OK) {
        return {"already formatted\n", false};
    }

    auto result = plainResult(run(call, {"fmt", file}, COMMAND_TIME), "");

    if (!result.failed && result.text == "\n") {
        result.text = "formatted:\n" + before.output + before.errors;
    }

    return result;
}

ToolResult runProgram(const Call& call)
{
    const auto program = programOf(call);
    auto command = runOptions(call, {"run"});

    if (call.flag("deterministic")) {
        command.emplace_back("--deterministic");
    }

    addProgram(call, command, program);
    return ranResult(run(call, std::move(command), timeLimit(call) + MARGIN, call.text("input")));
}

ToolResult test(const Call& call)
{
    const auto program = programOf(call, true);
    auto command = runOptions(call, {"test"});

    if (call.has("filter")) {
        command.push_back("--filter=" + call.text("filter"));
    }

    if (call.flag("update_snapshots")) {
        command.emplace_back("--bless");
    }

    command.push_back(program);
    auto result = plainResult(run(call, std::move(command), TEST_TIME), "no tests");

    if (result.text.find("`ikizama-dev test --bless`") != std::string::npos) {
        result.text += "[here the snapshots are written by the argument `update_snapshots`]\n";
    }

    return result;
}

ToolResult debug(const Call& call)
{
    const auto program = programOf(call);
    auto command = runOptions(call, {"run"});

    for (const auto& point : call.list("breaks")) {
        command.push_back("--break=" + point);
    }

    for (const auto& point : call.list("prints")) {
        command.push_back("--print=" + point);
    }

    if (call.has("trace")) {
        std::string names;

        for (const auto& name : call.list("trace")) {
            names += (names.empty() ? "=" : ",") + name;
        }

        command.push_back("--trace-calls" + names);
    }

    if (call.has("limit")) {
        command.push_back("--debug-limit=" + std::to_string(call.arguments["limit"].asInteger()));
    }

    // What is always useful, and enough when nothing else is asked.
    command.emplace_back("--on-error");
    addProgram(call, command, program);
    return ranResult(run(call, std::move(command), timeLimit(call) + MARGIN, call.text("input")), "debugger");
}

ToolResult profile(const Call& call)
{
    const auto program = programOf(call);
    const bool memory = call.flag("memory");
    const auto written =
        driver::pathToUtf8(call.folder.path() / (memory ? "profile.heapprofile" : "profile.cpuprofile"));
    auto command = runOptions(call, {"run", (memory ? "--profile-memory=" : "--profile=") + written});
    addProgram(call, command, program);
    auto finished = run(call, std::move(command), timeLimit(call) + MARGIN, call.text("input"));
    // The file goes with the temporary folder.
    replaceAll(
        finished.errors, std::string("\nwritten to ") + (memory ? "profile.heapprofile" : "profile.cpuprofile"), "");
    return ranResult(finished, "profile");
}

std::string placeOf(const Call& call)
{
    const auto file = checkedPath(call.options, call.text("file"));
    const auto question = call.text("question");
    const bool line = call.has("line");
    const bool name = call.has("name");

    if (line != call.has("column")) {
        throw ArgumentError("`line` and `column` go together");
    }

    if (question == "symbols" ? line || name : question == "visible" ? !line || name : line == name) {
        throw ArgumentError("`" + question + "` " +
                            (question == "symbols"   ? "is about the whole file: no place and no name"
                             : question == "visible" ? "needs a place, `line` and `column`"
                                                     : "needs a place, `line` and `column`, or a `name`"));
    }

    return line ? file + ":" + std::to_string(call.arguments["line"].asInteger()) + ":" +
                      std::to_string(call.arguments["column"].asInteger())
                : file;
}

ToolResult query(const Call& call)
{
    const auto target = placeOf(call);
    auto command = commandWith(call, {"query"});

    if (call.flag("all")) {
        command.emplace_back("--all");
    }

    command.push_back(call.text("question"));
    command.push_back(target);

    if (call.has("name")) {
        command.push_back(call.text("name"));
    }

    auto finished = run(call, std::move(command), COMMAND_TIME);

    // Not the whole usage of a command that the assistant does not see.
    if (const auto usage = finished.errors.find("\nUsage:"); usage != std::string::npos) {
        finished.errors.resize(usage);
    }

    return plainResult(finished, "nothing");
}

ToolResult outline(const Call& call)
{
    auto target = call.text("target");

    // A library by its name (`strings`), or a file.
    if (target.find_first_of("/\\.") != std::string::npos) {
        target = checkedPath(call.options, target);
    }
    else if (target.empty() || target.starts_with('-')) {
        throw ArgumentError("`target` is a file or the name of a library");
    }

    auto command = commandWith(call, {"query"});

    if (call.flag("all")) {
        command.emplace_back("--all");
    }

    command.emplace_back("outline");
    command.push_back(target);
    return plainResult(run(call, std::move(command), COMMAND_TIME), "nothing is declared");
}

ToolResult explain(const Call& call)
{
    if (const auto text = driver::explainError(call.text("code"))) {
        return {*text, false};
    }

    return {"there is no error `" + call.text("code") + "`: a code is an E or a W with four digits, `E0300`\n", true};
}

ToolResult reference(const Call& call)
{
    if (!call.has("topic")) {
        return {driver::languageReference(), false};
    }

    const auto topic = call.text("topic");

    for (const auto* document : {&driver::libraryReference(), &driver::languageReference()}) {
        if (auto section = sectionOf(*document, topic); !section.empty()) {
            return {std::move(section), false};
        }
    }

    std::string text = "there is no topic `" + topic + "`; there are:\n";

    for (const auto* document : {&driver::languageReference(), &driver::libraryReference()}) {
        for (std::size_t at = document->find("\n## "); at != std::string::npos; at = document->find("\n## ", at + 1)) {
            const auto title = "- " + document->substr(at + 4, document->find('\n', at + 4) - at - 4) + "\n";

            // Both documents have a section about the containers.
            if (text.find(title) == std::string::npos) {
                text += title;
            }
        }
    }

    return {std::move(text), true};
}

struct Tool
{
    std::string_view name;
    std::string_view title;
    std::string_view description;
    std::vector<Parameter> parameters;
    ToolResult (*function)(const Call&);
    // Runs a program of the assistant: what it can do depends on the permissions.
    bool runs = false;
    // Writes the files that it is given.
    bool writes = false;
};

const std::vector<Tool>& tools()
{
    using enum Parameter::Type;
    static const Parameter file{"file", String, "the path of the .iki (or .ikui) file"};
    static const Parameter code{
        "code", String, "the program as text, instead of a file: it can import only the libraries"};
    static const Parameter components{"components", Boolean, "`code` is a file of components (.ikui)"};
    static const Parameter arguments{"arguments", List, "the arguments of the program (`os::args()`)"};
    static const Parameter input{"input", String, "what the program reads from its standard input"};
    static const Parameter timeout{
        "timeout",
        Number,
        "the seconds after which the program is stopped (by default the most that the server allows)"};
    static const std::vector<Tool> list{
        {"reference",
         "The language in a few pages",
         "What to read before writing Ikizama, a statically typed language that is not in your training data: its syntax, "
         "what surprises who comes from other languages, the signatures of the standard library. With a topic, only a "
         "section, or a library with the description of its functions.",
         {{"topic", String, "the title of a section (`Containers`) or the name of a library (`strings`)"}},
         reference},
        {"check",
         "Errors and warnings",
         "Compiles a program without running it: its errors and warnings, each with its place, an explanation and, when "
         "there is one, the fix that the tool `fix` applies.",
         {file, code, components},
         check},
        {"fix",
         "Apply the fixes",
         "Applies the fixes that `check` shows to the file (and to the modules that it imports), then tells the errors that "
         "are left. For a program given as text, the answer is the new text.",
         {file, code, components, {"unsafe", Boolean, "also the fixes marked `(to review)`: look at what they change"}},
         fix,
         false,
         true},
        {"run",
         "Run a program",
         "Compiles and runs a program: its output, the errors of the compilation or the one that ended it with the stack, "
         "and its exit code. Its time and its memory have a limit; files, environment and network are closed to it unless "
         "the user has opened them in the configuration of this server.",
         {file,
          code,
          arguments,
          input,
          timeout,
          {"deterministic", Boolean, "the same time and the same random numbers at every run"}},
         runProgram,
         true},
        {"test",
         "Run the tests",
         "Runs the `#[test]` functions of a file, or of all the files of a folder, and the examples of its documentation "
         "comments: which ones fail and why.",
         {{"file", String, "the path of the file, or of a folder"},
          code,
          {"filter", String, "only the tests whose name contains this text"},
          {"update_snapshots", Boolean, "write the snapshots that are new or different, instead of failing"},
          timeout},
         test,
         true,
         true},
        {"format",
         "Format",
         "Lays out a file, or all the files of a folder, in the style of the language. For a program given as text, the "
         "answer is the new text.",
         {{"file", String, "the path of the file, or of a folder"}, code, components},
         format,
         false,
         true},
        {"query",
         "Ask about a name or an expression",
         "What the compiler knows about a place of a file or about a name in it, also when the file has errors: the type of "
         "an expression, where a name is declared, everywhere it is used, the members of a value or of a type, how a "
         "function is called, the names that can be written there.",
         {{"question",
           String,
           "what to ask",
           true,
           {"type", "definition", "references", "members", "signature", "visible", "symbols"}},
          {"file", String, "the path of the .iki (or .ikui) file", true},
          {"line", Integer, "the line, from 1, with `column`"},
          {"column", Integer, "the column in characters, from 1"},
          {"name",
           String,
           "instead of a place, a name of the top level: `area`, `geo::Point.length`, `list<int>.push`"},
          {"all", Boolean, "members: also the ones that are not public"}},
         query},
        {"outline",
         "The interface of a file or of a library",
         "The declarations of a file or of a library with their types and their documentation, without the bodies: the "
         "quickest way to know a module.",
         {{"target", String, "the path of a file (.iki, .ikui, .ikl), or the name of a library (`strings`)", true},
          {"all", Boolean, "also what the file does not export"}},
         outline},
        {"debug",
         "See what happens inside a program",
         "Runs a program and writes the variables, the stack and the calls at the points asked for, without stopping: "
         "better than adding prints. At an error that ends the program, the variables of every function are written.",
         {file,
          code,
          {"breaks",
           List,
           "lines where the variables and the stack are written: `12`, `12:x > 3` (only when it is true), "
           "`geometry.iki:7`"},
          {"prints", List, "expressions written each time a line is reached: `12=total * 2`, `geometry.iki:7=side`"},
          {"trace",
           List,
           "functions whose calls are written with arguments and result (`area`, `Point::length`); empty: all"},
          {"limit", Integer, "how many times each point and each function is written (20)"},
          arguments,
          input,
          timeout},
         debug,
         true},
        {"profile",
         "Where the time or the memory goes",
         "Runs a program and tells which functions and lines take its time, or allocate its memory.",
         {file, code, {"memory", Boolean, "the memory instead of the time"}, arguments, input, timeout},
         profile,
         true},
        {"explain",
         "Explain an error code",
         "The explanation of an error or of a warning, with examples of what is wrong and what is right.",
         {{"code", String, "the code: `E0300`, `W0001`", true}},
         explain},
    };
    return list;
}

std::string_view typeName(Parameter::Type type)
{
    switch (type) {
        case Parameter::Type::String:
            return "string";
        case Parameter::Type::Integer:
            return "integer";
        case Parameter::Type::Number:
            return "number";
        case Parameter::Type::Boolean:
            return "boolean";
        case Parameter::Type::List:
            break;
    }

    return "array";
}

bool isOfType(const json::Value& value, Parameter::Type type)
{
    switch (type) {
        case Parameter::Type::String:
            return value.isString();
        case Parameter::Type::Integer:
            return value.isNumber() && value.asDouble() == static_cast<double>(value.asInteger());
        case Parameter::Type::Number:
            return value.isNumber();
        case Parameter::Type::Boolean:
            return value.isBool();
        case Parameter::Type::List:
            break;
    }

    return value.isArray() && std::all_of(value.asArray().begin(), value.asArray().end(), [](const auto& item) {
               return item.isString();
           });
}

void checkArguments(const Tool& tool, const json::Value& arguments)
{
    for (const auto& [name, value] : arguments.asObject()) {
        const auto parameter = std::find_if(
            tool.parameters.begin(), tool.parameters.end(), [&](const Parameter& known) { return known.name == name; });

        if (parameter == tool.parameters.end()) {
            std::string names;

            for (const auto& known : tool.parameters) {
                names += (names.empty() ? "`" : ", `") + std::string(known.name) + "`";
            }

            throw ArgumentError("`" + std::string(tool.name) + "` has no argument `" + name + "`: they are " + names);
        }

        if (value.isNull()) {
            continue;
        }

        if (!isOfType(value, parameter->type)) {
            throw ArgumentError("`" + name + "` is " +
                                (parameter->type == Parameter::Type::List
                                     ? "an array of strings"
                                     : "of type " + std::string(typeName(parameter->type))));
        }

        // A NUL would cut an argument of the command.
        if (value.isString() && name != "code" && name != "input" && value.asString().find('\0') != std::string::npos) {
            throw ArgumentError("`" + name + "` contains a NUL");
        }

        if (const auto& choices = parameter->choices;
            !choices.empty() && std::find(choices.begin(), choices.end(), value.asString()) == choices.end()) {
            std::string names;

            for (const auto& choice : choices) {
                names += (names.empty() ? "`" : ", `") + std::string(choice) + "`";
            }

            throw ArgumentError("`" + name + "` is one of " + names);
        }
    }

    for (const auto& parameter : tool.parameters) {
        if (parameter.required && (arguments.find(parameter.name) == nullptr || arguments[parameter.name].isNull())) {
            throw ArgumentError("`" + std::string(tool.name) + "` needs `" + std::string(parameter.name) + "`");
        }
    }
}

std::string lowered(std::string_view text)
{
    std::string result;

    for (const char c : text) {
        if (c != '`') {
            result += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }

    return result;
}

} // namespace

std::string ikizama::mcp::sectionOf(std::string_view document, std::string_view title)
{
    const auto wanted = lowered(title);
    std::size_t start = std::string_view::npos;
    std::size_t level = 0;
    bool inBlock = false;

    for (std::size_t line = 0; line < document.size();) {
        const auto end = std::min(document.find('\n', line), document.size() - 1) + 1;
        const auto text = document.substr(line, end - line);

        if (text.starts_with("```")) {
            inBlock = !inBlock;
        }

        // `#[test]` in a block is not a title.
        const auto depth = text.find_first_not_of('#');

        if (!inBlock && depth != 0 && depth != std::string_view::npos && text[depth] == ' ') {
            if (start != std::string_view::npos && depth <= level) {
                return std::string(document.substr(start, line - start));
            }

            auto written = text.substr(depth + 1);

            while (!written.empty() && (written.back() == '\n' || written.back() == '\r' || written.back() == ' ')) {
                written.remove_suffix(1);
            }

            if (start == std::string_view::npos && depth > 1 && lowered(written) == wanted) {
                start = line;
                level = depth;
            }
        }

        line = end;
    }

    return start == std::string_view::npos ? std::string() : std::string(document.substr(start));
}

Toolbox::Toolbox(ToolboxOptions options) : m_options(std::move(options))
{
}

json::Value Toolbox::describe() const
{
    auto result = json::Value::makeArray();
    const auto& granted = m_options.permissions;
    const auto grants = [&granted](common::PermissionKind kind) {
        common::Permissions other = granted;
        // Something of the kind, not only the whole of it.
        const auto name = "--allow-" + std::string(common::permissionName(kind));
        const auto options = other.options();
        return std::any_of(options.begin(), options.end(), [&](const std::string& option) {
            return option == "--allow-all" || option.starts_with(name);
        });
    };
    const bool changes = grants(common::PermissionKind::Write) || grants(common::PermissionKind::Run);
    const bool reachesOut = grants(common::PermissionKind::Net) || grants(common::PermissionKind::Run);

    for (const auto& tool : tools()) {
        auto properties = json::Value::makeObject();
        auto required = json::Value::makeArray();

        for (const auto& parameter : tool.parameters) {
            auto property =
                json::Value::makeObject({{"type", typeName(parameter.type)}, {"description", parameter.description}});

            if (parameter.type == Parameter::Type::List) {
                property.set("items", json::Value::makeObject({{"type", "string"}}));
            }

            if (!parameter.choices.empty()) {
                auto choices = json::Value::makeArray();

                for (const auto& choice : parameter.choices) {
                    choices.push(choice);
                }

                property.set("enum", std::move(choices));
            }

            properties.set(std::string(parameter.name), std::move(property));

            if (parameter.required) {
                required.push(parameter.name);
            }
        }

        auto schema = json::Value::makeObject(
            {{"type", "object"}, {"properties", std::move(properties)}, {"additionalProperties", false}});

        if (!required.asArray().empty()) {
            schema.set("required", std::move(required));
        }

        const bool writes = tool.writes || (tool.runs && changes);
        auto annotations = json::Value::makeObject({{"readOnlyHint", !writes}});

        if (writes) {
            annotations.set("destructiveHint", tool.runs && changes);
        }

        annotations.set("openWorldHint", tool.runs && reachesOut);
        result.push(json::Value::makeObject({{"name", tool.name},
                                             {"title", tool.title},
                                             {"description", tool.description},
                                             {"inputSchema", std::move(schema)},
                                             {"annotations", std::move(annotations)}}));
    }

    return result;
}

std::optional<ToolResult> Toolbox::call(std::string_view name,
                                        const json::Value& arguments,
                                        const std::function<bool()>& cancelled) const
{
    const auto& list = tools();
    const auto tool = std::find_if(list.begin(), list.end(), [&](const Tool& known) { return known.name == name; });

    if (tool == list.end()) {
        return std::nullopt;
    }

    try {
        checkArguments(*tool, arguments);
        const Call call{m_options, arguments, cancelled, {}};
        return tool->function(call);
    } catch (const std::exception& e) {
        return ToolResult{"error: " + std::string(e.what()) + "\n", true};
    }
}
