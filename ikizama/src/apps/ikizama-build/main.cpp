// ikizama-build: the executable; the command itself is in projectcommand.cpp, shared with `ikizama-dev`.

#include <ikizama/core/common/platform.h>

#include "projectcommand.h"

#include <locale>

int main(int argc, char* argv[])
{
    std::locale::global(std::locale("C"));
    ikizama::core::common::platform::prepareConsole();
    return ikizama::apps::runProjectCommand(ikizama::core::common::platform::commandLineArguments(argc, argv));
}
