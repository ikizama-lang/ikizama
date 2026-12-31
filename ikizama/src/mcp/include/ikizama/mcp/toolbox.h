#pragma once

// T87: the tools of Ikizama as an AI assistant calls them (docs/tools.md, "ikizama-mcp"): each one is a command of
// `ikizama-dev`, run in a process of its own, so that a program that never ends, exhausts the memory or crashes takes
// nothing with it. What a program may do and for how long is decided by who starts the server, never by the assistant.

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/permissions.h>
#include <ikizama/core/driver/limits.h>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace mcp {

struct ToolboxOptions
{
    // The executable `ikizama-dev`.
    std::filesystem::path tool;
    // The files of the tools, and the modules that they import, are inside these folders (with everything below them); the
    // relative paths start from the first one, which must be the current folder.
    std::vector<std::filesystem::path> folders;
    // Of the programs that are run.
    core::common::Permissions permissions;
    core::driver::RunLimits limits{
        .steps = 0, .memory = std::size_t{512} * 1024 * 1024, .time = std::chrono::seconds(10)};
    // `--lib-path`, `--natives`.
    std::vector<std::string> libraryPaths;
    std::vector<std::string> natives;
};

struct ToolResult
{
    std::string text;
    // The tool could not do what it was asked (wrong arguments, a file that is not there); a program with errors, or
    // that fails, is an ordinary answer.
    bool failed = false;
};

class Toolbox
{
public:
    explicit Toolbox(ToolboxOptions options);

    // `tools/list`: the tools with the schemas of their arguments.
    [[nodiscard]] core::common::json::Value describe() const;

    // nullopt: there is no tool with this name. cancelled is asked while a command runs: when it is true the command is
    // ended (and the result means nothing).
    [[nodiscard]] std::optional<ToolResult> call(std::string_view name,
                                                 const core::common::json::Value& arguments,
                                                 const std::function<bool()>& cancelled) const;

private:
    ToolboxOptions m_options;
};

// The section of a Markdown document whose title is this one (`## Containers`, `` ## `strings` ``; the case does not count),
// with its subsections; empty when there is none.
[[nodiscard]] std::string sectionOf(std::string_view document, std::string_view title);

} // namespace mcp
} // namespace ikizama
