// The ikizama-lsp command as a function: its executable calls it, and so does `ikizama-dev` (T54: the one executable bundled
// with the VS Code extension).

#pragma once

#include <string>
#include <vector>

namespace ikizama::apps {

// Runs ikizama-lsp with its command line (the first argument is the name of the program, not read); returns the exit code.
int runLanguageServer(const std::vector<std::string>& arguments);

} // namespace ikizama::apps
