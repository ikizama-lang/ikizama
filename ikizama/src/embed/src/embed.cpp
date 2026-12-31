#include <ikizama/embed.h>

#include "internal.h"

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/variant.h>
#include <ikizama/core/vm/diagnostics.h>
#include <ikizama/core/vm/linker.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <streambuf>

using namespace ::ikizama::core;
using namespace ::ikizama::core::common;
using namespace ::ikizama::embed;

namespace {

// io::print through a callback of the host: a call for each flush (each io::print).
class CallbackBuffer : public std::streambuf
{
public:
    explicit CallbackBuffer(std::function<void(std::string_view)> callback) : m_callback(std::move(callback))
    {
    }

protected:
    int_type overflow(int_type c) override
    {
        if (c != traits_type::eof()) {
            m_buffer.push_back(static_cast<char>(c));
        }

        return c;
    }

    std::streamsize xsputn(const char* s, std::streamsize n) override
    {
        m_buffer.append(s, static_cast<std::size_t>(n));
        return n;
    }

    int sync() override
    {
        if (!m_buffer.empty()) {
            m_callback(m_buffer);
            m_buffer.clear();
        }

        return 0;
    }

private:
    std::function<void(std::string_view)> m_callback;
    std::string m_buffer;
};

std::string toUtf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

// T79: a finalizer of the host runs inside a collection, where the VM cannot run code.
constexpr const char* FROM_A_FINALIZER = "the VM cannot be used during a garbage collection (from a finalizer)";

Error usage(std::string message)
{
    Error error;
    error.kind = Error::Kind::Usage;
    error.message = message;
    error.text = "error: " + message + "\n";
    return error;
}

// The kind of value of a type (for the arguments and results).
Value::Kind kindOf(const Type& type)
{
    switch (type.kind()) {
        case VariableType::None:
            return Value::Kind::None;
        case VariableType::Bool:
            return Value::Kind::Bool;
        case VariableType::Int:
        // T31: the value of an enum reaches the host as its int.
        case VariableType::Enum:
            return Value::Kind::Int;
        case VariableType::Real:
            return Value::Kind::Real;
        case VariableType::String:
            return Value::Kind::String;
        case VariableType::Bytes:
            return Value::Kind::Bytes;
        case VariableType::Function:
            return Value::Kind::Function;
        case VariableType::Class:
        // T35a: lists and maps reach the host as opaque values (it can give them back to the program).
        case VariableType::List:
        case VariableType::Map:
        // T35: the other containers too.
        case VariableType::Set:
        case VariableType::Deque:
        case VariableType::Heap:
        // T62: a tuple too, T64: and the value of an enum with data.
        case VariableType::Tuple:
        case VariableType::Sum:
        // T42: an error reaches the host as an opaque value too; T43: a generator too.
        case VariableType::Error:
        case VariableType::Generator:
            return Value::Kind::Object;
        case VariableType::Union:
            // T32: checked member by member (Vm::checkArguments()).
            break;
        case VariableType::TypeParameter:
            // T33: the host does not call the generic functions; T78b: a function received through a type parameter
            // of a generic class of the host (`('T) -> none`): any value (Vm::checkArguments()).
            break;
    }

    return Value::Kind::None;
}

std::string describe(const Value& value)
{
    if (value.type()) {
        return "`" + value.type()->toString() + "`";
    }

    switch (value.kind()) {
        case Value::Kind::None:
            return "`none`";
        case Value::Kind::Bool:
            return "`bool`";
        case Value::Kind::Int:
            return "`int`";
        case Value::Kind::Real:
            return "`real`";
        case Value::Kind::String:
            return "`string`";
        case Value::Kind::Bytes:
            return "`bytes`";
        default:
            return "a value of unknown type";
    }
}

} // namespace

Vm::State::State(Options settings) : options(std::move(settings))
{
    if (options.onOutput) {
        buffer = std::make_unique<CallbackBuffer>(options.onOutput);
        stream = std::make_unique<std::ostream>(buffer.get());
    }

    machine = std::make_unique<vm::VirtualMachine>(stream ? *stream : options.output ? *options.output : std::cout);
    machine->setStepLimit(options.stepLimit);
    machine->setMemoryLimit(options.memoryLimit);
    machine->setMaxCallDepth(options.maxCallDepth);
    machine->setPermissions(options.permissions);
    machine->setDeterministic(options.deterministic);

    // T44b.
    if (options.onErrorOutput) {
        errorBuffer = std::make_unique<CallbackBuffer>(options.onErrorOutput);
        errorStream = std::make_unique<std::ostream>(errorBuffer.get());
    }

    machine->setErrorOutput(errorStream ? *errorStream : options.errorOutput ? *options.errorOutput : std::cerr);
    machine->setInput(options.input);
    machine->setArguments(options.arguments);
}

struct Value::Pin
{
    Pin(std::weak_ptr<Vm::State> state, ikiobject* object) : state(std::move(state)), object(object)
    {
    }

    ~Pin()
    {
        if (const auto alive = state.lock()) {
            alive->machine->unpin(object);
        }
    }

    Pin(const Pin&) = delete;
    Pin& operator=(const Pin&) = delete;

    std::weak_ptr<Vm::State> state;
    ikiobject* object;
};

// -----------------------------------------------------------------------------------------------------------------
// Value
// -----------------------------------------------------------------------------------------------------------------

bool Value::isExpired() const
{
    return m_pin && m_pin->state.expired();
}

std::string Value::toString() const
{
    switch (m_kind) {
        case Kind::None:
            return "none";
        case Kind::Bool:
            return asBool() ? "true" : "false";
        case Kind::Int:
            return std::to_string(asInt());
        case Kind::Real:
            return ikireal64_to_chars(asReal());
        case Kind::String:
            return m_string;
        case Kind::Bytes:
            return bytesLiteral(std::string_view(reinterpret_cast<const char*>(m_bytes.data()), m_bytes.size()));
        case Kind::Function:
            return "<function " + (m_type ? m_type->toString() : std::string("?")) + ">";
        case Kind::Object:
            return "<" + (m_type ? m_type->toString() : std::string("object")) + ">";
    }

    return {};
}

std::string Value::functionName() const
{
    if (m_kind != Kind::Function || isExpired() || m_object.p.data.type != ConstantType::IkiObject ||
        m_object.p.data.as.ikiObject == nullptr) {
        return {};
    }

    const ikiobject* object = m_object.p.data.as.ikiObject;

    switch (object->type()) {
        case IkiObjectType::Closure: {
            const auto& function = static_cast<const ::ikizama::core::common::Closure*>(object)->function();
            return function ? std::string(function->name()) : std::string();
        }
        case IkiObjectType::Function: {
            const auto* function = object->toFunctionPtr();
            return function != nullptr && *function ? std::string((*function)->name()) : std::string();
        }
        case IkiObjectType::NativeFunction: {
            const auto* native = static_cast<const ::ikizama::core::common::NativeFunctionObject*>(object)->function();
            return native != nullptr ? std::string(native->qualifiedName()) : std::string();
        }
        default:
            return {};
    }
}

Value Value::fromConstant(Vm& vm, const Constant& value, const Type& type)
{
    Value result;
    const auto& data = value.p.data;

    switch (data.type) {
        case ConstantType::IkiNone:
            return result;
        case ConstantType::IkiBool:
            return Value(static_cast<bool>(data.as.ikiBool));
        case ConstantType::IkiInt64:
            return Value(static_cast<std::int64_t>(data.as.ikiInt64));
        case ConstantType::IkiReal64:
            return Value(static_cast<double>(data.as.ikiReal64));
        case ConstantType::IkiObject:
            break;
    }

    if (data.as.ikiObject && data.as.ikiObject->type() == IkiObjectType::RawString) {
        return Value(*data.as.ikiObject->toRawStringPtr());
    }

    if (data.as.ikiObject && data.as.ikiObject->type() == IkiObjectType::Bytes) {
        const auto& bytes = *data.as.ikiObject->toRawStringPtr();
        return Value(Bytes(bytes.begin(), bytes.end()));
    }

    result.m_kind = type.isFunction() ? Kind::Function : Kind::Object;
    result.m_type = type;
    result.m_object = value;
    vm.m_state->machine->pin(data.as.ikiObject);
    result.m_pin = std::make_shared<Pin>(vm.m_state, data.as.ikiObject);
    return result;
}

Constant Value::toConstant(NativeContext& context) const
{
    GarbageObjectsListType unused;

    switch (m_kind) {
        case Kind::None:
            return createConstant();
        case Kind::Bool:
            return createConstant(static_cast<ikibool_t>(asBool()), unused);
        case Kind::Int:
            return createConstant(static_cast<ikiint64_t>(asInt()), unused);
        case Kind::Real:
            return createConstant(static_cast<ikireal64_t>(asReal()), unused);
        case Kind::String:
            return context.makeString(m_string);
        case Kind::Bytes:
            return context.makeBytes(RawString(m_bytes.begin(), m_bytes.end()));
        case Kind::Function:
        case Kind::Object:
            return m_object;
    }

    return createConstant();
}

// -----------------------------------------------------------------------------------------------------------------
// Program
// -----------------------------------------------------------------------------------------------------------------

std::vector<std::byte> Program::bytecode() const
{
    BytecodeWriter::Options options;
    options.debugInfo = true;
    options.sourceName = m_fileNames.empty() ? "<input>" : m_fileNames.front();

    if (m_fileNames.size() > 1) {
        options.otherSources.assign(m_fileNames.begin() + 1, m_fileNames.end());
    }

    return BytecodeWriter(options).write(*m_script);
}

// -----------------------------------------------------------------------------------------------------------------
// Vm
// -----------------------------------------------------------------------------------------------------------------

Vm::Vm(Options options) : m_state(std::make_shared<State>(std::move(options)))
{
}

Vm::~Vm() = default;

Result<Program> Vm::compile(std::string_view source, const std::string& name)
{
    const compiler::MemoryModuleLoader loader;
    return compile(source, name, std::filesystem::path(name), loader);
}

// The errors of a failed compilation, as a value.
Error ikizama::embed::detail::compileError(const compiler::Compilation& compilation)
{
    std::vector<const SourceFile*> sources;

    for (const auto& file : compilation.sources) {
        sources.push_back(&file);
    }

    Error error;
    error.kind = Error::Kind::Compile;
    error.diagnostics = compilation.diagnostics.diagnostics();

    for (const auto& diagnostic : error.diagnostics) {
        if (diagnostic.severity == Severity::Error) {
            error.code = diagnostic.code;
            error.message = diagnostic.message;
            break;
        }
    }

    error.text = sources.empty()
                     ? error.message + "\n"
                     : DiagnosticRenderer(sources, DiagnosticRenderer::Options{}).render(compilation.diagnostics);
    return error;
}

using ::ikizama::embed::detail::compileError;
using ::ikizama::embed::detail::runtimeError;

Result<std::vector<std::byte>> Vm::compileLibrary(std::string_view source,
                                                  const std::string& library,
                                                  const std::string& version,
                                                  const std::string& name)
{
    const compiler::MemoryModuleLoader loader;
    return compileLibrary(source, library, version, name, std::filesystem::path(name), loader);
}

Result<std::vector<std::byte>> Vm::compileLibrary(std::string_view source,
                                                  const std::string& library,
                                                  const std::string& version,
                                                  const std::string& name,
                                                  const std::filesystem::path& path,
                                                  const ModuleLoader& loader)
{
    if (!isLibraryName(library)) {
        return usage("invalid library name `" + library + "`");
    }

    compiler::CompilationOptions options;
    options.compilerOptions = m_state->options.compilerOptions;
    options.natives = &m_state->natives();
    options.libraries = m_state->options.libraries;
    options.libraryName = library;
    const auto compilation = compiler::compileProgram(name, path, std::string(source), loader, options);

    if (!compilation.succeeded()) {
        return compileError(compilation);
    }

    BytecodeWriter::Options writer;
    writer.debugInfo = true;
    writer.sourceName = name;

    for (std::size_t i = 1; i < compilation.sources.size(); ++i) {
        writer.otherSources.push_back(compilation.sources[i].name());
    }

    writer.library = LibraryInfo{library, version};
    return BytecodeWriter(writer).write(*compilation.script);
}

Result<Program> Vm::compile(std::string_view source,
                            const std::string& name,
                            const std::filesystem::path& path,
                            const ModuleLoader& loader)
{
    compiler::CompilationOptions options;
    options.compilerOptions = m_state->options.compilerOptions;
    options.natives = &m_state->natives();
    options.libraries = m_state->options.libraries;
    auto compilation = compiler::compileProgram(name, path, std::string(source), loader, options);

    if (!compilation.succeeded()) {
        return compileError(compilation);
    }

    Program program;
    program.m_script = compilation.script;

    for (const auto& file : compilation.sources) {
        program.m_fileNames.push_back(file.name());
    }

    program.m_sources = std::move(compilation.sources);
    // T53: for the debugger, which compiles the program again.
    program.m_paths = std::move(compilation.paths);
    program.m_mainPath = path;
    program.m_warnings = compilation.diagnostics.diagnostics();
    return program;
}

Result<Program> Vm::compileFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);

    if (!in) {
        return usage("cannot read the file `" + std::string(reinterpret_cast<const char*>(path.u8string().c_str())) +
                     "`");
    }

    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    if (text.starts_with("\xEF\xBB\xBF")) {
        text.erase(0, 3);
    }

    const auto u8name = path.generic_u8string();
    const compiler::FileModuleLoader loader;
    return compile(text, std::string(u8name.begin(), u8name.end()), path, loader);
}

Result<Program> Vm::load(std::span<const std::byte> bytecode, const std::string& name)
{
    try {
        auto read = BytecodeReader(&m_state->natives()).read(bytecode);

        if (read.library) {
            Error error;
            error.kind = Error::Kind::Load;
            error.message = name + " is the library `" + read.library->name + "`, not a program";
            error.text = "error: " + error.message + "\n";
            return error;
        }

        Program program;
        program.m_script = read.script;
        program.m_fileNames = read.sourceNames.empty() ? std::vector<std::string>{name} : read.sourceNames;
        return program;
    } catch (const BytecodeFormatException& e) {
        Error error;
        error.kind = Error::Kind::Load;
        error.message = e.what();
        error.text = "error: " + name + " is not a valid .ikb file: " + error.message + "\n";
        return error;
    }
}

Result<Program> Vm::loadFile(const std::filesystem::path& path)
{
    const auto u8name = path.generic_u8string();
    const std::string name(u8name.begin(), u8name.end());

    try {
        const auto bytes = readBytecodeFile(path);
        return load(bytes, name);
    } catch (const std::runtime_error& e) {
        return usage("cannot read the file `" + name + "`: " + e.what());
    }
}

// A runtime error as a value, rendered with the sources of the program when they are known.
Error ikizama::embed::detail::runtimeError(const vm::VirtualMachineException& e,
                                           const std::vector<SourceFile>& sources,
                                           const vm::VirtualMachine& machine)
{
    Error error;
    error.kind = Error::Kind::Runtime;
    error.code = e.code();
    error.message = toUtf8(e.message());

    // T44b: os::exit.
    if (e.exitCode()) {
        error.kind = Error::Kind::Exit;
        error.exitCode = *e.exitCode();
        return error;
    }

    auto diagnostic = vm::toDiagnostic(e);

    // T28: an error in a compiled library, whose source is not available: the stack trace says where it is.
    if (diagnostic.primary && diagnostic.primary->span && diagnostic.primary->span->fileId >= 0 &&
        static_cast<std::size_t>(diagnostic.primary->span->fileId) >= sources.size()) {
        diagnostic.primary.reset();
    }

    error.diagnostics.push_back(diagnostic);

    std::vector<const SourceFile*> files;

    for (const auto& file : sources) {
        files.push_back(&file);
    }

    // The files of the program, then the ones of its libraries.
    std::vector<std::string> names;

    for (const auto& name : machine.files()) {
        names.push_back(toUtf8(name));
    }

    error.json = vm::runtimeErrorToJson(e, names, files);

    if (!sources.empty()) {
        error.text = DiagnosticRenderer(files, DiagnosticRenderer::Options{}).render(diagnostic);
    }
    else {
        error.text = "error[" + error.code + "]: " + toUtf8(e.toString()) + "\n";
    }

    return error;
}

namespace {

Error corruptedError(const vm::VirtualMachineCorruptedBinaryException& e)
{
    Error error;
    error.kind = Error::Kind::Runtime;
    error.message = toUtf8(e.message());
    error.text = "error: " + error.message + "\n";
    return error;
}

} // namespace

Result<Value> Vm::run(const Program& program)
{
    if (m_state->machine->collecting()) {
        return usage(FROM_A_FINALIZER);
    }

    m_state->program = program;
    m_state->ran = false;
    vm::LinkedProgram linked;

    try {
        linked = vm::link(program.m_script, program.m_fileNames, m_state->options.libraries);

        // T93.
        if (m_state->machine->profiling()) {
            vm::setSourcePaths(linked, program.m_paths);
        }
    } catch (const vm::LinkError& e) {
        Error error;
        error.kind = Error::Kind::Link;
        error.code = e.code();
        error.message = e.what();
        auto diagnostic = Diagnostic::error(e.code(), e.what());
        diagnostic.notes = e.notes();
        error.diagnostics.push_back(diagnostic);
        error.text =
            DiagnosticRenderer(std::vector<const SourceFile*>{}, DiagnosticRenderer::Options{}).render(diagnostic);
        return error;
    }

    if (linked.program().sourceNames.empty()) {
        linked.units.back().sourceNames.push_back("<input>");
    }

    try {
        // U10: while the top level runs, the functions of the host it calls may call the program.
        struct Running
        {
            bool& flag;
            explicit Running(bool& running) : flag(running)
            {
                flag = true;
            }
            ~Running()
            {
                flag = false;
            }
        } running(m_state->running);
        const auto result = m_state->machine->interpret(linked);
        m_state->ran = true;

        switch (result.variableType()) {
            case VariableType::Bool:
                return Value(static_cast<bool>(result.toIkiBool()));
            case VariableType::Int:
                return Value(static_cast<std::int64_t>(result.toIkiInt64()));
            case VariableType::Real:
                return Value(static_cast<double>(result.toIkiReal64()));
            case VariableType::String:
                return Value(result.toString());
            default:
                return Value();
        }
    } catch (const vm::VirtualMachineException& e) {
        return runtimeError(e, program.m_sources, *m_state->machine);
    } catch (const vm::VirtualMachineCorruptedBinaryException& e) {
        return corruptedError(e);
    }
}

namespace {

std::optional<Error> checkProgram(bool hasProgram, bool ran, bool collecting)
{
    if (collecting) {
        return usage(FROM_A_FINALIZER);
    }

    if (!hasProgram) {
        return usage("no program ran in this VM");
    }

    if (!ran) {
        return usage("the program of this VM stopped with an error: it cannot be used");
    }

    return std::nullopt;
}

// The export of a name that the host can use: T61, a static member of a class only when it is public.
const Export* findPublicExport(const Function& script, std::string_view name)
{
    const auto* exported = script.findExport(RawString(name));
    return exported && exported->staticVisibility && *exported->staticVisibility != Function::Visibility::Public
               ? nullptr
               : exported;
}

} // namespace

NativeContext& Vm::context()
{
    return *m_state->machine;
}

Result<Value> Vm::get(std::string_view name)
{
    if (auto error = checkProgram(
            m_state->program.has_value(), m_state->ran || m_state->running, m_state->machine->collecting())) {
        return *error;
    }

    const auto* exported = findPublicExport(*m_state->program->m_script, name);

    if (!exported) {
        return usage("the program does not export `" + std::string(name) + "`");
    }

    try {
        return Value::fromConstant(*this, m_state->machine->global(exported->slot), exported->type);
    } catch (const std::out_of_range& e) {
        return usage(e.what());
    }
}

std::optional<Error> Vm::set(std::string_view name, const Value& value)
{
    if (auto error = checkProgram(
            m_state->program.has_value(), m_state->ran || m_state->running, m_state->machine->collecting())) {
        return error;
    }

    const auto* exported = findPublicExport(*m_state->program->m_script, name);

    if (!exported) {
        return usage("the program does not export `" + std::string(name) + "`");
    }

    if (exported->kind != Export::Kind::Variable) {
        return usage("`" + std::string(name) + "` is not a variable");
    }

    if (auto error = checkArguments(Type::function({exported->type}, Type()), {value})) {
        return error;
    }

    try {
        NativeContext& context = *m_state->machine;
        m_state->machine->setGlobal(exported->slot,
                                    m_state->machine->fromHost(value.toConstant(context), exported->type));
    } catch (const std::out_of_range& e) {
        return usage(e.what());
    }

    return std::nullopt;
}

Result<Value> Vm::call(std::string_view name, std::vector<Value> arguments)
{
    if (auto error = checkProgram(
            m_state->program.has_value(), m_state->ran || m_state->running, m_state->machine->collecting())) {
        return *error;
    }

    const auto* exported = findPublicExport(*m_state->program->m_script, name);

    if (!exported || !exported->type.isFunction()) {
        return usage("the program does not export a function `" + std::string(name) + "`");
    }

    if (exported->type.isGeneric()) {
        // T33: the types of its values are known only to the compiler.
        return usage("`" + std::string(name) + "` is a generic function: the host cannot call it");
    }

    try {
        return callConstant(m_state->machine->global(exported->slot), exported->type, arguments);
    } catch (const std::out_of_range& e) {
        return usage(e.what());
    }
}

Result<Value> Vm::invoke(const Value& function, std::vector<Value> arguments)
{
    if (auto error = checkProgram(
            m_state->program.has_value(), m_state->ran || m_state->running, m_state->machine->collecting())) {
        return *error;
    }

    if (function.kind() != Value::Kind::Function || !function.type() || !function.type()->isFunction()) {
        return usage("the value is not a function");
    }

    if (function.type()->isGeneric()) {
        return usage("the function is generic: the host cannot call it");
    }

    if (!function.m_pin || function.m_pin->state.lock() != m_state) {
        return usage("the function belongs to another VM");
    }

    return callConstant(function.m_object, *function.type(), arguments);
}

Result<Constant> Vm::invokeConstant(const Constant& function, std::span<const Constant> arguments)
{
    if (auto error = checkProgram(
            m_state->program.has_value(), m_state->ran || m_state->running, m_state->machine->collecting())) {
        return *error;
    }

    if (function.p.data.type != ConstantType::IkiObject || function.p.data.as.ikiObject == nullptr) {
        return usage("the value is not a function");
    }

    try {
        return m_state->machine->call(function, arguments);
    } catch (const vm::VirtualMachineException& e) {
        return runtimeError(e, m_state->program->m_sources, *m_state->machine);
    } catch (const vm::VirtualMachineCorruptedBinaryException& e) {
        return corruptedError(e);
    }
}

Result<Value> Vm::callMethod(const Value& instance, std::string_view method, std::vector<Value> arguments)
{
    if (auto error = checkProgram(
            m_state->program.has_value(), m_state->ran || m_state->running, m_state->machine->collecting())) {
        return *error;
    }

    if (instance.kind() != Value::Kind::Object || !instance.type() || !instance.type()->isClass()) {
        return usage("the value is not an instance");
    }

    if (!instance.m_pin || instance.m_pin->state.lock() != m_state) {
        return usage("the instance belongs to another VM");
    }

    // The class of the host: of the instance, or the one that its class of the program extends.
    const auto& data = instance.m_object.p.data;
    const auto* part = ::ikizama::core::common::hostInstanceOf(instance.m_object);
    const NativeClass* klass = part ? part->klass() : nullptr;

    if (!klass && data.type == ConstantType::IkiObject && data.as.ikiObject &&
        data.as.ikiObject->type() == IkiObjectType::Instance) {
        klass = static_cast<const Instance*>(data.as.ikiObject)->klass()->hostClass();
    }

    if (!klass) {
        return usage("the value is not an instance of a class of the host, or of a class that extends one");
    }

    const auto* native = klass->findMethod(RawString(method));

    if (!native) {
        return usage("the class `" + klass->qualifiedName() + "` has no method `" + std::string(method) + "`");
    }

    // Its type without the instance, with the type arguments of the instance (`ui::Model<int>`).
    const auto& parameters = native->type.parameters();
    auto type = Type::genericFunction(native->type.typeParameters(),
                                      std::vector<Type>(parameters.begin() + 1, parameters.end()),
                                      native->type.returnType());
    if (const auto view = instance.type()->asClass(native->ofClass->qualifiedName())) {
        type = type.substituted(view->typeBindings());
    }

    if (type.isGeneric() || type.containsTypeParameter()) {
        return usage("the method is generic: the host cannot call it");
    }

    if (auto error = checkArguments(type, arguments)) {
        return *error;
    }

    auto& machine = *m_state->machine;
    std::vector<Constant> values;
    NativeContext& context = machine;

    for (std::size_t i = 0; i < arguments.size(); ++i) {
        values.push_back(machine.fromHost(arguments[i].toConstant(context), type.parameters()[i]));
    }

    try {
        const auto result = context.callMethod(instance.m_object, RawString(method), values);
        return Value::fromConstant(*this, result, type.returnType());
    } catch (const vm::VirtualMachineException& e) {
        return runtimeError(e, m_state->program->m_sources, *m_state->machine);
    } catch (const vm::VirtualMachineCorruptedBinaryException& e) {
        return corruptedError(e);
    }
}

std::optional<Error> Vm::checkArguments(const Type& type, const std::vector<Value>& arguments) const
{
    const auto& parameters = type.parameters();

    if (parameters.size() != arguments.size()) {
        return usage("the function takes " + std::to_string(parameters.size()) + " argument(s), " +
                     std::to_string(arguments.size()) + " given");
    }

    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const auto& argument = arguments[i];
        const auto& parameter = parameters[i];
        // T32: a value of one of the members of a union.
        bool matches = false;

        for (const auto& member : parameter.members()) {
            const bool object = argument.kind() == Value::Kind::Function || argument.kind() == Value::Kind::Object;

            if (member.isTypeParameter()) {
                // T78b: erased (a handler `('T) -> none` kept by a generic class of the host, whose type arguments
                // the compiler checked): any value of this VM.
                matches = matches || !object || (argument.m_pin && argument.m_pin->state.lock() == m_state);
                continue;
            }

            bool memberMatches = argument.kind() == kindOf(member);

            if (memberMatches && object) {
                memberMatches = argument.type() && *argument.type() == member && argument.m_pin &&
                                argument.m_pin->state.lock() == m_state;
            }

            matches = matches || memberMatches;
        }

        if (!matches) {
            return usage("argument " + std::to_string(i + 1) + ": expected `" + parameter.toString() + "`, found " +
                         describe(argument) +
                         (argument.m_pin && argument.m_pin->state.lock() != m_state ? " of another VM" : ""));
        }
    }

    return std::nullopt;
}

Result<Value> Vm::callConstant(const Constant& callee, const Type& type, const std::vector<Value>& arguments)
{
    if (auto error = checkArguments(type, arguments)) {
        return *error;
    }

    auto& machine = *m_state->machine;
    std::vector<Constant> values;
    NativeContext& context = machine;

    for (std::size_t i = 0; i < arguments.size(); ++i) {
        // T32b: the value of an enum carries its enum.
        values.push_back(machine.fromHost(arguments[i].toConstant(context), type.parameters()[i]));
    }

    try {
        const auto result = machine.call(callee, values);
        return Value::fromConstant(*this, result, type.returnType());
    } catch (const vm::VirtualMachineException& e) {
        return runtimeError(e, m_state->program->m_sources, *m_state->machine);
    } catch (const vm::VirtualMachineCorruptedBinaryException& e) {
        return corruptedError(e);
    }
}

Value Vm::newInstance(const NativeClass& klass, std::shared_ptr<void> data)
{
    if (m_state->machine->collecting()) {
        // T79: from a finalizer (a none value: nothing throws through the API).
        return Value();
    }

    // No collection can run before the value pins the instance (collections run only in the instructions).
    NativeContext& context = *m_state->machine;
    return Value::fromConstant(*this, context.makeInstance(klass, std::move(data)), klass.type());
}

void Vm::setArguments(std::vector<std::string> arguments)
{
    m_state->machine->setArguments(std::move(arguments));
}

const ::ikizama::core::compiler::CompilerOptions& Vm::compilerOptions() const
{
    return m_state->options.compilerOptions;
}

void Vm::setCompilerOptions(::ikizama::core::compiler::CompilerOptions options)
{
    m_state->options.compilerOptions = std::move(options);
}

void Vm::setPermissions(Permissions permissions)
{
    m_state->machine->setPermissions(std::move(permissions));
}

const Permissions& Vm::permissions() const
{
    return m_state->machine->permissions();
}

void Vm::startProfile(const ProfileOptions& options)
{
    m_state->machine->startProfile(options);
}

Profile Vm::stopProfile()
{
    return m_state->machine->stopProfile();
}

const Profile* Vm::profile() const
{
    return m_state->machine->profile();
}

std::chrono::microseconds Vm::profileTime() const
{
    return m_state->machine->profileTime();
}

void Vm::profileProgress()
{
    m_state->machine->profileProgress();
}

void Vm::profileApplication(bool waited)
{
    m_state->machine->profileApplication(waited);
}

std::optional<FunctionPlace> Vm::placeOf(const Constant& function) const
{
    return m_state->machine->placeOf(function);
}

std::vector<TypeMemory> Vm::memoryByType()
{
    if (m_state->machine->collecting()) {
        return {};
    }

    return m_state->machine->memoryByType();
}

void Vm::interrupt() noexcept
{
    m_state->machine->interrupt();
}

void Vm::interrupt(std::chrono::milliseconds timeLimit) noexcept
{
    m_state->machine->interrupt(timeLimit);
}

void Vm::cancelInterrupt() noexcept
{
    m_state->machine->cancelInterrupt();
}

std::size_t Vm::collectGarbage()
{
    if (m_state->machine->collecting()) {
        return 0;
    }

    return m_state->machine->collectGarbage();
}

std::size_t Vm::memoryInUse() const
{
    return m_state->machine->memoryInUse();
}

vm::VirtualMachine& Vm::machine()
{
    return *m_state->machine;
}
