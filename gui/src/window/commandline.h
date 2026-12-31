#pragma once

// U02: the options of the command line shared by the executables of the GUI (ikizama-gui; U10 runs the script; U11 the
// options of the runner, docs/tools.md).
//
//   [--headless] [--frames <n>] [--scale <s>] [--size <w>x<h>] [--screenshot <png>] [--dump-tree[=properties]]
//   [--lib-path <dir>] [--allow-...] [--error-window <when>] [--dap] [--write-natives <file>] [--write-libraries <dir>]
//   [--record <file>] [--watch] [--preview [--component <name>] [--design] [--stdio]]
//   [--profile <file>] [--profile-...]
//   [--appearance <words>] [--windows <n>] [--animate] [--demo <name>] [--rtl] [--help] [--version] [arguments...]
#include "window/appearance.h"

#include <ikizama/core/common/permissions.h>
#include <ikizama/core/driver/profiling.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ikizama::gui {

struct CommandLine
{
    // No window of the system, virtual time (ApplicationOptions::headless).
    bool headless = false;
    // U21: headless, the fonts of the system too, for the texts that the embedded one has not.
    bool systemFonts = false;
    // Quit after n frames (ApplicationOptions::frames).
    std::optional<std::uint64_t> frames;
    // Headless: the scale of the windows.
    std::optional<float> scale;
    // The logical size of the windows.
    std::optional<float> width;
    std::optional<float> height;
    // Development (U02, until the scripts of U11): the number of windows of the demo and whether they animate.
    int windows = 1;
    bool animate = false;
    // The demo: "cards" (U02–U07), "layout" (U08) or "input" (U09), and whether its layout is right to left.
    std::string demo = "cards";
    bool rightToLeft = false;
    bool help = false;
    // U11.
    bool version = false;
    // Headless: the last frame of each window open at the end, into this PNG file (the second window `<stem>-2.png`, ...).
    std::string screenshot;
    // U29: the folder of the data of the application (`--data-folder`); empty: the one of the system, or headless a
    // temporary one.
    std::string dataFolder;
    // The textual tree of each window (DU14) on stdout when it goes, with the properties that are not their default.
    bool dumpTree = false;
    bool dumpTreeProperties = false;
    // Where the compiled libraries are found (`--lib-path`, repeatable) and what the program may access (`--allow-*`).
    std::vector<std::string> libraryPaths;
    core::common::Permissions permissions;
    // Errors in a window of the system: when there is no terminal to read them (auto), always or never.
    enum class ErrorWindow {
        Auto,
        Always,
        Never
    };
    ErrorWindow errorWindow = ErrorWindow::Auto;
    // The debug adapter of the applications (the Debug Adapter Protocol on stdin and stdout).
    bool dap = false;
    // U12b: writes what the user does in the windows into this file, as commands of `ikizama-gui drive`.
    std::string record;
    // U31: the hot reload: the files of the program watched, their changes applied to the windows open.
    bool watch = false;
    // U32: the preview of a component (preview/preview.h): the component shown (empty: the one the file shows), the
    // design mode (nothing of the logic runs, a click selects), the protocol of the editor on stdin and stdout.
    bool preview = false;
    std::string component;
    bool design = false;
    bool stdio = false;
    // U37: the profile of the program and of its frames (`--profile`, `--profile-memory`, `--profile-live`, ...).
    core::driver::ProfileArguments profile;
    // U20: how the application looks at the start (window/appearance.h).
    AppearanceOptions appearance;
    // Writes the declarations of the module ui for the tools (T80) into the file (`-`: stdout) and exits.
    std::string writeNatives;
    // U20: writes the compiled libraries embedded in the program (the controls) into the directory and exits.
    std::string writeLibraries;
    // What follows the options (the script and its arguments, U11); `--` ends the options.
    std::vector<std::string> arguments;
};

struct CommandLineResult
{
    CommandLine options;
    // Not empty when the arguments are wrong.
    std::string error;
};

// The arguments after the name of the program.
[[nodiscard]] CommandLineResult parseCommandLine(std::span<const char* const> arguments);

[[nodiscard]] std::string commandLineUsage(const std::string& program);

} // namespace ikizama::gui
