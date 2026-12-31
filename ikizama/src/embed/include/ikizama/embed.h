#pragma once

// The embedding API of Ikizama (T45): Ikizama as the scripting language of an application, like Lua.
//
//     ikizama::embed::Vm vm;
//     auto program = vm.compile("export fun add(a : int, b : int) : int { return a + b; }");
//     if (!program) { std::cerr << program.error().text; return; }
//     vm.run(program.value());
//     auto sum = vm.call("add", {1, 2});   // Result<Value>: sum.value().asInt() == 3
//
// Nothing throws through the API: compilation, loading and runtime errors are returned as values (Error, with the
// rendered text that the tools print). A VM is independent of the others (no global state): VMs can run in different
// threads, one thread per VM at a time. A Program can be run by several VMs, also in different threads.
//
// The application gives the scripts its own functions and classes through a NativeRegistry (T27, T34a), possibly
// with only some modules of the standard library (a sandbox without `io`): see Library for typed functions.
// Guide: docs/embedding.md.

#include <ikizama/core/common/diagnostic.h>
#include <ikizama/core/common/function.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/snapshots.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/compileroptions.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/core/vm/virtualmachine.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace ikizama {
namespace embed {

using ::ikizama::core::common::AttributeTarget;
using ::ikizama::core::common::Constant;
using ::ikizama::core::common::ConstantType;
using ::ikizama::core::common::createConstant;
using ::ikizama::core::common::DeterministicOptions;
using ::ikizama::core::common::Diagnostic;
using ::ikizama::core::common::hostData;
using ::ikizama::core::common::NativeAttribute;
using ::ikizama::core::common::NativeClass;
using ::ikizama::core::common::NativeContext;
using ::ikizama::core::common::NativeEnum;
using ::ikizama::core::common::NativeError;
using ::ikizama::core::common::NativeModule;
using ::ikizama::core::common::NativeParameter;
using ::ikizama::core::common::NativeRegistry;
using ::ikizama::core::common::Permission;
using ::ikizama::core::common::PermissionKind;
using ::ikizama::core::common::Permissions;
using ::ikizama::core::common::TracedValue;
using ::ikizama::core::common::Tracer;
using ::ikizama::core::common::Type;
using ::ikizama::core::common::VariableType;
using ::ikizama::core::common::Variant;
using ::ikizama::core::common::WeakValue;
using ::ikizama::core::compiler::ModuleLoader;
using ::ikizama::core::vm::cpuProfile;
using ::ikizama::core::vm::FunctionPlace;
using ::ikizama::core::vm::heapProfile;
using ::ikizama::core::vm::memoryJson;
using ::ikizama::core::vm::MemoryProfile;
using ::ikizama::core::vm::MemorySummary;
using ::ikizama::core::vm::memoryText;
using ::ikizama::core::vm::Profile;
using ::ikizama::core::vm::ProfileOptions;
using ::ikizama::core::vm::ProfileSummary;
using ::ikizama::core::vm::profileText;
using ::ikizama::core::vm::progressLine;
using ::ikizama::core::vm::summarize;
using ::ikizama::core::vm::summarizeMemory;
using ::ikizama::core::vm::TypeMemory;
using Export = ::ikizama::core::common::Function::Export;

// A failure: of the compilation (with all the diagnostics), of the loading of a .ikb file, of the linking to the
// compiled libraries it imports (T28: a library missing or incompatible), of the program at run time
// (with its stack trace), or of the use of the API (a name that is not exported, arguments of the wrong type, ...).
struct Error
{
    enum class Kind {
        Compile,
        Load,
        Link,
        Runtime,
        Usage,
        // T53b: changes that Vm::reload() cannot apply to the running program (one diagnostic each).
        Reload,
        // T44b: the program called os::exit(code) (code E0519, exitCode): it ended, without running its `finally`
        // blocks; not a failure of the program when the code is 0.
        Exit
    };

    Kind kind = Kind::Usage;
    // Catalog code (docs/errors.md) of compile, link, runtime and reload errors; empty otherwise.
    std::string code;
    // The error, in one line.
    std::string message;
    // As the tools print it: rendered diagnostics (with the source when available) or the runtime error with its stack
    // trace.
    std::string text;
    // Compile: all the diagnostics (errors and warnings); runtime: the error.
    std::vector<Diagnostic> diagnostics;
    // T44b: Exit: the code given to os::exit (0 to 255).
    int exitCode = 0;
    // T86: Runtime: the error as `--errors-format=json` writes it (docs/tools.md), with the stack trace as data.
    std::string json;
};

// A value or an Error.
template <typename T>
class Result
{
public:
    Result(T value) : m_data(std::move(value))
    {
    }

    Result(Error error) : m_data(std::move(error))
    {
    }

    [[nodiscard]] bool ok() const
    {
        return std::holds_alternative<T>(m_data);
    }

    explicit operator bool() const
    {
        return ok();
    }

    // Must only be called when ok().
    [[nodiscard]] const T& value() const&
    {
        return std::get<T>(m_data);
    }
    [[nodiscard]] T& value() &
    {
        return std::get<T>(m_data);
    }
    [[nodiscard]] T&& value() &&
    {
        return std::get<T>(std::move(m_data));
    }

    // Must only be called when !ok().
    [[nodiscard]] const Error& error() const
    {
        return std::get<Error>(m_data);
    }

private:
    std::variant<T, Error> m_data;
};

class Vm;
class Debugger;

// T65: the bytes of a `bytes` value, as the host sees them.
using Bytes = std::vector<std::uint8_t>;

// A value of a script held by the host: none, bool, int, real, string, bytes (T65), a function or an instance (of a class of the
// program or of the host). Functions and instances stay alive (they are roots of the GC of their VM) while a Value
// refers to them; such a Value belongs to its VM and becomes invalid when the VM is destroyed. T79: the data of an
// instance of the host that holds values of the scripts (the handlers of an item, which capture the item) holds them as
// Traced, not as Value: a Value there would make a cycle that is never collected.
class Value
{
public:
    enum class Kind {
        None,
        Bool,
        Int,
        Real,
        String,
        Function,
        Object,
        // T65: a `bytes` value (asBytes()).
        Bytes
    };

    Value() = default;
    Value(bool value) : m_kind(Kind::Bool), m_scalar(value)
    {
    }
    Value(std::int64_t value) : m_kind(Kind::Int), m_scalar(value)
    {
    }
    Value(int value) : Value(static_cast<std::int64_t>(value))
    {
    }
    Value(double value) : m_kind(Kind::Real), m_scalar(value)
    {
    }
    Value(std::string value) : m_kind(Kind::String), m_string(std::move(value))
    {
    }
    Value(const char* value) : Value(std::string(value))
    {
    }
    Value(Bytes value) : m_kind(Kind::Bytes), m_bytes(std::move(value))
    {
    }

    [[nodiscard]] Kind kind() const
    {
        return m_kind;
    }
    [[nodiscard]] bool isNone() const
    {
        return m_kind == Kind::None;
    }

    // The value; must match kind().
    [[nodiscard]] bool asBool() const
    {
        return std::get<bool>(m_scalar);
    }
    [[nodiscard]] std::int64_t asInt() const
    {
        return std::get<std::int64_t>(m_scalar);
    }
    [[nodiscard]] double asReal() const
    {
        return std::get<double>(m_scalar);
    }
    [[nodiscard]] const std::string& asString() const
    {
        return m_string;
    }
    [[nodiscard]] const Bytes& asBytes() const
    {
        return m_bytes;
    }

    // The static type of the value, when known: always for functions and instances (they come from the VM).
    [[nodiscard]] const std::optional<Type>& type() const
    {
        return m_type;
    }

    // A function or an instance whose VM is gone.
    [[nodiscard]] bool isExpired() const;

    // The data of an instance of a class of the host, or nullptr.
    template <typename T>
    [[nodiscard]] T* hostData() const
    {
        return m_kind == Kind::Object && !isExpired() ? ::ikizama::core::common::hostData<T>(m_object) : nullptr;
    }

    // T45a: the name of a function (`intro`, a native one `io::println`); empty for a lambda, another kind of value,
    // or an expired one. The host names the functions it received (labels of a scene, callbacks) in its messages and
    // saves.
    [[nodiscard]] std::string functionName() const;

    // The textual form, as io::print writes it (functions and instances: `<function (int) -> int>`, `<Point>`; bytes:
    // `b"GIF\x00"`).
    [[nodiscard]] std::string toString() const;

    // For the native functions written with NativeContext: a value of the VM from an argument (type: the type of the
    // parameter), and back.
    [[nodiscard]] static Value fromConstant(Vm& vm, const Constant& value, const Type& type);
    [[nodiscard]] Constant toConstant(NativeContext& context) const;

private:
    friend class Vm;

    // Keeps a function or an instance alive in its VM.
    struct Pin;

    Kind m_kind = Kind::None;
    std::variant<std::monostate, bool, std::int64_t, double> m_scalar;
    std::string m_string;
    Bytes m_bytes;
    std::optional<Type> m_type;
    Constant m_object = ::ikizama::core::common::createConstant();
    std::shared_ptr<Pin> m_pin;
};

// T44f: a test of a program, a `#[test]` function of its main file (Program::tests(), Vm::runTests()).
struct TestCase
{
    // The name given to the attribute (`#[test("adds two numbers")]`), else the name of the function.
    std::string name;
    // The function, with its namespace (`parsing::empty`).
    std::string function;
    // Where the function is declared: the name of the file (as in the diagnostics), its line and column (1-based).
    std::string file;
    int line = 0;
    int column = 0;
};

// T44f: what a test did.
struct TestResult
{
    enum class Outcome {
        Passed,
        // A failed assertion: `assert`, test::snapshot, test::fail (E0527), or an error of the host with one of the
        // TestOptions::failureCodes.
        Failed,
        // Any other runtime error, or an error returned by the test (`error?`).
        Error
    };
    TestCase test;
    Outcome outcome = Outcome::Passed;
    // Failed or Error: the error, with its stack trace.
    std::optional<::ikizama::embed::Error> error;
    // The snapshots written by the test (TestOptions::updateSnapshots), by name.
    std::vector<std::string> writtenSnapshots;
};

// U32: a component of the main file of a program (a file of components, `.ikui`), for a host that shows them one by one
// (the preview of ikizama-gui: CompilerOptions::shownComponent).
struct ComponentDeclaration
{
    // As written in the file (`Card`, `shapes::Card` in a namespace).
    std::string name;
    // The unique name of the class it extends (`ui::Item`); empty: none (it cannot be shown).
    std::string base;
    bool exported = false;
    // The attributes of the native modules written before it (`#[ui::preview("Long title", width = 360)]`): their names
    // with their modules (`ui::preview`) and their arguments by parameter, as written (the texts without their quotes).
    std::vector<::ikizama::core::common::Function::Attribute> attributes;
    // Where it is declared, 1-based.
    int line = 0;
    int column = 0;
};

class Program;

// T44f: the snapshots of the tests in a directory, a file per name (`<name>.txt`). Vm::runTests() makes one by itself; U12:
// a host that runs the tests of a file in several VMs makes one and gives it to each run (TestOptions::snapshots), so that
// a name used twice and the files nobody compares are seen across the runs. It also counts the files that the host
// compares itself in the directory (the images of `ikizama-gui test`).
class SnapshotFiles : public ::ikizama::core::common::Snapshots
{
public:
    // shownDirectory: the directory in the messages, ending with `/`. update: write the new and the different ones.
    SnapshotFiles(std::filesystem::path directory, std::string shownDirectory, bool update);
    // Next to the main file of the program, `<name of the file without extension>.snapshots`, or in the directory given;
    // nullptr without either.
    [[nodiscard]] static std::shared_ptr<SnapshotFiles> forProgram(const Program& program,
                                                                   const std::filesystem::path& directory,
                                                                   bool update);

    [[nodiscard]] Comparison compare(const std::string& name, const std::string& value) override;
    [[nodiscard]] std::string updateCommand() const override
    {
        return m_updateCommand;
    }
    void setUpdateCommand(std::string command)
    {
        m_updateCommand = std::move(command);
    }

    [[nodiscard]] const std::filesystem::path& directory() const
    {
        return m_directory;
    }
    [[nodiscard]] const std::string& shownDirectory() const
    {
        return m_shown;
    }
    [[nodiscard]] bool updates() const
    {
        return m_update;
    }
    // A file of the directory (`card.png`) compared by the host: false when it was already compared; and one it wrote.
    bool claim(const std::string& file);
    void addWritten(std::string name);
    // The names written since the last call.
    [[nodiscard]] std::vector<std::string> takeWritten();
    // The files of snapshots that were not compared, sorted: the names of the texts and, with one of the extensions
    // (`.png`), the files of the host.
    [[nodiscard]] std::vector<std::string> unused(const std::vector<std::string>& extensions = {}) const;

private:
    std::filesystem::path m_directory;
    std::string m_shown;
    std::string m_updateCommand = "ikizama-dev test --bless";
    bool m_update = false;
    // The files compared.
    std::set<std::string> m_compared;
    std::vector<std::string> m_written;
};

// T44f: how Vm::runTests() runs the tests.
struct TestOptions
{
    // Where the snapshots of test::snapshot are kept, one file per name (`<name>.txt`); empty: next to the main file,
    // `<name of the file without extension>.snapshots`, when the main file is a file of the disk. Without a main file
    // (a program compiled from a string) and without a directory, test::snapshot fails (E0528).
    std::filesystem::path snapshotDirectory;
    // Write the snapshots that are new or different instead of failing (`ikizama-dev test --bless`, IKIZAMA_BLESS=1).
    bool updateSnapshots = false;
    // U12: the snapshots kept by the host instead, for several runs (snapshotDirectory and updateSnapshots are not read,
    // and TestReport::unusedSnapshots is left to it).
    std::shared_ptr<SnapshotFiles> snapshots;
    // U14: the codes of runtime errors of the host that are failed assertions too, as E0527 (a GUI: the application is
    // not as the test expects); the others are errors.
    std::vector<std::string> failureCodes;
    // Which tests run (all when empty).
    std::function<bool(const TestCase&)> filter;
    // Called before each test runs, and after it (for the progress of a runner, the output of each test).
    std::function<void(const TestCase&)> onStart;
    std::function<void(const TestResult&)> onResult;
};

// T44f: what Vm::runTests() did.
struct TestReport
{
    // The tests that ran, in the order of their declarations.
    std::vector<TestResult> results;
    // The top-level code of the program failed: no test ran.
    std::optional<::ikizama::embed::Error> error;
    // The tests left out by the filter.
    std::size_t skipped = 0;
    // The files of snapshots that no test compared (only when every test ran: no filter, no error), by name.
    std::vector<std::string> unusedSnapshots;

    [[nodiscard]] std::size_t count(TestResult::Outcome outcome) const
    {
        std::size_t n = 0;

        for (const auto& result : results) {
            n += result.outcome == outcome ? 1 : 0;
        }

        return n;
    }
    // Every test passed and the program ran.
    [[nodiscard]] bool passed() const
    {
        return !error && count(TestResult::Outcome::Passed) == results.size();
    }
};

// A compiled or loaded script, ready to run (Vm::run()). Immutable: several VMs can run it.
class Program
{
public:
    // The names exported by the main file (`export fun`, `export var`, ...), with their types.
    [[nodiscard]] const std::vector<Export>& exports() const
    {
        return m_script->exports();
    }

    // The warnings of the compilation (empty for a loaded .ikb file).
    [[nodiscard]] const std::vector<Diagnostic>& warnings() const
    {
        return m_warnings;
    }

    // The .ikb form (with debug information), to save it and load it later without the compiler.
    [[nodiscard]] std::vector<std::byte> bytecode() const;

    // T44f: the source files of a program compiled from its sources, by file id (Span::fileId: the main file first),
    // to render its diagnostics (DiagnosticRenderer); empty for a loaded .ikb file.
    [[nodiscard]] const std::vector<::ikizama::core::common::SourceFile>& sources() const
    {
        return m_sources;
    }
    // U31: the path of each of those files, as the module loader identified it (the main file first); empty for a
    // loaded .ikb file.
    [[nodiscard]] const std::vector<std::filesystem::path>& paths() const
    {
        return m_paths;
    }

    // T44f: the tests of the main file (its `#[test]` functions), in the order of their declarations; only for a program
    // compiled from its sources (empty for a loaded .ikb file).
    [[nodiscard]] std::vector<TestCase> tests() const;
    // U32: the components of the main file, in the order of their declarations; only for a program compiled from its
    // sources.
    [[nodiscard]] std::vector<ComponentDeclaration> components() const;

private:
    friend class Vm;
    friend class Debugger;
    friend class SnapshotFiles;

    std::shared_ptr<::ikizama::core::common::Function> m_script;
    std::vector<std::string> m_fileNames;
    // The source files, when known (for the runtime errors).
    std::vector<::ikizama::core::common::SourceFile> m_sources;
    // T53: the path of each source file (ModuleLoader::identify()) and the path of the main file, when compiled.
    std::vector<std::filesystem::path> m_paths;
    std::filesystem::path m_mainPath;
    std::vector<Diagnostic> m_warnings;
};

// The settings of a VM.
struct Options
{
    // The libraries the scripts can import; nullptr: the whole standard library. Must outlive the VM.
    const NativeRegistry* natives = nullptr;
    // T28: the compiled libraries (.ikl) the scripts can import, after the ones of natives: used by compile() and by
    // run(), which links the program to them. A FileLibraryLoader (directories) or a MemoryLibraryLoader (bytes the
    // application has, e.g. from an archive), built with the same natives. nullptr: none. Must outlive the VM.
    const ::ikizama::core::common::LibraryLoader* libraries = nullptr;
    // Where io::print writes: onOutput when set, otherwise output, otherwise std::cout.
    std::function<void(std::string_view)> onOutput;
    std::ostream* output = nullptr;
    // T44b: where io::eprint writes: onErrorOutput when set, otherwise errorOutput, otherwise std::cerr.
    std::function<void(std::string_view)> onErrorOutput;
    std::ostream* errorOutput = nullptr;
    // T44b: what io::readLine and io::readAll read; nullptr (the default): no input, they find its end at once (a
    // console application passes &std::cin). Must outlive the VM.
    std::istream* input = nullptr;
    // T44b: the arguments of the program, os::args() (Vm::setArguments() changes them).
    std::vector<std::string> arguments;
    // Limits (0: none): loop iterations and calls of each run or call from the host (E0504), approximate bytes of the
    // objects (E0506).
    std::uint64_t stepLimit = 0;
    std::size_t memoryLimit = 0;
    std::size_t maxCallDepth = ::ikizama::core::vm::VirtualMachine::DEFAULT_MAX_CALL_DEPTH;
    // T69: what the scripts may access outside the VM through the native functions (the disk, the environment, the
    // network, other processes): none by default; Permissions::all() for everything. The console needs no permission.
    Permissions permissions;
    // T71: a deterministic run: the time starts from DeterministicOptions::now and moves with the steps of the program, the
    // zone `local` is UTC, the random numbers of the system come from the seed, and the environment has only the variables
    // named by the permissions (`--allow-env=HOME`). Every run() starts again from these options. nullopt: the real ones.
    std::optional<DeterministicOptions> deterministic;
    // Warnings and errors of the compiler (`-W error`, ...).
    ::ikizama::core::compiler::CompilerOptions compilerOptions;
};

// A virtual machine and the program it ran.
class Vm
{
public:
    explicit Vm(Options options = {});
    ~Vm();
    Vm(const Vm&) = delete;
    Vm& operator=(const Vm&) = delete;

    // Compiles a script: name is the name of the file in the messages; the files it imports are read through loader
    // (relative to path), none without one. Warnings do not make it fail (Program::warnings()).
    [[nodiscard]] Result<Program> compile(std::string_view source, const std::string& name = "<input>");
    [[nodiscard]] Result<Program> compile(std::string_view source,
                                          const std::string& name,
                                          const std::filesystem::path& path,
                                          const ModuleLoader& loader);
    // A file of the disk, with the files it imports.
    [[nodiscard]] Result<Program> compileFile(const std::filesystem::path& path);
    // T28: compiles a library named library (imported by the scripts with `import <library>;`): the bytes of its .ikl
    // file, for a LibraryLoader. The files it imports are read through loader (relative to path).
    [[nodiscard]] Result<std::vector<std::byte>> compileLibrary(std::string_view source,
                                                                const std::string& library,
                                                                const std::string& version,
                                                                const std::string& name = "<input>");
    [[nodiscard]] Result<std::vector<std::byte>> compileLibrary(std::string_view source,
                                                                const std::string& library,
                                                                const std::string& version,
                                                                const std::string& name,
                                                                const std::filesystem::path& path,
                                                                const ModuleLoader& loader);
    // A .ikb file (checked by the bytecode verifier).
    [[nodiscard]] Result<Program> load(std::span<const std::byte> bytecode, const std::string& name = "<bytecode>");
    [[nodiscard]] Result<Program> loadFile(const std::filesystem::path& path);

    // Runs the top-level code of a program, which becomes the program of the VM (the one of call() and get()); the
    // value of the script (D1). After a runtime error the program cannot be called. T28: first the program is linked to
    // the compiled libraries it imports (Options::libraries; a Link error when one is missing or incompatible), which
    // run once, before it. U10: while the top level runs, a function of the host that it called may call the program
    // back (invoke(), call(), callMethod(), get(), set()): an event loop run by a native function (`ui::run()`) calls the
    // handlers of the script; a runtime error of such a call is returned to the host, the top level goes on.
    Result<Value> run(const Program& program);

    // T44f: runs the tests of a program (Program::tests()): first its top-level code, as run() does (the program becomes
    // the program of the VM), then each test, in the order of their declarations, in the same VM (the tests share the
    // variables of the program). A test passes when it returns (without an error, for a test returning `error?`). The
    // snapshots of test::snapshot are kept in TestOptions::snapshotDirectory, outside of the permissions of the program.
    // A Usage error for a program without its sources (a .ikb file).
    Result<TestReport> runTests(const Program& program, const TestOptions& options = {});

    // T53b: what reload() did: the functions given new code (their names, `area`, `Point::length`, `<lambda>`), the new
    // ones, and the frames that still run the old code of a changed function (a debugger's frames; 0 between runs).
    struct Reloaded
    {
        std::vector<std::string> changed;
        std::vector<std::string> added;
        std::size_t oldFrames = 0;
        // U31: the top-level code changed (it does not run again: a host that wants it to runs the program again).
        bool topLevel = false;
    };
    // T53b: edit and continue. `program`, the program of the VM compiled again from its changed sources, replaces it
    // while its values live on: each function that changed gets the new code, keeping its identity (the closures, the
    // classes, the values held by the host and the exports call the new code from their next call). The changes that the
    // values already made depend on are refused, with nothing applied (Error::Kind::Reload, a diagnostic for each:
    // E0700–E0705): the signature of a function, the variables it captures, the variables and functions of the top
    // level, the classes, the enums, the compiled libraries imported. The top-level code does not run again. The frames
    // that run a changed function go on with its old code (Debugger::restartFrame() starts one again with the new code).
    // On success `program` refers to the functions of the running program and becomes the program of the VM. Between two
    // runs or calls, or from a debugger's onStop; both programs compiled from their sources (Usage error otherwise).
    Result<Reloaded> reload(Program& program);

    // U31: the VM as the context of the native functions, for a host that works with the Constants of its natives outside
    // of a call of theirs (the hot reload of the GUI writes the values it carries over); between two runs or calls, or
    // from a function of the host.
    [[nodiscard]] NativeContext& context();

    // An exported name of the program that ran: the value of a variable or constant, or a function.
    [[nodiscard]] Result<Value> get(std::string_view name);
    // Assigns an exported variable (not a constant or a function); the value must have its type.
    std::optional<Error> set(std::string_view name, const Value& value);

    // Calls an exported function with arguments of the types of its parameters.
    Result<Value> call(std::string_view name, std::vector<Value> arguments = {});
    // Calls a function value (returned by the program, or received by a function of the host).
    Result<Value> invoke(const Value& function, std::vector<Value> arguments = {});
    // U14: the same for a function held as a Constant by a native function (a TracedValue of its data: the handlers and
    // the bindings of a GUI), with Constants as they are, for a type the native does not know (a type parameter of its
    // class): the values of the enums keep their enum, in the arguments and in the result. The arguments are not
    // checked: they have the types of the parameters (the types of the native's signature did it).
    Result<Constant> invokeConstant(const Constant& function, std::span<const Constant> arguments = {});
    // T78c: calls a method of the class of the host of an instance (an instance of the class of the host, or of a class
    // of the program that extends it), with arguments of the types of its parameters: on an instance of a class of the
    // program that overrides it (ClassBuilder::overridable()), the override runs.
    Result<Value> callMethod(const Value& instance, std::string_view method, std::vector<Value> arguments = {});

    // An instance of a class of the host made by the application (to give it to the script), with its data. T79: none
    // from a finalizer (during a collection the VM cannot allocate; run(), call(), ... return a Usage error then).
    [[nodiscard]] Value newInstance(const NativeClass& klass, std::shared_ptr<void> data);

    // T69: changes the permissions of the scripts (Options::permissions), between two runs or calls or from a function
    // of the host.
    void setPermissions(Permissions permissions);
    [[nodiscard]] const Permissions& permissions() const;

    // T44b: changes the arguments of the program (Options::arguments, os::args()).
    void setArguments(std::vector<std::string> arguments);
    // U32: the options of the compilations from now on (Options::compilerOptions): another component shown by a file of
    // components (CompilerOptions::shownComponent).
    [[nodiscard]] const ::ikizama::core::compiler::CompilerOptions& compilerOptions() const;
    void setCompilerOptions(::ikizama::core::compiler::CompilerOptions options);

    // Thread-safe: stops the running code (or the next run or call) with a runtime error (E0507).
    void interrupt() noexcept;
    // T85: the same, because the code ran for longer than timeLimit, which the application measures: the error says so.
    void interrupt(std::chrono::milliseconds timeLimit) noexcept;
    // T85: thread-safe: forgets an interruption that no code has met yet, so that it does not stop the next run or call.
    void cancelInterrupt() noexcept;

    // T93: records where the scripts spend their time, from the next run or call on, until stopProfile() gives what was
    // recorded: the tree of the calls as plain data, for summarize() (the time of the functions and of the lines),
    // profileText() and cpuProfile() (a file that VS Code opens). Without a profile the scripts run at their full speed.
    void startProfile(const ProfileOptions& options = {});
    [[nodiscard]] Profile stopProfile();
    // T94: with ProfileOptions::memoryInterval also who allocates their memory and how much is in use in the time
    // (Profile::memory; summarizeMemory(), memoryText(), heapProfile()).

    // U37: what was recorded so far (nullptr: nothing is recorded), the time on its clock, a call of
    // ProfileOptions::onProgress now; for an application whose event loop is a function that the script calls, and that
    // is declared to wait (NativeModule::waits()): called before it waits (false) and after (true), so that its own work is
    // not taken for waiting. The place of a function of the script, with or without a profile. On the thread of the Vm.
    [[nodiscard]] const Profile* profile() const;
    [[nodiscard]] std::chrono::microseconds profileTime() const;
    void profileProgress();
    void profileApplication(bool waited);
    [[nodiscard]] std::optional<FunctionPlace> placeOf(const Constant& function) const;

    // T94: the objects in use by type, the ones that take the most memory first, after a full collection.
    [[nodiscard]] std::vector<TypeMemory> memoryByType();

    // A full collection now; returns the number of freed objects.
    std::size_t collectGarbage();
    // Approximate bytes of the objects of the program.
    [[nodiscard]] std::size_t memoryInUse() const;

    // The underlying VM, for advanced uses (pins, native functions that call back with VirtualMachine::call()).
    [[nodiscard]] ::ikizama::core::vm::VirtualMachine& machine();

    struct State;

private:
    friend class Value;
    friend class Debugger;

    Result<Value> callConstant(const Constant& callee, const Type& type, const std::vector<Value>& arguments);
    [[nodiscard]] std::optional<Error> checkArguments(const Type& type, const std::vector<Value>& arguments) const;

    std::shared_ptr<State> m_state;
};

namespace detail {

// T79: what Traced and Weak share: a Value of a VM held through a handle of the host (TracedValue, WeakValue) for a
// function or an instance, a copy for the other values (never collected).
template <typename Handle>
class HeldValue : public Handle
{
public:
    HeldValue() = default;
    HeldValue(Vm& vm, const Value& value)
    {
        set(vm, value);
    }

    using Handle::get;

    // A value of this VM (a function or an instance must belong to it).
    void set(Vm& vm, const Value& value)
    {
        if (value.kind() == Value::Kind::Function || value.kind() == Value::Kind::Object) {
            Handle::set(vm.machine(), value.isExpired() ? createConstant() : value.toConstant(vm.machine()));
            m_type = value.type();
            m_copy = Value();
        }
        else {
            Handle::reset();
            m_type.reset();
            m_copy = value;
        }
    }

    // A value received by a native function (an argument, of the type of its parameter).
    void set(NativeContext& context, const Constant& value, const Type& type)
    {
        const auto& data = value.p.data;
        const auto objectType = data.type == ConstantType::IkiObject && data.as.ikiObject
                                    ? data.as.ikiObject->type()
                                    : ::ikizama::core::common::IkiObjectType::None;
        if (data.type == ConstantType::IkiObject && data.as.ikiObject &&
            objectType != ::ikizama::core::common::IkiObjectType::RawString &&
            objectType != ::ikizama::core::common::IkiObjectType::Bytes) {
            Handle::set(context, value);
            m_type = type;
            m_copy = Value();
            return;
        }

        Handle::reset();
        m_type.reset();

        switch (data.type) {
            case ConstantType::IkiBool:
                m_copy = Value(static_cast<bool>(data.as.ikiBool));
                break;
            case ConstantType::IkiInt64:
                m_copy = Value(static_cast<std::int64_t>(data.as.ikiInt64));
                break;
            case ConstantType::IkiReal64:
                m_copy = Value(static_cast<double>(data.as.ikiReal64));
                break;
            case ConstantType::IkiObject:
                if (!data.as.ikiObject) {
                    m_copy = Value();
                }
                else if (objectType == ::ikizama::core::common::IkiObjectType::Bytes) {
                    const auto& bytes = *data.as.ikiObject->toRawStringPtr();
                    m_copy = Value(Bytes(bytes.begin(), bytes.end()));
                }
                else {
                    m_copy = Value(std::string(*data.as.ikiObject->toRawStringPtr()));
                }

                break;
            default:
                m_copy = Value();
                break;
        }
    }

    // The value (a Value that pins a function or an instance while it lives); none when empty or collected.
    [[nodiscard]] Value get(Vm& vm) const
    {
        if (!Handle::empty() && m_type) {
            return Value::fromConstant(vm, Handle::get(), *m_type);
        }

        return m_copy;
    }

    // Whether the value is none (never set, reset, or collected).
    [[nodiscard]] bool empty() const
    {
        return Handle::empty() && m_copy.isNone();
    }

    void reset()
    {
        Handle::reset();
        m_type.reset();
        m_copy = Value();
    }

private:
    std::optional<Type> m_type;
    Value m_copy;
};

} // namespace detail

// T79: a value of a script held by the data of an instance of a class of the host, alive while the instance is: the
// class lists it in its trace function (ClassBuilder::trace()). A cycle through the host (an item holds a handler that
// captures the item) is collected. Held by data that outlived its instance (the host kept the data after the script
// dropped the instance), it reads none after the next collection: hold a Value there.
//
//     struct Button { Traced onClick; };
//     ui.klass<Button>("Button")
//         .trace([](const Button& b, Tracer& tracer) { tracer(b.onClick); })
//         .native().method("onClick", Type::function({handlerType}, Type()), [&vm](NativeContext& context, auto args) {
//             hostData<Button>(args[0])->onClick.set(context, args[1], handlerType);   // or .set(vm, value)
//             return createConstant();
//         });
//     vm.invoke(button.hostData<Button>()->onClick.get(vm));
using Traced = detail::HeldValue<TracedValue>;

// T79: a value of a script that the host observes without keeping it alive: once the GC collects it, get() returns none.
using Weak = detail::HeldValue<WeakValue>;

// Thrown by the functions of the host (Library::function) to stop the script with a runtime error (E0508).
class HostError : public NativeError
{
public:
    explicit HostError(const std::string& message) : NativeError("E0508", message)
    {
    }
};

// The C++ types of the typed functions of Library, and their types in Ikizama.
template <typename T>
struct TypeOf;

template <>
struct TypeOf<void>
{
    static Type type()
    {
        return Type(VariableType::None);
    }
};

template <>
struct TypeOf<bool>
{
    static Type type()
    {
        return Type(VariableType::Bool);
    }
    static bool from(const Constant& c)
    {
        return c.p.data.as.ikiBool;
    }
    static Constant to(NativeContext&, bool value)
    {
        ::ikizama::core::common::GarbageObjectsListType unused;
        return ::ikizama::core::common::createConstant(static_cast<ikibool_t>(value), unused);
    }
};

template <>
struct TypeOf<std::int64_t>
{
    static Type type()
    {
        return Type(VariableType::Int);
    }
    static std::int64_t from(const Constant& c)
    {
        return c.p.data.as.ikiInt64;
    }
    static Constant to(NativeContext&, std::int64_t value)
    {
        ::ikizama::core::common::GarbageObjectsListType unused;
        return ::ikizama::core::common::createConstant(static_cast<ikiint64_t>(value), unused);
    }
};

template <>
struct TypeOf<double>
{
    static Type type()
    {
        return Type(VariableType::Real);
    }
    static double from(const Constant& c)
    {
        return c.p.data.as.ikiReal64;
    }
    static Constant to(NativeContext&, double value)
    {
        ::ikizama::core::common::GarbageObjectsListType unused;
        return ::ikizama::core::common::createConstant(static_cast<ikireal64_t>(value), unused);
    }
};

// T65: `bytes`.
template <>
struct TypeOf<Bytes>
{
    static Type type()
    {
        return Type(VariableType::Bytes);
    }
    static Bytes from(const Constant& c)
    {
        const auto& bytes = *c.p.data.as.ikiObject->toRawStringPtr();
        return Bytes(bytes.begin(), bytes.end());
    }
    static Constant to(NativeContext& context, const Bytes& value)
    {
        return context.makeBytes(::ikizama::core::common::RawString(value.begin(), value.end()));
    }
};

template <>
struct TypeOf<std::string>
{
    static Type type()
    {
        return Type(VariableType::String);
    }
    static std::string from(const Constant& c)
    {
        return *c.p.data.as.ikiObject->toRawStringPtr();
    }
    static Constant to(NativeContext& context, std::string value)
    {
        return context.makeString(std::move(value));
    }
};

// T78a: a class of the host declared with C++ types: the data of its instances is a T (Library::klass()), its
// constructor, methods and properties take and return the types of TypeOf (bool, std::int64_t, double, std::string,
// void as return type); other types through native() (NativeClass, with Ikizama types and NativeContext).
//
//     struct Item { std::int64_t width = 0; virtual ~Item() = default; };
//     struct Rectangle : Item { std::int64_t height = 0; };
//     Library ui(registry, "ui");
//     auto item = ui.klass<Item>("Item")                       // no constructor: made by the host
//                     .property("width", [](const Item& i) { return i.width; },
//                                        [](Item& i, std::int64_t w) { i.width = w; });
//     ui.klass<Rectangle>("Rectangle")
//         .base(item)                                          // a ui::Rectangle is a ui::Item
//         .constructor([](std::int64_t w, std::int64_t h) { Rectangle r; r.width = w; r.height = h; return r; })
//         .method("area", [](const Rectangle& r) { return r.width * r.height; });
//
// T78b: a generic class declares its type parameters first; the members that use them are written with Ikizama types:
//
//     const auto t = Type::typeParameter("T", "T");
//     auto signal = ui.klass<Signal>("Signal").typeParameters({t}).constructor([] { return Signal{}; });
//     signal.native().method("emit", Type::function({t}, Type()), [](NativeContext& context, auto args) { ... });
//
// The data of a subclass derives from the data of its base class (its first base: the methods of the base read it
// through a pointer to the base), or is the same type.
//
// T78c: a class with a constructor can be extended by the scripts (`class Counter : ui::Item { ... }`): the instance of
// the script holds a T made by the constructor in its `super.init(...)`, and the methods of the class read it as usual.
// The methods declared overridable() are the ones the script can override:
//
//     ui.klass<Item>("Item").constructor(...).method("paint", ...).overridable({"paint"});
//     vm.callMethod(item, "paint");                            // the override of the script, if any
template <typename T>
class ClassBuilder
{
public:
    explicit ClassBuilder(NativeClass& klass) : m_class(&klass)
    {
    }

    [[nodiscard]] NativeClass& native() const
    {
        return *m_class;
    }
    [[nodiscard]] Type type() const
    {
        return m_class->type();
    }

    // T78b: the type parameters of a generic class (`Type::typeParameter("T", "T")`), declared first
    // (NativeClass::typeParameters()). The members that use them are declared with Ikizama types through native():
    // their values are Constants (Value::fromConstant() with a Vm to keep or call them).
    ClassBuilder& typeParameters(std::vector<Type> parameters)
    {
        m_class->typeParameters(std::move(parameters));
        return *this;
    }

    // The base class, declared before the members (NativeClass::base()); T78b: with the type arguments of a generic
    // base.
    template <typename B>
    ClassBuilder& base(const ClassBuilder<B>& base, std::vector<Type> typeArguments = {})
    {
        static_assert(std::is_same_v<B, T> || std::is_base_of_v<B, T>,
                      "the data of a subclass derives from the data of its base class");
        m_class->base(base.native(), std::move(typeArguments));
        return *this;
    }

    // The constructor: a function of the arguments that returns a T or a std::shared_ptr<T>.
    template <typename F>
    ClassBuilder& constructor(F&& f, std::vector<NativeParameter> parameters = {})
    {
        return addConstructor(std::function{std::forward<F>(f)}, std::move(parameters));
    }

    // A method: a function of the instance (T& or const T&) and of the arguments.
    template <typename F>
    ClassBuilder& method(const std::string& name, F&& f, std::vector<NativeParameter> parameters = {})
    {
        return addMethod(name, std::function{std::forward<F>(f)}, std::move(parameters));
    }

    // T78c: the methods (declared before) that the classes of the scripts extending this class can override with
    // `override fun` (NativeClass::overridable()): Vm::callMethod() and NativeContext::callMethod() run the override.
    ClassBuilder& overridable(std::initializer_list<const char*> names)
    {
        m_class->overridable(names);
        return *this;
    }

    // T79: the function that lists the Traced values of a T (`tracer(item.onClick)`, for each handler of a list, ...),
    // called by the GC while the instance is alive (NativeClass::trace()). It must not call the VM.
    template <typename F>
    ClassBuilder& trace(F&& f)
    {
        m_class->trace([f = std::function<void(const T&, Tracer&)>(std::forward<F>(f))](
                           const void* data, Tracer& tracer) { f(*static_cast<const T*>(data), tracer); });
        return *this;
    }

    // T80: the documentation (markdown) of the class (member empty) or of one of its members declared before, shown by
    // the tools (NativeClass::document()).
    ClassBuilder& document(const std::string& member, std::string text)
    {
        m_class->document(member, std::move(text));
        return *this;
    }

    // A read-only property: a function of the instance (const T&) that returns its value.
    template <typename G>
    ClassBuilder& property(const std::string& name, G&& getter, std::string documentation = {})
    {
        return addProperty(name, std::function{std::forward<G>(getter)}, nullptr, std::move(documentation));
    }

    // A property: its getter and its setter (a function of the instance, T&, and of the value).
    template <typename G, typename S>
        requires(!std::is_convertible_v<S, std::string>)
    ClassBuilder& property(const std::string& name, G&& getter, S&& setter, std::string documentation = {})
    {
        return addProperty(name,
                           std::function{std::forward<G>(getter)},
                           std::function{std::forward<S>(setter)},
                           std::move(documentation));
    }

private:
    template <typename Self>
    static T& self(const Constant& instance)
    {
        static_assert(std::is_same_v<std::decay_t<Self>, T>, "the first parameter is the instance: T& or const T&");
        return *hostData<T>(instance);
    }

    template <typename R, typename... A>
    ClassBuilder& addConstructor(std::function<R(A...)> f, std::vector<NativeParameter> parameters)
    {
        auto* klass = m_class;
        m_class->constructor(
            {TypeOf<std::decay_t<A>>::type()...},
            [klass, f = std::move(f)](NativeContext& context, std::span<const Constant> args) {
                return construct(*klass, context, f, args, std::index_sequence_for<A...>{});
            },
            std::move(parameters));
        return *this;
    }

    template <typename R, typename... A, std::size_t... I>
    static Constant construct(const NativeClass& klass,
                              NativeContext& context,
                              const std::function<R(A...)>& f,
                              std::span<const Constant> args,
                              std::index_sequence<I...>)
    {
        if constexpr (std::is_same_v<R, std::shared_ptr<T>>) {
            return context.makeInstance(klass, f(TypeOf<std::decay_t<A>>::from(args[I])...));
        }
        else {
            static_assert(std::is_same_v<R, T>, "a constructor returns a T or a std::shared_ptr<T>");
            return context.makeInstance(klass, std::make_shared<T>(f(TypeOf<std::decay_t<A>>::from(args[I])...)));
        }
    }

    template <typename R, typename Self, typename... A>
    ClassBuilder& addMethod(const std::string& name,
                            std::function<R(Self, A...)> f,
                            std::vector<NativeParameter> parameters)
    {
        m_class->method(
            name,
            Type::function({TypeOf<std::decay_t<A>>::type()...}, TypeOf<R>::type()),
            [f = std::move(f)](NativeContext& context, std::span<const Constant> args) {
                return invokeMethod(f, context, args, std::index_sequence_for<A...>{});
            },
            std::move(parameters));
        return *this;
    }

    template <typename R, typename Self, typename... A, std::size_t... I>
    static Constant invokeMethod(const std::function<R(Self, A...)>& f,
                                 NativeContext& context,
                                 std::span<const Constant> args,
                                 std::index_sequence<I...>)
    {
        if constexpr (std::is_void_v<R>) {
            f(self<Self>(args[0]), TypeOf<std::decay_t<A>>::from(args[I + 1])...);
            return createConstant();
        }
        else {
            return TypeOf<R>::to(context, f(self<Self>(args[0]), TypeOf<std::decay_t<A>>::from(args[I + 1])...));
        }
    }

    template <typename R, typename Self, typename Setter>
    ClassBuilder& addProperty(const std::string& name,
                              std::function<R(Self)> getter,
                              [[maybe_unused]] Setter setter,
                              std::string documentation)
    {
        ::ikizama::core::common::NativeImplementation set;

        if constexpr (!std::is_same_v<Setter, std::nullptr_t>) {
            set = [setter = std::move(setter)](NativeContext&, std::span<const Constant> args) {
                setter(self<T>(args[0]), TypeOf<std::decay_t<R>>::from(args[1]));
                return createConstant();
            };
        }

        m_class->property(
            name,
            TypeOf<std::decay_t<R>>::type(),
            [getter = std::move(getter)](NativeContext& context, std::span<const Constant> args) {
                return TypeOf<std::decay_t<R>>::to(context, getter(self<Self>(args[0])));
            },
            std::move(set),
            std::move(documentation));
        return *this;
    }

    NativeClass* m_class;
};

// A library of the host: native functions declared with C++ types (bool, std::int64_t, double, std::string, void as
// return type), classes of the host and functions taking their instances through the module.
//
//     NativeRegistry registry;
//     ikizama::core::stdlib::addStandardLibrary(registry, {"math", "strings"});
//     Library(registry, "game").function("score", [](std::int64_t level) { return level * 100; });
//
// T63: the names of the parameters and their default values, for the named arguments of the scripts:
//
//     Library(registry, "game").function("bonus", [](std::int64_t level, std::int64_t extra) { ... },
//                                        {"level", {"extra", Variant(std::int64_t{0})}});  // game::bonus(3)
class Library
{
public:
    Library(NativeRegistry& registry, const std::string& name) : m_module(&registry.module(name))
    {
    }

    template <typename F>
    Library& function(const std::string& name, F&& f, std::vector<NativeParameter> parameters = {})
    {
        return add(name, std::function{std::forward<F>(f)}, std::move(parameters));
    }

    // T78a: a class of the host whose instances hold a T (ClassBuilder).
    template <typename T>
    ClassBuilder<T> klass(const std::string& name)
    {
        return ClassBuilder<T>(m_module->addClass(name));
    }

    // T78a: an enum (NativeModule::addEnum()): its values in order (0, 1, 2...), or with their ints.
    const NativeEnum& enumeration(const std::string& name, std::initializer_list<const char*> values)
    {
        return m_module->addEnum(name, values);
    }
    const NativeEnum& enumeration(const std::string& name, std::vector<std::pair<std::string, std::int64_t>> values)
    {
        return m_module->addEnum(name, std::move(values));
    }

    // T78a: an attribute of the module (`#[ui::preview(...)]`, NativeAttribute).
    Library& attribute(NativeAttribute attribute)
    {
        m_module->attribute(std::move(attribute));
        return *this;
    }

    // T80: the documentation (markdown) of the module (name empty) or of one of its functions, classes, enums or
    // constants declared before, shown by the tools (NativeModule::document()).
    Library& document(const std::string& name, std::string text)
    {
        m_module->document(name, std::move(text));
        return *this;
    }

    // T69: every overload of a function declared before needs a whole kind of permission (NativeModule::permission()):
    // without it a call gives the error E0518. A permission that depends on the arguments (a path) is checked by the
    // function with NativeContext::require().
    Library& permission(const std::string& name, PermissionKind kind)
    {
        m_module->permission(name, kind);
        return *this;
    }

    // The module, for functions and classes declared with Ikizama types and NativeContext (NativeModule::add(),
    // NativeModule::addClass()).
    [[nodiscard]] NativeModule& module()
    {
        return *m_module;
    }

private:
    template <typename R, typename... A>
    Library& add(const std::string& name, std::function<R(A...)> f, std::vector<NativeParameter> parameters)
    {
        const auto type = Type::function({TypeOf<std::decay_t<A>>::type()...}, TypeOf<R>::type());
        m_module->add(
            name,
            type,
            [f = std::move(f)](NativeContext& context, std::span<const Constant> args) {
                return invoke(f, context, args, std::index_sequence_for<A...>{});
            },
            std::move(parameters));
        return *this;
    }

    template <typename R, typename... A, std::size_t... I>
    static Constant invoke(const std::function<R(A...)>& f,
                           NativeContext& context,
                           std::span<const Constant> args,
                           std::index_sequence<I...>)
    {
        if constexpr (std::is_void_v<R>) {
            f(TypeOf<std::decay_t<A>>::from(args[I])...);
            return ::ikizama::core::common::createConstant();
        }
        else {
            return TypeOf<R>::to(context, f(TypeOf<std::decay_t<A>>::from(args[I])...));
        }
    }

    NativeModule* m_module;
};

} // namespace embed
} // namespace ikizama
