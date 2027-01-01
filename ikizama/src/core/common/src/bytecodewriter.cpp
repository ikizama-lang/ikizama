// BytecodeWriter: a program or a library as the bytes of a `.ikb` or `.ikl` file.
#include "bytecodelayout.h"
#include <ikizama/core/common/library.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/version.h>

#include <bit>
#include <stdexcept>

using namespace ikizama::core::common;

namespace {

// Appends little-endian values to a byte buffer.
class Sink
{
public:
    explicit Sink(std::vector<std::byte>& out) : m_out(out)
    {
    }

    void bytes(const void* data, std::size_t size)
    {
        const auto* p = static_cast<const std::byte*>(data);
        m_out.insert(m_out.end(), p, p + size);
    }

    template <typename T>
    void value(T v)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        bytes(&v, sizeof(v)); // little-endian host (static_assert above)
    }

    void u8(std::uint8_t v)
    {
        value(v);
    }

    void u32(std::uint32_t v)
    {
        value(v);
    }

    void i32(std::int32_t v)
    {
        value(v);
    }

    void string(const std::string& s)
    {
        u32(static_cast<std::uint32_t>(s.size()));
        bytes(s.data(), s.size());
    }

private:
    std::vector<std::byte>& m_out;
};

void writeFunction(Sink& out, const Function& function, bool debugInfo);

void writeConstant(Sink& out, const Constant& constant, bool debugInfo)
{
    const auto& data = constant.p.data;

    switch (data.type) {
        case ConstantType::IkiNone:
            out.u8(static_cast<std::uint8_t>(ConstantTag::None));
            return;
        case ConstantType::IkiBool:
            out.u8(static_cast<std::uint8_t>(ConstantTag::Bool));
            out.u8(data.as.ikiBool ? 1 : 0);
            return;
        case ConstantType::IkiInt64:
            out.u8(static_cast<std::uint8_t>(ConstantTag::Int));
            out.value<std::int64_t>(data.as.ikiInt64);
            return;
        case ConstantType::IkiReal64:
            // Bit by bit (IEEE 754 binary64): every value, infinities included, round-trips (one NaN: Chunk).
            out.u8(static_cast<std::uint8_t>(ConstantTag::Real));
            out.value<std::uint64_t>(std::bit_cast<std::uint64_t>(data.as.ikiReal64));
            return;
        case ConstantType::IkiObject:
            switch (data.as.ikiObject->type()) {
                case IkiObjectType::RawString:
                    out.u8(static_cast<std::uint8_t>(ConstantTag::String));
                    out.string(*data.as.ikiObject->toRawStringPtr());
                    return;
                case IkiObjectType::Bytes:
                    out.u8(static_cast<std::uint8_t>(ConstantTag::Bytes));
                    out.string(*data.as.ikiObject->toRawStringPtr());
                    return;
                case IkiObjectType::Function:
                    out.u8(static_cast<std::uint8_t>(ConstantTag::Function));
                    writeFunction(out, **data.as.ikiObject->toFunctionPtr(), debugInfo);
                    return;
                case IkiObjectType::Class: {
                    const auto* klass = static_cast<const ClassDescriptor*>(data.as.ikiObject);
                    out.u8(static_cast<std::uint8_t>(ConstantTag::Class));
                    out.string(klass->id());
                    out.string(klass->name());
                    const auto names = [&out](const std::vector<RawString>& list) {
                        out.u32(static_cast<std::uint32_t>(list.size()));

                        for (const auto& name : list) {
                            out.string(name);
                        }
                    };
                    names(klass->fields());
                    names(klass->ancestors());
                    names(klass->methods());
                    // T34c (4.9): the methods of its contracts.
                    const auto& contracts = klass->contracts();
                    out.i32(contracts.equals);
                    out.i32(contracts.compare);
                    out.i32(contracts.hash);
                    out.i32(contracts.toString);
                    out.string(contracts.equalsOther);
                    out.string(contracts.compareOther);

                    // T34d (4.10): the methods of its operators.
                    for (std::size_t i = 0; i < contracts.operators.size(); ++i) {
                        out.i32(contracts.operators[i]);
                        out.string(contracts.operatorOther[i]);
                    }

                    // T35b (4.12): its type parameters and its base classes with their type arguments.
                    names(klass->typeParameters());
                    names(klass->ancestorTypes());
                    return;
                }
                case IkiObjectType::NativeFunction: {
                    const auto* native = nativeFunctionOf(constant);
                    out.u8(static_cast<std::uint8_t>(ConstantTag::Native));
                    out.string(native->serializedName());
                    out.string(native->type.signature());
                    return;
                }
                default:
                    break;
            }

            break;
    }

    // Closures and upvalues exist only at run time; the compiler never puts them in a constant pool.
    throw std::logic_error("a constant of this kind cannot be written in a .ikb file");
}

void writeFunction(Sink& out, const Function& function, bool debugInfo)
{
    out.u8(function.type() == Function::Type::Script ? 1 : 0);
    out.string(function.name());
    out.string(function.returnType().signature());
    out.i32(function.arity());

    out.u32(static_cast<std::uint32_t>(function.upvalues().size()));

    for (const auto& upvalue : function.upvalues()) {
        out.u8(upvalue.isLocal ? 1 : 0);
        out.i32(upvalue.index);
    }

    const auto& chunk = function.chunk();
    const auto& code = chunk.codeAsStdVector();
    out.u32(static_cast<std::uint32_t>(code.size()));
    out.bytes(code.data(), code.size());

    const auto& constants = chunk.constantsAsStdVector();
    out.u32(static_cast<std::uint32_t>(constants.size()));

    for (const auto& constant : constants) {
        writeConstant(out, constant, debugInfo);
    }

    if (debugInfo) {
        // Lines: run-length pairs (number of code bytes, line), as in the Chunk.
        const auto& lines = chunk.linesAsStdVector();
        out.u32(static_cast<std::uint32_t>(lines.size() / 2));

        for (const auto value : lines) {
            out.i32(value);
        }

        const auto& spans = chunk.spansAsStdVector();
        out.u32(static_cast<std::uint32_t>(spans.size()));

        for (const auto& [offset, span] : spans) {
            out.i32(offset);
            out.i32(span.start);
            out.i32(span.end);
            out.i32(span.fileId);
        }

        // T53 (4.17).
        const auto& debug = function.debugInfo();
        out.string(debug.id);
        // One per upvalue, or none.
        const bool named = !debug.upvalueNames.empty();
        out.u32(named ? static_cast<std::uint32_t>(function.upvalues().size()) : 0);

        for (std::size_t i = 0; named && i < function.upvalues().size(); ++i) {
            out.string(i < debug.upvalueNames.size() ? debug.upvalueNames[i] : RawString());
        }

        out.u32(static_cast<std::uint32_t>(debug.locals.size()));

        for (const auto& local : debug.locals) {
            out.string(local.name);
            out.i32(local.slot);
            out.i32(local.start);
            out.i32(local.end);
            out.string(local.type.signature());
        }

        out.u32(static_cast<std::uint32_t>(debug.statements.size()));

        for (const auto& statement : debug.statements) {
            out.i32(statement.offset);
            out.i32(statement.line);
            out.i32(statement.span.start);
            out.i32(statement.span.end);
            out.i32(statement.span.fileId);
        }
    }
}

} // namespace

namespace ikizama {
namespace core {
namespace common {

std::vector<std::byte> BytecodeWriter::write(const Function& script) const
{
    std::vector<std::byte> payload;
    Sink body(payload);
    body.string(IKIZAMA_VERSION);

    if (m_options.library) {
        body.string(m_options.library->name);
        body.string(m_options.library->version);
    }

    if (m_options.debugInfo) {
        // The source files, by file id (T26).
        body.u32(static_cast<std::uint32_t>(1 + m_options.otherSources.size()));
        body.string(m_options.sourceName);

        for (const auto& name : m_options.otherSources) {
            body.string(name);
        }

        // 4.18: the directory of the sources.
        body.string(m_options.sourceRoot);
    }

    writeFunction(body, script, m_options.debugInfo);

    // T34b (4.3): `u8` 1 and the note and the version for a deprecated name, `u8` 0 otherwise.
    const auto writeDeprecation = [&](const std::optional<Function::Deprecation>& deprecation) {
        body.u8(deprecation ? 1 : 0);

        if (deprecation) {
            body.string(deprecation->note);
            body.string(deprecation->since);
        }
    };

    // T63 (4.4): the parameters of a function, `u32` count, then `string` name and `u8` 1 when it has a default value.
    const auto writeParameters = [&](const std::vector<Function::Parameter>& parameters) {
        body.u32(static_cast<std::uint32_t>(parameters.size()));

        for (const auto& parameter : parameters) {
            body.string(parameter.name);
            body.u8(parameter.hasDefault ? 1 : 0);
        }
    };

    // T45: the exports of the script.
    body.u32(static_cast<std::uint32_t>(script.exports().size()));

    for (const auto& e : script.exports()) {
        body.string(e.name);
        body.i32(e.slot);
        body.u8(static_cast<std::uint8_t>(e.kind));
        body.string(e.type.signature());
        writeDeprecation(e.deprecation);
        writeParameters(e.parameters);
        // T61 (4.8).
        body.u8(e.staticVisibility ? static_cast<std::uint8_t>(1 + static_cast<std::uint8_t>(*e.staticVisibility)) : 0);
    }

    // T28: the classes of a library and the imports of compiled libraries.
    const auto writeFields = [&](const std::vector<Function::ClassExport::Field>& fields, bool visibility) {
        body.u32(static_cast<std::uint32_t>(fields.size()));

        for (const auto& field : fields) {
            body.string(field.name);
            body.string(field.type.signature());

            if (visibility) {
                body.u8(static_cast<std::uint8_t>(field.visibility));
                writeDeprecation(field.deprecation);
                // T61 (4.8).
                body.u8(field.isConst ? 1 : 0);
                // U18 (4.25).
                body.u8(static_cast<std::uint8_t>(field.component));
            }
        }
    };
    body.u32(static_cast<std::uint32_t>(script.classes().size()));

    for (const auto& c : script.classes()) {
        body.string(c.name);
        body.string(c.id);
        body.string(c.shown);
        // T34.
        body.string(c.base);
        body.u8(c.isAbstract ? 1 : 0);
        body.i32(c.classSlot);
        writeDeprecation(c.deprecation);
        writeFields(c.fields, true);
        body.u32(static_cast<std::uint32_t>(c.methods.size()));

        for (const auto& method : c.methods) {
            body.string(method.name);
            body.i32(method.slot);
            body.string(method.type.signature());
            body.u8(static_cast<std::uint8_t>(method.visibility));
            body.u8(method.isAbstract ? 1 : 0);
            writeDeprecation(method.deprecation);
            writeParameters(method.parameters);
        }

        // T34c (4.9).
        body.u8(c.derives);
        body.u8(c.implements);
        // T34d (4.10).
        body.u8(c.operators);
        // T35 (4.11).
        body.u32(static_cast<std::uint32_t>(c.typeParameters.size()));

        for (const auto& parameter : c.typeParameters) {
            body.string(parameter.className());
            body.string(typeConstraintsName(parameter.constraints(), "+"));
        }

        body.string(c.baseType ? c.baseType->signature() : RawString());
        // U18 (4.25).
        body.u8(c.isComponent ? 1 : 0);
    }

    const auto& imports = script.imports();
    body.u32(static_cast<std::uint32_t>(imports.libraries.size()));

    for (const auto& library : imports.libraries) {
        body.string(library.name);
        body.string(library.version);
    }

    body.u32(static_cast<std::uint32_t>(imports.symbols.size()));

    for (const auto& symbol : imports.symbols) {
        body.u32(symbol.library);
        body.string(symbol.name);
        body.u8(static_cast<std::uint8_t>(symbol.kind));
        body.string(symbol.type.signature());
    }

    body.u32(static_cast<std::uint32_t>(imports.classes.size()));

    for (const auto& c : imports.classes) {
        body.u32(c.library);
        body.string(c.id);
        writeFields(c.fields, false);
        writeFields(c.methods, false);
    }

    // T78a (4.19): the classes of the host with their bases and the enums of the native modules, then the attributes of
    // the native modules of the exports, of the classes, of their fields and of their methods, in their order.
    const auto& host = script.hostTypes();
    body.u32(static_cast<std::uint32_t>(host.classes.size()));

    for (const auto& c : host.classes) {
        body.string(c.id);
        body.u32(static_cast<std::uint32_t>(c.ancestors.size()));

        for (const auto& ancestor : c.ancestors) {
            body.string(ancestor);
        }

        // T78b (4.20).
        body.u32(static_cast<std::uint32_t>(c.typeParameters.size()));

        for (const auto& parameter : c.typeParameters) {
            body.string(parameter);
        }
    }

    body.u32(static_cast<std::uint32_t>(host.enums.size()));

    for (const auto& e : host.enums) {
        body.string(e.id);
        body.u32(static_cast<std::uint32_t>(e.members.size()));

        for (const auto& [name, value] : e.members) {
            body.string(name);
            body.value<std::int64_t>(value);
        }
    }

    const auto writeAttributes = [&](const std::vector<Function::Attribute>& attributes) {
        body.u32(static_cast<std::uint32_t>(attributes.size()));

        for (const auto& attribute : attributes) {
            body.string(attribute.name);
            body.u32(static_cast<std::uint32_t>(attribute.arguments.size()));

            for (const auto& [name, value] : attribute.arguments) {
                body.string(name);
                body.string(value);
            }
        }
    };

    for (const auto& e : script.exports()) {
        writeAttributes(e.attributes);
    }

    for (const auto& c : script.classes()) {
        writeAttributes(c.attributes);

        for (const auto& field : c.fields) {
            writeAttributes(field.attributes);
        }

        for (const auto& method : c.methods) {
            writeAttributes(method.attributes);
        }
    }

    // T28b (4.24): the enums of a library, then the enums that the script uses of the libraries it imports.
    body.u32(static_cast<std::uint32_t>(script.enums().size()));

    for (const auto& e : script.enums()) {
        body.string(e.name);
        body.string(e.id);
        body.u8(e.hasData ? 1 : 0);
        body.u32(static_cast<std::uint32_t>(e.typeParameters.size()));

        for (const auto& parameter : e.typeParameters) {
            body.string(parameter.className());
            body.string(typeConstraintsName(parameter.constraints(), "+"));
        }

        writeDeprecation(e.deprecation);
        body.u32(static_cast<std::uint32_t>(e.members.size()));

        for (const auto& member : e.members) {
            body.string(member.name);

            if (e.hasData) {
                body.u8(member.named ? 1 : 0);
                body.u32(static_cast<std::uint32_t>(member.fieldTypes.size()));

                for (std::size_t i = 0; i < member.fieldTypes.size(); ++i) {
                    body.string(member.named ? member.fieldNames.at(i) : RawString());
                    body.string(member.fieldTypes[i].signature());
                }
            }
            else {
                body.value<std::int64_t>(member.value);
            }

            writeDeprecation(member.deprecation);
        }
    }

    body.u32(static_cast<std::uint32_t>(imports.enums.size()));

    for (const auto& e : imports.enums) {
        body.u32(e.library);
        body.string(e.id);
        body.string(e.shape);
    }

    // U19 (4.27): the names of the values of the signals of the classes, then the documentation of a library (left out
    // with the debug information).
    for (const auto& c : script.classes()) {
        for (const auto& field : c.fields) {
            if (field.component == Function::ComponentField::Signal) {
                body.u32(static_cast<std::uint32_t>(field.signalParameters.size()));

                for (const auto& parameter : field.signalParameters) {
                    body.string(parameter);
                }
            }
        }
    }

    const Function::Documentation none;
    const auto& documentation = m_options.debugInfo ? script.documentation() : none;
    body.u32(static_cast<std::uint32_t>(documentation.size()));

    for (const auto& [name, text] : documentation) {
        body.string(name);
        body.string(text);
    }

    std::vector<std::byte> file;
    Sink header(file);
    header.bytes(MAGIC.data(), MAGIC.size());
    header.value<std::uint16_t>(BYTECODE_FORMAT_MAJOR);
    header.value<std::uint16_t>(BYTECODE_FORMAT_MINOR);
    header.u32((m_options.debugInfo ? FLAG_DEBUG_INFO : 0) | (m_options.library ? FLAG_LIBRARY : 0));
    header.u32(static_cast<std::uint32_t>(payload.size()));
    header.u32(crc32(payload));
    file.insert(file.end(), payload.begin(), payload.end());
    return file;
}

} // namespace common
} // namespace core
} // namespace ikizama
