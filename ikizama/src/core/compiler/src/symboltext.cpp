#include <ikizama/core/compiler/symboltext.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using SymbolInfo = SemanticModel::SymbolInfo;
using Kind = SymbolInfo::Kind;

namespace {

// `fun geo::area(w : real) : real`; the names of the parameters and their default values from the signature, when there is
// one.
std::string functionText(const SymbolInfo& symbol, const Type& type, const SemanticModel::Signature* signature)
{
    auto text = "fun " + symbol.qualifiedName + typeParametersText(type.typeParameters()) + "(";

    if (!type.isFunction()) {
        return text + ")";
    }

    for (std::size_t i = 0; i < type.parameters().size(); ++i) {
        text += i > 0 ? ", " : "";

        if (signature && i < signature->parameters.size()) {
            text += signature->parameters[i].label();
        }
        else {
            text +=
                (i < symbol.parameters.size() ? symbol.parameters[i] + " : " : "") + type.parameters()[i].toString();
        }
    }

    text += ")";

    if (type.returnType().kind() != VariableType::None) {
        text += " : " + type.returnType().toString();
    }

    return text;
}

std::string functionText(const SymbolInfo& symbol)
{
    return symbol.type
               ? functionText(symbol, *symbol.type, symbol.signatures.empty() ? nullptr : &symbol.signatures.front())
               : "fun " + symbol.qualifiedName;
}

} // namespace

std::string ikizama::core::compiler::typeParametersText(const std::vector<Type>& parameters)
{
    std::string text;

    // T33.
    for (const auto& parameter : parameters) {
        text += (text.empty() ? "<" : ", ") + parameter.className();

        if (!parameter.constraints().empty()) {
            text += " : " + typeConstraintsName(parameter.constraints());
        }
    }

    return text.empty() ? text : text + ">";
}

std::string ikizama::core::compiler::symbolSignature(const SymbolInfo& symbol)
{
    const auto type = symbol.type ? symbol.type->toString() : std::string("?");

    switch (symbol.kind) {
        case Kind::Function:
        case Kind::Method:
            return functionText(symbol);
        case Kind::NativeFunction: {
            std::string text;

            for (std::size_t i = 0; i < symbol.overloads.size(); ++i) {
                text +=
                    (text.empty() ? "" : "\n") +
                    functionText(
                        symbol, symbol.overloads[i], i < symbol.signatures.size() ? &symbol.signatures[i] : nullptr);
            }

            return text;
        }
        case Kind::Variable:
            return "var " + symbol.qualifiedName + " : " + type;
        case Kind::Constant:
            return "const " + symbol.qualifiedName + " : " + type;
        case Kind::Parameter:
            return symbol.name + " : " + type;
        case Kind::Field:
            // T32c: the fields of the variants of an enum with data are not assigned.
            return (symbol.isMutable ? "var " : "const ") + symbol.qualifiedName + " : " + type;
        case Kind::Class:
            // U19: a component with its base class.
            if (symbol.component) {
                return "component " + symbol.qualifiedName + (symbol.base.empty() ? "" : " : " + symbol.base);
            }

            return "class " + symbol.qualifiedName;
        case Kind::Property:
            return "property " + symbol.qualifiedName + " : " + type;
        case Kind::Signal:
            return "signal" + functionText(symbol).substr(3);
        case Kind::Object:
            return "id " + symbol.name + " : " + type;
        case Kind::Namespace:
            return "namespace " + symbol.qualifiedName;
        case Kind::Module:
        case Kind::Library:
            return "import " + symbol.name;
        case Kind::Alias:
            return "use " + symbol.name;
        case Kind::TypeAlias:
            return "typename " + symbol.qualifiedName + " = " + (symbol.type ? symbol.type->structuralString() : "?");
        case Kind::Enum:
            return "enum " + symbol.qualifiedName;
        case Kind::Label:
            return symbol.name;
        case Kind::TypeParameter:
            // T33: `T : ordered`.
            if (symbol.type && !symbol.type->constraints().empty()) {
                return symbol.name + " : " + typeConstraintsName(symbol.type->constraints());
            }

            return symbol.name;
    }

    return symbol.name;
}

SymbolInfo ikizama::core::compiler::memberSymbol(const SemanticModel::Member& member)
{
    SymbolInfo symbol;

    switch (member.kind) {
        case SemanticModel::Member::Kind::Field:
            symbol.kind = Kind::Field;
            break;
        case SemanticModel::Member::Kind::Method:
            symbol.kind = Kind::Method;
            break;
        case SemanticModel::Member::Kind::Property:
            symbol.kind = Kind::Property;
            break;
        case SemanticModel::Member::Kind::Signal:
            symbol.kind = Kind::Signal;
            break;
    }

    symbol.name = member.name;
    symbol.qualifiedName = member.name;
    symbol.type = member.type;
    symbol.documentation = member.documentation;
    symbol.declaration = member.declaration;
    symbol.deprecation = member.deprecation;
    symbol.parameters = member.parameters;
    symbol.isMutable = member.kind == SemanticModel::Member::Kind::Field && !member.isConst;
    symbol.isPublic = member.isPublic;
    symbol.isProtected = member.isProtected;
    symbol.isAbstract = member.isAbstract;

    if (member.type && member.type->isFunction()) {
        SemanticModel::Signature signature;
        signature.name = member.name;
        signature.returnType = member.type->returnType();
        signature.documentation = member.documentation;

        for (std::size_t i = 0; i < member.type->parameters().size(); ++i) {
            signature.parameters.push_back(
                SemanticModel::Parameter{i < member.parameters.size() ? member.parameters[i] : std::string(),
                                         member.type->parameters()[i],
                                         i < member.defaults.size() ? member.defaults[i] : std::string()});
        }

        symbol.signatures.push_back(std::move(signature));
    }

    return symbol;
}

std::string ikizama::core::compiler::symbolKindName(const SymbolInfo& symbol)
{
    return symbol.component ? "component" : symbolKindName(symbol.kind);
}

std::string ikizama::core::compiler::symbolKindName(Kind kind)
{
    switch (kind) {
        case Kind::Variable:
            return "variable";
        case Kind::Constant:
            return "constant";
        case Kind::Parameter:
            return "parameter";
        case Kind::Function:
        case Kind::NativeFunction:
            return "function";
        case Kind::Method:
            return "method";
        case Kind::Field:
            return "field";
        case Kind::Class:
            return "class";
        case Kind::Namespace:
            return "namespace";
        case Kind::Module:
            return "module";
        case Kind::Library:
            return "library";
        case Kind::Alias:
            return "alias";
        case Kind::TypeAlias:
            return "typeAlias";
        case Kind::Enum:
            return "enum";
        case Kind::Label:
            return "label";
        case Kind::TypeParameter:
            return "typeParameter";
        case Kind::Property:
            return "property";
        case Kind::Signal:
            return "signal";
        case Kind::Object:
            return "object";
    }

    return "variable";
}
