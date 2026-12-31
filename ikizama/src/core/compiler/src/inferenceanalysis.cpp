// ExpressionAnalyzer: the generic functions (T33): the type parameters found from the arguments, the constraints.
#include <ikizama/core/compiler/expressionanalyzer.h>
#include "analysissupport.h"

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;

namespace {

// T33: whether a type mentions one of the type parameters (by their unique names).
bool mentions(const Type& type, const std::set<RawString>& parameters)
{
    switch (type.kind()) {
        case VariableType::TypeParameter:
            return parameters.contains(type.classId());
        case VariableType::Function:
            return mentions(type.returnType(), parameters) ||
                   std::any_of(type.parameters().begin(), type.parameters().end(), [&](const Type& t) {
                       return mentions(t, parameters);
                   });
        case VariableType::List:
        case VariableType::Set:
        case VariableType::Deque:
        case VariableType::Heap:
        case VariableType::Generator:
            return mentions(type.element(), parameters);
        case VariableType::Map:
            return mentions(type.key(), parameters) || mentions(type.value(), parameters);
        case VariableType::Tuple:
            return std::any_of(
                type.elements().begin(), type.elements().end(), [&](const Type& t) { return mentions(t, parameters); });
        case VariableType::Union: {
            const auto members = type.members();
            return std::any_of(members.begin(), members.end(), [&](const Type& t) { return mentions(t, parameters); });
        }
        case VariableType::Class:
        case VariableType::Sum:
            // T35: the type arguments of a generic class or enum.
            return std::any_of(type.typeArguments().begin(), type.typeArguments().end(), [&](const Type& t) {
                return mentions(t, parameters);
            });
        default:
            return false;
    }
}

// T33: the types of the type parameters of a generic function found by matching the types of its parameters with the
// types of the arguments, and the first conflict (two types of which neither contains the other).
struct Inference
{
    // The source of a type: the index of an argument, or the expected type of the call.
    static constexpr std::size_t EXPECTED = static_cast<std::size_t>(-1);

    struct Conflict
    {
        Type parameter;
        Type first;
        std::size_t firstSource;
        Type second;
        std::size_t secondSource;
    };

    std::set<RawString> parameters;
    std::map<RawString, Type> types;
    std::map<RawString, std::size_t> sources;
    std::optional<Conflict> conflict;

    explicit Inference(const Type& generic)
    {
        for (const auto& parameter : generic.typeParameters()) {
            parameters.insert(parameter.classId());
        }
    }

    void bind(const Type& parameter, const Type& type, std::size_t source)
    {
        const auto& id = parameter.classId();
        const auto it = types.find(id);

        if (it == types.end()) {
            types.emplace(id, type);
            sources[id] = source;
        }
        else if (isAssignable(it->second, type)) {
            // `int` after `int?`: the wider one stays.
        }
        else if (isAssignable(type, it->second)) {
            it->second = type;
            sources[id] = source;
        }
        else if (!conflict) {
            conflict = Conflict{parameter, it->second, sources[id], type, source};
        }
    }

    void match(const Type& pattern, const Type& actual, std::size_t source)
    {
        if (!mentions(pattern, parameters)) {
            return;
        }

        if (pattern.isTypeParameter()) {
            bind(pattern, actual, source);
        }
        else if ((pattern.hasElements() || pattern.isGenerator()) && actual.kind() == pattern.kind()) {
            // T35a: `list<T>` with a `list<int>`; T35: also a set, a deque, a heap; T43: a generator.
            match(pattern.element(), actual.element(), source);
        }
        else if (pattern.kind() == VariableType::Map && actual.kind() == VariableType::Map) {
            match(pattern.key(), actual.key(), source);
            match(pattern.value(), actual.value(), source);
        }
        else if (pattern.isSum() && actual.isSum() && pattern.classId() == actual.classId() &&
                 pattern.typeArguments().size() == actual.typeArguments().size()) {
            // T35: `Option<T>` with an `Option<int>` (or one of its variants).
            for (std::size_t i = 0; i < pattern.typeArguments().size(); ++i) {
                match(pattern.typeArguments()[i], actual.typeArguments()[i], source);
            }
        }
        else if (pattern.isClass() && actual.isClass()) {
            // T35: `Box<T>` with a `Box<int>`, or with a subclass of `Box<int>`.
            const auto view = actual.asClass(pattern.classId());

            if (view && view->typeArguments().size() == pattern.typeArguments().size()) {
                for (std::size_t i = 0; i < pattern.typeArguments().size(); ++i) {
                    match(pattern.typeArguments()[i], view->typeArguments()[i], source);
                }
            }
        }
        else if (pattern.isTuple() && actual.isTuple() && pattern.elements().size() == actual.elements().size()) {
            // T62.
            for (std::size_t i = 0; i < pattern.elements().size(); ++i) {
                match(pattern.elements()[i], actual.elements()[i], source);
            }
        }
        else if (pattern.isFunction() && actual.isFunction() &&
                 pattern.parameters().size() == actual.parameters().size()) {
            for (std::size_t i = 0; i < pattern.parameters().size(); ++i) {
                match(pattern.parameters()[i], actual.parameters()[i], source);
            }

            match(pattern.returnType(), actual.returnType(), source);
        }
        else if (pattern.isUnion()) {
            // `T?` with `int?` or `int`: the members of the value that are not fixed members of the pattern go to its
            // one open member.
            std::vector<Type> fixed;
            std::vector<Type> open;

            for (const auto& member : pattern.members()) {
                (mentions(member, parameters) ? open : fixed).push_back(member);
            }

            std::vector<Type> rest;

            for (const auto& member : actual.members()) {
                if (std::find(fixed.begin(), fixed.end(), member) == fixed.end()) {
                    rest.push_back(member);
                }
            }

            if (open.size() > 1) {
                // U23b: `list<T> | Model<T>` with a `list<int>`: each member to the open one of its kind.
                for (const auto& member : rest) {
                    const Type* target = nullptr;

                    for (const auto& candidate : open) {
                        if (candidate.kind() == member.kind() &&
                            (!candidate.isClass() || member.asClass(candidate.classId())) &&
                            (!candidate.isSum() || member.classId() == candidate.classId())) {
                            if (target) {
                                return;
                            }

                            target = &candidate;
                        }
                    }

                    if (target) {
                        match(*target, member, source);
                    }
                }

                return;
            }

            if (open.empty() || rest.empty()) {
                return;
            }

            if (open.front().isTypeParameter()) {
                bind(open.front(), Type::unionOf(rest), source);
            }
            else if (rest.size() == 1) {
                match(open.front(), rest.front(), source);
            }
        }
    }
};

} // namespace

std::optional<Type> ikizama::core::compiler::matchGenericOverload(const Type& generic,
                                                                  const std::vector<Type>& arguments)
{
    if (!generic.isGeneric() || generic.parameters().size() != arguments.size()) {
        return std::nullopt;
    }

    Inference inference(generic);

    for (std::size_t i = 0; i < arguments.size(); ++i) {
        inference.match(generic.parameters()[i], arguments[i], i);
    }

    if (inference.conflict || inference.types.size() != inference.parameters.size()) {
        return std::nullopt;
    }

    for (const auto& parameter : generic.typeParameters()) {
        if (!satisfies(inference.types.at(parameter.classId()), parameter.constraints())) {
            return std::nullopt;
        }
    }

    auto type = generic.substituted(inference.types);

    for (std::size_t i = 0; i < arguments.size(); ++i) {
        if (!isAssignable(type.parameters()[i], arguments[i])) {
            return std::nullopt;
        }
    }

    return type;
}

bool ExpressionAnalyzer::checkConstraints(const Type& generic,
                                          const std::map<RawString, Type>& bindings,
                                          const std::string& calleeName,
                                          const std::function<Label(const RawString&)>& where)
{
    bool satisfied = true;

    for (const auto& parameter : generic.typeParameters()) {
        const auto it = bindings.find(parameter.classId());

        if (it == bindings.end() || satisfies(it->second, parameter.constraints())) {
            continue;
        }

        // T34d: the first constraint that the type does not satisfy.
        const auto all = parameter.constraints().list();
        const auto missing = *std::find_if(
            all.begin(), all.end(), [&](TypeConstraint constraint) { return !satisfies(it->second, constraint); });
        const auto constraint = typeConstraintName(missing);
        const auto lacks = isOperatorConstraint(missing)
                               ? " does not take `" + std::string(operatorSymbol(missing)) + "` (`" + constraint + "`)"
                               : " is not " + constraint;
        auto diagnostic = Diagnostic::error("E0324",
                                            quoted(it->second) + lacks + ": it cannot be the type " + "parameter " +
                                                quoted(parameter.className()) + " of " + quoted(calleeName));
        diagnostic.primary = where(parameter.classId());
        diagnostic.primary->message = quoted(parameter.className()) + " is " + quoted(it->second) + " here";
        diagnostic.notes.push_back(
            quoted(calleeName) + " declares " +
            quoted(parameter.className() + " : " + typeConstraintsName(parameter.constraints())));
        diagnostic.notes.push_back(constraintMeaning(missing));

        if (isOperatorConstraint(missing) && it->second.isClass()) {
            diagnostic.notes.push_back("a class takes it with `#[implements(" + constraint + ")]` and a method `" +
                                       constraint + "` whose operand and result are of its own type");
        }

        report(std::move(diagnostic));
        satisfied = false;
    }

    return satisfied;
}

template <typename Node>
std::optional<Type> ExpressionAnalyzer::instantiate(const Node& expr,
                                                    const Type& generic,
                                                    const std::optional<Type>& expected)
{
    const auto name = nameOf(expr.name());
    const auto& parameters = generic.typeParameters();
    std::map<RawString, Type> bindings;

    if (!expr.typeArguments().empty()) {
        const auto span = *expr.typeArgumentsSpan();

        if (parameters.empty()) {
            auto diagnostic = Diagnostic::error("E0325", quoted(name) + " takes no type arguments");
            diagnostic.primary =
                Label::at(span, std::is_same_v<Node, GetExpr> ? "not a generic method" : "not a generic function");
            diagnostic.notes.push_back("the type of " + quoted(name) + " is " + quoted(generic));
            diagnostic.notes.push_back(
                "after a name, `<` starts type arguments when a `>` closes them and a `(`, "
                "`)`, `,`, `;`, `]` or `}` follows");
            diagnostic.help.push_back("for a comparison, add parentheses: `(" + name + " < ...)`");
            report(std::move(diagnostic));
            return std::nullopt;
        }

        std::vector<Type> arguments;

        for (const auto& written : expr.typeArguments()) {
            std::optional<Type> type;

            if (m_typeResolver) {
                // The names of all the arguments are recorded once.
                type = m_typeResolver(
                    written,
                    span,
                    arguments.empty() ? expr.typeArgumentNames() : std::vector<std::shared_ptr<Token>>{});
            }
            else if (!written.isUnresolved()) {
                type = written;
            }

            if (!type) {
                return std::nullopt;
            }

            arguments.push_back(*type);
        }

        if (arguments.size() != parameters.size()) {
            const auto count = [](std::size_t n) {
                return std::to_string(n) + (n == 1 ? " type argument" : " type arguments");
            };
            auto diagnostic = Diagnostic::error("E0325",
                                                quoted(name) + " takes " + count(parameters.size()) + " but " +
                                                    count(arguments.size()) +
                                                    (arguments.size() == 1 ? " was" : " were") + " supplied");
            diagnostic.primary = Label::at(span, "expected " + count(parameters.size()));
            diagnostic.notes.push_back("the type of " + quoted(name) + " is " + quoted(generic));
            report(std::move(diagnostic));
            return std::nullopt;
        }

        for (std::size_t i = 0; i < parameters.size(); ++i) {
            bindings.emplace(parameters[i].classId(), arguments[i]);
        }

        if (!checkConstraints(generic, bindings, name, [&span](const RawString&) { return Label::at(span); })) {
            return std::nullopt;
        }

        return generic.substituted(bindings);
    }

    // A value of the expected function type (`const f : (int) -> int = id;`).
    if (expected && expected->isFunction() && !expected->isGeneric() &&
        expected->parameters().size() == generic.parameters().size()) {
        Inference inference(generic);

        for (std::size_t i = 0; i < generic.parameters().size(); ++i) {
            inference.match(generic.parameters()[i], expected->parameters()[i], 0);
        }

        inference.match(generic.returnType(), expected->returnType(), 0);

        if (!inference.conflict && inference.types.size() == parameters.size()) {
            if (!checkConstraints(generic, inference.types, name, [&expr](const RawString&) {
                    return Label::at(expr.name()->span());
                })) {
                return std::nullopt;
            }

            return generic.substituted(inference.types);
        }
    }

    auto diagnostic = Diagnostic::error("E0322", "cannot infer the type parameters of " + quoted(name));
    diagnostic.primary = Label::at(
        expr.name()->span(),
        std::is_same_v<Node, GetExpr> ? "a generic method used as a value" : "a generic function used as a value");
    diagnostic.notes.push_back("the type of " + quoted(name) + " is " + quoted(generic));
    diagnostic.help.push_back("give its type arguments, `" + name +
                              "<...>`, or use it where a value of a function type is expected");
    report(std::move(diagnostic));
    return std::nullopt;
}

// For the names and for the members.
template std::optional<Type> ExpressionAnalyzer::instantiate(const VariableExpr&,
                                                             const Type&,
                                                             const std::optional<Type>&);
template std::optional<Type> ExpressionAnalyzer::instantiate(const GetExpr&, const Type&, const std::optional<Type>&);

std::optional<Type> ExpressionAnalyzer::inferCall(const CallExpr& expr,
                                                  const std::string& name,
                                                  const Type& generic,
                                                  const std::optional<Type>& expected,
                                                  std::map<RawString, Type>& bindings,
                                                  const std::vector<std::size_t>& parameterOf,
                                                  bool expectedFirst)
{
    Inference inference(generic);

    if (expectedFirst && expected) {
        // The member of the expected type that is the class (or the enum) made (`Option<int>` of `Option<int>?`).
        const auto& made = generic.returnType();
        const auto members = expected->members();
        const auto isMade = [&made](const Type& member) {
            return member.kind() == made.kind() &&
                   (made.isSum() ? member.classId() == made.classId() : member.asClass(made.classId()).has_value());
        };
        const auto it = std::find_if(members.begin(), members.end(), isMade);

        // T35b: not when the expected type has several of its types (`Box<int> | Box<string>`): the arguments tell.
        if (std::count_if(members.begin(), members.end(), isMade) < 2) {
            inference.match(made, it != members.end() ? *it : *expected, Inference::EXPECTED);
            inference.conflict.reset();
        }
    }

    bool failed = false;
    const auto argCount = expr.arguments() ? expr.arguments()->size() : 0;

    for (std::size_t i = 0; i < argCount; ++i) {
        const auto& argument = *(*expr.arguments())[i];
        // T63: in the order of the arguments, each one with its parameter.
        const auto& parameter = generic.parameters()[i < parameterOf.size() ? parameterOf[i] : i];
        // The type of the parameter when the arguments before have given its type parameters (a `[]` or a `none`
        // needs it).
        const auto known = parameter.substituted(inference.types);
        // T56: an anonymous function takes the types of its parameters from what is known already, and gives the rest
        // (`apply(1, (x) => x * 2)` with `apply<T, U>(x : T, f : (T) -> U)`).
        const bool function = argument.type() == Expr::Type::FUNCTION && known.isFunction();
        const bool unknown = mentions(known, inference.parameters);

        if (function && unknown) {
            m_unknownTypeParameters = &inference.parameters;
        }

        const auto& type = analyze(argument, unknown && !function ? std::nullopt : std::optional(known));
        m_unknownTypeParameters = nullptr;

        if (!type) {
            failed = true;
            continue;
        }

        inference.match(parameter, *type, i);
    }

    if (failed) {
        return std::nullopt;
    }

    const auto argumentLabel = [&](std::size_t source, std::string message) {
        return source == Inference::EXPECTED
                   ? semantic::labelOn(expr, expr.paren(), std::move(message))
                   : semantic::labelOn(*(*expr.arguments())[source], expr.paren(), std::move(message));
    };

    if (const auto& conflict = inference.conflict) {
        const auto parameterName = quoted(conflict->parameter.className());
        auto diagnostic =
            Diagnostic::error("E0323",
                              "conflicting types for the type parameter " + parameterName + " of " + quoted(name) +
                                  ": " + quoted(conflict->first) + " and " + quoted(conflict->second));
        diagnostic.primary =
            argumentLabel(conflict->secondSource, parameterName + " is " + quoted(conflict->second) + " here");
        diagnostic.secondary.push_back(
            argumentLabel(conflict->firstSource, parameterName + " is " + quoted(conflict->first) + " here"));
        diagnostic.notes.push_back("the type of " + quoted(name) + " is " + quoted(generic));
        diagnostic.help.push_back("if both are meant, give the type: `" + name + "<" +
                                  Type::unionOf({conflict->first, conflict->second}).toString() + ">(...)`");
        report(std::move(diagnostic));
        return std::nullopt;
    }

    // The ones that no argument gives, from the expected type (`const xs : list<int> = empty();`).
    if (inference.types.size() < inference.parameters.size() && expected) {
        inference.match(generic.returnType(), *expected, Inference::EXPECTED);

        if (inference.conflict) {
            inference.conflict.reset();
        }
    }

    for (const auto& parameter : generic.typeParameters()) {
        if (inference.types.contains(parameter.classId())) {
            continue;
        }

        auto diagnostic = Diagnostic::error(
            "E0322", "cannot infer the type parameter " + quoted(parameter.className()) + " of " + quoted(name));
        diagnostic.primary = semantic::labelOn(expr, expr.paren(), "the arguments do not give it");
        diagnostic.notes.push_back("the type of " + quoted(name) + " is " + quoted(generic));
        diagnostic.help.push_back("give the type arguments: `" + name + "<...>(...)`");
        report(std::move(diagnostic));
        return std::nullopt;
    }

    if (!checkConstraints(generic, inference.types, name, [&](const RawString& id) {
            return argumentLabel(inference.sources.at(id), {});
        })) {
        return std::nullopt;
    }

    bindings = inference.types;
    return generic.substituted(bindings);
}
