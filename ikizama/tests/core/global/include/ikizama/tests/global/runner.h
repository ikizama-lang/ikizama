#pragma once

#include <ikizama/core/common/string.h>
#include <ikizama/core/common/variant.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/vm/heap.h>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace ikizama {
namespace tests {

// Pipeline stage that produced an error.
enum class Stage {
    Scan,
    Parse,
    Compile,
    Runtime,
    // An exception that none of the stages is expected to throw (bug in the implementation).
    Internal
};

[[nodiscard]] std::string toString(Stage stage);
[[nodiscard]] std::optional<Stage> stageFromString(const std::string& str);

struct ErrorInfo
{
    Stage stage = Stage::Internal;
    // Catalog code (docs/errors.md); empty for internal errors.
    std::string code;
    std::string message;
    // 1-based; empty when the stage does not report a position.
    std::optional<int> line;
    std::optional<int> column;
    // Runtime errors: "<function>:<line>" per frame (1-based line), innermost first.
    std::vector<std::string> stackTrace;
    // Runtime errors: the full text of the error, as printed to users.
    std::string details;
};

// Human readable form: "<stage> <line>[:<column>] <message>".
[[nodiscard]] std::string toString(const ErrorInfo& error);

struct RunOptions
{
    // When true, the chunk disassembly is stored in RunResult::disassembly (useful in failure reports).
    bool disassemble = false;
    // Overrides VirtualMachine::DEFAULT_MAX_CALL_DEPTH.
    std::optional<std::size_t> maxCallDepth;
    // GC stress mode of the VM (T47: true is Heap::Stress::Incremental). When not set, it comes from the environment
    // variable IKIZAMA_GC_STRESS (used by a CI run of the whole test suite): 1 for Incremental, `full` for Full.
    std::optional<bool> gcStress;
    // T47: the stress mode, instead of gcStress.
    std::optional<::ikizama::core::vm::Heap::Stress> gcStressMode;
    // Name of the source file in diagnostics and stack traces.
    std::string fileName = "<input>";
    // Called with the parsed statements before the compilation, to test the compiler on trees the parser does
    // not build (e.g. internal compiler errors, T16e).
    std::function<void(std::vector<std::shared_ptr<::ikizama::core::compiler::Stmt>>&)> beforeCompile;
    // T18: the compiled program is written in the .ikb format and read back before running it; the disassembly of
    // every function must not change (otherwise an Internal error is reported).
    bool roundTrip = false;
    // T18: run this .ikb file instead of the compiled program (the source is still compiled, and its .ikb is in
    // RunResult::bytecode): reference files checked in the repository.
    std::optional<std::vector<std::byte>> runBytecode;
    // T26: the files that the program can import, and the path of the program (the imports are relative to it;
    // default: fileName). Without a loader nothing can be imported.
    std::shared_ptr<const ::ikizama::core::compiler::ModuleLoader> moduleLoader;
    std::filesystem::path mainPath;
    // When false, the program is compiled (and written in RunResult::bytecode with roundTrip) but not run: programs
    // that never end (T19).
    bool execute = true;
    // Warnings enabled/disabled and as errors (T17).
    ::ikizama::core::compiler::CompilerOptions compilerOptions;
    // The libraries the program can import (T27, T34a); nullptr: the standard library.
    const ::ikizama::core::common::NativeRegistry* natives = nullptr;
};

struct RunResult
{
    // Value returned by the script; empty when an error occurred.
    std::optional<::ikizama::core::common::Variant> value;
    // Everything written by print/println, including what was printed before an error.
    std::string output;
    // The first error (of the earliest stage that failed).
    std::optional<ErrorInfo> error;
    // All the diagnostics rendered as shown to users (without colors), with the summary line for compile-time
    // errors and warnings; empty without diagnostics.
    std::string diagnostics;
    std::string disassembly;
    // The .ikb form of the compiled program (with roundTrip or runBytecode).
    std::vector<std::byte> bytecode;
    // Values left on the VM stack when the script returned (only meaningful without errors).
    std::size_t finalStackSize = 0;
    // Objects still on the VM heap when the script returned (only meaningful without errors).
    std::size_t finalHeapSize = 0;
};

// Runs source through scanner -> parser -> compiler -> VM, never throws.
[[nodiscard]] RunResult runSource(const ::ikizama::core::common::UnicodeString& source, const RunOptions& options = {});

[[nodiscard]] inline RunResult runSource(const std::string& sourceUtf8, const RunOptions& options = {})
{
    return runSource(::ikizama::core::common::UnicodeString::fromUTF8(sourceUtf8), options);
}

// Typed, human readable form of a value: none, true, 42, 42.5, "text" (with \n, \t, \", \\ escapes).
[[nodiscard]] std::string toLiteral(const ::ikizama::core::common::Variant& value);

// Inverse of toLiteral. Returns empty on syntax error.
[[nodiscard]] std::optional<::ikizama::core::common::Variant> parseLiteral(const std::string& literal);

// Decodes \n, \t, \r, \", \\ escapes.
[[nodiscard]] std::string unescape(const std::string& str);
// Inverse of unescape (only for the characters above).
[[nodiscard]] std::string escape(const std::string& str);

} // namespace tests
} // namespace ikizama
