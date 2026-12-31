#include "outline.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/compiler/symboltext.h>

#include <algorithm>
#include <tuple>

namespace common = ::ikizama::core::common;
namespace compiler = ::ikizama::core::compiler;

using namespace ::ikizama::query;
using common::VariableType;
using Kind = SemanticModel::SymbolInfo::Kind;
using MemberKind = SemanticModel::Member::Kind;

namespace {

constexpr const char* INDENT = "    ";
constexpr const char* UNKNOWN = "...";

// The members of a class that are not declared in the source, as a class is usually written.
int memberRank(const OutlineItem& item)
{
    switch (item.symbol.kind) {
        case Kind::Constant:
        case Kind::Variable:
        case Kind::Field:
        case Kind::Property:
            return item.symbol.isStatic ? 0 : 1;
        case Kind::Signal:
            return 2;
        default:
            return item.symbol.name == "init" ? 3 : item.symbol.isStatic ? 5 : 4;
    }
}

// In the order of the source, when every item is declared there.
void sortBySource(std::vector<OutlineItem>& items)
{
    if (std::all_of(items.begin(), items.end(), [](const auto& item) { return item.symbol.declaration; })) {
        std::stable_sort(items.begin(), items.end(), [](const OutlineItem& a, const OutlineItem& b) {
            const auto& x = *a.symbol.declaration;
            const auto& y = *b.symbol.declaration;
            return std::tie(x.fileId, x.start) < std::tie(y.fileId, y.start);
        });
    }
}

// The members that a class declares itself: its `init`, its fields, properties, signals and methods, its static ones.
std::vector<OutlineItem> classMembers(const SemanticModel& model, const SemanticModel::SymbolInfo& klass, bool all)
{
    std::vector<OutlineItem> items;
    const auto name = klass.type ? klass.type->className() : klass.qualifiedName;
    std::optional<common::Span> init;

    if (klass.members) {
        for (const auto id : model.scopes().at(*klass.members).symbols) {
            const auto& symbol = model.symbol(id);

            if (symbol.isStatic && (symbol.isPublic || symbol.isProtected || all)) {
                items.push_back({symbol, std::nullopt, {}});
            }

            if (symbol.name == "init") {
                init = symbol.declaration;
            }
        }
    }

    // Not the `init` that the compiler makes, without parameters.
    if (!klass.component && !klass.isAbstract && !klass.signatures.empty() &&
        (init || klass.isHost || !klass.signatures.front().parameters.empty())) {
        OutlineItem item;
        item.symbol.kind = Kind::Method;
        item.symbol.name = "init";
        item.symbol.qualifiedName = "init";
        item.symbol.declaration = init ? init : klass.declaration;
        auto signature = klass.signatures.front();
        signature.name = "init";
        signature.returnType = common::Type(VariableType::None);
        std::vector<common::Type> types;

        for (const auto& parameter : signature.parameters) {
            types.push_back(parameter.type);
            item.symbol.parameters.push_back(parameter.name);
        }

        item.symbol.type = common::Type::function(std::move(types), signature.returnType);
        item.symbol.documentation = signature.documentation;
        item.symbol.signatures.push_back(std::move(signature));
        items.push_back(std::move(item));
    }

    if (klass.type) {
        for (const auto& member : model.membersOf(*klass.type)) {
            if (member.owner != name || member.isDerived || !(member.isPublic || member.isProtected || all)) {
                continue;
            }

            auto symbol = compiler::memberSymbol(member);

            if (member.symbol) {
                const auto& declared = model.symbol(*member.symbol);

                // An object of the tree of a component: a part of its body.
                if (declared.kind == Kind::Object) {
                    continue;
                }

                symbol.declaration = declared.declaration;
                symbol.deprecation = declared.deprecation;
                symbol.deprecationNote = declared.deprecationNote;
                symbol.deprecationSince = declared.deprecationSince;
                symbol.attributes = declared.attributes;
            }

            // A property of a class of the host is a field for the programs.
            if (!klass.component && member.kind == MemberKind::Property) {
                symbol.kind = Kind::Field;
                symbol.isMutable = !member.isReadOnly;
            }

            items.push_back({std::move(symbol), member, {}});
        }
    }

    std::stable_sort(items.begin(), items.end(), [](const OutlineItem& a, const OutlineItem& b) {
        return memberRank(a) < memberRank(b);
    });
    sortBySource(items);
    return items;
}

std::string joined(const std::vector<std::string>& names)
{
    std::string text;

    for (const auto& name : names) {
        text += (text.empty() ? "" : ", ") + name;
    }

    return text;
}

class Writer
{
public:
    explicit Writer(bool exports) : m_exports(exports)
    {
    }

    void write(const std::vector<OutlineItem>& items, const std::string& indent, bool top)
    {
        bool first = true;
        bool wasBlock = false;

        for (const auto& item : items) {
            const bool block = !item.members.empty() || !item.symbol.documentation.empty();

            // A blank line around what takes more than one.
            if (!first && (block || wasBlock)) {
                text += "\n";
            }

            write(item, indent, top);
            first = false;
            wasBlock = block;
        }
    }

    std::string text;

private:
    bool m_exports;

    void documentation(const std::string& written, const std::string& indent)
    {
        for (const auto& line : linesOf(written)) {
            text += indent + (line.empty() ? "//" : "// " + line) + "\n";
        }
    }

    void attributes(const SemanticModel::SymbolInfo& symbol, const std::string& indent)
    {
        if (!symbol.deprecation.empty()) {
            std::string arguments;

            if (!symbol.deprecationNote.empty()) {
                arguments = "note = " + common::json::quote(symbol.deprecationNote);
            }

            if (!symbol.deprecationSince.empty()) {
                arguments += (arguments.empty() ? "" : ", ");
                arguments += "since = " + common::json::quote(symbol.deprecationSince);
            }

            text += indent + "#[deprecated" + (arguments.empty() ? "" : "(" + arguments + ")") + "]\n";
        }

        if (!symbol.derives.empty()) {
            text += indent + "#[derive(" + joined(symbol.derives) + ")]\n";
        }

        if (!symbol.implements.empty()) {
            text += indent + "#[implements(" + joined(symbol.implements) + ")]\n";
        }
    }

    // `<T>(w : real, h : real = 1.0) : real`.
    static std::string call(const common::Type& type, const SemanticModel::Signature& signature)
    {
        auto written = compiler::typeParametersText(type.typeParameters()) + "(";

        for (std::size_t i = 0; i < signature.parameters.size(); ++i) {
            auto parameter = signature.parameters[i];

            if (parameter.name.empty()) {
                parameter.name = "p" + std::to_string(i + 1);
            }

            // A value of several lines (a function).
            if (parameter.defaultValue.find('\n') != std::string::npos) {
                parameter.defaultValue = UNKNOWN;
            }

            written += (i > 0 ? ", " : "") + parameter.label();
        }

        return written + ")" +
               (signature.returnType.kind() == VariableType::None ? "" : " : " + signature.returnType.toString());
    }

    // Of a member of a class: the fields and the static values are private when nothing is written, the functions public.
    static std::string visibility(const OutlineItem& item)
    {
        const auto& symbol = item.symbol;

        if (!item.member && !symbol.isStatic) {
            return {};
        }

        const bool isValue =
            symbol.kind == Kind::Field || symbol.kind == Kind::Variable || symbol.kind == Kind::Constant;
        return symbol.isProtected ? "protected "
               : symbol.isPublic  ? (isValue ? "public " : "")
                                  : (isValue ? "" : "private ");
    }

    void block(const std::string& header, const OutlineItem& item, const std::string& indent)
    {
        text += indent + header;

        if (item.members.empty()) {
            text += " {}\n";
            return;
        }

        text += " {\n";
        write(item.members, indent + INDENT, false);
        text += indent + "}\n";
    }

    void enumeration(const std::string& header, const OutlineItem& item, const std::string& indent)
    {
        text += indent + header + " {\n";

        for (std::size_t i = 0; i < item.members.size(); ++i) {
            const auto& value = item.members[i].symbol;
            documentation(value.documentation, indent + INDENT);
            attributes(value, indent + INDENT);
            text += indent + INDENT + value.name;

            if (!value.value.empty()) {
                text += " = " + value.value;
            }
            else if (!value.signatures.empty()) {
                // T64: the fields of a variant, by name or by position.
                const auto& fields = value.signatures.front().parameters;
                const bool named = !fields.empty() && !fields.front().name.empty();
                std::string list;

                for (const auto& field : fields) {
                    list += (list.empty() ? "" : ", ") + field.label();
                }

                text += named ? " { " + list + " }" : "(" + list + ")";
            }

            text += i + 1 < item.members.size() ? ",\n" : "\n";
        }

        text += indent + "}\n";
    }

    void write(const OutlineItem& item, const std::string& indent, bool top)
    {
        const auto& symbol = item.symbol;
        const auto type = symbol.type ? symbol.type->toString() : std::string(UNKNOWN);
        const auto prefix = (top && m_exports && symbol.exported ? std::string("export ") : std::string()) +
                            visibility(item) + (symbol.isStatic ? "static " : "");
        documentation(symbol.documentation, indent);
        attributes(symbol, indent);

        switch (symbol.kind) {
            case Kind::Function:
            case Kind::Method:
            case Kind::NativeFunction: {
                const auto modifiers = std::string(item.member && item.member->isAbstract ? "abstract " : "") +
                                       (item.member && item.member->isOverride ? "override " : "");
                for (std::size_t i = 0; i < symbol.signatures.size(); ++i) {
                    const auto& called = i < symbol.overloads.size() ? symbol.overloads[i] : *symbol.type;
                    text +=
                        indent + prefix + modifiers + "fun " + symbol.name + call(called, symbol.signatures[i]) + ";\n";
                }

                break;
            }
            case Kind::Signal:
                text += indent + "signal " + symbol.name;

                if (!symbol.signatures.empty()) {
                    text += call(*symbol.type, symbol.signatures.front());
                }

                text += ";\n";
                break;
            case Kind::Constant:
                text += indent + prefix + "const " + symbol.name + " : " + type + " = " +
                        (symbol.value.empty() ? UNKNOWN : symbol.value) + ";\n";
                break;
            case Kind::Variable:
                text += indent + prefix + "var " + symbol.name + " : " + type + ";\n";
                break;
            case Kind::Field:
                text += indent + prefix + (symbol.isMutable ? "var " : "const ") + symbol.name + " : " + type + ";\n";
                break;
            case Kind::Property:
                text += indent + "property " + symbol.name + " : " + type + ";\n";
                break;
            case Kind::TypeAlias:
                text += indent + prefix + "typename " + symbol.name + " = " +
                        (symbol.type ? symbol.type->structuralString() : UNKNOWN) + ";\n";
                break;
            case Kind::Namespace:
                block(prefix + "namespace " + symbol.name, item, indent);
                break;
            case Kind::Class: {
                const auto base = symbol.base.empty() ? std::string() : " : " + symbol.base;
                const auto parameters =
                    symbol.type ? compiler::typeParametersText(symbol.type->typeArguments()) : std::string();
                block(prefix +
                          (symbol.component    ? "component "
                           : symbol.isAbstract ? "abstract class "
                                               : "class ") +
                          symbol.name + parameters + base,
                      item,
                      indent);
                break;
            }
            case Kind::Enum:
                enumeration(
                    prefix + "enum " + symbol.name +
                        (symbol.type ? compiler::typeParametersText(symbol.type->typeArguments()) : std::string()),
                    item,
                    indent);
                break;
            default:
                break;
        }
    }
};

} // namespace

std::vector<OutlineItem> ikizama::query::outlineOf(const SemanticModel& model,
                                                   SemanticModel::ScopeId scope,
                                                   bool all,
                                                   bool privateMembers)
{
    std::vector<OutlineItem> items;

    for (const auto id : model.scopes().at(scope).symbols) {
        const auto& symbol = model.symbol(id);

        if (!symbol.exported && !all) {
            continue;
        }

        OutlineItem item{symbol, std::nullopt, {}};

        switch (symbol.kind) {
            case Kind::Module:
            case Kind::Library:
            case Kind::Alias:
            case Kind::Label:
            case Kind::TypeParameter:
            case Kind::Parameter:
                continue;
            case Kind::Namespace:
                if (symbol.members) {
                    // Everything in an exported namespace is.
                    item.members = outlineOf(model, *symbol.members, true, privateMembers);
                }

                break;
            case Kind::Class:
                item.members = classMembers(model, symbol, privateMembers);
                break;
            case Kind::Enum:
                if (symbol.members) {
                    for (const auto member : model.scopes().at(*symbol.members).symbols) {
                        const auto& value = model.symbol(member);

                        // Not `values()` and `fromInt()`, that every enum without data has.
                        if (value.kind == Kind::Constant || (symbol.type && symbol.type->isSum())) {
                            item.members.push_back({value, std::nullopt, {}});
                        }
                    }
                }

                break;
            default:
                break;
        }

        items.push_back(std::move(item));
    }

    sortBySource(items);
    return items;
}

std::string ikizama::query::outlineText(const std::vector<OutlineItem>& items, bool exports)
{
    Writer writer(exports);
    writer.write(items, "", true);
    return std::move(writer.text);
}

Value ikizama::query::outlineValue(const SemanticModel& model,
                                   const std::vector<OutlineItem>& items,
                                   const Places* places)
{
    auto list = Value::makeArray();

    for (const auto& item : items) {
        auto value = item.member ? memberValue(model, *item.member, places) : symbolValue(item.symbol, places);

        if (!item.members.empty()) {
            value.set("members", outlineValue(model, item.members, places));
        }

        list.push(std::move(value));
    }

    return list;
}
