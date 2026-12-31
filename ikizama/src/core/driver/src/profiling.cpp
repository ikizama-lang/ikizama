#include <ikizama/core/driver/profiling.h>

#include <ikizama/core/driver/driver.h>

#include <chrono>
#include <fstream>
#include <memory>
#include <utility>

namespace ikizama {
namespace core {
namespace driver {

bool ProfileArguments::parse(const std::vector<std::string>& args, std::size_t& index)
{
    const auto& arg = args[index];

    if (arg == "--profile-calls") {
        options.calls = true;

        if (m_needing.empty()) {
            m_needing = arg;
        }

        return true;
    }

    for (const std::string name : {"--profile", "--profile-memory", "--profile-live", "--profile-interval"}) {
        const bool attached = arg.starts_with(name + "=");

        if (arg != name && !attached) {
            continue;
        }

        if (!attached && index + 1 >= args.size()) {
            throw UsageError("missing value after " + name);
        }

        const auto value = attached ? arg.substr(name.size() + 1) : args[++index];

        if (name != "--profile-interval") {
            if (value.empty()) {
                throw UsageError("missing value after " + name);
            }

            (name == "--profile" ? file : name == "--profile-memory" ? memoryFile : liveFile) = value;
            return true;
        }

        const auto microseconds = parseThousandths(value).value_or(0);

        if (microseconds < 10 || microseconds > 1000000) {
            throw UsageError("invalid value '" + value +
                             "' for --profile-interval: a number of milliseconds from 0.01 to 1000");
        }

        options.interval = std::chrono::microseconds(microseconds);

        if (m_needing.empty()) {
            m_needing = name;
        }

        return true;
    }

    return false;
}

void ProfileArguments::check() const
{
    if (file.empty() && !m_needing.empty()) {
        throw UsageError("the option " + m_needing + " needs --profile");
    }

    if (!liveFile.empty() && !enabled()) {
        throw UsageError("the option --profile-live needs --profile or --profile-memory");
    }
}

::ikizama::core::vm::ProfileOptions ProfileArguments::vmOptions(std::function<std::string()> members) const
{
    auto result = options;
    result.time = !file.empty();
    result.memoryInterval = memoryFile.empty() ? 0 : ::ikizama::core::vm::ProfileOptions::DEFAULT_MEMORY_INTERVAL;

    if (!liveFile.empty()) {
        result.onProgress = [out = std::make_shared<std::ofstream>(pathFromUtf8(liveFile),
                                                                   std::ios::binary | std::ios::app),
                             members = std::move(members)](const auto& profile, auto recent) {
            *out << ::ikizama::core::vm::progressLine(profile, recent, 30, members ? members() : std::string()) << '\n';
            out->flush();
        };
    }

    return result;
}

bool writeProfile(const ::ikizama::core::vm::Profile& profile,
                  const ProfileArguments& arguments,
                  std::ostream& err,
                  bool colors,
                  const std::string& members)
{
    bool written = true;
    const auto write = [&](const std::string& file, const std::string& summary, const std::string& content) {
        err << summary;
        std::ofstream out(pathFromUtf8(file), std::ios::binary);
        out << content;
        out.close();

        if (!out) {
            printError(err, "cannot write the profile '" + file + "'", colors);
            written = false;
            return;
        }

        err << "\nwritten to " << file << "\n";
    };

    if (!arguments.file.empty()) {
        write(arguments.file,
              ::ikizama::core::vm::profileText(profile),
              ::ikizama::core::vm::cpuProfile(profile, members));
    }

    // T94.
    if (!arguments.memoryFile.empty()) {
        err << (arguments.file.empty() ? "" : "\n");
        write(
            arguments.memoryFile, ::ikizama::core::vm::memoryText(profile), ::ikizama::core::vm::heapProfile(profile));
    }

    return written;
}

} // namespace driver
} // namespace core
} // namespace ikizama
