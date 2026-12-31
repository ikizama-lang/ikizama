// The signatures of the types (`(int, string) -> bool`), read.
#include <ikizama/core/common/types.h>

#include <cctype>

using namespace ikizama::core::common;

namespace {

class SignatureParser
{
public:
    explicit SignatureParser(std::string_view s) : m_s(s)
    {
    }

    std::optional<Type> parseAll()
    {
        auto t = parseUnion();
        skipSpaces();

        if (!t || m_pos != m_s.size()) {
            return std::nullopt;
        }

        return t;
    }

private:
    void skipSpaces()
    {
        while (m_pos < m_s.size() && std::isspace(static_cast<unsigned char>(m_s[m_pos]))) {
            ++m_pos;
        }
    }

    bool accept(std::string_view token)
    {
        skipSpaces();

        if (m_s.substr(m_pos, token.size()) == token) {
            m_pos += token.size();
            return true;
        }

        return false;
    }

    // T32: `A|B|...`.
    std::optional<Type> parseUnion()
    {
        std::vector<Type> members;

        do {
            auto member = parseType();

            if (!member) {
                return std::nullopt;
            }

            members.push_back(*member);
        } while (accept("|"));

        return members.size() == 1 ? members.front() : Type::unionOf(std::move(members));
    }

    std::optional<Type> parseType()
    {
        // T33: a generic function, `<'T,'U:ordered>(...)->...`; its type parameters are known in the rest of it.
        std::vector<Type> typeParameters;

        if (accept("<")) {
            do {
                skipSpaces();

                if (!accept("'")) {
                    return std::nullopt;
                }

                const auto name = parseName();

                if (name.empty()) {
                    return std::nullopt;
                }

                TypeConstraints constraints;

                if (accept(":")) {
                    do {
                        const auto named = typeConstraintNamed(parseName());

                        if (!named) {
                            return std::nullopt;
                        }

                        constraints.insert(*named);
                    } while (accept("+"));
                }

                typeParameters.push_back(Type::typeParameter(name, name, constraints));
                m_typeParameters.push_back(typeParameters.back());
            } while (accept(","));

            if (!accept(">")) {
                return std::nullopt;
            }

            skipSpaces();

            if (m_s.substr(m_pos, 1) != "(") {
                return std::nullopt;
            }
        }

        if (accept("(")) {
            std::vector<Type> parameters;

            if (!accept(")")) {
                do {
                    auto p = parseUnion();

                    if (!p) {
                        return std::nullopt;
                    }

                    parameters.push_back(*p);
                } while (accept(","));

                if (!accept(")")) {
                    return std::nullopt;
                }
            }

            if (!accept("->")) {
                // T32: a parenthesized type (a function type in a union); T62: a tuple.
                if (!typeParameters.empty() || parameters.empty()) {
                    return std::nullopt;
                }

                return parameters.size() == 1 ? parameters.front() : Type::tuple(std::move(parameters));
            }

            auto ret = parseUnion();

            if (!ret) {
                return std::nullopt;
            }

            return Type::genericFunction(std::move(typeParameters), std::move(parameters), *ret);
        }

        skipSpaces();

        // T33: a type parameter, `'T`: the one of the enclosing generic function type, else without a constraint.
        if (accept("'")) {
            const auto name = parseName();

            if (name.empty()) {
                return std::nullopt;
            }

            for (auto it = m_typeParameters.rbegin(); it != m_typeParameters.rend(); ++it) {
                if (it->className() == name) {
                    return *it;
                }
            }

            return Type::typeParameter(name, name);
        }

        // T31: an enum, `#id`; T64: an enum with data, `+id`, or one of its variants, `+id.Variant`.
        const bool isEnum = accept("#");
        const bool isSum = !isEnum && accept("+");
        const auto begin = m_pos;
        // A name, possibly qualified, possibly with the prefix of a module (`$1::geo::Point`).
        const auto isNameChar = [](char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '$' || c == ':' || c == '%';
        };

        while (m_pos < m_s.size() && isNameChar(m_s[m_pos])) {
            ++m_pos;
        }

        const auto name = m_s.substr(begin, m_pos - begin);

        if (name.empty() || std::isdigit(static_cast<unsigned char>(name.front())) || name.back() == ':') {
            return std::nullopt;
        }

        // T35a: `list<T>`, `map<K,V>`; T35: `set<T>`, `deque<T>`, `heap<T>`.
        const auto sequence = name == "list"    ? std::optional(VariableType::List)
                              : name == "set"   ? std::optional(VariableType::Set)
                              : name == "deque" ? std::optional(VariableType::Deque)
                              : name == "heap"  ? std::optional(VariableType::Heap)
                              // T43.
                              : name == "generator" ? std::optional(VariableType::Generator)
                                                    : std::nullopt;
        if ((sequence || name == "map") && accept("<")) {
            auto first = parseUnion();

            if (!first) {
                return std::nullopt;
            }

            if (sequence) {
                return accept(">") ? std::optional(Type::sequence(*sequence, *first)) : std::nullopt;
            }

            if (!accept(",")) {
                return std::nullopt;
            }

            auto second = parseUnion();

            if (!second || !accept(">")) {
                return std::nullopt;
            }

            return Type::map(*first, *second);
        }

        for (auto kind : {VariableType::None,
                          VariableType::Bool,
                          VariableType::Int,
                          VariableType::Real,
                          VariableType::String,
                          VariableType::Error,
                          // T65.
                          VariableType::Bytes}) {
            if (name == variableTypeToRawString(kind)) {
                return Type(kind);
            }
        }

        // A class (T34a): the name shown is the one without the prefixes of the modules.
        const RawString id(name);

        if (isSum) {
            RawString variant;

            if (m_pos < m_s.size() && m_s[m_pos] == '.') {
                ++m_pos;
                variant = parseName();

                if (variant.empty()) {
                    return std::nullopt;
                }
            }

            auto type = Type::sumType(id, Type::shownClassName(id), variant);

            // T35: `+Option.Some<int>`.
            if (accept("<")) {
                auto arguments = parseArguments();

                if (!arguments) {
                    return std::nullopt;
                }

                type = type.withTypeArguments(std::move(*arguments));
            }

            return type;
        }

        if (isEnum) {
            return Type::enumType(id, Type::shownClassName(id));
        }

        auto type = Type::classType(id, Type::shownClassName(id));

        // T35: `Box<int,string>`.
        if (accept("<")) {
            auto arguments = parseArguments();

            if (!arguments) {
                return std::nullopt;
            }

            type = type.withTypeArguments(std::move(*arguments));
        }

        return type;
    }

    // T35: the type arguments after `<`, and the `>`.
    std::optional<std::vector<Type>> parseArguments()
    {
        std::vector<Type> arguments;

        do {
            auto argument = parseUnion();

            if (!argument) {
                return std::nullopt;
            }

            arguments.push_back(*argument);
        } while (accept(","));

        if (!accept(">")) {
            return std::nullopt;
        }

        return arguments;
    }

    // T33: a plain name (`T`, `ordered`).
    RawString parseName()
    {
        skipSpaces();
        const auto begin = m_pos;

        while (m_pos < m_s.size() && (std::isalnum(static_cast<unsigned char>(m_s[m_pos])) || m_s[m_pos] == '_')) {
            ++m_pos;
        }

        const auto name = m_s.substr(begin, m_pos - begin);

        if (name.empty() || std::isdigit(static_cast<unsigned char>(name.front()))) {
            return {};
        }

        return RawString(name);
    }

    std::string_view m_s;
    size_t m_pos = 0;
    std::vector<Type> m_typeParameters;
};

} // namespace

std::optional<Type> Type::parse(std::string_view signature)
{
    return SignatureParser(signature).parseAll();
}
