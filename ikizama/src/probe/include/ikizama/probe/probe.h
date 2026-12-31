#pragma once

// T86: the debugger driven by options instead of by a person: the program never waits, what it does at the points asked
// for is written while it runs (docs/tools.md, "Debugging from the command line").

#include <ikizama/debugger.h>
#include <ikizama/embed.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace probe {

// A line of the program where something is written each time it is reached.
struct Point
{
    enum class Kind {
        // `--break`: the stack and the variables.
        Break,
        // `--print`: the value of an expression.
        Print
    };
    Kind kind = Kind::Break;
    // As written, possibly only the end of the path; empty: the main file.
    std::string file;
    // 1-based.
    int line = 0;
    // Break: only when it is true (empty: always). Print: what is written.
    std::string expression;
};

// `[file:]line[:condition]` and `[file:]line=expression`; throw std::invalid_argument with the reason.
[[nodiscard]] Point parseBreak(const std::string& text);
[[nodiscard]] Point parsePrint(const std::string& text);

struct Options
{
    static constexpr int DEFAULT_LIMIT = 20;
    static constexpr int DEFAULT_CALL_DEPTH = 10;

    std::vector<Point> points;
    // The calls of the functions named (`area`, `Point::length`), or of every function of the program.
    bool calls = false;
    std::vector<std::string> functions;
    // The calls written inside one another; the ones inside them are not.
    int callDepth = DEFAULT_CALL_DEPTH;
    // The variables of every frame at the error that ends the program.
    bool errors = false;
    // How many times each point, and each function, is written.
    int limit = DEFAULT_LIMIT;
    // A line of JSON for each event, instead of text.
    bool json = false;

    [[nodiscard]] bool enabled() const
    {
        return !points.empty() || calls || errors;
    }
};

class Probe
{
public:
    // Attached to the VM until it is destroyed; the VM and the program must outlive it. write is called on the thread of
    // the VM with whole lines.
    Probe(embed::Vm& vm, const embed::Program& program, Options options, std::function<void(std::string_view)> write);
    Probe(const Probe&) = delete;
    Probe& operator=(const Probe&) = delete;

    // What is wrong in the options for this program (a line without statements, an expression that does not compile, a
    // function that does not exist): then it must not run. Empty when nothing is.
    [[nodiscard]] const std::vector<std::string>& problems() const
    {
        return m_problems;
    }

    // Around the time in which the program waits for what is written about it (a limit of time does not count it).
    std::function<void()> onPause;
    std::function<void()> onResume;

    // After the run: the points never reached, and the ones reached more times than they were written.
    void finish();

private:
    struct State
    {
        Point point;
        // `main.iki:12`.
        std::string name;
        int id = 0;
        std::int64_t hits = 0;
    };
    void place(const Point& point);
    [[nodiscard]] std::optional<std::string> findFile(const std::string& written);
    void checkFunctions();

    embed::Debugger::Resume stopped(const embed::Debugger::Stop& stop);
    void writeBreak(const State& state);
    void writePrint(const State& state);
    void writeError(const embed::Debugger::Stop& stop);
    void called(const embed::Debugger::Call& call);
    void returned(const embed::Debugger::Call& call);

    using Location = embed::Debugger::Location;
    using Variable = embed::Debugger::Variable;
    using Frame = embed::Debugger::Frame;

    [[nodiscard]] const ::ikizama::core::common::SourceFile* sourceOf(const Location& location) const;
    [[nodiscard]] std::vector<Variable> variablesOf(int frame) const;
    [[nodiscard]] std::vector<Frame> framesOf() const;
    // `main.iki:12:5`.
    [[nodiscard]] static std::string placeText(const Location& location);
    // `"file":...,"range":...`.
    [[nodiscard]] std::string placeJson(const Location& location) const;
    [[nodiscard]] std::string frameJson(const Frame& frame, bool variables) const;
    [[nodiscard]] std::string framesText(const std::vector<Frame>& frames, bool variables) const;
    [[nodiscard]] std::string framesJson(const std::vector<Frame>& frames, bool variables) const;

    const embed::Program& m_program;
    Options m_options;
    std::function<void(std::string_view)> m_write;
    std::vector<std::string> m_problems;
    std::vector<State> m_points;
    // How many times each function was called.
    std::map<std::string, std::int64_t> m_calls;
    // Whether each traced call that has not returned was written, the outermost first.
    std::vector<bool> m_open;
    std::int64_t m_tooDeep = 0;
    embed::Debugger m_debugger;
};

} // namespace probe
} // namespace ikizama
