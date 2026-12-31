// ikizamac: the executable; the command itself is in ikizamac.cpp, shared with `ikizama-dev`.

#include <ikizama/core/common/platform.h>

#include "ikizamac.h"

#include <locale>

int main(int argc, char* argv[])
{
    std::locale::global(std::locale("C"));
    ikizama::core::common::platform::prepareConsole();
    return ikizama::apps::runCompiler(ikizama::core::common::platform::commandLineArguments(argc, argv));
}
