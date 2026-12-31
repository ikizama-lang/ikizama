#include <ikizama/core/compiler/basicmethods.h>

#include <algorithm>
#include <cstring>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

const std::vector<BasicMethod>& stringMethods()
{
    static const std::vector<BasicMethod> methods = [] {
        std::vector<BasicMethod> result;

        for (const char* name :
             {"capitalize", "characters",   "compare",      "contains",     "count",    "endsWith", "equalsIgnoreCase",
              "find",       "findLast",     "format",       "isAscii",      "isBlank",  "isDigit",  "isEmpty",
              "isLetter",   "isLower",      "isUpper",      "isWhitespace", "length",   "lines",    "padEnd",
              "padStart",   "removePrefix", "removeSuffix", "repeat",       "replace",  "reversed", "split",
              "startsWith", "substring",    "toBytes",      "toLower",      "toString", "toUpper",  "trim",
              "trimEnd",    "trimStart",    "truncate"}) {
            result.push_back({name, "strings", name});
        }

        result.push_back({"toInt", "strings", "parseInt"});
        result.push_back({"toReal", "strings", "parseReal"});
        result.push_back({"toIntOrNone", "strings", "parseIntOrNone"});
        result.push_back({"toRealOrNone", "strings", "parseRealOrNone"});
        std::sort(result.begin(), result.end(), [](const BasicMethod& a, const BasicMethod& b) {
            return std::strcmp(a.name, b.name) < 0;
        });
        return result;
    }();
    return methods;
}

// T65: the functions of the module `bytes` that take bytes first, and `toString()` (their literal).
const std::vector<BasicMethod>& bytesMethods()
{
    static const std::vector<BasicMethod> methods = [] {
        std::vector<BasicMethod> result;

        for (const char* name : {"contains",
                                 "endsWith",
                                 "find",
                                 "findLast",
                                 "isEmpty",
                                 "length",
                                 "readInt",
                                 "readReal",
                                 "repeat",
                                 "replace",
                                 "slice",
                                 "split",
                                 "startsWith",
                                 "toList",
                                 "toText",
                                 "toTextLossy"}) {
            result.push_back({name, "bytes", name});
        }

        result.push_back({"toString", "strings", "toString"});
        std::sort(result.begin(), result.end(), [](const BasicMethod& a, const BasicMethod& b) {
            return std::strcmp(a.name, b.name) < 0;
        });
        return result;
    }();
    return methods;
}

} // namespace

bool ikizama::core::compiler::isBasicType(const Type& type)
{
    switch (type.kind()) {
        case VariableType::Bytes:
        case VariableType::String:
        case VariableType::Int:
        case VariableType::Real:
        case VariableType::Bool:
            return true;
        default:
            return false;
    }
}

std::vector<BasicMethod> ikizama::core::compiler::basicMethods(const Type& type)
{
    const BasicMethod toString{"toString", "strings", "toString"};

    switch (type.kind()) {
        case VariableType::String:
            return stringMethods();
        case VariableType::Bytes:
            return bytesMethods();
        case VariableType::Int:
            return {{"toBase", "strings", "toBase"}, {"toReal", "math", "toReal"}, toString};
        case VariableType::Real:
            return {{"round", "math", "round"}, toString, {"trunc", "math", "trunc"}};
        case VariableType::Bool:
        case VariableType::None:
            return {toString};
        case VariableType::Union:
        case VariableType::TypeParameter:
            if (satisfies(type, TypeConstraint::Printable)) {
                return {toString};
            }

            return {};
        default:
            return {};
    }
}

std::vector<const NativeFunction*> ikizama::core::compiler::basicMethodOverloads(const NativeRegistry& natives,
                                                                                 const Type& receiver,
                                                                                 const BasicMethod& method)
{
    const auto* library = natives.findModule(method.module);

    if (!library) {
        return {};
    }

    std::vector<const NativeFunction*> exact;
    std::vector<const NativeFunction*> asText;

    for (const auto* overload : library->overloads(method.function)) {
        const auto& parameters = overload->type.parameters();

        if (parameters.empty()) {
            continue;
        }

        if (parameters.front() == receiver) {
            exact.push_back(overload);
        }
        else if (!overload->type.isGeneric() && isConvertedToText(overload, parameters.front(), receiver)) {
            asText.push_back(overload);
        }
    }

    return exact.empty() ? asText : exact;
}

Type ikizama::core::compiler::methodType(const Type& function)
{
    const auto& parameters = function.parameters();
    std::vector<Type> rest(parameters.begin() + (parameters.empty() ? 0 : 1), parameters.end());

    if (function.isGeneric()) {
        return Type::genericFunction(function.typeParameters(), std::move(rest), function.returnType());
    }

    return Type::function(std::move(rest), function.returnType());
}
