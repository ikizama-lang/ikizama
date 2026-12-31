#pragma once

#include <exception>
#include <set>
#include <string>
#include <string_view>

namespace ikizama {
namespace core {
namespace compiler {

// T51: thrown by a compilation that was cancelled (CompilationOptions::cancel, Compiler::setCancel()).
struct CompilationCancelled : std::exception
{
    [[nodiscard]] const char* what() const noexcept override
    {
        return "compilation cancelled";
    }
};

// Options of a compilation (T17): which warnings are reported and whether they are errors.
struct CompilerOptions
{
    // Warnings that are off unless enabled (none since T36, which enabled W0007).
    static const std::set<std::string>& warningsDisabledByDefault()
    {
        static const std::set<std::string> codes;
        return codes;
    }

    // Explicitly enabled and disabled warnings (codes), on top of the defaults.
    std::set<std::string> enabledWarnings;
    std::set<std::string> disabledWarnings;
    // Every warning is reported as an error (and the compilation fails).
    bool warningsAsErrors = false;
    // U18: the objects of the components know where they are written (file, position, path in the component), for the
    // tools of the host.
    bool componentSources = true;
    // U32: the component that a file of components run as a program shows (its name in the file, `Card`), instead of its
    // last exported one (the preview of `ikizama-gui`); E0267 when the file has no such component with a base class.
    std::string shownComponent;

    [[nodiscard]] bool isWarningEnabled(const std::string& code) const
    {
        if (disabledWarnings.contains(code)) {
            return false;
        }

        return enabledWarnings.contains(code) || !warningsDisabledByDefault().contains(code);
    }

    // Applies a flag in the form of the command line (T20) and of the `compile-flags` directive of the tests:
    // `-W error` (warnings are errors), `-W <code>` (enable a warning), `-A <code>` (allow: disable a warning).
    // Returns false when the flag is not recognized.
    bool applyFlag(std::string_view flag, std::string_view value)
    {
        const auto isWarningCode = [](std::string_view code) {
            return code.size() == 5 && code[0] == 'W';
        };

        if (flag == "-W" && value == "error") {
            warningsAsErrors = true;
            return true;
        }

        if (flag == "-W" && isWarningCode(value)) {
            enabledWarnings.emplace(value);
            disabledWarnings.erase(std::string(value));
            return true;
        }

        if (flag == "-A" && isWarningCode(value)) {
            disabledWarnings.emplace(value);
            enabledWarnings.erase(std::string(value));
            return true;
        }

        return false;
    }
};

} // namespace compiler
} // namespace core
} // namespace ikizama
