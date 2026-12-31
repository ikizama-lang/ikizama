#pragma once

// U24: the dialogs of the system (docs/windows.md): choosing files and folders, a message with some buttons. The VM thread
// asks (VmThread::showDialog()), the main thread shows (Application), the answer comes back in a later event. Headless
// nobody can answer one: a test or `ikizama-gui drive` gives the answers (VmThread::answerDialog()), else it is cancelled.
#include "window/events.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui {

enum class MessageLevel : std::uint8_t {
    Info,
    Warning,
    Error,
};

struct DialogRequest
{
    enum class Kind : std::uint8_t {
        OpenFile,
        OpenFiles,
        SaveFile,
        Folder,
        Message,
    };
    Kind kind = Kind::OpenFile;
    // The window it is about (0: none).
    WindowId window = 0;
    std::string title;
    // Of a dialog of files: the kinds of files, each a name and its extensions without the point (`*`: any), and where it
    // starts: a folder, or a file proposed.
    std::vector<std::pair<std::string, std::vector<std::string>>> filters;
    std::string location;
    // Of a message.
    std::string text;
    MessageLevel level = MessageLevel::Info;
    std::vector<std::string> buttons;

    [[nodiscard]] bool isMessage() const
    {
        return kind == Kind::Message;
    }
};

struct DialogAnswer
{
    // The files chosen, or the button; empty: closed without choosing.
    std::vector<std::string> values;
    // The system cannot show it.
    std::string error;
};

// `open files "Open an image" (Images: png jpg)`: the messages of the tests and of `drive`.
[[nodiscard]] std::string describeDialog(const DialogRequest& request);

} // namespace ikizama::gui
