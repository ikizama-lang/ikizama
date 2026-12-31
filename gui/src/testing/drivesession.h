#pragma once

// U12b: an application driven from outside, a command at a time (DU14, docs/testing.md "Driving an application"): the
// commands of `ikizama-gui drive` and of the MCP server run here, on the VM thread, with the engine of the tests
// (AppDriver): the same selectors, the same input, the same virtual time. Between two commands the application waits:
// no time passes but the one a command lets pass, so a session gives the same answers every time.
//
// Each answer says whether the command worked (or the error, with the code of `ui::test`: U0006 the application is not
// as expected, U0007 the command is wrong, the code of the runtime error of a handler), what it found, and for the
// commands that act what changed in the windows (testing/treechanges.h), the output of the program and the messages of
// the application meanwhile.
#include "module/frames.h"
#include "module/hotreload.h"
#include "render/image.h"
#include "testing/appdriver.h"
#include "testing/drivecommand.h"
#include "window/options.h"

#include <ikizama/core/common/json.h>

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui::apptest {

struct DriveResponse
{
    bool ok = true;
    // Of an error.
    std::string code;
    // The error, or a short remark ("2 items", "the application quit"); may be empty.
    std::string message;
    // What the command found (the tree, the items, the problems).
    std::vector<std::string> lines;
    // The same, for the JSON answers.
    core::common::json::Value result;
    // What the command changed (the commands that act).
    std::vector<std::string> changes;
    // U31: what the hot reload did before the command (`drive --watch`): its summary, and the errors of a program that
    // does not compile.
    std::vector<std::string> reload;
    // What the program printed meanwhile, and the messages of the application (warnings, errors).
    std::string output;
    std::vector<std::string> messages;
    // A screenshot without a file (the MCP server).
    Image image;
    // The application ended (its exit code): the session ends after this answer.
    std::optional<int> exitCode;
};

// The answer as text: a line `ok` (with the remark) or `error[U0006]: ...`, then the lines, the changes, the output
// (`| ` before each line) and the messages; each line of the result is never empty, and an empty line ends the answer.
[[nodiscard]] std::string formatDriveText(const DriveResponse& response);
// The answer as one JSON object: ok, error {code, message}, message, result, changes, output, messages, exitCode, id.
[[nodiscard]] core::common::json::Value formatDriveJson(const DriveResponse& response,
                                                        const core::common::json::Value& id = {});

class DriveSession
{
public:
    explicit DriveSession(VmThread& thread);

    [[nodiscard]] AppDriver& driver()
    {
        return m_driver;
    }

    // The application started: its first frames (AppDriver::start()); the answer tells the windows open.
    [[nodiscard]] DriveResponse start();
    [[nodiscard]] DriveResponse execute(const DriveRequest& request);

    // U31: the hot reload of the program (`reload`); none: a program without its sources.
    void setReload(std::function<ReloadReport()> reload)
    {
        m_reload = std::move(reload);
    }

    // U37: the profile of the frames, for `frames`.
    void setFrames(std::shared_ptr<FrameRecorder> frames)
    {
        m_frames = std::move(frames);
    }

    // What the program prints (VM thread) and the messages of the application (any thread).
    void output(std::string_view text);
    void message(LogLevel level, std::string_view text);
    // Taken by the next answer.
    [[nodiscard]] std::string takeOutput();

private:
    void run(const DriveRequest& request, DriveResponse& response);
    void tree(const DriveRequest& request, DriveResponse& response);
    void get(const DriveRequest& request, DriveResponse& response);
    void screenshot(const DriveRequest& request, DriveResponse& response);
    void check(const DriveRequest& request, DriveResponse& response);
    [[nodiscard]] WindowId windowNamed(const std::string& title);
    void finish(DriveResponse& response);

    VmThread& m_thread;
    AppDriver m_driver;
    std::string m_output;
    std::mutex m_messagesMutex;
    std::vector<std::string> m_messages;
    // Everything since the start, for `log`.
    std::string m_log;
    std::function<ReloadReport()> m_reload;
    std::shared_ptr<FrameRecorder> m_frames;
    bool m_rebuilt = false;
};

} // namespace ikizama::gui::apptest
