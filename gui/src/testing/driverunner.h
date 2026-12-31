#pragma once

// U12b: `ikizama-gui drive <app.iki> [-- arguments...]` (docs/testing.md "Driving an application"): the application
// headless with the profile of the tests, driven by commands, a line at a time on stdin (or from a file with `--script`,
// which prints the transcript), an answer for each on stdout (testing/drivesession.h); `--json` for JSON lines.
// `--to-test <file>` writes the commands of the script as a test (`#[test]` with `ui::test`); `--window` shows the
// windows while they are driven. The MCP server (testing/mcpserver.h) drives its applications with the same
// DrivenApplication.
#include "testing/drivecommand.h"
#include "testing/drivesession.h"

#include <ikizama/core/common/permissions.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ikizama::gui::apptest {

struct DriveOptions
{
    // The program (.iki or .ikb) and its arguments (os::args()).
    std::string program;
    std::vector<std::string> arguments;
    // Answers as JSON lines; the commands may be JSON objects or lines of text.
    bool json = false;
    // The commands from this file instead of stdin; the transcript on stdout.
    std::string script;
    // Writes the commands of the script as a test into this file (when they all worked).
    std::string toTest;
    // The windows shown on the screen while they are driven (the time stays virtual).
    bool window = false;
    float scale = 1;
    // False: no screenshots, as on a machine without a GPU.
    bool gpu = true;
    // U31: the files of the program are read again before each command, and their changes applied (the answer tells it).
    bool watch = false;
    // U21: the fonts of the system too (not the same on every machine).
    bool systemFonts = false;
    // How long a command may take in real time (a handler that never ends is stopped there).
    std::chrono::milliseconds timeout{60000};
    std::vector<std::string> libraryPaths;
    core::common::Permissions permissions;
    bool help = false;
};

struct DriveCommandLine
{
    DriveOptions options;
    // Not empty when the arguments are wrong.
    std::string error;
};

// The arguments after `drive`.
[[nodiscard]] DriveCommandLine parseDriveArguments(std::span<const char* const> arguments);
[[nodiscard]] std::string driveUsage(const std::string& program);

// An application driven by commands: run() starts it on the main thread and iterates it until it ends, while the
// commands come from other threads (submit()); they run one after the other on the VM thread.
class DrivenApplication
{
public:
    using Reply = std::function<void(const DriveResponse&)>;

    // Called on the VM thread with the answer of the start (the program compiled, its top level run, its windows open)
    // or with its error, before any command; the diagnostics of an error are in DriveResponse::lines.
    explicit DrivenApplication(DriveOptions options, Reply onStarted);
    ~DrivenApplication();

    DrivenApplication(const DrivenApplication&) = delete;
    DrivenApplication& operator=(const DrivenApplication&) = delete;

    // Main thread: until the application ends (its last answer given); its exit code (that of the tools for a program
    // that does not start).
    int run();
    // Any thread: a command (or a line that is not one: its error is the answer, in its turn).
    void submit(std::optional<DriveRequest> request, std::string error, Reply reply);
    // Any thread: no more commands; the application ends after those submitted.
    void close();

    struct Channel;

private:
    DriveOptions m_options;
    Reply m_onStarted;
    std::shared_ptr<Channel> m_channel;
};

// `ikizama-gui drive`: the commands from the stream (or the file of --script), the answers on out. Its exit code: 0, or
// the code of the application that quit by itself, 2 when a command of a script failed, the codes of the tools when the
// program does not start.
int runDrive(const DriveOptions& options, std::istream& in, std::ostream& out, std::ostream& err);

// `--to-test`: the commands as a file with one test that imports the program (`import "<program>" as app;`) and ends
// with a snapshot of the tree, named after the file (written by the first run, `ikizama-gui test --bless`).
[[nodiscard]] std::string testFromCommands(const std::vector<DriveRequest>& requests,
                                           const std::string& program,
                                           const std::string& testFile,
                                           const std::string& commandLine);

} // namespace ikizama::gui::apptest
