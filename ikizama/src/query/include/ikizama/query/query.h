#pragma once

// T67: what the compiler knows of a program, asked from outside an editor (docs/tools.md, "Asking about a program"): the
// answers of the language server, from the same semantic model, as text and as JSON. Nothing is printed here.

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/compiler/pipeline.h>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace query {

enum class Question {
    // The type of the expression at a place, or of a name.
    Type,
    // What a name is, and where it is declared.
    Definition,
    // Every place where a name is used.
    References,
    // The declarations of a file, nested.
    Symbols,
    // The members of the type of an expression, of a class, of a namespace, of a module or of a library.
    Members,
    // How a function is called.
    Signature,
    // The names that can be written at a place.
    Visible,
    // The interface of a file, of a compiled library or of a library of the language, without the bodies.
    Outline
};

[[nodiscard]] std::optional<Question> questionNamed(std::string_view name);
[[nodiscard]] const char* questionName(Question question);

// 1-based, the column in characters: as the diagnostics.
struct Position
{
    int line = 1;
    int column = 1;
};

// What a question is about: `main.iki:12:5`, or a file and a name in it, `main.iki` and `geo::Point.length`.
struct Target
{
    std::string file;
    std::optional<Position> position;

    // The place after the last characters of a path (`C:\a.iki:3:1`). An invalid one is an std::invalid_argument
    // ("main.iki:12" has no column).
    [[nodiscard]] static Target parse(const std::string& text);
};

struct Request
{
    Question question = Question::Type;
    Target target;
    // Instead of a position: a name visible at the top level of the file (`geo::area`), a member (`Point.length`), a type
    // (`list<int>.push`).
    std::string name;
    // Outline: also what is not exported; Members: also what is not public.
    bool all = false;
};

struct Options
{
    // The native modules that the programs can import; nullptr: the standard library.
    const core::common::NativeRegistry* natives = nullptr;
    // Where the compiled libraries are looked for, besides the folder of the file.
    std::vector<std::filesystem::path> libraryPaths;
    core::compiler::CompilerOptions compilerOptions;
    // Where the sources are read from; nullptr: the disk.
    const core::compiler::ModuleLoader* loader = nullptr;
    // The current folder: the files other than the one given are written relative to it.
    std::filesystem::path folder;
};

struct Answer
{
    enum class Status {
        Found,
        // Nothing to say: no name there, a place outside the file, an unknown name or library.
        NotFound,
        // The file cannot be read.
        Unreadable,
        // A .ikl file that is not valid.
        InvalidLibrary
    };

    Status status = Status::Found;
    // Lines, each with its end; empty unless Found.
    std::string text;
    // The answer, null unless Found.
    core::common::json::Value value;
    // Why there is no answer.
    std::string message;
    // The errors of the program (or of its project file, projectError): the answer can be incomplete.
    std::size_t errors = 0;
    std::string projectError;

    // The document of `--json`.
    [[nodiscard]] core::common::json::Value json(const Request& request) const;
};

[[nodiscard]] Answer ask(const Request& request, const Options& options);

} // namespace query
} // namespace ikizama
