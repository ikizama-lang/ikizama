// ikizama-lsp: the executable; the command itself is in languageserver.cpp, shared with `ikizama-dev`.

#include <ikizama/core/common/platform.h>

#include "languageserver.h"

#include <locale>

int main(int argc, char* argv[])
{
    std::locale::global(std::locale("C"));
    return ikizama::apps::runLanguageServer(ikizama::core::common::platform::commandLineArguments(argc, argv));
}
