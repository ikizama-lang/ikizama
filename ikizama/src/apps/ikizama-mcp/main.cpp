// ikizama-mcp: the executable; the command itself is in mcpserver.cpp, shared with `ikizama-dev`.

#include <ikizama/core/common/platform.h>

#include "mcpserver.h"

#include <locale>

int main(int argc, char* argv[])
{
    std::locale::global(std::locale("C"));
    return ikizama::apps::runMcpServer(ikizama::core::common::platform::commandLineArguments(argc, argv), {});
}
