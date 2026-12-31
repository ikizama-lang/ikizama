#pragma once

// U12b: `ikizama-gui mcp [app.iki]` (docs/testing.md "The MCP server"): a server of the Model Context Protocol on stdin and
// stdout, whose tools are the commands of `ikizama-gui drive`: an assistant (Claude Code: `claude mcp add ikizama-gui
// -- ikizama-gui mcp`) launches an application, reads its tree, clicks, types, looks at its screenshots, as it would
// use a web page. JSON-RPC 2.0, one message per line (the stdio transport of MCP); the protocol is mcp::Protocol, shared
// with `ikizama-mcp`.
//
// The applications run on the main thread (DrivenApplication), one at a time; the messages are read on a thread of
// their own, which waits for the answer of each tool.
#include "testing/driverunner.h"

#include <iosfwd>
#include <span>
#include <string>

namespace ikizama::gui::apptest {

struct McpOptions
{
    // The application that `launch` starts without a program, and that the first tool starts when none runs; its
    // options (scale, permissions, ...) are those of every application of the server.
    DriveOptions drive;
    bool help = false;
};

struct McpCommandLine
{
    McpOptions options;
    std::string error;
};

// The arguments after `mcp`.
[[nodiscard]] McpCommandLine parseMcpArguments(std::span<const char* const> arguments);
[[nodiscard]] std::string mcpUsage(const std::string& program);

// The server, until the client closes its input (main thread); the exit code.
int runMcp(const McpOptions& options, std::istream& in, std::ostream& out, std::ostream& err);

} // namespace ikizama::gui::apptest
