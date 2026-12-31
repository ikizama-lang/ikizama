#pragma once

// T93: the profile of a run asked for on the command line (`--profile <file>`, T94: `--profile-memory <file>`).

#include <ikizama/core/vm/profile.h>

#include <cstddef>
#include <functional>
#include <ostream>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace driver {

struct ProfileArguments
{
    // The `.cpuprofile` to write; empty: no profile of the time.
    std::string file;
    // T94: the `.heapprofile` to write; empty: no profile of the memory.
    std::string memoryFile;
    // T94: where the lines of progressLine() go while the program runs, for the tool that shows it; empty: nowhere.
    std::string liveFile;
    // options.time, options.memoryInterval and options.onProgress are set by vmOptions().
    ::ikizama::core::vm::ProfileOptions options;

    // Reads args[index] when it is one of the options (index moves to its value when it is the next argument): false for
    // another option; a wrong or missing value is a UsageError.
    bool parse(const std::vector<std::string>& args, std::size_t& index);
    // After the whole command line: a UsageError when the other options are given without the ones they need.
    void check() const;

    [[nodiscard]] bool enabled() const
    {
        return !file.empty() || !memoryFile.empty();
    }

    // What the VM records (VirtualMachine::startProfile()). U37: members gives what an application adds to a line of the
    // live file (progressLine()).
    [[nodiscard]] ::ikizama::core::vm::ProfileOptions vmOptions(std::function<std::string()> members = {}) const;

private:
    // The first option that needs `--profile`.
    std::string m_needing;
};

// For the usage texts.
inline constexpr const char* PROFILE_OPTIONS_USAGE =
    R"(Profile (where the program spends its time; also when it stops with an error or goes above a limit):
  --profile <file>         write the profile, a .cpuprofile that VS Code opens, and a summary on stderr
  --profile-calls          measure every call instead of taking samples: exact counts, but slower, and the small
                           functions look slower than they are
  --profile-interval <ms>  the time between two samples (default 1; also 0.1)
  --profile-memory <file>  write who allocates the memory, how much is in use in the time and the garbage collector, a
                           .heapprofile that VS Code opens, and a summary on stderr; also without --profile
  --profile-live <file>    while the program runs, append the profile so far, a line of JSON (for the editors)
)";

// Writes the files and the summaries (on err); false, with an error on err, when a file cannot be written. U37: members is
// what an application adds to the `.cpuprofile` (cpuProfile()).
bool writeProfile(const ::ikizama::core::vm::Profile& profile,
                  const ProfileArguments& arguments,
                  std::ostream& err,
                  bool colors,
                  const std::string& members = {});

} // namespace driver
} // namespace core
} // namespace ikizama
