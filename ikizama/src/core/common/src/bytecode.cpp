#include <ikizama/core/common/bytecode.h>
#include "bytecodelayout.h"
#include <ikizama/core/common/bytecodeverifier.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/version.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <fstream>
#include <set>
#include <stdexcept>
#include <unordered_map>

using namespace ikizama::core::common;

namespace {

// Reads little-endian values from a byte range, with bounds checks; offsets are reported relative to the start
// of the file.
class Source
{
public:
    Source(std::span<const std::byte> bytes, std::size_t base) : m_bytes(bytes), m_base(base)
    {
    }

    [[nodiscard]] std::size_t offset() const
    {
        return m_base + m_position;
    }

    [[nodiscard]] std::size_t remaining() const
    {
        return m_bytes.size() - m_position;
    }

    [[noreturn]] void fail(const std::string& message) const
    {
        throw BytecodeFormatException(message, offset());
    }

    std::span<const std::byte> take(std::size_t size, const char* what)
    {
        if (size > remaining()) {
            fail(std::string("unexpected end of file reading ") + what);
        }

        const auto result = m_bytes.subspan(m_position, size);
        m_position += size;
        return result;
    }

    template <typename T>
    T value(const char* what)
    {
        T v;
        std::memcpy(&v, take(sizeof(T), what).data(), sizeof(T));
        return v;
    }

    std::uint8_t u8(const char* what)
    {
        return value<std::uint8_t>(what);
    }

    std::uint32_t u32(const char* what)
    {
        return value<std::uint32_t>(what);
    }

    std::int32_t i32(const char* what)
    {
        return value<std::int32_t>(what);
    }

    // A count of elements of at least minimumSize bytes each: larger counts cannot fit in the rest of the file
    // (protects from huge allocations with corrupted files).
    std::uint32_t count(const char* what, std::size_t minimumSize)
    {
        const auto start = offset();
        const auto n = u32(what);

        if (minimumSize > 0 && n > remaining() / minimumSize) {
            throw BytecodeFormatException(std::string("invalid ") + what + ": " + std::to_string(n), start);
        }

        return n;
    }

    std::int32_t nonNegative(const char* what)
    {
        const auto start = offset();
        const auto v = i32(what);

        if (v < 0) {
            throw BytecodeFormatException(std::string("negative ") + what + ": " + std::to_string(v), start);
        }

        return v;
    }

    std::string string(const char* what)
    {
        const auto size = count(what, 1);
        const auto data = take(size, what);
        return std::string(reinterpret_cast<const char*>(data.data()), data.size());
    }

private:
    std::span<const std::byte> m_bytes;
    std::size_t m_base;
    std::size_t m_position = 0;
};

} // namespace

namespace ikizama {
namespace core {
namespace common {

// Reads the parts of a Function; a friend of Chunk to restore its content.
class BytecodeReaderImpl
{
public:
    // Where the code of each function starts in the file, to report the errors of the verifier.
    using CodeOffsets = std::unordered_map<const Function*, std::size_t>;

    // What every function of a file shares.
    struct Context
    {
        bool debugInfo;
        const NativeRegistry* natives;
        CodeOffsets& offsets;
        // The minor version of the file.
        std::uint16_t minor;
    };

    static std::shared_ptr<Function> readFunction(Source& in, Context& context, int depth);

private:
    static Constant readConstant(Source& in, Chunk& chunk, Context& context, int depth);
    // T53: Function::DebugInfo (4.17), after the span table.
    static void readDebugInfo(Source& in, Function& function);
};

void BytecodeReaderImpl::readDebugInfo(Source& in, Function& function)
{
    auto& debug = function.debugInfo();
    const auto codeSize = static_cast<ikisize_t>(function.chunk().codeSize());
    debug.id = in.string("function id");

    const auto names = in.count("upvalue name count", 4);

    if (names != 0 && names != static_cast<std::uint32_t>(function.upvalueCount())) {
        in.fail("the upvalue names are not one per upvalue");
    }

    for (std::uint32_t i = 0; i < names; ++i) {
        debug.upvalueNames.push_back(in.string("upvalue name"));
    }

    const auto locals = in.count("local count", 20);

    for (std::uint32_t i = 0; i < locals; ++i) {
        Function::DebugInfo::Local local;
        local.name = in.string("local name");
        local.slot = in.nonNegative("local slot");
        local.start = in.nonNegative("local start");
        local.end = in.nonNegative("local end");
        const auto typeOffset = in.offset();
        const auto signature = in.string("local type");
        const auto type = Type::parse(signature);

        if (!type) {
            throw BytecodeFormatException("invalid local type '" + signature + "'", typeOffset);
        }

        local.type = *type;

        if (local.end < local.start || local.end > codeSize ||
            (!debug.locals.empty() && debug.locals.back().start > local.start)) {
            in.fail("invalid local table");
        }

        debug.locals.push_back(std::move(local));
    }

    const auto statements = in.count("statement count", 20);

    for (std::uint32_t i = 0; i < statements; ++i) {
        Function::DebugInfo::Statement statement;
        statement.offset = in.nonNegative("statement offset");
        statement.line = in.nonNegative("statement line");
        statement.span.start = in.nonNegative("statement start");
        statement.span.end = in.nonNegative("statement end");
        statement.span.fileId = in.i32("statement file");

        if (statement.span.end < statement.span.start || statement.offset >= codeSize ||
            (!debug.statements.empty() && debug.statements.back().offset >= statement.offset)) {
            in.fail("invalid statement table");
        }

        debug.statements.push_back(statement);
    }
}

} // namespace common
} // namespace core
} // namespace ikizama

Constant BytecodeReaderImpl::readConstant(Source& in, Chunk& chunk, Context& context, int depth)
{
    const auto start = in.offset();

    switch (static_cast<ConstantTag>(in.u8("constant tag"))) {
        case ConstantTag::None:
            return createConstant();
        case ConstantTag::Bool: {
            const auto v = in.u8("bool constant");

            if (v > 1) {
                in.fail("invalid bool constant " + std::to_string(v));
            }

            return createConstant(static_cast<ikibool_t>(v == 1), chunk.constantObjects());
        }
        case ConstantTag::Int:
            return createConstant(in.value<std::int64_t>("int constant"), chunk.constantObjects());
        case ConstantTag::Real:
            return createConstant(std::bit_cast<ikireal64_t>(in.value<std::uint64_t>("real constant")),
                                  chunk.constantObjects());
        case ConstantTag::String:
            return createConstant(in.string("string constant"), chunk.constantObjects(), IkiObjectType::RawString);
        case ConstantTag::Bytes:
            if (context.minor < 22) {
                in.fail("a bytes constant in a file of format 4." + std::to_string(context.minor));
            }

            return createConstant(in.string("bytes constant"), chunk.constantObjects(), IkiObjectType::Bytes);
        case ConstantTag::Function:
            return createConstant(
                readFunction(in, context, depth + 1), chunk.constantObjects(), IkiObjectType::Function);
        case ConstantTag::Class: {
            auto id = in.string("class name");
            auto name = in.string("class name");
            const auto names = [&in](const char* count, const char* what) {
                const auto size = in.count(count, 4);
                std::vector<RawString> list;

                for (std::uint32_t i = 0; i < size; ++i) {
                    list.push_back(in.string(what));
                }

                return list;
            };
            auto fields = names("field count", "field name");
            auto ancestors = names("base class count", "base class name");
            auto methods = names("method count", "method name");
            // T34c (4.9): the methods of its contracts, -1 or an index in the table.
            ClassContracts contracts;

            if (context.minor >= 9) {
                for (auto* index : {&contracts.equals, &contracts.compare, &contracts.hash, &contracts.toString}) {
                    const auto offset = in.offset();
                    *index = in.value<std::int32_t>("contract method");

                    if (*index < -1 || (*index >= 0 && static_cast<std::size_t>(*index) >= methods.size())) {
                        throw BytecodeFormatException("invalid contract method " + std::to_string(*index), offset);
                    }
                }

                contracts.equalsOther = in.string("class name");
                contracts.compareOther = in.string("class name");
            }

            // T34d (4.10).
            if (context.minor >= 10) {
                for (std::size_t i = 0; i < contracts.operators.size(); ++i) {
                    const auto offset = in.offset();
                    auto& index = contracts.operators[i];
                    index = in.value<std::int32_t>("operator method");

                    if (index < -1 || (index >= 0 && static_cast<std::size_t>(index) >= methods.size())) {
                        throw BytecodeFormatException("invalid operator method " + std::to_string(index), offset);
                    }

                    contracts.operatorOther[i] = in.string("class name");
                }
            }

            // T35b (4.12): its type parameters (`'T`) and its base classes with their type arguments (none, or one per
            // base class).
            std::vector<RawString> typeParameters;
            std::vector<RawString> ancestorTypes;

            if (context.minor >= 12) {
                const auto parsed = [&in](const char* what, bool parameter) {
                    const auto offset = in.offset();
                    auto signature = in.string(what);
                    const auto type = Type::parse(signature);

                    if (!type || (parameter ? !type->isTypeParameter() : !type->isClass())) {
                        throw BytecodeFormatException(std::string("invalid ") + what + " '" + signature + "'", offset);
                    }

                    return signature;
                };
                const auto parameterCount = in.count("type parameter count", 4);

                for (std::uint32_t i = 0; i < parameterCount; ++i) {
                    typeParameters.push_back(parsed("type parameter", true));
                }

                const auto offset = in.offset();
                const auto baseCount = in.count("base class type count", 4);

                if (baseCount != 0 && baseCount != ancestors.size()) {
                    throw BytecodeFormatException("the base class types do not match the base classes", offset);
                }

                for (std::uint32_t i = 0; i < baseCount; ++i) {
                    ancestorTypes.push_back(parsed("base class type", false));
                }
            }

            // T78c (4.21): a class that extends a class of the host: the nearest of its ancestors that the registry has
            // (the unique names of the classes of the program are prefixed), with the same bases, and the field of its
            // data first.
            const NativeClass* hostClass = nullptr;

            for (std::size_t i = 0; context.natives && i < ancestors.size() && !hostClass; ++i) {
                hostClass = context.natives->findClass(ancestors[i]);

                if (hostClass && (!std::equal(ancestors.begin() + static_cast<std::ptrdiff_t>(i) + 1,
                                              ancestors.end(),
                                              hostClass->ancestors().begin(),
                                              hostClass->ancestors().end()) ||
                                  fields.empty() || fields.front() != "$host")) {
                    throw BytecodeFormatException("the class '" + id + "' does not extend the class of the host '" +
                                                      ancestors[i] + "' as declared",
                                                  start);
                }
            }

            Constant c = createConstant();
            auto* klass = new ClassDescriptor(std::move(id),
                                              std::move(name),
                                              std::move(fields),
                                              std::move(ancestors),
                                              std::move(methods),
                                              std::move(contracts));
            klass->setGenerics(std::move(typeParameters), std::move(ancestorTypes));
            klass->setHostClass(hostClass);
            chunk.constantObjects().push_back(klass);
            c.p.data.type = ConstantType::IkiObject;
            c.p.data.as.ikiObject = klass;
            return c;
        }
        case ConstantTag::Native: {
            const auto name = in.string("native function name");
            const auto signatureOffset = in.offset();
            const auto signature = in.string("native function type");
            const auto type = Type::parse(signature);

            if (!type || !type->isFunction()) {
                throw BytecodeFormatException("invalid native function type '" + signature + "'", signatureOffset);
            }

            const auto* native = context.natives ? context.natives->find(name, *type) : nullptr;

            if (!native) {
                throw BytecodeFormatException(
                    "unknown native function '" + name + "' of type '" + type->toString() + "'", start);
            }

            return createNativeFunctionConstant(native, chunk.constantObjects());
        }
    }

    throw BytecodeFormatException("unknown constant tag", start);
}

std::shared_ptr<Function> BytecodeReaderImpl::readFunction(Source& in, Context& context, int depth)
{
    const auto debugInfo = context.debugInfo;
    auto& offsets = context.offsets;

    if (depth > MAX_FUNCTION_DEPTH) {
        in.fail("functions nested too deeply");
    }

    const auto typeOffset = in.offset();
    const auto type = in.u8("function type");

    if (type > 1) {
        throw BytecodeFormatException("invalid function type " + std::to_string(type), typeOffset);
    }

    if ((type == 1) != (depth == 0)) {
        throw BytecodeFormatException(
            depth == 0 ? "the program does not start with the script" : "a script nested in a function", typeOffset);
    }

    auto name = in.string("function name");
    const auto signatureOffset = in.offset();
    const auto signature = in.string("return type");
    const auto returnType = Type::parse(signature);

    if (!returnType) {
        throw BytecodeFormatException("invalid return type '" + signature + "'", signatureOffset);
    }

    const auto arity = in.nonNegative("arity");

    auto function = std::make_shared<Function>(
        type == 1 ? Function::Type::Script : Function::Type::Function, name, *returnType, arity);

    const auto upvalues = in.count("upvalue count", 5);

    for (std::uint32_t i = 0; i < upvalues; ++i) {
        const auto isLocal = in.u8("upvalue");

        if (isLocal > 1) {
            in.fail("invalid upvalue flag");
        }

        std::ignore = function->addUpvalue(isLocal == 1, in.nonNegative("upvalue index"));
    }

    auto& chunk = function->chunk();
    const auto codeSize = in.count("code size", 1);
    offsets[function.get()] = in.offset();
    const auto code = in.take(codeSize, "code");
    chunk.m_code.resize(code.size());
    std::memcpy(chunk.m_code.data(), code.data(), code.size());

    const auto constants = in.count("constant count", 1);
    chunk.m_constants.reserve(constants);

    for (std::uint32_t i = 0; i < constants; ++i) {
        chunk.m_constants.push_back(readConstant(in, chunk, context, depth));
    }

    if (debugInfo) {
        const auto pairs = in.count("line table size", 8);
        std::size_t covered = 0;

        for (std::uint32_t i = 0; i < pairs; ++i) {
            const auto bytes = in.nonNegative("line run");
            const auto line = in.nonNegative("line");
            covered += static_cast<std::size_t>(bytes);
            chunk.m_lines.push_back(bytes);
            chunk.m_lines.push_back(line);
        }

        if (covered != chunk.m_code.size()) {
            in.fail("the line table does not cover the code");
        }

        const auto spans = in.count("span count", 16);

        for (std::uint32_t i = 0; i < spans; ++i) {
            const auto offset = in.nonNegative("span offset");
            Span span;
            span.start = in.nonNegative("span start");
            span.end = in.nonNegative("span end");
            span.fileId = in.i32("span file");

            if (span.end < span.start || offset >= static_cast<std::int32_t>(chunk.m_code.size()) ||
                (!chunk.m_spans.empty() && chunk.m_spans.back().first >= offset)) {
                in.fail("invalid span table");
            }

            chunk.m_spans.emplace_back(offset, span);
        }

        if (context.minor >= 17) {
            readDebugInfo(in, *function);
        }
    }

    return function;
}

BytecodeReader::Program BytecodeReader::read(std::span<const std::byte> bytes) const
{
    Source header(bytes, 0);

    if (bytes.size() < HEADER_SIZE) {
        throw BytecodeFormatException("not a .ikb file: too short (" + std::to_string(bytes.size()) + " bytes)", 0);
    }

    const auto magic = header.take(MAGIC.size(), "magic");

    if (!std::equal(magic.begin(), magic.end(), MAGIC.begin())) {
        throw BytecodeFormatException("not a .ikb file: wrong magic number", 0);
    }

    const auto major = header.value<std::uint16_t>("version");
    const auto minor = header.value<std::uint16_t>("version");
    const auto version = std::to_string(major) + "." + std::to_string(minor);

    if (major != BYTECODE_FORMAT_MAJOR) {
        throw BytecodeFormatException("unsupported .ikb format version " + version +
                                          " (this version of Ikizama reads " + std::to_string(BYTECODE_FORMAT_MAJOR) +
                                          ".x)",
                                      4);
    }

    if (minor > BYTECODE_FORMAT_MINOR) {
        throw BytecodeFormatException(
            "the .ikb format version " + version + " is newer than the one of this version of Ikizama (" +
                std::to_string(BYTECODE_FORMAT_MAJOR) + "." + std::to_string(BYTECODE_FORMAT_MINOR) + ")",
            6);
    }

    const auto flags = header.u32("flags");

    if ((flags & ~KNOWN_FLAGS) != 0) {
        throw BytecodeFormatException("unknown flags " + std::to_string(flags), 8);
    }

    const auto payloadSize = header.u32("payload size");
    const auto checksum = header.u32("checksum");

    const auto payload = bytes.subspan(HEADER_SIZE);

    if (payload.size() != payloadSize) {
        throw BytecodeFormatException("the payload is " + std::to_string(payload.size()) + " bytes, the header says " +
                                          std::to_string(payloadSize) + " (truncated or corrupted file)",
                                      12);
    }

    if (crc32(payload) != checksum) {
        throw BytecodeFormatException("checksum mismatch (corrupted file)", 16);
    }

    Program program;
    program.hasDebugInfo = (flags & FLAG_DEBUG_INFO) != 0;

    Source in(payload, HEADER_SIZE);
    program.compilerVersion = in.string("compiler version");

    if ((flags & FLAG_LIBRARY) != 0) {
        const auto nameOffset = in.offset();
        LibraryInfo library{in.string("library name"), in.string("library version")};

        if (!isLibraryName(library.name)) {
            throw BytecodeFormatException("invalid library name '" + library.name + "'", nameOffset);
        }

        program.library = std::move(library);
    }

    if (program.hasDebugInfo) {
        const auto files = in.count("source file count", 4);

        if (files == 0) {
            in.fail("no source file");
        }

        for (std::uint32_t i = 0; i < files; ++i) {
            program.sourceNames.push_back(in.string("source name"));
        }

        program.sourceName = program.sourceNames.front();

        if (minor >= 18) {
            program.sourceRoot = in.string("source root");
        }
    }

    BytecodeReaderImpl::CodeOffsets codeOffsets;
    BytecodeReaderImpl::Context context{program.hasDebugInfo, m_natives, codeOffsets, minor};
    program.script = BytecodeReaderImpl::readFunction(in, context, 0);

    // T45: the exports (name, slot, kind, type); the slots are checked by the VM when they are read.
    const auto exports = in.count("export count", 10);
    const auto readType = [&](const char* what) {
        const auto offset = in.offset();
        const auto signature = in.string(what);
        const auto type = Type::parse(signature);

        if (!type) {
            throw BytecodeFormatException(std::string("invalid ") + what + " '" + signature + "'", offset);
        }

        return *type;
    };
    // T34b: since 4.3.
    const auto readDeprecation = [&]() -> std::optional<Function::Deprecation> {
        if (minor < 3) {
            return std::nullopt;
        }

        const auto offset = in.offset();
        const auto flag = in.u8("deprecation flag");

        if (flag > 1) {
            throw BytecodeFormatException("invalid deprecation flag " + std::to_string(flag), offset);
        }

        if (flag == 0) {
            return std::nullopt;
        }

        Function::Deprecation deprecation;
        deprecation.note = in.string("deprecation note");
        deprecation.since = in.string("deprecation version");
        return deprecation;
    };
    // T63: since 4.4; none, or one per parameter of the function (`expected`, without `this` for a method).
    const auto readParameters = [&](std::size_t expected) {
        std::vector<Function::Parameter> parameters;

        if (minor < 4) {
            return parameters;
        }

        const auto offset = in.offset();
        const auto count = in.count("parameter count", 5);

        if (count != 0 && count != expected) {
            throw BytecodeFormatException("invalid parameter count " + std::to_string(count), offset);
        }

        for (std::uint32_t i = 0; i < count; ++i) {
            Function::Parameter parameter;
            parameter.name = in.string("parameter name");
            const auto flagOffset = in.offset();
            const auto flag = in.u8("default value flag");

            if (flag > 1) {
                throw BytecodeFormatException("invalid default value flag " + std::to_string(flag), flagOffset);
            }

            parameter.hasDefault = flag == 1;
            parameters.push_back(std::move(parameter));
        }

        return parameters;
    };
    std::vector<Function::Export> exportList;

    for (std::uint32_t i = 0; i < exports; ++i) {
        Function::Export e;
        e.name = in.string("export name");
        e.slot = in.nonNegative("export slot");
        const auto kindOffset = in.offset();
        const auto kind = in.u8("export kind");

        if (kind > static_cast<std::uint8_t>(Function::Export::Kind::Function)) {
            throw BytecodeFormatException("invalid export kind " + std::to_string(kind), kindOffset);
        }

        e.kind = static_cast<Function::Export::Kind>(kind);
        const auto typeOffset = in.offset();
        const auto signature = in.string("export type");
        const auto type = Type::parse(signature);

        if (!type) {
            throw BytecodeFormatException("invalid export type '" + signature + "'", typeOffset);
        }

        e.type = *type;
        e.deprecation = readDeprecation();
        e.parameters = readParameters(
            e.kind == Function::Export::Kind::Function && e.type.isFunction() ? e.type.parameters().size() : 0);
        // T61 (4.8): 0, or 1 + the visibility of a static member of a class.
        if (minor >= 8) {
            const auto staticOffset = in.offset();
            const auto value = in.u8("static member flag");

            if (value > 1 + static_cast<std::uint8_t>(Function::Visibility::Private)) {
                throw BytecodeFormatException("invalid static member flag " + std::to_string(value), staticOffset);
            }

            if (value > 0) {
                e.staticVisibility = static_cast<Function::Visibility>(value - 1);
            }
        }

        exportList.push_back(std::move(e));
    }

    program.script->setExports(std::move(exportList));

    // T28: the classes of a library and the imports of compiled libraries.
    {
        const auto readVisibility = [&](const char* what) {
            const auto offset = in.offset();
            const auto value = in.u8(what);

            if (value > static_cast<std::uint8_t>(Function::Visibility::Private)) {
                throw BytecodeFormatException(std::string("invalid ") + what + " " + std::to_string(value), offset);
            }

            return static_cast<Function::Visibility>(value);
        };
        const auto readFlag = [&](const char* what) {
            const auto offset = in.offset();
            const auto value = in.u8(what);

            if (value > 1) {
                throw BytecodeFormatException(std::string("invalid ") + what + " " + std::to_string(value), offset);
            }

            return value == 1;
        };
        const auto readFields = [&](bool visibility) {
            std::vector<Function::ClassExport::Field> fields;
            const auto count = in.count("field count", 8);

            for (std::uint32_t i = 0; i < count; ++i) {
                auto name = in.string("field name");
                auto type = readType("field type");
                const auto fieldVisibility =
                    visibility ? readVisibility("field visibility") : Function::Visibility::Public;
                auto deprecation = visibility ? readDeprecation() : std::nullopt;
                // T61 (4.8).
                const bool isConst = visibility && minor >= 8 && readFlag("const flag");
                // U18 (4.25).
                auto component = Function::ComponentField::None;

                if (visibility && minor >= 25) {
                    const auto offset = in.offset();
                    const auto value = in.u8("component field");
                    // U21 (4.26): the container.
                    const auto last =
                        minor >= 26 ? Function::ComponentField::Container : Function::ComponentField::Object;
                    if (value > static_cast<std::uint8_t>(last)) {
                        throw BytecodeFormatException("invalid component field " + std::to_string(value), offset);
                    }

                    component = static_cast<Function::ComponentField>(value);

                    // The type of a property is the class of its object, with the type of the value.
                    if (component == Function::ComponentField::Property &&
                        (!type.isClass() || type.typeArguments().size() != 1)) {
                        throw BytecodeFormatException("invalid type of the property '" + name + "'", offset);
                    }
                }

                fields.push_back(Function::ClassExport::Field{std::move(name),
                                                              std::move(type),
                                                              fieldVisibility,
                                                              std::move(deprecation),
                                                              isConst,
                                                              {},
                                                              component,
                                                              {}});
            }

            return fields;
        };
        std::vector<Function::ClassExport> classes;
        const auto classCount = in.count("class count", 24);

        for (std::uint32_t i = 0; i < classCount; ++i) {
            Function::ClassExport c;
            c.name = in.string("class name");
            c.id = in.string("class id");
            c.shown = in.string("class name");
            c.base = in.string("base class");
            c.isAbstract = readFlag("abstract flag");
            c.classSlot = in.nonNegative("class slot");
            c.deprecation = readDeprecation();
            c.fields = readFields(true);
            const auto methods = in.count("method count", 14);

            for (std::uint32_t m = 0; m < methods; ++m) {
                Function::ClassExport::Method method;
                method.name = in.string("method name");
                method.slot = in.nonNegative("method slot");
                const auto typeOffset = in.offset();
                method.type = readType("method type");

                // T35: the instance of a generic class has its type parameters as arguments.
                if (!method.type.isFunction() || method.type.parameters().empty() ||
                    !method.type.parameters().front().isClass() || method.type.parameters().front().classId() != c.id) {
                    throw BytecodeFormatException("invalid type of the method '" + method.name + "'", typeOffset);
                }

                method.visibility = readVisibility("method visibility");
                method.isAbstract = readFlag("abstract flag");
                method.deprecation = readDeprecation();
                method.parameters = readParameters(method.type.parameters().size() - 1);
                c.methods.push_back(std::move(method));
            }

            // T34c (4.9).
            if (minor >= 9) {
                for (auto* constraints : {&c.derives, &c.implements}) {
                    const auto offset = in.offset();
                    *constraints = in.u8("class constraints");

                    if (*constraints > 0xF) {
                        throw BytecodeFormatException("invalid class constraints " + std::to_string(*constraints),
                                                      offset);
                    }
                }
            }

            // T34d (4.10).
            if (minor >= 10) {
                const auto offset = in.offset();
                c.operators = in.u8("class operators");

                if (c.operators > 0x3F) {
                    throw BytecodeFormatException("invalid class operators " + std::to_string(c.operators), offset);
                }
            }

            // T35 (4.11).
            if (minor >= 11) {
                const auto parameters = in.count("type parameter count", 8);

                for (std::uint32_t p = 0; p < parameters; ++p) {
                    const auto offset = in.offset();
                    const auto name = in.string("type parameter name");
                    const auto written = in.string("type parameter constraints");
                    // A type parameter alone is `'T`, its constraints after `:` (as in a generic function type).
                    const auto parsed = Type::parse("<'" + name + (written.empty() ? "" : ":" + written) + ">()->none");

                    if (!parsed || parsed->typeParameters().size() != 1 ||
                        parsed->typeParameters().front().className() != name) {
                        throw BytecodeFormatException("invalid type parameter '" + name + "'", offset);
                    }

                    c.typeParameters.push_back(parsed->typeParameters().front());
                }

                const auto offset = in.offset();
                const auto base = in.string("base class type");

                if (!base.empty()) {
                    auto type = Type::parse(base);

                    if (!type || !type->isClass() || type->classId() != c.base) {
                        throw BytecodeFormatException("invalid base class type '" + base + "'", offset);
                    }

                    c.baseType = std::move(*type);
                }
            }

            // U18 (4.25).
            c.isComponent = minor >= 25 && readFlag("component flag");

            if (!program.library) {
                in.fail("classes in a program");
            }

            classes.push_back(std::move(c));
        }

        program.script->setClasses(std::move(classes));

        auto& imports = program.script->imports();
        const auto libraries = in.count("library count", 8);

        for (std::uint32_t i = 0; i < libraries; ++i) {
            const auto offset = in.offset();
            Function::Imports::Library library{in.string("library name"), in.string("library version")};

            if (!isLibraryName(library.name)) {
                throw BytecodeFormatException("invalid library name '" + library.name + "'", offset);
            }

            imports.libraries.push_back(std::move(library));
        }

        const auto readLibrary = [&] {
            const auto offset = in.offset();
            const auto index = in.u32("library index");

            if (index >= imports.libraries.size()) {
                throw BytecodeFormatException("invalid library index " + std::to_string(index), offset);
            }

            return index;
        };
        const auto symbols = in.count("imported name count", 13);

        for (std::uint32_t i = 0; i < symbols; ++i) {
            Function::Imports::Symbol symbol;
            symbol.library = readLibrary();
            symbol.name = in.string("imported name");
            const auto kindOffset = in.offset();
            const auto kind = in.u8("imported kind");

            if (kind > static_cast<std::uint8_t>(Function::Export::Kind::Class)) {
                throw BytecodeFormatException("invalid import kind " + std::to_string(kind), kindOffset);
            }

            symbol.kind = static_cast<Function::Export::Kind>(kind);
            symbol.type = readType("imported type");
            imports.symbols.push_back(std::move(symbol));
        }

        const auto importedClasses = in.count("imported class count", 20);

        for (std::uint32_t i = 0; i < importedClasses; ++i) {
            Function::Imports::Class c;
            c.library = readLibrary();
            c.id = in.string("imported class");
            c.fields = readFields(false);
            c.methods = readFields(false);
            imports.classes.push_back(std::move(c));
        }
    }

    if (minor >= 19) {
        // T78a: what the program assumes of the native modules, checked against the registry.
        auto& host = program.script->hostTypes();
        const auto hostClasses = in.count("host class count", 8);

        for (std::uint32_t i = 0; i < hostClasses; ++i) {
            const auto offset = in.offset();
            Function::HostTypes::Class c;
            c.id = in.string("host class");
            const auto ancestors = in.count("host base class count", 4);

            for (std::uint32_t j = 0; j < ancestors; ++j) {
                c.ancestors.push_back(in.string("host base class"));
            }

            // T78b (4.20): the type parameters, and the bases as types (in 4.19 their ids, the signatures of the
            // classes without type arguments).
            if (minor >= 20) {
                const auto parameters = in.count("host type parameter count", 4);

                for (std::uint32_t j = 0; j < parameters; ++j) {
                    c.typeParameters.push_back(in.string("host type parameter"));
                }
            }

            const auto* klass = m_natives ? m_natives->findClass(c.id) : nullptr;

            if (!klass || klass->ancestorSignatures() != c.ancestors) {
                std::string bases;

                for (const auto& ancestor : c.ancestors) {
                    bases += (bases.empty() ? "" : ", ") + ancestor;
                }

                throw BytecodeFormatException(
                    klass ? "the class of the host '" + c.id + "' does not have the base classes " + bases
                          : "unknown class of the host '" + c.id + "'",
                    offset);
            }

            if (klass->typeParameterSignatures() != c.typeParameters) {
                std::string parameters;

                for (const auto& parameter : c.typeParameters) {
                    parameters += (parameters.empty() ? "" : ", ") + parameter;
                }

                throw BytecodeFormatException(
                    "the class of the host '" + c.id + "' does not have the type parameters <" + parameters + ">",
                    offset);
            }

            host.classes.push_back(std::move(c));
        }

        const auto hostEnums = in.count("native enum count", 8);

        for (std::uint32_t i = 0; i < hostEnums; ++i) {
            const auto offset = in.offset();
            Function::HostTypes::Enum e;
            e.id = in.string("native enum");
            const auto members = in.count("native enum value count", 12);

            for (std::uint32_t j = 0; j < members; ++j) {
                auto name = in.string("native enum value");
                e.members.emplace_back(std::move(name), in.value<std::int64_t>("native enum value"));
            }

            const auto* enumeration = m_natives ? m_natives->findEnum(e.id) : nullptr;

            if (!enumeration || enumeration->members != e.members) {
                throw BytecodeFormatException(enumeration ? "the enum '" + e.id + "' of the host has other values"
                                                          : "unknown enum '" + e.id + "' of the host",
                                              offset);
            }

            host.enums.push_back(std::move(e));
        }

        const auto readAttributes = [&] {
            std::vector<Function::Attribute> attributes;
            const auto count = in.count("attribute count", 8);

            for (std::uint32_t i = 0; i < count; ++i) {
                Function::Attribute attribute;
                attribute.name = in.string("attribute name");
                const auto arguments = in.count("attribute argument count", 8);

                for (std::uint32_t j = 0; j < arguments; ++j) {
                    auto name = in.string("attribute argument");
                    attribute.arguments.emplace_back(std::move(name), in.string("attribute argument value"));
                }

                attributes.push_back(std::move(attribute));
            }

            return attributes;
        };
        auto exportsWithAttributes = program.script->exports();

        for (auto& e : exportsWithAttributes) {
            e.attributes = readAttributes();
        }

        program.script->setExports(std::move(exportsWithAttributes));
        auto classesWithAttributes = program.script->classes();

        for (auto& c : classesWithAttributes) {
            c.attributes = readAttributes();

            for (auto& field : c.fields) {
                field.attributes = readAttributes();
            }

            for (auto& method : c.methods) {
                method.attributes = readAttributes();
            }
        }

        program.script->setClasses(std::move(classesWithAttributes));
    }

    // T28b (4.24): the enums of a library and the ones that the script uses of the libraries it imports.
    if (minor >= 24) {
        std::vector<Function::EnumExport> enums;
        const auto enumCount = in.count("enum count", 18);

        for (std::uint32_t i = 0; i < enumCount; ++i) {
            const auto offset = in.offset();
            Function::EnumExport e;
            e.name = in.string("enum name");
            e.id = in.string("enum id");
            const auto flagOffset = in.offset();
            const auto flag = in.u8("enum data flag");

            if (flag > 1) {
                throw BytecodeFormatException("invalid enum data flag " + std::to_string(flag), flagOffset);
            }

            e.hasData = flag == 1;
            const auto parameters = in.count("type parameter count", 8);

            for (std::uint32_t p = 0; p < parameters; ++p) {
                const auto parameterOffset = in.offset();
                const auto name = in.string("type parameter name");
                const auto written = in.string("type parameter constraints");
                const auto parsed = Type::parse("<'" + name + (written.empty() ? "" : ":" + written) + ">()->none");

                if (!parsed || parsed->typeParameters().size() != 1 ||
                    parsed->typeParameters().front().className() != name) {
                    throw BytecodeFormatException("invalid type parameter '" + name + "'", parameterOffset);
                }

                e.typeParameters.push_back(parsed->typeParameters().front());
            }

            e.deprecation = readDeprecation();
            const auto members = in.count("enum value count", 6);
            std::set<RawString> names;

            for (std::uint32_t m = 0; m < members; ++m) {
                Function::EnumExport::Member member;
                const auto memberOffset = in.offset();
                member.name = in.string("enum value name");

                if (member.name.empty() || !names.insert(member.name).second) {
                    throw BytecodeFormatException("invalid enum value name '" + member.name + "'", memberOffset);
                }

                if (e.hasData) {
                    const auto namedOffset = in.offset();
                    const auto named = in.u8("variant field flag");

                    if (named > 1) {
                        throw BytecodeFormatException("invalid variant field flag " + std::to_string(named),
                                                      namedOffset);
                    }

                    member.named = named == 1;
                    const auto fields = in.count("variant field count", 5);
                    std::set<RawString> fieldNames;

                    for (std::uint32_t f = 0; f < fields; ++f) {
                        const auto fieldOffset = in.offset();
                        auto fieldName = in.string("variant field name");

                        if (member.named ? fieldName.empty() || !fieldNames.insert(fieldName).second
                                         : !fieldName.empty()) {
                            throw BytecodeFormatException("invalid variant field name '" + fieldName + "'",
                                                          fieldOffset);
                        }

                        member.fieldNames.push_back(std::move(fieldName));
                        member.fieldTypes.push_back(readType("variant field type"));
                    }

                    if (!member.named) {
                        member.fieldNames.assign(member.fieldTypes.size(), RawString());
                    }
                }
                else {
                    member.value = in.value<std::int64_t>("enum value");
                }

                member.deprecation = readDeprecation();
                e.members.push_back(std::move(member));
            }

            if (e.id.empty() || e.members.empty() || (!e.hasData && !e.typeParameters.empty())) {
                throw BytecodeFormatException("invalid enum '" + e.id + "'", offset);
            }

            if (!program.library) {
                throw BytecodeFormatException("enums in a program", offset);
            }

            enums.push_back(std::move(e));
        }

        program.script->setEnums(std::move(enums));
        auto& imports = program.script->imports();
        const auto importedEnums = in.count("imported enum count", 12);

        for (std::uint32_t i = 0; i < importedEnums; ++i) {
            Function::Imports::Enum e;
            const auto offset = in.offset();
            e.library = in.u32("library index");

            if (e.library >= imports.libraries.size()) {
                throw BytecodeFormatException("invalid library index " + std::to_string(e.library), offset);
            }

            e.id = in.string("imported enum");
            e.shape = in.string("imported enum shape");
            imports.enums.push_back(std::move(e));
        }
    }

    // U19 (4.27).
    if (minor >= 27) {
        auto classes = program.script->classes();

        for (auto& c : classes) {
            for (auto& field : c.fields) {
                if (field.component == Function::ComponentField::Signal) {
                    const auto names = in.count("signal value count", 4);

                    for (std::uint32_t i = 0; i < names; ++i) {
                        field.signalParameters.push_back(in.string("signal value name"));
                    }
                }
            }
        }

        program.script->setClasses(std::move(classes));
        Function::Documentation documentation;
        const auto count = in.count("documentation count", 8);

        for (std::uint32_t i = 0; i < count; ++i) {
            const auto offset = in.offset();
            auto name = in.string("documented name");
            auto text = in.string("documentation");

            if (!program.library) {
                throw BytecodeFormatException("documentation in a program", offset);
            }

            documentation.insert_or_assign(std::move(name), std::move(text));
        }

        program.script->setDocumentation(std::move(documentation));
    }

    // The upvalues of a script are its imported names (T28).
    const auto& upvalues = program.script->upvalues();

    if (upvalues.size() != program.script->imports().symbols.size()) {
        in.fail("the upvalues of the script are not its imported names");
    }

    for (std::size_t i = 0; i < upvalues.size(); ++i) {
        if (upvalues[i].isLocal || upvalues[i].index != static_cast<ikisize_t>(i)) {
            in.fail("the upvalues of the script are not its imported names");
        }
    }

    if (in.remaining() != 0) {
        in.fail("unexpected data after the program");
    }

    // Every span refers to one of the source files.
    if (program.hasDebugInfo) {
        const auto checkSpans = [&](const auto& self, const Function& function) -> void {
            const auto check = [&](const Span& span, const char* table) {
                if (span.fileId < 0 || static_cast<std::size_t>(span.fileId) >= program.sourceNames.size()) {
                    throw BytecodeFormatException("invalid source file " + std::to_string(span.fileId) + " in the " +
                                                      table + " table of function '" + function.name() + "'",
                                                  codeOffsets[&function]);
                }
            };

            for (const auto& [offset, span] : function.chunk().spansAsStdVector()) {
                check(span, "span");
            }

            // T53.
            for (const auto& statement : function.debugInfo().statements) {
                check(statement.span, "statement");
            }

            for (const auto& nested : function.chunk().functions()) {
                self(self, *nested);
            }
        };
        checkSpans(checkSpans, *program.script);
    }

    // The structure is valid: now the code (T19).
    try {
        BytecodeVerifier().verify(*program.script);
    } catch (const BytecodeVerificationException& e) {
        const auto it = codeOffsets.find(e.function());
        throw BytecodeFormatException("invalid code in function '" + e.function()->name() + "': " + e.message(),
                                      (it == codeOffsets.end() ? 0 : it->second) + e.codeOffset());
    }

    return program;
}

std::uint32_t ikizama::core::common::crc32(std::span<const std::byte> bytes)
{
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};

        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;

            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }

            t[i] = c;
        }

        return t;
    }();

    std::uint32_t crc = 0xFFFFFFFFu;

    for (const auto b : bytes) {
        crc = table[(crc ^ static_cast<std::uint8_t>(b)) & 0xFFu] ^ (crc >> 8);
    }

    return crc ^ 0xFFFFFFFFu;
}

void ikizama::core::common::writeBytecodeFile(const std::filesystem::path& path, std::span<const std::byte> bytes)
{
    // The messages do not repeat the path: the caller knows it (and path.string() throws on Windows for the names
    // that the ANSI code page cannot represent).
    std::ofstream file(path, std::ios::binary | std::ios::trunc);

    if (!file) {
        throw std::runtime_error("cannot open the file for writing");
    }

    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();

    if (!file) {
        throw std::runtime_error("write error");
    }
}

std::vector<std::byte> ikizama::core::common::readBytecodeFile(const std::filesystem::path& path)
{
    std::error_code error;

    if (std::filesystem::is_directory(path, error)) {
        throw std::runtime_error("is a directory");
    }

    std::ifstream file(path, std::ios::binary);

    if (!file) {
        throw std::runtime_error(std::filesystem::exists(path, error) ? "cannot open the file" : "no such file");
    }

    std::vector<char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

    if (file.bad()) {
        throw std::runtime_error("read error");
    }

    std::vector<std::byte> bytes(data.size());

    // An empty file has no data to point to.
    if (!data.empty()) {
        std::memcpy(bytes.data(), data.data(), data.size());
    }

    return bytes;
}
