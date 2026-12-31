// T44f: `ikizama-dev test`: runs the `#[test]` functions of a file, or of every file of a directory that has some, with
// the test runner of the embedding API (Vm::runTests()); a summary as text or JSON (ikizama/testing/testreport.h,
// docs/tools.md). T70: then the examples of the documentation comments (ikizama/core/compiler/examples.h), each one a
// program of its own that imports the documented file.

#include "test.h"

#include <ikizama/core/common/library.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/compiler/examples.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/embed.h>
#include <ikizama/testing/testreport.h>

#include <algorithm>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace common = ikizama::core::common;
namespace compiler = ikizama::core::compiler;
namespace driver = ikizama::core::driver;
namespace embed = ikizama::embed;
namespace testing = ikizama::testing;

namespace {

using Example = compiler::DocumentationExample;
using Outcome = embed::TestResult::Outcome;

embed::TestCase testCaseOf(const Example& example, const common::SourceFile& source)
{
    embed::TestCase result;
    const auto number = example.number > 1 ? std::to_string(example.number) : std::string();
    result.name = "example " + (number.empty() ? "" : number + " ") + "of `" + example.declaration + "`";
    result.function = "example:" + example.declaration + (number.empty() ? "" : "#" + number);
    result.file = source.name();
    const auto position = source.position(example.opening.start);
    result.line = static_cast<int>(position.line) + 1;
    result.column = static_cast<int>(position.column) + 1;
    return result;
}

// The lines of an output, without the spaces at their end.
std::vector<std::string> linesOf(const std::string& text)
{
    std::vector<std::string> result;

    for (auto line : common::split(text, "\n")) {
        line.erase(line.find_last_not_of(" \t\r") + 1);
        result.push_back(std::move(line));
    }

    if (!result.empty() && result.back().empty()) {
        result.pop_back();
    }

    return result;
}

// What the example printed against its `// prints:` comments: the first line that differs.
std::optional<common::Diagnostic> compareOutput(const Example& example, const std::string& output)
{
    if (example.output.empty()) {
        return std::nullopt;
    }

    const auto printed = linesOf(output);

    for (std::size_t i = 0; i < example.output.size(); ++i) {
        const auto& expected = example.output[i];
        const auto text = expected.text.substr(0, expected.text.find_last_not_of(" \t\r") + 1);

        if (i < printed.size() && printed[i] == text) {
            continue;
        }

        auto diagnostic = common::Diagnostic::error("", "the example does not print this line");
        diagnostic.withPrimary(common::Label::at(expected.span));
        diagnostic.withNote(i < printed.size() ? "it prints `" + printed[i] + "`" : "it prints nothing more");
        return diagnostic;
    }

    if (printed.size() > example.output.size()) {
        auto diagnostic = common::Diagnostic::error("", "the example prints more than this");
        diagnostic.withPrimary(common::Label::at(example.output.back().span, "the last line expected"));
        diagnostic.withNote("then it prints `" + printed[example.output.size()] + "`");
        return diagnostic;
    }

    return std::nullopt;
}

// Compiles and runs an example of the file of index file of a program.
class ExampleRunner
{
public:
    ExampleRunner(const embed::Program& program,
                  std::size_t file,
                  const common::LibraryLoader& libraries,
                  const TestArguments& args,
                  bool colors)
        : m_source(program.sources()[file])
        , m_path(program.paths()[file])
        , m_libraries(libraries)
        , m_args(args)
        , m_colors(colors)
    {
    }

    testing::TestRun run(const Example& example)
    {
        testing::TestRun result;
        result.result.test = testCaseOf(example, m_source);

        if (example.error) {
            // Its place is already in the source.
            fail(result, example, Outcome::Error, embed::Error::Kind::Compile, {*example.error}, {}, false);
            return result;
        }

        std::string text;
        example.program.toUTF8String(text);
        // Next to the documented file, for the paths of the imports, but not that file: the example imports it.
        auto path = m_path;
        path += "#example";

        embed::Options options;
        options.natives = m_args.natives;
        options.libraries = &m_libraries;
        // The warnings of an example are not shown: not errors either.
        options.compilerOptions = m_args.compilerOptions;
        options.compilerOptions.warningsAsErrors = false;
        options.permissions = m_args.permissions;
        options.deterministic = m_args.deterministic;
        options.stepLimit = m_args.limits.steps;
        options.memoryLimit = m_args.limits.memory;
        options.arguments = m_args.programArguments;
        options.onOutput = [&result](std::string_view written) {
            result.output += written;
        };
        std::string errorOutput;
        options.onErrorOutput = [&errorOutput](std::string_view written) {
            errorOutput += written;
        };
        embed::Vm vm(options);
        const compiler::FileModuleLoader loader;
        const auto program = vm.compile(text, m_source.name(), path, loader);

        if (!program) {
            // Compiled again for the sources of the modules, which its diagnostics may point to.
            compiler::CompilationOptions compilation;
            compilation.compilerOptions = options.compilerOptions;
            compilation.natives = m_args.natives;
            compilation.libraries = &m_libraries;
            const auto failed = compiler::compileProgram(m_source.name(), path, text, loader, compilation);
            std::vector<common::Diagnostic> errors;

            for (const auto& diagnostic : program.error().diagnostics) {
                if (diagnostic.severity == common::Severity::Error) {
                    errors.push_back(diagnostic);
                }
            }

            fail(result, example, Outcome::Error, program.error().kind, std::move(errors), failed.sources, true);

            if (result.errorText.empty()) {
                result.result.error = program.error();
                result.errorText = program.error().text;
            }

            return result;
        }

        if (!example.run) {
            return result;
        }

        // T85.
        driver::Watchdog watchdog(m_args.limits.time, [&] { vm.interrupt(m_args.limits.time); });
        watchdog.start();
        const auto ran = vm.run(program.value());
        watchdog.stop();

        if (!ran) {
            const auto& error = ran.error();

            // os::exit(0) is an end like another.
            if (error.kind != embed::Error::Kind::Exit || error.exitCode != 0) {
                auto errors = error.diagnostics;
                const auto outcome = error.code == "E0527" ? Outcome::Failed : Outcome::Error;
                explainCheck(example, errors);
                fail(result, example, outcome, error.kind, std::move(errors), program.value().sources(), true);

                if (result.result.error->diagnostics.empty()) {
                    result.result.error = error;
                    result.errorText = error.text;
                }

                result.output += errorOutput;
                return result;
            }
        }

        if (auto difference = compareOutput(example, result.output)) {
            fail(result, example, Outcome::Failed, embed::Error::Kind::Runtime, {std::move(*difference)}, {}, false);
        }

        result.output += errorOutput;
        return result;
    }

private:
    // The assertion made from `value; // => 42` does not quote its condition, which nobody wrote.
    static void explainCheck(const Example& example, std::vector<common::Diagnostic>& errors)
    {
        if (errors.empty() || errors.front().code != "E0527" || !errors.front().primary ||
            !errors.front().primary->span) {
            return;
        }

        const auto& span = *errors.front().primary->span;
        const bool isCheck = span.fileId == 0 && std::ranges::any_of(example.checks, [&](const auto& check) {
                                 return check.start == span.start;
                             });

        if (isCheck) {
            auto& message = errors.front().message;
            const auto values = message.find("\n  left: ");
            message = "the example does not give this value" +
                      (values == std::string::npos ? std::string() : message.substr(values));
        }
    }

    // The errors rendered with the documented file in the place of the program made from it. inProgram: their places are
    // in that program, not yet in the file.
    void fail(testing::TestRun& run,
              const Example& example,
              Outcome outcome,
              embed::Error::Kind kind,
              std::vector<common::Diagnostic> errors,
              const std::vector<common::SourceFile>& sources,
              bool inProgram) const
    {
        std::vector<const common::SourceFile*> files{&m_source};

        for (std::size_t i = 1; i < sources.size(); ++i) {
            files.push_back(&sources[i]);
        }

        const common::DiagnosticRenderer renderer(files, common::DiagnosticRenderer::Options{m_colors});
        const auto moved = [&](common::Label& label) {
            if (inProgram && label.span && label.span->fileId == 0) {
                label.span = example.inSource(*label.span, m_source);
            }
        };

        for (auto& error : errors) {
            if (error.primary) {
                moved(*error.primary);
            }

            std::ranges::for_each(error.secondary, moved);

            if (inProgram) {
                // T66: written for the program made from the example, not for the lines of a comment.
                error.fixes.clear();
            }

            run.errorText += renderer.render(error);
        }

        embed::Error error;
        error.kind = kind;
        error.text = run.errorText;

        if (!errors.empty()) {
            error.code = errors.front().code;
            error.message = errors.front().message;

            if (const auto& primary = errors.front().primary; primary && primary->span) {
                const auto file = static_cast<std::size_t>(std::max(primary->span->fileId, 0));

                if (file < files.size()) {
                    const auto position = files[file]->position(primary->span->start);
                    run.errorPlace = testing::TestRun::Place{files[file]->name(),
                                                             static_cast<int>(position.line) + 1,
                                                             static_cast<int>(position.column) + 1};
                }
            }
        }

        error.diagnostics = std::move(errors);
        run.result.outcome = outcome;
        run.result.error = std::move(error);
    }

    const common::SourceFile& m_source;
    const std::filesystem::path& m_path;
    const common::LibraryLoader& m_libraries;
    const TestArguments& m_args;
    bool m_colors;
};

// The examples of the main file of a program, and of its modules when args asks for them: listed or run into the report.
void addExamples(testing::FileReport& report,
                 const embed::Program& program,
                 const testing::Selection& selection,
                 const common::LibraryLoader& libraries,
                 const TestArguments& args,
                 bool colors)
{
    const auto files =
        args.examplesOfModules ? program.sources().size() : std::min<std::size_t>(1, program.sources().size());

    for (std::size_t file = 0; file < files && file < program.paths().size(); ++file) {
        const auto& source = program.sources()[file];
        const auto& path = program.paths()[file];

        // The components run in `ikizama-gui`.
        if (path.extension() != ".iki") {
            continue;
        }

        ExampleRunner runner(program, file, libraries, args, colors);

        for (const auto& example : compiler::documentationExamples(source, driver::pathToUtf8(path.filename()))) {
            const auto test = testCaseOf(example, source);

            if (!selection.selects(test)) {
                ++report.skipped;
            }
            else if (args.list) {
                report.tests.push_back(test);
            }
            else {
                report.runs.push_back(runner.run(example));
            }
        }
    }
}

} // namespace

testing::FileReport runTestFile(const std::string& file,
                                const std::filesystem::path& path,
                                const common::LibraryLoader& libraries,
                                const TestArguments& args,
                                bool colors)
{
    const testing::Selection selection{args.filter, args.only};
    std::string text;

    try {
        text = driver::readTextFile(path);
    } catch (const std::runtime_error& e) {
        return testing::unreadableFile(file, e.what());
    }

    std::string output;
    embed::Options options;
    options.natives = args.natives;
    options.libraries = &libraries;
    options.compilerOptions = args.compilerOptions;
    options.permissions = args.permissions;
    options.deterministic = args.deterministic;
    options.stepLimit = args.limits.steps;
    options.memoryLimit = args.limits.memory;
    options.arguments = args.programArguments;
    options.onOutput = [&output](std::string_view written) {
        output += written;
    };
    options.onErrorOutput = [&output](std::string_view written) {
        output += written;
    };
    embed::Vm vm(options);

    const compiler::FileModuleLoader loader;
    auto program = vm.compile(text, file, path, loader);

    if (!program) {
        return testing::failedCompilation(file, program.error());
    }

    const testing::ProgramDiagnostics diagnostics(program.value(), colors);
    testing::FileReport report;
    report.file = file;
    report.warnings = diagnostics.warnings();

    if (args.list) {
        for (auto& test : program.value().tests()) {
            if (selection.selects(test)) {
                report.tests.push_back(std::move(test));
            }
        }

        addExamples(report, program.value(), selection, libraries, args, colors);
        return report;
    }

    // T70: a file with nothing but examples does not run by itself: they import it.
    if (program.value().tests().empty()) {
        addExamples(report, program.value(), selection, libraries, args, colors);

        if (!report.runs.empty() || report.skipped > 0) {
            return report;
        }
    }

    embed::TestOptions testOptions;
    testOptions.snapshots = embed::SnapshotFiles::forProgram(program.value(), {}, args.bless);

    if (testOptions.snapshots) {
        testOptions.snapshots->setUpdateCommand(args.updateCommand);
    }

    if (!selection.empty()) {
        testOptions.filter = [&selection](const embed::TestCase& test) {
            return selection.selects(test);
        };
    }

    // T85: the time of the top-level code, then of each test (an interruption that came at the end of one is not for the
    // next).
    driver::Watchdog watchdog(args.limits.time, [&] { vm.interrupt(args.limits.time); });

    bool started = false;
    testOptions.onStart = [&](const embed::TestCase&) {
        watchdog.stop();
        vm.cancelInterrupt();
        watchdog.start();

        if (!started) {
            report.programOutput = std::exchange(output, {});
            started = true;
        }

        output.clear();
    };
    testOptions.onResult = [&](const embed::TestResult& result) {
        watchdog.stop();
        testing::TestRun run;
        run.result = result;
        run.output = std::exchange(output, {});

        if (result.error) {
            run.errorText = diagnostics.render(*result.error);
            run.errorPlace = diagnostics.place(*result.error);
        }

        report.runs.push_back(std::move(run));
    };

    if (args.recordedProfile) {
        vm.startProfile(args.profile.vmOptions());
    }

    watchdog.start();
    auto ran = vm.runTests(program.value(), testOptions);
    watchdog.stop();

    if (args.recordedProfile) {
        args.recordedProfile->add(vm.stopProfile());
    }

    if (!started) {
        report.programOutput = std::exchange(output, {});
    }

    if (!ran) {
        report.error = ran.error();
        return report;
    }

    report.skipped = ran.value().skipped;

    // As runTests() does for its own snapshots.
    if (testOptions.snapshots && report.skipped == 0) {
        report.unusedSnapshots = testOptions.snapshots->unused();
    }

    if (ran.value().error) {
        auto error = *ran.value().error;
        error.text = diagnostics.render(error);
        report.error = std::move(error);
    }
    else if (!program.value().tests().empty()) {
        addExamples(report, program.value(), selection, libraries, args, colors);
    }

    return report;
}

int withTestProfile(TestArguments& args, bool colors, const std::function<int()>& run)
{
    if (!args.profile.enabled() || args.list) {
        return run();
    }

    ::ikizama::core::vm::Profile profile;
    args.recordedProfile = &profile;
    const auto code = run();
    args.recordedProfile = nullptr;
    std::cout.flush();
    const bool written = driver::writeProfile(profile, args.profile, std::cerr, colors);
    return code == driver::EXIT_OK && !written ? driver::EXIT_CANNOT_CREATE : code;
}

int runTestCommand(const TestArguments& given, bool colors)
{
    auto args = given;
    // In a directory each file is tested by itself.
    std::error_code ignored;
    args.examplesOfModules = !std::filesystem::is_directory(driver::pathFromUtf8(args.input), ignored);

    return withTestProfile(args, colors, [&] {
        std::vector<testing::FileReport> reports;

        for (const auto& file : testing::testFiles(args.input, true)) {
            const auto path = driver::pathFromUtf8(file);
            const common::FileLibraryLoader libraries(driver::librarySearchPath(args.libraryPaths, path), args.natives);
            reports.push_back(runTestFile(file, path, libraries, args, colors && !args.json));
        }

        return testing::printReports(std::cout, std::cerr, reports, {args.input, args.json, args.list, colors, true});
    });
}
