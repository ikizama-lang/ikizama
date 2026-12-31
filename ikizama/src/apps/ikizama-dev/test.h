#pragma once

// T44f: `ikizama-dev test` (test.cpp); T77: also `ikizama-build test`, which gives the files and their libraries.

#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/deterministicoptions.h>
#include <ikizama/core/common/permissions.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/driver/limits.h>
#include <ikizama/core/driver/profiling.h>
#include <ikizama/testing/testreport.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

struct TestArguments
{
    // A file, or a directory: its `.iki` files with tests.
    std::string input;
    // Rewrite the snapshots (`--bless`, IKIZAMA_BLESS=1).
    bool bless = false;
    // Only the tests whose name has this text.
    std::string filter;
    // T54: `--only <function>`: only the tests of these functions (as `--list` names them, with their namespaces).
    std::vector<std::string> only;
    // `--format=json`.
    bool json = false;
    // `--list`: the tests, without running them.
    bool list = false;
    std::vector<std::string> libraryPaths;
    const ::ikizama::core::common::NativeRegistry* natives = nullptr;
    ::ikizama::core::compiler::CompilerOptions compilerOptions;
    ::ikizama::core::common::Permissions permissions;
    // T71: `--deterministic`.
    std::optional<::ikizama::core::common::DeterministicOptions> deterministic;
    // T85: of the top-level code of a file, of each test and of each example.
    ::ikizama::core::driver::RunLimits limits;
    // T93: of the tests, all the files together (not of the examples); recorded by runTestFile() in recordedProfile.
    ::ikizama::core::driver::ProfileArguments profile;
    ::ikizama::core::vm::Profile* recordedProfile = nullptr;
    std::vector<std::string> programArguments;
    // T77: the command that writes the snapshots, for the messages.
    std::string updateCommand = "ikizama-dev test --bless";
    // T70: run the examples of the documentation of the modules that the file imports too, not only its own.
    bool examplesOfModules = false;
};

// Runs (or lists) the tests of a file and the examples of its documentation (T70), shown with this name in the report, with the compiled libraries that it can import.
::ikizama::testing::FileReport runTestFile(const std::string& name,
                                           const std::filesystem::path& path,
                                           const ::ikizama::core::common::LibraryLoader& libraries,
                                           const TestArguments& args,
                                           bool colors);

// T93: runs the reports with the profile that the arguments ask for, written at their end: the exit code of the reports,
// or EXIT_CANNOT_CREATE when it is 0 and the profile cannot be written.
int withTestProfile(TestArguments& args, bool colors, const std::function<int()>& run);

// Runs (or lists) the tests and prints what happened; returns the exit code: 0 every test passed, 1 a file does not
// compile, 2 a test failed or the program stopped before its tests.
int runTestCommand(const TestArguments& args, bool colors);
