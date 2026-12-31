#pragma once

// T67: `ikizama-dev query` (query.cpp).

#include <string>
#include <vector>

// Answers a question about a program; args[0] is the name of the command, as for the other tools. Returns the exit code:
// 0 there is an answer, 1 there is none, 3 a compiled library is not valid, 64 wrong command line, 66 a file cannot be
// read.
int runQueryCommand(const std::vector<std::string>& args);
