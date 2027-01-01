#include <ikizama/core/driver/driver.h>

#include <ikizama/core/common/sha256.h>
#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/chunkdisassembler.h>
#include <ikizama/core/common/diagnosticjson.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/nativedeclarations.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/version.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/core/vm/diagnostics.h>
#include <ikizama/core/vm/linker.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <sstream>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::vm;

namespace ikizama {
namespace core {
namespace driver {

std::filesystem::path pathFromUtf8(const std::string& path)
{
    return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

bool parsePermissionOption(const std::string& argument, Permissions& permissions)
{
    try {
        return permissions.parseOption(argument);
    } catch (const std::invalid_argument& error) {
        throw UsageError(error.what());
    }
}

void setDeterministicNow(DeterministicOptions& options, const std::string& text)
{
    const auto now = parseInstant(text);

    if (!now) {
        throw UsageError("invalid value '" + text +
                         "' for --now: an instant such as 2026-01-01T09:30:00Z or 2026-01-01T09:30:00+01:00, or a day");
    }

    options.now = *now;
}

void setDeterministicSeed(DeterministicOptions& options, const std::string& text)
{
    std::uint64_t seed = 0;
    const auto* end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, seed);

    if (error != std::errc() || stop != end) {
        throw UsageError("invalid value '" + text + "' for --seed: an integer from 0 to 18446744073709551615");
    }

    options.seed = seed;
}

bool DeterministicArguments::parse(const std::vector<std::string>& args, std::size_t& index)
{
    const auto& arg = args[index];

    if (arg == "--deterministic") {
        m_enabled = true;
        return true;
    }

    for (const std::string name : {"--now", "--seed"}) {
        const bool attached = arg.starts_with(name + "=");

        if (arg != name && !attached) {
            continue;
        }

        if (!attached && index + 1 >= args.size()) {
            throw UsageError("missing value after " + name);
        }

        const auto value = attached ? arg.substr(name.size() + 1) : args[++index];
        (name == "--now" ? setDeterministicNow : setDeterministicSeed)(m_options, value);

        if (m_needing.empty()) {
            m_needing = name;
        }

        return true;
    }

    return false;
}

std::optional<DeterministicOptions> DeterministicArguments::options() const
{
    if (!m_enabled && !m_needing.empty()) {
        throw UsageError("the option " + m_needing + " needs --deterministic");
    }

    return m_enabled ? std::optional(m_options) : std::nullopt;
}

std::string pathToUtf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

std::string readTextFile(const std::filesystem::path& path)
{
    std::error_code error;

    if (std::filesystem::is_directory(path, error)) {
        throw std::runtime_error("is a directory");
    }

    std::ifstream in(path, std::ios::binary);

    if (!in) {
        throw std::runtime_error(std::filesystem::exists(path, error) ? "cannot open the file" : "no such file");
    }

    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    if (in.bad()) {
        throw std::runtime_error("read error");
    }

    if (text.starts_with("\xEF\xBB\xBF")) {
        text.erase(0, 3);
    }

    return text;
}

bool colorsFromOption(std::string_view value)
{
    if (value == "auto") {
        return defaultColors();
    }

    if (value == "always") {
        return true;
    }

    if (value == "never") {
        return false;
    }

    throw UsageError("invalid value '" + std::string(value) + "' for --color (expected auto, always or never)");
}

bool defaultColors()
{
    return platform::useColors(platform::OutputStream::Err);
}

void printError(std::ostream& err, const std::string& message, bool colors)
{
    if (colors) {
        err << "\x1b[1;31merror\x1b[0m\x1b[1m: " << message << "\x1b[0m\n";
    }
    else {
        err << "error: " << message << "\n";
    }
}

void printError(std::ostream& err, const std::string& message, bool colors, bool json)
{
    if (json) {
        err << diagnosticsToJsonLine({diagnosticToJson(Diagnostic::error("", message), {})});
    }
    else {
        printError(err, message, colors);
    }
}

bool jsonFromOption(std::string_view value, std::string_view option)
{
    if (value != "text" && value != "json") {
        throw UsageError("invalid value '" + std::string(value) + "' for " + std::string(option) + ": text or json");
    }

    return value == "json";
}

std::string disassembleProgram(const Function& script, bool debugInfo)
{
    const auto name = script.type() == Function::Type::Script ? std::string("<script>") : script.name();
    std::string text = "== " + name + " ==\n" + ChunkDisassembler().visit(script.chunk()).toString();

    if (debugInfo) {
        const auto& debug = script.debugInfo();
        std::ostringstream out;
        out << "-- debug: id '" << debug.id << "'\n";

        for (std::size_t i = 0; i < debug.upvalueNames.size(); ++i) {
            out << "upvalue " << i << " " << debug.upvalueNames[i] << "\n";
        }

        for (const auto& local : debug.locals) {
            out << "local " << local.name << " : " << local.type.toString() << " slot " << local.slot << " ["
                << local.start << ", " << local.end << ")\n";
        }

        for (const auto& statement : debug.statements) {
            out << "statement " << statement.offset << " line " << statement.line + 1 << " [" << statement.span.start
                << ", " << statement.span.end << ") file " << statement.span.fileId << "\n";
        }

        text += out.str();
    }

    for (const auto& nested : script.chunk().functions()) {
        text += "\n" + disassembleProgram(*nested, debugInfo);
    }

    return text;
}

std::string describeInterface(const BytecodeReader::Program& program)
{
    std::ostringstream out;
    const auto& script = *program.script;

    if (program.library) {
        out << "== library " << program.library->name << " " << program.library->version << " ==\n";
    }

    for (const auto& e : script.exports()) {
        static const char* const kinds[] = {"var", "const", "fun", "method"};
        out << "export " << kinds[static_cast<int>(e.kind)] << " " << e.name << " : " << e.type.toString() << " (slot "
            << e.slot << ")\n";
    }

    for (const auto& c : script.classes()) {
        out << "class " << (c.name.empty() ? "(not exported) " + c.id : c.name) << " {";

        for (const auto& field : c.fields) {
            out << " " << field.name << " : " << field.type.toString() << ";";
        }

        for (const auto& method : c.methods) {
            out << " " << method.name << " (slot " << method.slot << ");";
        }

        out << " }\n";
    }

    const auto& imports = script.imports();

    for (std::size_t i = 0; i < imports.libraries.size(); ++i) {
        out << "import " << imports.libraries[i].name << " " << imports.libraries[i].version << ":";

        for (const auto& symbol : imports.symbols) {
            if (symbol.library == i) {
                out << " " << symbol.name;
            }
        }

        out << "\n";
    }

    return out.str();
}

std::optional<std::filesystem::path> findSourcePath(const std::string& sourceName,
                                                    const std::filesystem::path& bytecodePath)
{
    if (sourceName.empty()) {
        return std::nullopt;
    }

    const auto recorded = pathFromUtf8(sourceName);

    for (const auto& candidate : {recorded, bytecodePath.parent_path() / recorded.filename()}) {
        std::error_code error;

        if (std::filesystem::is_regular_file(candidate, error)) {
            return candidate;
        }
    }

    return std::nullopt;
}

std::optional<SourceFile> findSource(const std::string& sourceName, const std::filesystem::path& bytecodePath)
{
    if (const auto path = findSourcePath(sourceName, bytecodePath)) {
        try {
            return SourceFile::fromUtf8(sourceName, readTextFile(*path));
        } catch (const std::runtime_error&) {
        }
    }

    return std::nullopt;
}

namespace {

// The run of the program, with its end reported on stderr when it is an error: the exit code.
int runMachine(VirtualMachine& vm,
               const LinkedProgram& program,
               Watchdog& watchdog,
               const std::vector<std::string>& allNames,
               const std::vector<std::optional<SourceFile>>& sources,
               bool colors,
               bool jsonErrors)
{
    try {
        std::ignore = vm.interpret(program);
        watchdog.stop();
        std::cout.flush();
        return EXIT_OK;
    } catch (const VirtualMachineException& e) {
        watchdog.stop();
        std::cout.flush();

        // T44b: os::exit.
        if (e.exitCode()) {
            return *e.exitCode();
        }

        const auto exitCode = isLimitError(e.code()) ? EXIT_LIMIT_EXCEEDED : EXIT_RUNTIME_ERROR;

        if (jsonErrors) {
            std::vector<const SourceFile*> available;

            for (const auto& source : sources) {
                available.push_back(source ? &*source : nullptr);
            }

            std::cerr << diagnosticsToJsonLine({::ikizama::core::vm::runtimeErrorToJson(e, allNames, available)});
            return exitCode;
        }

        auto diagnostic = ::ikizama::core::vm::toDiagnostic(e);

        // The files without their text are shown empty; the error in one of them has no code to underline.
        std::vector<SourceFile> placeholders;
        placeholders.reserve(allNames.size() + 1);
        std::vector<const SourceFile*> files;

        for (std::size_t i = 0; i < allNames.size(); ++i) {
            placeholders.emplace_back(allNames[i], UnicodeString());
        }

        for (std::size_t i = 0; i < allNames.size(); ++i) {
            files.push_back(i < sources.size() && sources[i] ? &*sources[i] : &placeholders[i]);
        }

        if (files.empty()) {
            placeholders.emplace_back("<input>", UnicodeString());
            files.push_back(&placeholders.back());
        }

        if (diagnostic.primary.has_value()) {
            const auto fileId = diagnostic.primary->span ? diagnostic.primary->span->fileId : 0;
            const bool available = fileId >= 0 && static_cast<std::size_t>(fileId) < sources.size() &&
                                   sources[static_cast<std::size_t>(fileId)].has_value();
            if (!available) {
                // Without the source text there is nothing to underline: the stack trace says where the error is.
                const auto name = fileId >= 0 && static_cast<std::size_t>(fileId) < allNames.size()
                                      ? allNames[static_cast<std::size_t>(fileId)]
                                      : files.front()->name();
                diagnostic.primary.reset();
                diagnostic.notes.insert(diagnostic.notes.begin(),
                                        "source file `" + name + "` not found: the code cannot be shown");
            }
        }

        const DiagnosticRenderer renderer(files, DiagnosticRenderer::Options{colors});
        std::cerr << renderer.render(diagnostic);
        return exitCode;
    } catch (const VirtualMachineCorruptedBinaryException& e) {
        watchdog.stop();
        std::cout.flush();
        std::string message;
        e.message().toUTF8String(message);
        printError(std::cerr, "corrupted program: " + message, colors, jsonErrors);
        return EXIT_INVALID_BYTECODE;
    }
}

} // namespace

int runProgram(const std::shared_ptr<Function>& script,
               const std::vector<std::string>& fileNames,
               const std::vector<std::optional<SourceFile>>& sources,
               const RunSettings& settings)
{
    LinkedProgram program;

    try {
        program = link(script, fileNames, settings.libraries);
    } catch (const LinkError& e) {
        printLinkError(std::cerr, e, settings.colors, settings.jsonErrors);
        return EXIT_LINK_ERROR;
    }

    if (program.program().sourceNames.empty()) {
        program.units.back().sourceNames.push_back("<input>");
    }

    // The files of the libraries follow the ones of the program (their text is not available).
    auto allNames = fileNames;

    for (const auto& unit : program.units) {
        if (!unit.name.empty()) {
            allNames.insert(allNames.end(), unit.sourceNames.begin(), unit.sourceNames.end());
        }
    }

    VirtualMachine vm(std::cout);
    vm.setStepLimit(settings.limits.steps);
    vm.setMemoryLimit(settings.limits.memory);
    vm.setPermissions(settings.permissions);
    vm.setDeterministic(settings.deterministic);
    vm.setArguments(settings.arguments);
    // T47: at the end of the run, also after an error.
    struct GcStatistics
    {
        const VirtualMachine& vm;
        bool enabled;
        ~GcStatistics()
        {
            if (enabled) {
                std::cout.flush();
                const auto& s = vm.gcStatistics();
                const auto ms = [](std::chrono::nanoseconds t) {
                    return std::chrono::duration<double, std::milli>(t).count();
                };
                std::cerr << std::fixed << std::setprecision(3) << "gc: " << s.cycles << " cycles, " << s.steps
                          << " steps, " << s.freed << " objects freed, " << ms(s.total) << " ms in total, longest step "
                          << ms(s.longestStep) << " ms, peak " << s.peakBytes << " bytes\n";
            }
        }
    } gcStatistics{vm, settings.gcStatistics};

    // T85.
    Watchdog watchdog(
        settings.limits.time,
        [&] { vm.interrupt(settings.limits.time); },
        [&] {
            if (settings.profile.enabled()) {
                std::cerr << "the profile was not written: the program is waiting inside a native function\n";
            }

            exitStuckProgram(settings.limits.time, settings.colors, settings.jsonErrors);
        });

    if (settings.profile.enabled()) {
        setSourcePaths(program, settings.sourcePaths);
        vm.startProfile(settings.profile.vmOptions());
    }

    watchdog.start();
    const auto code = runMachine(vm, program, watchdog, allNames, sources, settings.colors, settings.jsonErrors);

    // T93.
    if (settings.profile.enabled() && !writeProfile(vm.stopProfile(), settings.profile, std::cerr, settings.colors) &&
        code == EXIT_OK) {
        return EXIT_CANNOT_CREATE;
    }

    return code;
}

std::filesystem::path programDirectory(const std::filesystem::path& program)
{
    auto directory = program.parent_path();

    if (directory.empty()) {
        directory = ".";
    }

    std::error_code error;
    const auto absolute = std::filesystem::absolute(directory, error);
    const auto normal = (error ? directory : absolute).lexically_normal();
    // `/folder/.` becomes `/folder/`, but not on Windows: the same text everywhere (T96). A root keeps its separator.
    return normal.has_filename() || !normal.has_relative_path() ? normal : normal.parent_path();
}

std::vector<std::filesystem::path> librarySearchPath(const std::vector<std::string>& commandLine,
                                                     const std::filesystem::path& program)
{
    std::vector<std::filesystem::path> directories;

    if (!program.empty()) {
        directories.push_back(programDirectory(program));
    }

    for (const auto& directory : commandLine) {
        directories.push_back(pathFromUtf8(directory));
    }

    for (auto& directory : platform::environmentPaths("IKIZAMA_PATH")) {
        directories.push_back(std::move(directory));
    }

    if (const auto executable = platform::executablePath(); !executable.empty()) {
        directories.push_back((executable.parent_path().parent_path() / "lib" / "ikizama").lexically_normal());
    }

    return directories;
}

std::string nativesFingerprint(const std::vector<std::filesystem::path>& files)
{
    std::string fingerprint;

    for (const auto& file : files) {
        fingerprint += ::ikizama::core::common::sha256Hex(readTextFile(file)) + "\n";
    }

    return fingerprint;
}

std::vector<std::filesystem::path> nativeDeclarationFiles(const std::vector<std::string>& commandLine)
{
    std::vector<std::filesystem::path> files;
    const auto add = [&files](const std::filesystem::path& path, bool required) {
        std::error_code error;

        if (!std::filesystem::is_directory(path, error)) {
            if (required || std::filesystem::exists(path, error)) {
                files.push_back(path);
            }

            return;
        }

        std::vector<std::filesystem::path> found;

        for (const auto& entry : std::filesystem::directory_iterator(path, error)) {
            if (entry.path().extension() == ".json" && !entry.is_directory(error)) {
                found.push_back(entry.path());
            }
        }

        std::sort(found.begin(), found.end());
        files.insert(files.end(), found.begin(), found.end());
    };

    for (const auto& path : commandLine) {
        add(pathFromUtf8(path), true);
    }

    for (const auto& path : platform::environmentPaths("IKIZAMA_NATIVES")) {
        add(path, false);
    }

    if (const auto executable = platform::executablePath(); !executable.empty()) {
        add((executable.parent_path().parent_path() / "share" / "ikizama" / "natives").lexically_normal(), false);
    }

    return files;
}

std::shared_ptr<const NativeRegistry> readNatives(const std::vector<std::filesystem::path>& files)
{
    if (files.empty()) {
        // Not owned: the registry of the standard library lives as long as the program.
        return std::shared_ptr<const NativeRegistry>(std::shared_ptr<void>(), &stdlib::standardLibrary());
    }

    auto registry = std::make_shared<NativeRegistry>();
    stdlib::addStandardLibrary(*registry);

    for (const auto& file : files) {
        std::string text;

        try {
            text = readTextFile(file);
        } catch (const std::runtime_error& error) {
            throw std::runtime_error(pathToUtf8(file) + ": " + error.what());
        }

        readNativeDeclarations(text, *registry, pathToUtf8(file.filename()), true);
    }

    return registry;
}

void printLinkError(std::ostream& err, const std::runtime_error& error, bool colors, bool json)
{
    Diagnostic diagnostic;

    if (const auto* link = dynamic_cast<const LinkError*>(&error)) {
        diagnostic = Diagnostic::error(link->code(), link->what());
        diagnostic.notes = link->notes();
    }
    else {
        diagnostic = Diagnostic::error("", error.what());
    }

    if (json) {
        err << diagnosticsToJsonLine({diagnosticToJson(diagnostic, {})});
        return;
    }

    const DiagnosticRenderer renderer(std::vector<const SourceFile*>{}, DiagnosticRenderer::Options{colors});
    err << renderer.render(diagnostic);
}

std::optional<std::string> explainError(std::string_view code)
{
    const auto& catalog = errorCatalog();

    if (code.size() != 5 || (code[0] != 'E' && code[0] != 'W')) {
        return std::nullopt;
    }

    const auto heading = "\n### " + std::string(code) + " ";
    const auto start = catalog.find(heading);

    if (start == std::string::npos) {
        return std::nullopt;
    }

    auto end = catalog.find("\n#", start + heading.size());

    if (end == std::string::npos) {
        end = catalog.size();
    }

    auto text = catalog.substr(start + 1, end - start - 1);

    while (!text.empty() && text.back() == '\n') {
        text.pop_back();
    }

    return text + "\n";
}

std::string versionText(const std::string& tool)
{
    return tool + " " + IKIZAMA_VERSION + " (.ikb format " + std::to_string(BYTECODE_FORMAT_MAJOR) + "." +
           std::to_string(BYTECODE_FORMAT_MINOR) + ")";
}

} // namespace driver
} // namespace core
} // namespace ikizama
