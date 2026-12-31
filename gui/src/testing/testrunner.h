#pragma once

// U12: `ikizama-gui test <file|directory>` (docs/testing.md): runs the `#[test]` functions of the applications. Every
// test has an application of its own, headless with the profile of the tests (applyTestProfile()): its VM runs the top
// level of the program, which opens the windows, then the test, which uses it with `ui::test`; so a test starts from the
// same state alone or after others. The command line and the report are those of `ikizama-dev test`
// (ikizama/testing/testreport.h).
#include <ikizama/core/common/permissions.h>
#include <ikizama/testing/testreport.h>

#include <chrono>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ikizama::gui::apptest {

struct RunnerOptions
{
    // A file, or a directory: its `.iki` files with tests.
    std::string input;
    ikizama::testing::Selection selection;
    // The tests, without running them.
    bool list = false;
    bool json = false;
    std::optional<bool> colors;
    // Writes the snapshots that are new or different.
    bool bless = false;
    // The scale of the windows: the pixels of the images per logical unit.
    float scale = 1;
    // False: the images are not compared, as on a machine without a GPU.
    bool gpu = true;
    // How long a test may take, in real time (its program is stopped then).
    std::chrono::milliseconds timeout{60000};
    std::vector<std::string> libraryPaths;
    core::common::Permissions permissions;
    // os::args() of the programs.
    std::vector<std::string> arguments;
    bool help = false;
};

struct RunnerCommandLine
{
    RunnerOptions options;
    // Not empty when the arguments are wrong.
    std::string error;
};

// The arguments after `test`.
[[nodiscard]] RunnerCommandLine parseRunnerArguments(std::span<const char* const> arguments);
[[nodiscard]] std::string runnerUsage(const std::string& program);

// The tests of a file (main thread: the applications live on it).
[[nodiscard]] ikizama::testing::FileReport testFile(const std::string& file, const RunnerOptions& options);

// Runs the tests of the input and prints the report on stdout; returns the exit code (printReports()).
int runTests(const RunnerOptions& options);

} // namespace ikizama::gui::apptest
