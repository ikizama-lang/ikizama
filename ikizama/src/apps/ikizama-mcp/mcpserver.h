#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ikizama {
namespace apps {

// T87: `ikizama-mcp`, also `ikizama-dev mcp`. arguments[0] is the name of the command; tool: the executable `ikizama-dev`
// that does the work, empty when it is looked for beside this one and then in PATH.
int runMcpServer(const std::vector<std::string>& arguments, const std::filesystem::path& tool);

} // namespace apps
} // namespace ikizama
