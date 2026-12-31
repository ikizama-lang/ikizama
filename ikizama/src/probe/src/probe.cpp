#include <ikizama/probe/probe.h>

#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/compiler/suggestions.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

using namespace ikizama;
using namespace ikizama::probe;
using embed::Debugger;
using ikizama::core::common::jsonString;
using ikizama::core::common::SourceFile;

namespace {

// The frames of a deep recursion that are written: the innermost ones, and the last ones (where it started).
constexpr std::size_t INNER_FRAMES = 8;
constexpr std::size_t OUTER_FRAMES = 2;

bool isDigit(char c)
{
    return c >= '0' && c <= '9';
}

// `[file:]line` at the start of text, up to a separator or the end: the point and where it ends.
std::pair<Point, std::size_t> parsePlace(const std::string& text, char separator)
{
    // The first `:<digits>` followed by the separator or by the end (`C:\a.iki:12` has another `:`).
    const auto lineAt = [&](std::size_t start) -> std::size_t {
        auto end = start;

        while (end < text.size() && isDigit(text[end])) {
            ++end;
        }

        return end > start && (end == text.size() || text[end] == separator) ? end : std::string::npos;
    };
    Point point;
    std::size_t start = 0;
    auto end = lineAt(0);

    for (auto colon = text.find(':'); end == std::string::npos && colon != std::string::npos;
         colon = text.find(':', colon + 1)) {
        start = colon + 1;
        end = lineAt(start);
        point.file = text.substr(0, colon);
    }

    if (end == std::string::npos || end - start > 9 || std::stoi(text.substr(start, end - start)) == 0) {
        throw std::invalid_argument("no line in it");
    }

    point.line = std::stoi(text.substr(start, end - start));
    return {point, end};
}

std::string counted(std::int64_t count, const std::string& what)
{
    return std::to_string(count) + " " + what + (count == 1 ? "" : "s");
}

std::string variableText(const Debugger::Variable& variable)
{
    return variable.name + ": " + variable.type + " = " + variable.value;
}

std::string variableJson(const Debugger::Variable& variable)
{
    return "{\"name\":" + jsonString(variable.name) + ",\"type\":" + jsonString(variable.type) +
           ",\"value\":" + jsonString(variable.value) + "}";
}

std::string variablesJson(const std::vector<Debugger::Variable>& variables)
{
    std::string text;

    for (const auto& variable : variables) {
        text += (text.empty() ? "" : ",") + variableJson(variable);
    }

    return "[" + text + "]";
}

// The last names of a path: `geo.iki` or `shapes/geo.iki` for `src/shapes/geo.iki`.
bool endsWithPath(const std::string& path, const std::string& end)
{
    return path.size() > end.size() && path.ends_with(end) &&
           (path[path.size() - end.size() - 1] == '/' || path[path.size() - end.size() - 1] == '\\');
}

} // namespace

Point ikizama::probe::parseBreak(const std::string& text)
{
    auto [point, end] = parsePlace(text, ':');

    if (end < text.size()) {
        point.expression = text.substr(end + 1);

        if (point.expression.find_first_not_of(" \t") == std::string::npos) {
            throw std::invalid_argument("no condition after the line");
        }
    }

    return point;
}

Point ikizama::probe::parsePrint(const std::string& text)
{
    auto [point, end] = parsePlace(text, '=');
    point.kind = Point::Kind::Print;

    if (end >= text.size() || text.find_first_not_of(" \t", end + 1) == std::string::npos) {
        throw std::invalid_argument("no expression after the line");
    }

    point.expression = text.substr(end + 1);
    return point;
}

Probe::Probe(embed::Vm& vm, const embed::Program& program, Options options, std::function<void(std::string_view)> write)
    : m_program(program)
    , m_options(std::move(options))
    , m_write(std::move(write))
    , m_debugger(vm)
{
    m_debugger.setProgram(program);
    m_debugger.setErrorFilter(m_options.errors ? Debugger::ErrorFilter::Uncaught : Debugger::ErrorFilter::None);

    // The points of a file are given together, each with the file it is in.
    std::map<std::string, std::vector<Point>> files;
    std::vector<std::string> order;

    for (const auto& point : m_options.points) {
        const auto file = findFile(point.file);

        if (!file) {
            continue;
        }

        if (!files.contains(*file)) {
            order.push_back(*file);
        }

        files[*file].push_back(point);
    }

    for (const auto& file : order) {
        std::vector<Debugger::SourceBreakpoint> breakpoints;

        for (const auto& point : files[file]) {
            Debugger::SourceBreakpoint breakpoint;
            breakpoint.line = point.line;
            breakpoint.condition = point.kind == Point::Kind::Break ? point.expression : std::string();
            breakpoints.push_back(std::move(breakpoint));
        }

        const auto results = m_debugger.setBreakpoints(file, breakpoints);

        for (std::size_t i = 0; i < results.size(); ++i) {
            const auto& point = files[file][i];
            State state{point, file + ":" + std::to_string(point.line), results[i].id, 0};

            if (!results[i].verified) {
                m_problems.push_back(state.name + ": " + results[i].message);
            }
            else if (results[i].line != point.line) {
                m_problems.push_back(state.name + ": no statement starts at this line; the next one is at line " +
                                     std::to_string(results[i].line));
            }
            else if (!point.expression.empty()) {
                const bool condition = point.kind == Point::Kind::Break;

                if (const auto error = m_debugger.checkExpression(results[i].id, point.expression, condition)) {
                    m_problems.push_back(state.name + ": the " + (condition ? "condition" : "expression") + " `" +
                                         point.expression + "`: " + error->message);
                }
            }

            m_points.push_back(std::move(state));
        }
    }

    if (m_options.calls) {
        checkFunctions();
        m_debugger.traceCalls(m_options.functions);
        m_debugger.onCall = [this](const Debugger::Call& call) {
            called(call);
        };
        m_debugger.onReturn = [this](const Debugger::Call& call) {
            returned(call);
        };
    }

    m_debugger.onStop = [this](const Debugger::Stop& stop) {
        if (onPause) {
            onPause();
        }

        const auto resume = stopped(stop);

        if (onResume) {
            onResume();
        }

        return resume;
    };
    // The condition of a point that failed: the point is written too.
    m_debugger.onLog = [this](std::string_view message) {
        m_write(m_options.json
                    ? "{\"event\":\"warning\",\"message\":" +
                          jsonString(std::string(message.substr(0, message.find_last_not_of('\n') + 1))) + "}\n"
                    : "[break] " + std::string(message));
    };
}

std::optional<std::string> Probe::findFile(const std::string& written)
{
    const auto& sources = m_program.sources();

    if (written.empty() && !sources.empty()) {
        return sources.front().name();
    }

    std::vector<std::string> found;
    std::string names;

    for (const auto& source : sources) {
        if (source.name() == written) {
            return written;
        }

        if (endsWithPath(source.name(), written)) {
            found.push_back(source.name());
        }

        names += (names.empty() ? "`" : ", `") + source.name() + "`";
    }

    if (found.size() == 1) {
        return found.front();
    }

    if (found.size() > 1) {
        m_problems.push_back("`" + written + "` is more than one file of the program: `" + found[0] + "`, `" +
                             found[1] + "`");
        return std::nullopt;
    }

    // Another way to write its path, or a source of a compiled library: the debugger knows them.
    if (m_debugger.hasFile(written)) {
        return written;
    }

    m_problems.push_back("`" + written + "` is not a file of the program: " + names);
    return std::nullopt;
}

void Probe::checkFunctions()
{
    const auto known = m_debugger.functions();

    for (const auto& name : m_options.functions) {
        if (std::find(known.begin(), known.end(), name) != known.end()) {
            continue;
        }

        const auto close = core::compiler::closestName(name, known);
        m_problems.push_back(
            "no function `" + name + "` in the program" +
            (close ? ": did you mean `" + *close + "`?" : " whose calls are traced (not the generators)"));
    }
}

const SourceFile* Probe::sourceOf(const Location& location) const
{
    for (const auto& source : m_program.sources()) {
        if (source.name() == location.file) {
            return &source;
        }
    }

    return nullptr;
}

std::string Probe::placeText(const Location& location)
{
    if (location.line == 0) {
        return location.file;
    }

    return location.file + ":" + std::to_string(location.line) + ":" + std::to_string(location.column);
}

std::string Probe::placeJson(const Location& location) const
{
    if (location.line == 0) {
        return {};
    }

    const auto* source = sourceOf(location);

    if (!source || location.line > source->lineCount() || location.endLine > source->lineCount()) {
        return core::common::jsonLocation(location.file, location.line - 1);
    }

    // The columns are characters.
    const auto offset = [&](int line, int column) {
        const auto text = source->lineText(line - 1);
        return source->lineStart(line - 1) + text.moveIndex32(0, column - 1);
    };
    return core::common::jsonLocation(
        *source,
        core::common::Span{offset(location.line, location.column), offset(location.endLine, location.endColumn), 0});
}

std::vector<Probe::Variable> Probe::variablesOf(int frame) const
{
    std::vector<Variable> result;
    const auto scopes = m_debugger.scopes(frame);

    for (const auto& scope : scopes) {
        const bool captured = scope.name == "Captured";

        // The variables of the top level only when the top level is the frame.
        if (scope.name == "Globals" && scopes.size() > 1) {
            continue;
        }

        for (auto& variable : m_debugger.variables(scope.reference)) {
            // Not what the compiler names, nor the functions and the classes that the function uses.
            if (!variable.name.starts_with("$") && !(captured && variable.value.starts_with("<function"))) {
                result.push_back(std::move(variable));
            }
        }
    }

    return result;
}

std::vector<Probe::Frame> Probe::framesOf() const
{
    auto frames = m_debugger.frames();
    // The hidden method that computes the default values of the parameters of another.
    std::erase_if(frames, [](const Frame& frame) { return frame.name.find('$') != std::string::npos; });
    return frames;
}

std::string Probe::frameJson(const Frame& frame, bool variables) const
{
    const auto place = placeJson(frame.location);
    return "{\"function\":" + jsonString(frame.name) + (place.empty() ? "" : "," + place) +
           (variables ? ",\"variables\":" + variablesJson(variablesOf(frame.id)) : std::string()) + "}";
}

std::string Probe::framesText(const std::vector<Frame>& frames, bool variables) const
{
    std::string text;

    for (std::size_t i = 0; i < frames.size(); ++i) {
        if (frames.size() > INNER_FRAMES + OUTER_FRAMES && i == INNER_FRAMES) {
            const auto left = frames.size() - INNER_FRAMES - OUTER_FRAMES;
            text += "  ... " + counted(static_cast<std::int64_t>(left), "more frame") + "\n";
            i += left;
        }

        text += "  at " + placeText(frames[i].location) + " in " + frames[i].name + "\n";

        if (variables) {
            for (const auto& variable : variablesOf(frames[i].id)) {
                text += "    " + variableText(variable) + "\n";
            }
        }
    }

    return text;
}

std::string Probe::framesJson(const std::vector<Frame>& frames, bool variables) const
{
    std::string text;

    for (std::size_t i = 0; i < frames.size(); ++i) {
        if (frames.size() > INNER_FRAMES + OUTER_FRAMES && i == INNER_FRAMES) {
            const auto left = frames.size() - INNER_FRAMES - OUTER_FRAMES;
            text += ",{\"omitted\":" + std::to_string(left) + "}";
            i += left;
        }

        text += (text.empty() ? "" : ",") + frameJson(frames[i], variables);
    }

    return "[" + text + "]";
}

Debugger::Resume Probe::stopped(const Debugger::Stop& stop)
{
    if (stop.reason == Debugger::StopReason::Error) {
        writeError(stop);
        return Debugger::Resume::Continue;
    }

    for (const auto id : stop.breakpoints) {
        const auto state =
            std::find_if(m_points.begin(), m_points.end(), [&](const State& point) { return point.id == id; });

        if (state == m_points.end() || ++state->hits > m_options.limit) {
            continue;
        }

        if (state->point.kind == Point::Kind::Break) {
            writeBreak(*state);
        }
        else {
            writePrint(*state);
        }
    }

    return Debugger::Resume::Continue;
}

void Probe::writeBreak(const State& state)
{
    const auto frames = framesOf();
    const auto variables = variablesOf(0);

    if (m_options.json) {
        m_write("{\"event\":\"break\",\"point\":" + jsonString(state.name) + ",\"hit\":" + std::to_string(state.hits) +
                ",\"variables\":" + variablesJson(variables) + ",\"trace\":" + framesJson(frames, false) + "}\n");
        return;
    }

    std::string text = "[break] " + state.name + " (hit " + std::to_string(state.hits) + ")";

    if (const auto* source = sourceOf(frames.front().location)) {
        std::string line;
        source->lineText(state.point.line - 1).trim().toUTF8String(line);
        text += ": " + line;
    }

    text += "\n";

    for (const auto& variable : variables) {
        text += "  " + variableText(variable) + "\n";
    }

    m_write(text + framesText(frames, false));
}

void Probe::writePrint(const State& state)
{
    const auto value = m_debugger.evaluate(state.point.expression);

    if (m_options.json) {
        const auto place = placeJson(m_debugger.frames().front().location);
        m_write("{\"event\":\"print\",\"point\":" + jsonString(state.name) + ",\"hit\":" + std::to_string(state.hits) +
                (place.empty() ? "" : "," + place) + ",\"expression\":" + jsonString(state.point.expression) +
                (value ? ",\"type\":" + jsonString(value.value().type) + ",\"value\":" + jsonString(value.value().value)
                       : ",\"error\":" + jsonString(value.error().message)) +
                "}\n");
        return;
    }

    m_write("[print] " + state.name + ": " + state.point.expression +
            (value ? " = " + value.value().value : " failed: " + value.error().message) + "\n");
}

void Probe::writeError(const Debugger::Stop& stop)
{
    const auto frames = framesOf();

    if (m_options.json) {
        m_write("{\"event\":\"error\",\"code\":" + jsonString(stop.error->code) +
                ",\"message\":" + jsonString(stop.error->message) + ",\"trace\":" + framesJson(frames, true) + "}\n");
        return;
    }

    m_write("[error] " + (stop.error->code.empty() ? std::string() : stop.error->code + ": ") + stop.error->message +
            "\n" + framesText(frames, true));
}

void Probe::called(const Debugger::Call& call)
{
    const auto calls = ++m_calls[call.name];
    const bool tooDeep = m_open.size() >= static_cast<std::size_t>(m_options.callDepth);
    m_tooDeep += tooDeep ? 1 : 0;
    const bool written = !tooDeep && calls <= m_options.limit;
    m_open.push_back(written);

    if (!written) {
        return;
    }

    if (m_options.json) {
        const auto place = placeJson(call.location);
        m_write("{\"event\":\"call\",\"function\":" + jsonString(call.name) +
                ",\"depth\":" + std::to_string(m_open.size()) + (place.empty() ? "" : "," + place) +
                ",\"arguments\":" + variablesJson(call.arguments) + "}\n");
        return;
    }

    std::string arguments;

    for (const auto& argument : call.arguments) {
        arguments += (arguments.empty() ? "" : ", ") + argument.name + ": " + argument.value;
    }

    m_write("[call] " + std::string(2 * (m_open.size() - 1), ' ') + call.name + "(" + arguments + ")" +
            (call.location.line > 0 ? " from " + placeText(call.location) : std::string()) + "\n");
}

void Probe::returned(const Debugger::Call& call)
{
    if (m_open.empty()) {
        return;
    }

    const auto depth = m_open.size();
    const bool written = m_open.back();
    m_open.pop_back();

    if (!written) {
        return;
    }

    if (m_options.json) {
        m_write("{\"event\":\"return\",\"function\":" + jsonString(call.name) + ",\"depth\":" + std::to_string(depth) +
                (call.failed ? ",\"failed\":true" : std::string()) +
                (call.returnValue ? ",\"type\":" + jsonString(call.returnValue->type) +
                                        ",\"value\":" + jsonString(call.returnValue->value)
                                  : std::string()) +
                "}\n");
        return;
    }

    m_write("[return] " + std::string(2 * (depth - 1), ' ') + call.name +
            (call.failed        ? " ended by an error"
             : call.returnValue ? " = " + call.returnValue->value
                                : std::string()) +
            "\n");
}

void Probe::finish()
{
    if (m_options.json) {
        std::string points;
        std::string functions;

        for (const auto& state : m_points) {
            points += (points.empty() ? "" : ",") + ("{\"point\":" + jsonString(state.name)) +
                      ",\"hits\":" + std::to_string(state.hits) +
                      ",\"written\":" + std::to_string(std::min<std::int64_t>(state.hits, m_options.limit)) + "}";
        }

        for (const auto& [name, calls] : m_calls) {
            functions += (functions.empty() ? "" : ",") + ("{\"function\":" + jsonString(name)) +
                         ",\"calls\":" + std::to_string(calls) + "}";
        }

        m_write("{\"event\":\"end\",\"points\":[" + points + "]" +
                (m_options.calls ? ",\"functions\":[" + functions + "]" : std::string()) + "}\n");
        return;
    }

    for (const auto& state : m_points) {
        const std::string tag = state.point.kind == Point::Kind::Break ? "[break] " : "[print] ";

        if (state.hits == 0) {
            const bool condition = state.point.kind == Point::Kind::Break && !state.point.expression.empty();
            m_write(tag + state.name +
                    (condition ? " was never reached with `" + state.point.expression + "`\n"
                               : std::string(" was never reached\n")));
        }
        else if (state.hits > m_options.limit) {
            m_write(tag + state.name + " was reached " + counted(state.hits, "time") + ": only the first " +
                    std::to_string(m_options.limit) + " are written (--debug-limit)\n");
        }
    }

    for (const auto& [name, calls] : m_calls) {
        if (calls > m_options.limit) {
            m_write("[call] " + name + " was called " + counted(calls, "time") + ": at most the first " +
                    std::to_string(m_options.limit) + " are written (--debug-limit)\n");
        }
    }

    if (m_tooDeep > 0) {
        m_write("[call] " + counted(m_tooDeep, "call") + " inside more than " + std::to_string(m_options.callDepth) +
                " others not written (--trace-depth)\n");
    }

    if (m_options.calls && m_calls.empty()) {
        m_write("[call] no call\n");
    }
}
