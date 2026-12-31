#pragma once

// U12: what the runners of the tests of the scripts share, `ikizama-dev test` (T44f) and `ikizama-gui test`: the files
// with tests of a directory, the choice of the tests, the errors rendered with their sources, and the report as text or
// as the JSON that the editors read (docs/tools.md): the same command line and output, whoever runs the tests.

#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/embed.h>

#include <cstddef>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace ikizama {
namespace testing {

// `--filter` (a text of the name) and `--only` (the functions, as TestCase::function); everything when both are empty.
struct Selection
{
    std::string filter;
    std::vector<std::string> only;

    [[nodiscard]] bool empty() const
    {
        return filter.empty() && only.empty();
    }
    [[nodiscard]] bool selects(const embed::TestCase& test) const;
};

// A test that ran.
struct TestRun
{
    // A place in a source file, 1-based.
    struct Place
    {
        std::string file;
        int line = 0;
        int column = 0;
    };

    embed::TestResult result;
    // What the program printed during the test.
    std::string output;
    // The error rendered with the sources, and where it happened.
    std::string errorText;
    std::optional<Place> errorPlace;
    // U12: the files left by a failure (DU14: the screenshot, the tree, the log), and remarks of the runner (an image not
    // compared).
    std::vector<std::string> artifacts;
    std::vector<std::string> notes;
};

// What happened to one file.
struct FileReport
{
    std::string file;
    // The tests of the file, when they are listed.
    std::vector<embed::TestCase> tests;
    std::vector<TestRun> runs;
    // The output of the top-level code of the program.
    std::string programOutput;
    // A compile, link or usage error, or the top-level code that failed (its text rendered).
    std::optional<embed::Error> error;
    bool compileFailed = false;
    // The warnings of the compilation, rendered.
    std::string warnings;
    std::vector<std::string> unusedSnapshots;
    // The tests left out by the selection.
    std::size_t skipped = 0;
};

// Renders the diagnostics of a program with its sources (the program must outlive it).
class ProgramDiagnostics
{
public:
    ProgramDiagnostics(const embed::Program& program, bool colors);

    // Empty without warnings.
    [[nodiscard]] std::string warnings() const;
    [[nodiscard]] std::string render(const embed::Error& error) const;
    [[nodiscard]] std::optional<TestRun::Place> place(const embed::Error& error) const;

private:
    const embed::Program& m_program;
    core::common::DiagnosticRenderer m_renderer;
};

// The report of a file that cannot be read, or that does not compile.
[[nodiscard]] FileReport unreadableFile(const std::string& file, const std::string& reason);
[[nodiscard]] FileReport failedCompilation(const std::string& file, embed::Error error);

// The files to test: the file given, or the `.iki` and `.ikui` files of a directory (and of its subdirectories) that declare tests,
// by name. T70: examples: also the ones whose documentation has examples, for a runner that runs them.
[[nodiscard]] std::vector<std::string> testFiles(const std::string& input, bool examples = false);

struct ReportOptions
{
    // The file or the directory asked for.
    std::string input;
    // JSON instead of text.
    bool json = false;
    // The tests were listed, not run.
    bool list = false;
    bool colors = false;
    // T70: the runner runs the examples of the documentation too.
    bool examples = false;
};

// Prints the reports and returns the exit code: 0 every test passed, 1 a file does not compile, 2 a test failed or a
// program stopped before its tests.
int printReports(std::ostream& out,
                 std::ostream& err,
                 const std::vector<FileReport>& reports,
                 const ReportOptions& options);

} // namespace testing
} // namespace ikizama
