#pragma once

#include <ikizama/core/common/function.h>
#include <ikizama/core/common/library.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace vm {

// T28: a program that cannot be linked to the compiled libraries it imports (docs/errors.md, E0600-E0699): a library
// that is missing, invalid, or without a name the program uses. Nothing has run.
class LinkError : public std::runtime_error
{
public:
    LinkError(std::string code, const std::string& message, std::vector<std::string> notes = {})
        : std::runtime_error(message)
        , m_code(std::move(code))
        , m_notes(std::move(notes))
    {
    }

    [[nodiscard]] const std::string& code() const
    {
        return m_code;
    }

    [[nodiscard]] const std::vector<std::string>& notes() const
    {
        return m_notes;
    }

private:
    std::string m_code;
    std::vector<std::string> m_notes;
};

// T28: a program with the compiled libraries it needs, directly or through other libraries: each library once, in the
// order in which they run (every library after the ones it imports), the program last.
struct LinkedProgram
{
    struct Unit
    {
        std::shared_ptr<::ikizama::core::common::Function> script;
        // The name and the version of the library; empty for the program.
        std::string name;
        std::string version;
        // The source files, by file id (empty without debug information).
        std::vector<std::string> sourceNames;
        // For each upvalue of the script (its imported names): the unit that holds the variable, and its slot.
        struct Binding
        {
            std::size_t unit = 0;
            ikisize_t slot = 0;
        };
        std::vector<Binding> bindings;
        // The directory of the sources of a library (BytecodeReader::Program::sourceRoot; empty when unknown).
        std::string sourceRoot;
        // T93: where the source files are, by file id, for the tools that open them; empty, or shorter, when unknown.
        std::vector<std::string> sourcePaths;
    };
    std::vector<Unit> units;

    [[nodiscard]] const Unit& program() const
    {
        return units.back();
    }
};

// Finds the libraries of a program (recursively) with the loader and binds every imported name to the variable of its
// library, checking that it is there with the same kind and type, and that the classes whose layout the program uses
// have the same fields. Throws LinkError. libraries may be nullptr for a program that imports no compiled library.
[[nodiscard]] LinkedProgram link(const std::shared_ptr<::ikizama::core::common::Function>& script,
                                 const std::vector<std::string>& sourceNames,
                                 const ::ikizama::core::common::LibraryLoader* libraries);

// T93: where the source files are (LinkedProgram::Unit::sourcePaths): the ones of the program, by file id (empty: not
// known), and the ones of the libraries, from their sourceRoot.
void setSourcePaths(LinkedProgram& program, const std::vector<std::filesystem::path>& paths);

} // namespace vm
} // namespace core
} // namespace ikizama
