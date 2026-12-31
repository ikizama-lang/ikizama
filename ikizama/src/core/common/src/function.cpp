#include <ikizama/core/common/function.h>

#include <cassert>

using namespace ikizama::core::common;

Function::Function(Type type,
                   const ::ikizama::core::common::RawString& name,
                   const ::ikizama::core::common::Type& returnType,
                   ikisize_t arity)
    : m_type(type)
    , m_name(name)
    , m_returnType(returnType)
    , m_arity(arity)
{
}

Function::Type Function::type() const
{
    return m_type;
}

const RawString& Function::name() const
{
    return m_name;
}

const Chunk& Function::chunk() const
{
    return m_chunk;
}

Chunk& Function::chunk()
{
    return m_chunk;
}

const Type& Function::returnType() const
{
    return m_returnType;
}

ikisize_t Function::arity() const
{
    return m_arity;
}

const std::vector<Function::UpvalueDesc>& Function::upvalues() const
{
    return m_upvalues;
}

ikisize_t Function::upvalueCount() const
{
    return static_cast<ikisize_t>(m_upvalues.size());
}

ikisize_t Function::addUpvalue(ikibool_t isLocal, ikisize_t index, const RawString& name)
{
    for (ikisize_t i = 0; i < static_cast<ikisize_t>(m_upvalues.size()); ++i) {
        if (m_upvalues[i].isLocal == isLocal && m_upvalues[i].index == index) {
            return i;
        }
    }

    m_upvalues.push_back(UpvalueDesc{isLocal, index});

    if (!name.empty()) {
        m_debugInfo.upvalueNames.resize(m_upvalues.size() - 1);
        m_debugInfo.upvalueNames.push_back(name);
    }

    return static_cast<ikisize_t>(m_upvalues.size() - 1);
}

std::shared_ptr<Function> Function::exchangeCode(Function& replacement)
{
    auto old = std::make_shared<Function>(m_type, m_name, m_returnType, m_arity);
    // Moved: the buffers of the code and of the constants stay where they are.
    old->m_chunk = std::move(m_chunk);
    old->m_upvalues = m_upvalues;
    old->m_exports = m_exports;
    old->m_classes = m_classes;
    old->m_enums = m_enums;
    old->m_imports = m_imports;
    old->m_debugInfo = std::move(m_debugInfo);
    old->m_layout = std::move(m_layout);
    old->setMaxStackHeight(maxStackHeight());

    m_chunk = std::move(replacement.m_chunk);
    m_returnType = replacement.m_returnType;
    m_upvalues = replacement.m_upvalues;
    m_exports = replacement.m_exports;
    m_classes = replacement.m_classes;
    m_enums = replacement.m_enums;
    m_imports = replacement.m_imports;
    m_debugInfo = std::move(replacement.m_debugInfo);
    m_layout = std::move(replacement.m_layout);
    setMaxStackHeight(replacement.maxStackHeight());
    replacement.m_chunk = Chunk();
    replacement.setMaxStackHeight(UNKNOWN_STACK_HEIGHT);
    return old;
}

void Function::takePositions(Function& replacement)
{
    m_chunk.takePositions(replacement.m_chunk);
    m_debugInfo = std::move(replacement.m_debugInfo);
    m_layout = std::move(replacement.m_layout);
    m_exports = replacement.m_exports;
}

RawString Function::EnumExport::shape() const
{
    // One line per value (`Red=0`) or variant (`Circle(+%geo::Point,r)`: the names of the fields by name, then the
    // signatures of their types), after the type parameters.
    RawString text;

    for (const auto& parameter : typeParameters) {
        text += "<" + parameter.signature() + ">";
    }

    for (const auto& member : members) {
        text += "\n" + member.name;

        if (!hasData) {
            text += "=" + std::to_string(member.value);
            continue;
        }

        text += member.named ? "{" : "(";

        for (std::size_t i = 0; i < member.fieldTypes.size(); ++i) {
            text += (i == 0 ? "" : ",") +
                    (member.named && i < member.fieldNames.size() ? member.fieldNames[i] + ":" : "") +
                    member.fieldTypes[i].signature();
        }

        text += member.named ? "}" : ")";
    }

    return text;
}
