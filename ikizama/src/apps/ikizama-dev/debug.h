#pragma once

// T86: `ikizama-dev run` with the options of the debugger (debug.cpp).

#include <ikizama/core/common/deterministicoptions.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/permissions.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/driver/limits.h>
#include <ikizama/probe/probe.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// For the usage text.
inline constexpr const char* DEBUG_OPTIONS_USAGE =
    R"(Debugging (run: the program never waits; what is asked for is written on stderr while it runs):
  --break [<file>:]<line>[:<condition>]
                        each time the line is reached (and the condition, an expression, is true): the variables and
                        the stack (repeatable; without a file, the one given)
  --print [<file>:]<line>=<expression>
                        each time the line is reached: the value of the expression (repeatable)
  --trace-calls[=<f,g>] the calls of the functions named (`area`, `Point::length`), or of all: arguments and value
  --trace-depth <n>     the calls written inside one another (default 10)
  --on-error            at the error that ends the program: the variables of every function on the stack
  --debug-limit <n>     how many times each point and each function is written (default 20)
  --debug-format <f>    text (default) or json: an object for each line
)";

// Reads args[index] when it is one of the options (index moves to its value when it is the next argument): false for
// another option; a wrong or missing value is a driver::UsageError.
bool parseDebugOption(const std::vector<std::string>& args, std::size_t& index, ikizama::probe::Options& options);

struct DebugArguments
{
    // A file whose compilation succeeded, as it was given.
    std::string input;
    std::string text;
    const ikizama::core::common::NativeRegistry* natives = nullptr;
    const ikizama::core::common::LibraryLoader* libraries = nullptr;
    ikizama::core::compiler::CompilerOptions compilerOptions;
    ikizama::core::common::Permissions permissions;
    std::optional<ikizama::core::common::DeterministicOptions> deterministic;
    ikizama::core::driver::RunLimits limits;
    std::vector<std::string> programArguments;
    ikizama::probe::Options debug;
    bool jsonErrors = false;
};

// Runs the program: the exit codes of `run`; EXIT_USAGE, before running it, when an option does not fit the program.
int runWithDebugger(const DebugArguments& args, bool colors);
