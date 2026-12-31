#pragma once

// T52: `ikizama-dev fmt` (format.cpp).

#include <ikizama/core/compiler/formatter.h>

#include <string>
#include <vector>

struct FormatArguments
{
    // Files, directories (their `.iki` and `.ikui` files, and those of their subdirectories) or `-` (stdin to stdout).
    std::vector<std::string> inputs;
    // `--check`: rewrite nothing, list the files that are not formatted.
    bool check = false;
    // Its `components` is of stdin: the files have their extension.
    ::ikizama::core::compiler::FormatOptions options;
};

// Formats the files; returns the exit code: 0 done (with --check: every file is formatted), 1 a file has syntax errors
// (or, with --check, is not formatted), 66 a file cannot be read or written, 101 a bug of the formatter.
int runFormatCommand(const FormatArguments& args, bool colors);
