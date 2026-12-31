// The ikizama-build command as a function: its executable calls it, and so does `ikizama-dev project` (T77).

#pragma once

#include <string>
#include <vector>

namespace ikizama::apps {

// Runs ikizama-build with its command line (the first argument is the name of the program, not read); returns the exit
// code.
int runProjectCommand(const std::vector<std::string>& arguments);

} // namespace ikizama::apps
