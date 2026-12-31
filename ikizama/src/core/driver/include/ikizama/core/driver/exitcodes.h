#pragma once

namespace ikizama {
namespace core {
namespace driver {

// Exit codes of the executables (T20), documented in docs/tools.md. 64-73 come from the BSD sysexits.h, 101 from
// rustc.
inline constexpr int EXIT_OK = 0;
// ikizamac, ikizama-dev: the program has compilation errors.
inline constexpr int EXIT_COMPILE_ERROR = 1;
// ikizama, ikizama-dev: the program stopped with a runtime error.
inline constexpr int EXIT_RUNTIME_ERROR = 2;
// ikizama, ikizama-dev: the .ikb file is not a valid program (corrupted, wrong version, rejected by the verifier).
inline constexpr int EXIT_INVALID_BYTECODE = 3;
// ikizama, ikizama-dev: a compiled library the program imports is missing or incompatible (T28).
inline constexpr int EXIT_LINK_ERROR = 4;
// ikizama, ikizama-dev: the program went above a limit of the command line (T85: steps, memory, time).
inline constexpr int EXIT_LIMIT_EXCEEDED = 5;
// Wrong command line.
inline constexpr int EXIT_USAGE = 64;
// The input file cannot be read.
inline constexpr int EXIT_NO_INPUT = 66;
// The output file cannot be written.
inline constexpr int EXIT_CANNOT_CREATE = 73;
// A bug of the compiler (InternalCompilerError).
inline constexpr int EXIT_INTERNAL_ERROR = 101;

} // namespace driver
} // namespace core
} // namespace ikizama
