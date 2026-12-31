#include <ikizama/tests/global/runner.h>

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/bytecodeverifier.h>
#include <ikizama/core/common/chunkdisassembler.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/core/vm/diagnostics.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <charconv>
#include <locale>
#include <sstream>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;
using namespace ::ikizama::core::vm;

namespace ikizama {
namespace tests {

namespace {

std::string toUtf8(const UnicodeString& str)
{
    std::string result;
    str.toUTF8String(result);
    return result;
}

// ErrorInfo from a diagnostic (1-based positions, from the primary label, in its file).
ErrorInfo makeError(Stage stage, const Diagnostic& diagnostic, const std::vector<SourceFile>& sources)
{
    ErrorInfo error{stage, diagnostic.code, diagnostic.message, std::nullopt, std::nullopt};

    if (diagnostic.primary.has_value()) {
        if (diagnostic.primary->span.has_value()) {
            const auto fileId = static_cast<std::size_t>(std::max(0, diagnostic.primary->span->fileId));
            const auto& source = sources[fileId < sources.size() ? fileId : 0];
            const auto position = source.position(diagnostic.primary->span->start);
            error.line = static_cast<int>(position.line) + 1;
            error.column = static_cast<int>(position.column) + 1;
        }
        else if (diagnostic.primary->line.has_value()) {
            error.line = static_cast<int>(*diagnostic.primary->line) + 1;
        }
    }

    return error;
}

// The first error of the bag (warnings may come before it: the diagnostics are in source order).
const Diagnostic& firstError(const DiagnosticBag& diagnostics)
{
    for (const auto& diagnostic : diagnostics.diagnostics()) {
        if (diagnostic.severity == Severity::Error) {
            return diagnostic;
        }
    }

    return diagnostics.diagnostics().front();
}

} // namespace

std::string toString(Stage stage)
{
    switch (stage) {
        case Stage::Scan:
            return "scan";
        case Stage::Parse:
            return "parse";
        case Stage::Compile:
            return "compile";
        case Stage::Runtime:
            return "runtime";
        case Stage::Internal:
            return "internal";
    }

    return "internal";
}

std::optional<Stage> stageFromString(const std::string& str)
{
    for (auto stage : {Stage::Scan, Stage::Parse, Stage::Compile, Stage::Runtime, Stage::Internal}) {
        if (toString(stage) == str) {
            return stage;
        }
    }

    return std::nullopt;
}

std::string toString(const ErrorInfo& error)
{
    std::ostringstream s;
    s << toString(error.stage) << ' ';

    if (error.line) {
        s << *error.line;

        if (error.column) {
            s << ':' << *error.column;
        }
    }
    else {
        s << '?';
    }

    s << ' ' << error.message;
    return s.str();
}

RunResult runSource(const UnicodeString& source, const RunOptions& options)
{
    RunResult result;
    std::ostringstream output;

    CompilationOptions compilationOptions;
    compilationOptions.compilerOptions = options.compilerOptions;
    compilationOptions.beforeCompile = options.beforeCompile;
    compilationOptions.natives = options.natives;
    // The imports (T26) are read through the loader of the options (none: no file can be imported).
    const auto loader = options.moduleLoader ? options.moduleLoader : std::make_shared<const MemoryModuleLoader>();
    const auto mainPath = options.mainPath.empty() ? std::filesystem::path(options.fileName) : options.mainPath;
    auto compilation = compileProgram(options.fileName, mainPath, toUtf8(source), *loader, compilationOptions);
    auto& diagnostics = compilation.diagnostics;
    const auto& sourceFiles = compilation.sources;
    std::vector<const SourceFile*> sourcePointers;
    std::vector<std::string> otherSources;
    std::vector<UnicodeString> fileNames;

    for (const auto& file : sourceFiles) {
        sourcePointers.push_back(&file);
        fileNames.push_back(UnicodeString::fromUTF8(file.name()));

        if (&file != &sourceFiles.front()) {
            otherSources.push_back(file.name());
        }
    }

    const DiagnosticRenderer renderer(sourcePointers, DiagnosticRenderer::Options{});

    try {
        if (compilation.failedStage == Compilation::Stage::Internal) {
            // A bug of the compiler (T16e): reported after the errors found so far, as its own stage.
            result.error = makeError(Stage::Internal, diagnostics.diagnostics().back(), sourceFiles);
            result.diagnostics = renderer.render(diagnostics);
        }
        else if (compilation.failedStage) {
            const auto stage = *compilation.failedStage == Compilation::Stage::Scan    ? Stage::Scan
                               : *compilation.failedStage == Compilation::Stage::Parse ? Stage::Parse
                                                                                       : Stage::Compile;
            result.error = makeError(stage, firstError(diagnostics), sourceFiles);
            result.diagnostics = renderer.render(diagnostics);
        }
        else {
            // Warnings of a successful compilation (T17).
            if (!diagnostics.diagnostics().empty()) {
                result.diagnostics = renderer.render(diagnostics);
            }

            if (options.disassemble) {
                result.disassembly = ChunkDisassembler().visit(compilation.script->chunk()).toString();
            }

            // The compiler output must pass the checks of the files loaded from disk (T19).
            BytecodeVerifier().verify(*compilation.script);

            auto script = compilation.script;

            if (options.roundTrip || options.runBytecode) {
                result.bytecode =
                    BytecodeWriter(BytecodeWriter::Options{true, options.fileName, otherSources}).write(*script);
                const auto& bytes = options.runBytecode ? *options.runBytecode : result.bytecode;
                const auto program =
                    BytecodeReader(options.natives ? options.natives : &::ikizama::core::stdlib::standardLibrary())
                        .read(bytes);
                using ::ikizama::core::driver::disassembleProgram;

                if (options.roundTrip &&
                    disassembleProgram(*program.script) != disassembleProgram(*compilation.script)) {
                    throw std::runtime_error("the .ikb round trip changed the disassembly");
                }

                script = program.script;
            }

            if (!options.execute) {
                result.output = output.str();
                return result;
            }

            VirtualMachine vm(output);

            if (options.maxCallDepth.has_value()) {
                vm.setMaxCallDepth(*options.maxCallDepth);
            }

            vm.setGcStressMode(options.gcStressMode ? *options.gcStressMode
                               : options.gcStress ? (*options.gcStress ? Heap::Stress::Incremental : Heap::Stress::Off)
                                                  : Heap::stressOfEnvironment());
            try {
                result.value = vm.interpret(script, fileNames);
                result.finalStackSize = vm.stackSize();
                result.finalHeapSize = vm.heapSize();
            } catch (const VirtualMachineException& e) {
                const auto diagnostic = ::ikizama::core::vm::toDiagnostic(e);
                result.error = makeError(Stage::Runtime, diagnostic, sourceFiles);

                for (const auto& entry : e.stackTrace()) {
                    auto frame = toUtf8(entry.function);

                    if (entry.line != StackTraceEntry::UNKNOWN_LINE) {
                        frame += ":" + std::to_string(entry.line + 1);
                    }

                    result.error->stackTrace.push_back(frame);
                }

                result.error->details = toUtf8(e.toString());
                result.diagnostics = renderer.render(diagnostic);
            }
        }
    } catch (const VirtualMachineCorruptedBinaryException& e) {
        result.error = ErrorInfo{Stage::Internal, "", "corrupted binary: " + toUtf8(e.message())};
    } catch (const std::exception& e) {
        result.error = ErrorInfo{Stage::Internal, "", e.what()};
    } catch (...) {
        result.error = ErrorInfo{Stage::Internal, "", "unknown exception"};
    }

    if (result.error) {
        result.value.reset();
    }

    result.output = output.str();
    return result;
}

std::string escape(const std::string& str)
{
    std::string result;

    for (char c : str) {
        switch (c) {
            case '\n':
                result += "\\n";
                break;
            case '\t':
                result += "\\t";
                break;
            case '\r':
                result += "\\r";
                break;
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            default:
                result += c;
        }
    }

    return result;
}

std::string unescape(const std::string& str)
{
    std::string result;

    for (size_t i = 0; i < str.size(); ++i) {
        if (str[i] == '\\' && i + 1 < str.size()) {
            switch (str[++i]) {
                case 'n':
                    result += '\n';
                    break;
                case 't':
                    result += '\t';
                    break;
                case 'r':
                    result += '\r';
                    break;
                case '"':
                    result += '"';
                    break;
                case '\\':
                    result += '\\';
                    break;
                default:
                    result += '\\';
                    result += str[i];
            }
        }
        else {
            result += str[i];
        }
    }

    return result;
}

std::string toLiteral(const Variant& value)
{
    return std::visit(
        [](const auto& arg) -> std::string {
            using T = std::decay_t<decltype(arg)>;

            if constexpr (std::is_same_v<T, std::monostate>) {
                return "none";
            }
            else if constexpr (std::is_same_v<T, ikibool_t>) {
                return arg ? "true" : "false";
            }
            else if constexpr (std::is_same_v<T, ikiint64_t>) {
                return std::to_string(arg);
            }
            else if constexpr (std::is_same_v<T, ikireal64_t>) {
                // Always distinguishable from an int literal.
                auto s = ikireal64_to_chars(arg);

                if (s.find_first_of(".eEna") == std::string::npos) {
                    s += ".0";
                }

                return s;
            }
            else if constexpr (std::is_same_v<T, RawString>) {
                return "\"" + escape(arg) + "\"";
            }
            else {
                return "\"" + escape(toUtf8(arg)) + "\"";
            }
        },
        static_cast<const Variant::variant&>(value));
}

std::optional<Variant> parseLiteral(const std::string& literal)
{
    if (literal == "none") {
        return Variant();
    }

    if (literal == "true") {
        return Variant(true);
    }

    if (literal == "false") {
        return Variant(false);
    }

    if (literal.size() >= 2 && literal.front() == '"' && literal.back() == '"') {
        return Variant(RawString(unescape(literal.substr(1, literal.size() - 2))));
    }

    const auto* begin = literal.data();
    const auto* end = literal.data() + literal.size();

    if (literal.find_first_of(".eE") != std::string::npos) {
        // Apple libc++ has no floating-point std::from_chars: parse with a stream in the classic locale.
        std::istringstream stream(literal);
        stream.imbue(std::locale::classic());
        ikireal64_t value = 0;
        stream >> value;

        if (!stream.fail() && stream.peek() == std::char_traits<char>::eof()) {
            return Variant(value);
        }

        return std::nullopt;
    }

    ikiint64_t value = 0;
    auto [ptr, ec] = std::from_chars(begin, end, value);

    if (ec == std::errc{} && ptr == end) {
        return Variant(value);
    }

    return std::nullopt;
}

} // namespace tests
} // namespace ikizama
