// ikizama-dap: the executable; the command itself is in debugadapter.cpp, shared with `ikizama-dev`.

#include <ikizama/core/common/platform.h>

#include "debugadapter.h"

#include <locale>

int main(int argc, char* argv[])
{
    std::locale::global(std::locale("C"));
    return ikizama::apps::runDebugAdapter(ikizama::core::common::platform::commandLineArguments(argc, argv));
}
