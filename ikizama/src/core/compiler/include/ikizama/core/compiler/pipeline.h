#pragma once

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/common/string.h>
#include <ikizama/core/compiler/componentcatalog.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/compiler/semanticmodel.h>
#include <ikizama/core/compiler/stmt.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

class ParseCache;

// The whole compilation of a source text (T20): scanner, parser, compiler. Used by the executables and by the test
// harness, so that they all run the same steps.
struct CompilationOptions
{
    CompilerOptions compilerOptions;
    // Stop after the parser (the syntax tree is in Compilation::statements).
    bool parseOnly = false;
    // Called with the parsed statements before the compilation (tests: trees the parser does not build).
    std::function<void(std::vector<std::shared_ptr<Stmt>>&)> beforeCompile;
    // The libraries that `import name;` can import (T27); nullptr: the standard library. The compiled code refers to
    // its functions: it must outlive the script.
    const ::ikizama::core::common::NativeRegistry* natives = nullptr;
    // T28: where `import name;` finds the compiled libraries (.ikl), after the libraries of natives; nullptr: none.
    const ::ikizama::core::common::LibraryLoader* libraries = nullptr;
    // T28: compile a library with this name instead of a program (written as a .ikl file).
    std::optional<std::string> libraryName;
    // U20: the other files of a library written in several files (`ikizamac --lib name a.iki b.iki`): with the main one
    // they are a single module, whose names they share without importing each other; they run in order, the main one
    // first.
    struct LibraryFile
    {
        std::string name;
        std::filesystem::path path;
        std::string text;
    };
    std::vector<LibraryFile> libraryFiles;
    // T50: build the semantic model (Compilation::model), also when the program has errors: the scanner and the parser
    // recover from them, and the compiler runs on what they keep (its diagnostics are not reported then: the syntax
    // errors come first). The diagnostics are the same as without it.
    bool semanticModel = false;
    // U18: describe the components of the files (Compilation::components).
    bool components = false;
    // T51: the syntax trees of the files met in earlier compilations, reused when their text did not change; nullptr:
    // none. Not thread safe: one compilation at a time.
    ParseCache* cache = nullptr;
    // T51: the compilation stops with CompilationCancelled when the flag becomes true (another thread sets it).
    const std::atomic<bool>* cancel = nullptr;
};

struct Compilation
{
    enum class Stage {
        Scan,
        Parse,
        Compile,
        // A bug of the compiler (InternalCompilerError): its diagnostic is the last one of the bag.
        Internal
    };

    // The compiled script; empty when the compilation failed (or with parseOnly).
    std::shared_ptr<::ikizama::core::common::Function> script;
    // Errors and warnings, in source order (the internal error, if any, last).
    ::ikizama::core::common::DiagnosticBag diagnostics;
    // The stage that failed; empty on success.
    std::optional<Stage> failedStage;
    // The syntax tree, when the parser succeeded (of the main file).
    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> statements;
    // compileProgram(): the source files, by file id (the main file first, then the modules in the order in which
    // they were found).
    std::vector<::ikizama::core::common::SourceFile> sources;
    // T51: the path of each source file (ModuleLoader::identify()), by file id.
    std::vector<std::filesystem::path> paths;
    // T50: with CompilationOptions::semanticModel (not with parseOnly).
    std::shared_ptr<const SemanticModel> model;
    // U18: with CompilationOptions::components, the components of its files.
    std::vector<ComponentDescription> components;

    [[nodiscard]] bool succeeded() const
    {
        return !failedStage.has_value();
    }
};

// T51: the scanner and parser results of the files of the programs (the language server compiles the same files again
// at every change of one of them). A file is found again by its identity, its file id in the program and its text;
// the trees are reused as they are, so the compiler never relies on what an earlier compilation left in them. The
// least recently used entries go beyond the capacity.
class ParseCache
{
public:
    explicit ParseCache(std::size_t capacity = 256) : m_capacity(capacity)
    {
    }

    struct Entry
    {
        std::string text;
        std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> statements;
        std::map<const Token*, std::string> documentation;
        std::vector<::ikizama::core::common::Diagnostic> diagnostics;
        bool scanFailed = false;
        bool parseFailed = false;
        std::uint64_t lastUse = 0;
    };

    // The entry of a file with this text, or nullptr. recovery: parsed for the semantic model.
    [[nodiscard]] const Entry* find(const std::filesystem::path& identity,
                                    int32_t fileId,
                                    bool recovery,
                                    const std::string& text);
    void store(const std::filesystem::path& identity, int32_t fileId, bool recovery, Entry entry);

    [[nodiscard]] std::size_t hits() const
    {
        return m_hits;
    }
    [[nodiscard]] std::size_t misses() const
    {
        return m_misses;
    }
    [[nodiscard]] std::size_t size() const
    {
        return m_entries.size();
    }

private:
    using Key = std::tuple<std::u8string, int32_t, bool>;
    std::map<Key, Entry> m_entries;
    std::size_t m_capacity;
    std::uint64_t m_clock = 0;
    std::size_t m_hits = 0;
    std::size_t m_misses = 0;
};

[[nodiscard]] Compilation compileSource(const ::ikizama::core::common::UnicodeString& source,
                                        const CompilationOptions& options = {});

// Where the modules come from (T26): the files of the disk (FileModuleLoader) or, in the tests, files in memory.
class ModuleLoader
{
public:
    virtual ~ModuleLoader() = default;

    // The identity of a file: two paths of the same file give the same result (an imported module is compiled once).
    [[nodiscard]] virtual std::filesystem::path identify(const std::filesystem::path& path) const
    {
        return path.lexically_normal();
    }

    // The text (UTF-8) of a file; empty when it cannot be read.
    [[nodiscard]] virtual std::optional<std::string> read(const std::filesystem::path& path) const = 0;
};

// Modules read from the disk; identify() resolves the path (symbolic links, `..`, the case of the names on
// case-insensitive systems) when the file exists.
class FileModuleLoader : public ModuleLoader
{
public:
    // T87: when this variable of the environment is set, the only folders whose files are read (with everything below them),
    // separated as in PATH: `ikizama-mcp` gives it to the tools that it runs, so that a program of an assistant cannot show
    // the lines of another file by importing it.
    static constexpr const char* FOLDERS_VARIABLE = "IKIZAMA_SOURCE_FOLDERS";
    [[nodiscard]] static bool isAllowed(const std::filesystem::path& path);

    [[nodiscard]] std::filesystem::path identify(const std::filesystem::path& path) const override;
    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& path) const override;
};

// Modules in memory, by path (lexically normalized), for the tests.
class MemoryModuleLoader : public ModuleLoader
{
public:
    void add(const std::filesystem::path& path, std::string text)
    {
        m_files[path.lexically_normal().generic_u8string()] = std::move(text);
    }

    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& path) const override
    {
        const auto it = m_files.find(path.lexically_normal().generic_u8string());
        return it == m_files.end() ? std::nullopt : std::optional(it->second);
    }

private:
    std::map<std::u8string, std::string> m_files;
};

// A whole program (T26): the main file (name shown in the diagnostics, path used to find the imported files, text)
// and the modules it imports, recursively, through the loader. The modules are found from the paths of the imports,
// relative to the importing file; a cycle of imports is an error. The program is compiled into one script, where
// every module runs once, after the modules it imports.
[[nodiscard]] Compilation compileProgram(const std::string& mainName,
                                         const std::filesystem::path& mainPath,
                                         const std::string& mainText,
                                         const ModuleLoader& loader,
                                         const CompilationOptions& options = {});

} // namespace compiler
} // namespace core
} // namespace ikizama
