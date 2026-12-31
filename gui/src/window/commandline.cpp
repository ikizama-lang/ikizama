#include "window/commandline.h"

#include <ikizama/core/driver/driver.h>

#include <charconv>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace ikizama::gui {

namespace {

template <typename Number>
bool parseNumber(std::string_view text, Number& value)
{
    const char* end = text.data() + text.size();
    const auto [pointer, error] = std::from_chars(text.data(), end, value);
    return error == std::errc{} && pointer == end;
}

// std::from_chars of floating point numbers is missing in the libc++ of Xcode 16; the command line is in the "C"
// locale (nothing calls setlocale).
template <>
bool parseNumber(std::string_view text, float& value)
{
    const std::string copy(text);

    if (copy.empty()) {
        return false;
    }

    char* end = nullptr;
    value = std::strtof(copy.c_str(), &end);
    return end == copy.c_str() + copy.size();
}

// The options with a value, also written `--option=value`.
bool takesValue(std::string_view option)
{
    return option == "--frames" || option == "--scale" || option == "--size" || option == "--windows" ||
           option == "--demo" || option == "--screenshot" || option == "--lib-path" || option == "--error-window" ||
           option == "--write-natives" || option == "--write-libraries" || option == "--record" ||
           option == "--appearance" || option == "--component" || option == "--data-folder";
}

} // namespace

CommandLineResult parseCommandLine(std::span<const char* const> arguments)
{
    CommandLineResult result;
    CommandLine& options = result.options;

    for (std::size_t index = 0; index < arguments.size(); ++index) {
        std::string_view argument = arguments[index];

        if (argument == "-h") {
            options.help = true;
            continue;
        }

        if (!argument.starts_with("--")) {
            options.arguments.assign(arguments.begin() + std::ptrdiff_t(index), arguments.end());
            break;
        }

        if (argument == "--") {
            options.arguments.assign(arguments.begin() + std::ptrdiff_t(index) + 1, arguments.end());
            break;
        }

        // T69: `--allow-read[=<paths>]`, ...
        if (argument.starts_with("--allow-")) {
            try {
                if (core::driver::parsePermissionOption(std::string(argument), options.permissions)) {
                    continue;
                }
            } catch (const std::exception& error) {
                result.error = error.what();
                return result;
            }

            result.error = "unknown option " + std::string(argument);
            return result;
        }

        // U37: `--profile <file>`, `--profile-live=<file>`, ...
        if (argument.starts_with("--profile")) {
            const std::vector<std::string> all(arguments.begin(), arguments.end());

            try {
                if (options.profile.parse(all, index)) {
                    continue;
                }
            } catch (const std::exception& error) {
                result.error = error.what();
                return result;
            }

            result.error = "unknown option " + std::string(argument);
            return result;
        }

        std::optional<std::string_view> attached;

        if (const std::size_t equals = argument.find('='); equals != std::string_view::npos) {
            const std::string_view name = argument.substr(0, equals);

            if (takesValue(name) || name == "--dump-tree") {
                attached = argument.substr(equals + 1);
                argument = name;
            }
        }

        const auto value = [&]() -> std::optional<std::string_view> {
            if (attached) {
                return attached;
            }

            if (index + 1 >= arguments.size()) {
                result.error = std::string(argument) + " needs a value";
                return std::nullopt;
            }

            return std::string_view(arguments[++index]);
        };
        if (argument == "--system-fonts") {
            options.systemFonts = true;
        }
        else if (argument == "--headless") {
            options.headless = true;
        }
        else if (argument == "--animate") {
            options.animate = true;
        }
        else if (argument == "--rtl") {
            options.rightToLeft = true;
        }
        else if (argument == "--help") {
            options.help = true;
        }
        else if (argument == "--version") {
            options.version = true;
        }
        else if (argument == "--dap") {
            options.dap = true;
        }
        else if (argument == "--watch") {
            options.watch = true;
        }
        else if (argument == "--preview") {
            options.preview = true;
        }
        else if (argument == "--design") {
            options.design = true;
        }
        else if (argument == "--stdio") {
            options.stdio = true;
        }
        else if (argument == "--component") {
            const auto text = value();

            if (!text) {
                return result;
            }

            if (text->empty()) {
                result.error = "--component needs the name of a component";
                return result;
            }

            options.component = std::string(*text);
        }
        else if (argument == "--dump-tree") {
            if (attached && *attached != "properties") {
                result.error = "--dump-tree takes only =properties";
                return result;
            }

            options.dumpTree = true;
            options.dumpTreeProperties = attached.has_value();
        }
        else if (argument == "--demo") {
            const auto text = value();

            if (!text) {
                return result;
            }

            if (*text != "cards" && *text != "layout" && *text != "input") {
                result.error = "--demo needs cards, layout or input";
                return result;
            }

            options.demo = std::string(*text);
        }
        else if (argument == "--screenshot" || argument == "--lib-path" || argument == "--write-natives" ||
                 argument == "--write-libraries" || argument == "--record" || argument == "--data-folder") {
            const auto text = value();

            if (!text) {
                return result;
            }

            if (text->empty()) {
                result.error = std::string(argument) + " needs a value";
                return result;
            }

            if (argument == "--screenshot") {
                options.screenshot = std::string(*text);
            }
            else if (argument == "--lib-path") {
                options.libraryPaths.emplace_back(*text);
            }
            else if (argument == "--write-libraries") {
                options.writeLibraries = std::string(*text);
            }
            else if (argument == "--record") {
                options.record = std::string(*text);
            }
            else if (argument == "--data-folder") {
                options.dataFolder = std::string(*text);
            }
            else {
                options.writeNatives = std::string(*text);
            }
        }
        else if (argument == "--appearance") {
            const auto text = value();

            if (!text) {
                return result;
            }

            if (!readAppearance(*text, options.appearance, result.error)) {
                result.error = "--appearance: " + result.error;
                return result;
            }
        }
        else if (argument == "--error-window") {
            const auto text = value();

            if (!text) {
                return result;
            }

            if (*text == "auto") {
                options.errorWindow = CommandLine::ErrorWindow::Auto;
            }
            else if (*text == "always") {
                options.errorWindow = CommandLine::ErrorWindow::Always;
            }
            else if (*text == "never") {
                options.errorWindow = CommandLine::ErrorWindow::Never;
            }
            else {
                result.error = "--error-window needs auto, always or never";
                return result;
            }
        }
        else if (argument == "--frames") {
            const auto text = value();

            if (!text) {
                return result;
            }

            std::uint64_t frames = 0;

            if (!parseNumber(*text, frames) || frames == 0) {
                result.error = "--frames needs a number of frames greater than 0";
                return result;
            }

            options.frames = frames;
        }
        else if (argument == "--windows") {
            const auto text = value();

            if (!text) {
                return result;
            }

            int windows = 0;

            if (!parseNumber(*text, windows) || windows < 1 || windows > 16) {
                result.error = "--windows needs a number from 1 to 16";
                return result;
            }

            options.windows = windows;
        }
        else if (argument == "--scale") {
            const auto text = value();

            if (!text) {
                return result;
            }

            float scale = 0;

            if (!parseNumber(*text, scale) || !(scale >= 0.25f && scale <= 8.0f)) {
                result.error = "--scale needs a number from 0.25 to 8";
                return result;
            }

            options.scale = scale;
        }
        else if (argument == "--size") {
            const auto text = value();

            if (!text) {
                return result;
            }

            const std::size_t x = text->find('x');
            float width = 0;
            float height = 0;

            if (x == std::string_view::npos || !parseNumber(text->substr(0, x), width) ||
                !parseNumber(text->substr(x + 1), height) ||
                !(width >= 1 && height >= 1 && width <= 16384 && height <= 16384)) {
                result.error = "--size needs a size like 800x600";
                return result;
            }

            options.width = width;
            options.height = height;
        }
        else {
            result.error = "unknown option " + std::string(argument);
            return result;
        }
    }

    if (!options.screenshot.empty() && !options.headless) {
        result.error = "--screenshot needs --headless (the pixels of a window of the system are not read back)";
    }

    if (!options.record.empty() && (options.headless || options.arguments.empty() || options.dap)) {
        result.error = "--record records the use of a program in its windows: a program, without --headless or --dap";
    }

    try {
        options.profile.check();
    } catch (const std::exception& error) {
        result.error = error.what();
    }

    if (options.profile.enabled() && (options.arguments.empty() || options.dap || options.preview)) {
        result.error = "--profile records the run of a program: a program, without --dap or --preview";
    }

    if (!options.preview && (!options.component.empty() || options.design || options.stdio)) {
        result.error = "--component, --design and --stdio are options of --preview";
    }

    if (options.preview && (options.arguments.empty() || options.dap || !options.record.empty())) {
        result.error = "--preview shows the components of a file: a file, without --dap or --record";
    }

    return result;
}

std::string commandLineUsage(const std::string& program)
{
    return "Usage: " + program + " [options] <app.iki | app.ikb> [arguments...]\n" + "       " + program +
           " test [options] <app.iki | directory>\n" + "       " + program + " drive [options] <app.iki>      " +
           program + " mcp [options] [app.iki]\n" + "       " + program +
           " --dap | --write-natives <file> | --demo <name>\n" + "       " + program +
           " --preview [--component <name>] [--design] [--stdio] <file.ikui>\n"
           "\n"
           "Runs an application written in Ikizama with the module ui: a source file (compiled with its modules) or a\n"
           "program compiled by `ikizamac`. The arguments after the file are the program's (os::args()).\n"
           "`" +
           program + " test` runs the tests of applications (`" + program + " test --help`), `" + program +
           " drive` drives one\n"
           "with commands, `" +
           program +
           " mcp` is a server of the Model Context Protocol that drives them.\n"
           "\n"
           "Options:\n"
           "  --headless             no window of the system: offscreen targets and virtual time (60 frames a second)\n"
           "  --system-fonts         headless: the fonts of the system too, not only the embedded one (the texts in other\n"
           "                         scripts; the result depends on the machine)\n"
           "  --frames <n>           quit after n frames (headless: n iterations)\n"
           "  --data-folder <dir>    the folder of the data of the application (ui::applicationFolder(), the windows\n"
           "                         remembered); by default the one of the system for the name of the program, headless\n"
           "                         a new temporary folder\n"
           "  --size <w>x<h>         the logical size of the windows of the demo\n"
           "  --scale <s>            headless: the scale of the windows (2: twice the pixels of the logical size)\n"
           "  --screenshot <png>     headless: at the end, the last frame of each window open into a PNG file (the\n"
           "                         second window into <png stem>-2.png, ...)\n"
           "  --dump-tree[=properties]\n"
           "                         the textual tree of each window on stdout when it goes (closed by the user, or\n"
           "                         open at the end), with the properties that are not their default\n"
           "  --lib-path <dir>       look for the compiled libraries (.ikl) the program imports in <dir> (repeatable),\n"
           "                         before IKIZAMA_PATH and lib/ikizama of the installation\n"
           "  --appearance <words>   how the application looks at the start: system, light or dark, compact, normal or\n"
           "                         touch, an accent color, high-contrast (`--appearance \"dark compact #e11d48\"`)\n"
           "  --error-window <when>  show the errors in a window of the system: auto (when there is no terminal),\n"
           "                         always, never\n"
           "  --watch                the hot reload: the files of the program are watched, and a change is seen in the\n"
           "                         windows open, with what the user did (errors over the windows until it compiles)\n"
           "  --preview              the preview of a component (the last exported one of the file, or --component), with\n"
           "                         the files watched as --watch, a component marked #[ui::preview] shown with its\n"
           "                         appearance; Alt+click on an item says where it is written\n"
           "  --component <name>     --preview: the component shown\n"
           "  --design               --preview: the design mode, nothing of the logic runs (no input reaches the\n"
           "                         items, no timer fires, no animation), a click selects an item\n"
           "  --stdio                --preview: the protocol of the editor (JSON-RPC, as LSP) on stdin and stdout; the\n"
           "                         preview ends with its input\n"
           "  --record <file>        write what the user does in the windows as commands of `" +
           program +
           " drive`, which\n"
           "                         plays them again (`drive app.iki --script <file>`)\n"
           "  --dap                  the debug adapter of the applications: the Debug Adapter Protocol on stdin and\n"
           "                         stdout (started by the editor)\n"
           "  --write-natives <file> write the declarations of the module ui for ikizamac, ikizama-lsp and ikizama-dap\n"
           "                         into the file (- for stdout) and exit\n"
           "  --write-libraries <dir>\n"
           "                         write the compiled libraries inside the program (the controls: controls.ikl) into\n"
           "                         the directory, for the --lib-path of the same tools, and exit\n"
           "  --demo <name>          without a program: a demo of the library, cards (the renderer, the text), layout\n"
           "                         (anchors and layouts) or input (pointer, keyboard, focus, scrolling)\n"
           "  --windows <n>          the number of windows of the demo\n"
           "  --animate              the demo animates its windows\n"
           "  --rtl                  the layout demo right to left\n"
           "  -h, --help             print this help and exit\n"
           "  --version              print the version and exit\n"
           "\n" +
           core::driver::PERMISSION_OPTIONS_USAGE + "\n" + core::driver::PROFILE_OPTIONS_USAGE +
           "  The profile has the frames too: the ones slower than the screen (16.7 ms), with what the program did for them\n"
           "  (docs/tools.md, \"The profile of an application\").\n"
           "\n"
           "Exit codes: 0 the application ended (or the code of os::exit), 1 compilation errors, 2 runtime error of the\n"
           "top level, 3 not a valid .ikb file, 4 a library is missing or incompatible, 64 wrong command line, 66 file\n"
           "not readable, 73 a screenshot or a\n"
           "profile not written.\n";
}

} // namespace ikizama::gui
