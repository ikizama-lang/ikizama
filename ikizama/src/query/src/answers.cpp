#include "answers.h"

#include <ikizama/core/compiler/symboltext.h>

#include <sstream>

namespace common = ::ikizama::core::common;
namespace compiler = ::ikizama::core::compiler;

using namespace ::ikizama::query;
using common::Span;
using common::VariableType;
using Kind = SemanticModel::SymbolInfo::Kind;

Places::Places(const compiler::Compilation& compilation, std::function<std::string(const std::filesystem::path&)> shown)
    : m_compilation(compilation)
    , m_shown(std::move(shown))
{
}

std::string Places::file(int32_t fileId) const
{
    return m_shown(m_compilation.paths.at(static_cast<std::size_t>(fileId)));
}

std::string Places::text(const Span& span) const
{
    const auto position = m_compilation.sources.at(static_cast<std::size_t>(span.fileId)).position(span.start);
    return file(span.fileId) + ":" + std::to_string(position.line + 1) + ":" + std::to_string(position.column + 1);
}

Value Places::range(const Span& span) const
{
    const auto position = [&](int32_t offset) {
        const auto [line, character] = m_compilation.model->positionOf(span.fileId, offset);
        return Value::makeObject({{"line", line}, {"character", character}});
    };
    return Value::makeObject({{"start", position(span.start)}, {"end", position(span.end)}});
}

void Places::add(Value& object, const Span& span) const
{
    object.set("file", file(span.fileId)).set("range", range(span));
}

std::string Places::line(const Span& span) const
{
    const auto& source = m_compilation.sources.at(static_cast<std::size_t>(span.fileId));
    std::string text;
    source.lineText(source.position(span.start).line).toUTF8String(text);
    const auto start = text.find_first_not_of(" \t\r\n");
    return start == std::string::npos ? std::string()
                                      : text.substr(start, text.find_last_not_of(" \t\r\n") + 1 - start);
}

std::vector<std::string> ikizama::query::linesOf(const std::string& text)
{
    std::vector<std::string> lines;
    std::istringstream stream(text);

    for (std::string line; std::getline(stream, line);) {
        lines.push_back(line);
    }

    return lines;
}

Value ikizama::query::signatureValue(const SemanticModel::Signature& signature)
{
    auto parameters = Value::makeArray();

    for (const auto& parameter : signature.parameters) {
        auto value = Value::makeObject({{"name", parameter.name}, {"type", parameter.type.toString()}});

        if (!parameter.defaultValue.empty()) {
            value.set("default", parameter.defaultValue);
        }

        parameters.push(std::move(value));
    }

    return Value::makeObject({{"label", signature.label()},
                              {"parameters", std::move(parameters)},
                              {"returns", signature.returnType.toString()}});
}

Value ikizama::query::symbolValue(const SemanticModel::SymbolInfo& symbol, const Places* places)
{
    auto value = Value::makeObject({{"name", symbol.name},
                                    {"qualifiedName", symbol.qualifiedName},
                                    {"kind", compiler::symbolKindName(symbol)},
                                    {"signature", compiler::symbolSignature(symbol)}});
    const auto text = [&value](const char* name, const std::string& what) {
        if (!what.empty()) {
            value.set(name, what);
        }
    };
    const auto flag = [&value](const char* name, bool set) {
        if (set) {
            value.set(name, true);
        }
    };
    const auto names = [&value](const char* name, const std::vector<std::string>& what) {
        if (what.empty()) {
            return;
        }

        auto list = Value::makeArray();

        for (const auto& item : what) {
            list.push(item);
        }

        value.set(name, std::move(list));
    };

    if (symbol.type) {
        value.set("type", symbol.kind == Kind::TypeAlias ? symbol.type->structuralString() : symbol.type->toString());
    }

    text("value", symbol.value);
    text("library", symbol.library);
    text("documentation", symbol.documentation);
    text("deprecated", symbol.deprecation);
    text("base", symbol.base);
    flag("exported", symbol.exported && symbol.library.empty());
    flag("static", symbol.isStatic);

    if (!symbol.isPublic) {
        value.set("visibility", symbol.isProtected ? "protected" : "private");
    }

    flag("abstract", symbol.isAbstract);
    names("derives", symbol.derives);
    names("implements", symbol.implements);

    if (!symbol.signatures.empty()) {
        auto signatures = Value::makeArray();

        for (const auto& signature : symbol.signatures) {
            signatures.push(signatureValue(signature));
        }

        value.set("signatures", std::move(signatures));
    }

    if (!symbol.attributes.empty()) {
        auto attributes = Value::makeArray();

        for (const auto& attribute : symbol.attributes) {
            auto arguments = Value::makeObject();

            for (const auto& [name, argument] : attribute.arguments) {
                arguments.set(name, argument);
            }

            attributes.push(Value::makeObject({{"name", attribute.name}, {"arguments", std::move(arguments)}}));
        }

        value.set("attributes", std::move(attributes));
    }

    if (places && symbol.declaration) {
        places->add(value, *symbol.declaration);
    }

    return value;
}

Value ikizama::query::memberValue(const SemanticModel& model, const SemanticModel::Member& member, const Places* places)
{
    auto symbol = compiler::memberSymbol(member);

    if (member.symbol) {
        symbol.declaration = model.symbol(*member.symbol).declaration;
    }

    auto value = symbolValue(symbol, places);

    if (!member.owner.empty()) {
        value.set("from", member.owner);
    }

    if (member.isReadOnly || (member.isConst && member.kind == SemanticModel::Member::Kind::Field)) {
        value.set("readOnly", true);
    }

    return value;
}
