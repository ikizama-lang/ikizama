// The reports of the tests of the scripts (T44f, U12), as text and as JSON (docs/tools.md), and the tests of a directory.

#include <ikizama/testing/testreport.h>

#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/compiler/examples.h>
#include <ikizama/core/driver/driver.h>

#include <algorithm>
#include <filesystem>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <system_error>

using namespace ikizama::testing;
namespace common = ikizama::core::common;
namespace compiler = ikizama::core::compiler;
namespace driver = ikizama::core::driver;
namespace embed = ikizama::embed;

namespace {

using Outcome = embed::TestResult::Outcome;

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

std::vector<const common::SourceFile*> sourcesOf(const embed::Program& program)
{
    std::vector<const common::SourceFile*> sources;

    for (const auto& source : program.sources()) {
        sources.push_back(&source);
    }

    return sources;
}

std::string indent(const std::string& text, const std::string& prefix)
{
    std::string result;
    std::size_t start = 0;

    while (start < text.size()) {
        auto end = text.find('\n', start);

        if (end == std::string::npos) {
            end = text.size();
        }

        const auto line = text.substr(start, end - start);
        result += (line.empty() ? std::string() : prefix + line) + "\n";
        start = end + 1;
    }

    return result;
}

const char* outcomeName(Outcome outcome)
{
    switch (outcome) {
        case Outcome::Passed:
            return "passed";
        case Outcome::Failed:
            return "failed";
        case Outcome::Error:
            return "error";
    }

    return "";
}

// --- Text ---

std::string paint(const std::string& text, const char* color, bool colors)
{
    return colors ? std::string("\x1b[") + color + "m" + text + "\x1b[0m" : text;
}

void printText(std::ostream& stdOut,
               std::ostream& stdErr,
               const std::vector<FileReport>& reports,
               const ReportOptions& options)
{
    const bool colors = options.colors;
    std::size_t passed = 0;
    std::size_t failed = 0;
    std::size_t errors = 0;
    std::size_t filesWithErrors = 0;

    for (const auto& report : reports) {
        stdOut.flush();
        stdErr << report.warnings;
        stdErr.flush();
        stdOut << paint(report.file, "1", colors) << "\n";

        if (report.error && report.runs.empty()) {
            ++filesWithErrors;

            if (!report.compileFailed && report.error->kind != embed::Error::Kind::Compile) {
                stdOut << "  " << paint("the program stopped before its tests:", "1;31", colors) << "\n";
            }

            stdOut << indent(report.error->text, "  ");

            if (!report.programOutput.empty()) {
                stdOut << "  output:\n" << indent(report.programOutput, "    ");
            }

            continue;
        }

        if (options.list) {
            for (const auto& test : report.tests) {
                stdOut << "  " << test.name << "  (" << test.function << ", " << test.file << ":" << test.line << ")\n";
            }

            continue;
        }

        if (report.runs.empty()) {
            stdOut << "  no tests" << (report.skipped > 0 ? " match the filter" : "") << "\n";
        }

        for (const auto& run : report.runs) {
            const auto& result = run.result;

            switch (result.outcome) {
                case Outcome::Passed:
                    ++passed;
                    stdOut << "  " << paint("ok    ", "32", colors);
                    break;
                case Outcome::Failed:
                    ++failed;
                    stdOut << "  " << paint("FAILED", "1;31", colors);
                    break;
                case Outcome::Error:
                    ++errors;
                    stdOut << "  " << paint("ERROR ", "1;31", colors);
                    break;
            }

            stdOut << "  " << result.test.name;

            for (const auto& written : result.writtenSnapshots) {
                stdOut << paint("  (snapshot `" + written + "` written)", "33", colors);
            }

            for (const auto& note : run.notes) {
                stdOut << paint("  (" + note + ")", "33", colors);
            }

            stdOut << "\n";
        }

        // The failures, with their output.
        for (const auto& run : report.runs) {
            const auto& result = run.result;

            if (result.outcome == Outcome::Passed) {
                continue;
            }

            stdOut << "\n  " << paint("--- " + result.test.name, "1", colors) << " (" << result.test.file << ":"
                   << result.test.line << ")\n";
            if (result.error && result.error->message.starts_with("the test returned an error: ")) {
                stdOut << "  the test returned an error:\n";
            }

            stdOut << indent(run.errorText, "  ");

            if (!run.output.empty()) {
                stdOut << "  output:\n" << indent(run.output, "    ");
            }

            if (!run.artifacts.empty()) {
                stdOut << "  artifacts:\n";

                for (const auto& artifact : run.artifacts) {
                    stdOut << "    " << artifact << "\n";
                }
            }
        }

        for (const auto& unused : report.unusedSnapshots) {
            stdOut << "  " << paint("warning", "1;33", colors) << ": the snapshot `" << unused
                   << "` is not compared by any test (delete its file if it is obsolete)\n";
        }

        if (!report.runs.empty() && reports.size() > 1) {
            stdOut << "\n";
        }
    }

    if (options.list) {
        return;
    }

    const auto total = passed + failed + errors;
    std::ostringstream summary;
    summary << total << (total == 1 ? " test" : " tests");

    if (reports.size() > 1) {
        summary << " in " << reports.size() << " files";
    }

    summary << ": " << passed << " passed, " << failed << " failed, " << errors << (errors == 1 ? " error" : " errors");

    if (filesWithErrors > 0) {
        summary << "; " << filesWithErrors << (filesWithErrors == 1 ? " file" : " files") << " did not run";
    }

    const bool ok = failed == 0 && errors == 0 && filesWithErrors == 0;
    stdOut << "\n" << paint(ok ? "ok" : "FAILED", ok ? "1;32" : "1;31", colors) << ": " << summary.str() << "\n";
}

// --- JSON ---

std::string jsonError(const embed::Error& error, const std::string& text, const std::optional<TestRun::Place>& at)
{
    std::string kind;

    switch (error.kind) {
        case embed::Error::Kind::Compile:
            kind = "compile";
            break;
        case embed::Error::Kind::Load:
            kind = "load";
            break;
        case embed::Error::Kind::Link:
            kind = "link";
            break;
        case embed::Error::Kind::Runtime:
            kind = "runtime";
            break;
        case embed::Error::Kind::Usage:
            kind = "usage";
            break;
        case embed::Error::Kind::Reload:
            kind = "reload";
            break;
        case embed::Error::Kind::Exit:
            kind = "exit";
            break;
    }

    std::string result = "{\"kind\":" + common::jsonString(kind) + ",\"code\":" + common::jsonString(error.code) +
                         ",\"message\":" + common::jsonString(error.message) + ",\"text\":" + common::jsonString(text);
    if (at) {
        result += ",\"file\":" + common::jsonString(at->file) + ",\"line\":" + std::to_string(at->line) +
                  ",\"column\":" + std::to_string(at->column);
    }

    return result + "}";
}

std::string jsonTest(const embed::TestCase& test)
{
    return "\"name\":" + common::jsonString(test.name) + ",\"function\":" + common::jsonString(test.function) +
           ",\"file\":" + common::jsonString(test.file) + ",\"line\":" + std::to_string(test.line) +
           ",\"column\":" + std::to_string(test.column);
}

std::string jsonStrings(const std::vector<std::string>& texts)
{
    std::string result = "[";

    for (std::size_t i = 0; i < texts.size(); ++i) {
        result += (i > 0 ? "," : "") + common::jsonString(texts[i]);
    }

    return result + "]";
}

void printJson(std::ostream& stdOut, const std::vector<FileReport>& reports, const ReportOptions& options)
{
    std::size_t counts[3] = {0, 0, 0};
    stdOut << "{\"files\":[";

    for (std::size_t f = 0; f < reports.size(); ++f) {
        const auto& report = reports[f];
        stdOut << (f > 0 ? "," : "") << "{\"file\":" << common::jsonString(report.file)
               << ",\"error\":" << (report.error ? jsonError(*report.error, report.error->text, std::nullopt) : "null")
               << ",\"output\":" << common::jsonString(report.programOutput) << ",\"tests\":[";
        if (options.list) {
            for (std::size_t i = 0; i < report.tests.size(); ++i) {
                stdOut << (i > 0 ? "," : "") << "{" << jsonTest(report.tests[i]) << "}";
            }
        }
        else {
            for (std::size_t i = 0; i < report.runs.size(); ++i) {
                const auto& run = report.runs[i];
                const auto& result = run.result;
                ++counts[static_cast<int>(result.outcome)];
                stdOut << (i > 0 ? "," : "") << "{" << jsonTest(result.test)
                       << ",\"outcome\":" << common::jsonString(outcomeName(result.outcome)) << ",\"error\":"
                       << (result.error ? jsonError(*result.error, result.error->text, run.errorPlace) : "null")
                       << ",\"output\":" << common::jsonString(run.output)
                       << ",\"writtenSnapshots\":" << jsonStrings(result.writtenSnapshots)
                       << (run.artifacts.empty() ? std::string() : ",\"artifacts\":" + jsonStrings(run.artifacts))
                       << (run.notes.empty() ? std::string() : ",\"notes\":" + jsonStrings(run.notes)) << "}";
            }
        }

        stdOut << "],\"skipped\":" << report.skipped << ",\"unusedSnapshots\":" << jsonStrings(report.unusedSnapshots)
               << "}";
    }

    stdOut << "]";

    if (!options.list) {
        stdOut << ",\"passed\":" << counts[0] << ",\"failed\":" << counts[1] << ",\"errors\":" << counts[2];
    }

    stdOut << "}\n";
}

// T70: whether the comments of a file may have examples (compiler::documentationExamples() finds them).
bool hasExamples(const std::string& text)
{
    std::istringstream lines(text);
    std::string line;

    while (std::getline(lines, line)) {
        const auto start = line.find_first_not_of(" \t");

        if (start == std::string::npos || line.compare(start, 2, "//") != 0) {
            continue;
        }

        if (compiler::opensExample(line.substr(line.find_first_not_of('/', start) == std::string::npos
                                                   ? line.size()
                                                   : line.find_first_not_of('/', start)))) {
            return true;
        }
    }

    return false;
}

} // namespace

bool Selection::selects(const embed::TestCase& test) const
{
    return (filter.empty() || test.name.find(filter) != std::string::npos) &&
           (only.empty() || std::ranges::find(only, test.function) != only.end());
}

std::vector<std::string> ikizama::testing::testFiles(const std::string& input, bool examples)
{
    const auto path = driver::pathFromUtf8(input);
    std::error_code error;

    if (!std::filesystem::is_directory(path, error)) {
        return {input};
    }

    std::vector<std::string> files;

    for (std::filesystem::recursive_directory_iterator it(path, error), end; !error && it != end; it.increment(error)) {
        if (!it->is_regular_file(error) || (it->path().extension() != ".iki" && it->path().extension() != ".ikui")) {
            continue;
        }

        try {
            const auto text = driver::readTextFile(it->path());

            if (text.find("#[test") != std::string::npos ||
                (examples && it->path().extension() == ".iki" && hasExamples(text))) {
                files.push_back(utf8(it->path()));
            }
        } catch (const std::runtime_error&) {
            files.push_back(utf8(it->path()));
        }
    }

    std::sort(files.begin(), files.end());
    return files;
}

ProgramDiagnostics::ProgramDiagnostics(const embed::Program& program, bool colors)
    : m_program(program)
    , m_renderer(sourcesOf(program), common::DiagnosticRenderer::Options{colors})
{
}

std::string ProgramDiagnostics::warnings() const
{
    if (m_program.warnings().empty()) {
        return {};
    }

    common::DiagnosticBag bag;

    for (const auto& warning : m_program.warnings()) {
        bag.add(warning);
    }

    return m_renderer.render(bag);
}

std::string ProgramDiagnostics::render(const embed::Error& error) const
{
    if (error.diagnostics.empty()) {
        return error.text;
    }

    std::string text;

    for (const auto& diagnostic : error.diagnostics) {
        text += m_renderer.render(diagnostic);
    }

    return text;
}

std::optional<TestRun::Place> ProgramDiagnostics::place(const embed::Error& error) const
{
    if (error.diagnostics.empty() || !error.diagnostics.front().primary || !error.diagnostics.front().primary->span) {
        return std::nullopt;
    }

    const auto& span = *error.diagnostics.front().primary->span;
    const auto& sources = m_program.sources();

    if (span.fileId < 0 || static_cast<std::size_t>(span.fileId) >= sources.size()) {
        return std::nullopt;
    }

    const auto& source = sources[static_cast<std::size_t>(span.fileId)];
    const auto position = source.position(span.start);
    return TestRun::Place{source.name(), static_cast<int>(position.line) + 1, static_cast<int>(position.column) + 1};
}

FileReport ikizama::testing::unreadableFile(const std::string& file, const std::string& reason)
{
    FileReport report;
    report.file = file;
    embed::Error error;
    error.message = "cannot read '" + file + "': " + reason;
    error.text = "error: " + error.message + "\n";
    report.error = std::move(error);
    return report;
}

FileReport ikizama::testing::failedCompilation(const std::string& file, embed::Error error)
{
    FileReport report;
    report.file = file;
    report.compileFailed = error.kind == embed::Error::Kind::Compile;
    report.error = std::move(error);
    return report;
}

int ikizama::testing::printReports(std::ostream& out,
                                   std::ostream& err,
                                   const std::vector<FileReport>& reports,
                                   const ReportOptions& options)
{
    if (options.json) {
        printJson(out, reports, options);
    }
    else if (reports.empty()) {
        out << "no tests in '" << options.input << "' (no file "
            << (options.examples ? "has a `#[test]` function or an example in its documentation"
                                 : "declares a `#[test]` function")
            << ")\n";
    }
    else {
        printText(out, err, reports, options);
    }

    bool compileFailed = false;
    bool failed = false;

    for (const auto& report : reports) {
        compileFailed = compileFailed || report.compileFailed;
        failed = failed || (report.error && !report.compileFailed) ||
                 std::any_of(report.runs.begin(), report.runs.end(), [](const TestRun& run) {
                     return run.result.outcome != Outcome::Passed;
                 });
    }

    if (compileFailed) {
        return driver::EXIT_COMPILE_ERROR;
    }

    return failed ? driver::EXIT_RUNTIME_ERROR : driver::EXIT_OK;
}
