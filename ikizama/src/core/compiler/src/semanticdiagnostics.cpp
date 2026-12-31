#include <algorithm>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/basicmethods.h>
#include <ikizama/core/compiler/suggestions.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

std::string semantic::quoted(const std::string& text)
{
    return "`" + text + "`";
}

std::string semantic::quoted(const Type& type)
{
    return quoted(type.toString());
}

std::string semantic::nameOf(const std::shared_ptr<Token>& token)
{
    return token->lexeme().toString();
}

semantic::ExprLabel semantic::labelOn(const Expr& expr, const std::shared_ptr<Token>& fallback, std::string message)
{
    if (expr.span().length() > 0 || !fallback) {
        return ExprLabel{Label::at(expr.span(), std::move(message)), &expr};
    }

    return ExprLabel{Label::at(fallback->span(), std::move(message)), nullptr};
}

bool semantic::suggestName(Diagnostic& diagnostic,
                           const std::string& name,
                           const std::vector<std::string>& candidates,
                           const std::string& prefix,
                           const std::optional<Span>& at)
{
    const auto suggestion = closestSuggestion(name, candidates);

    if (!suggestion) {
        return false;
    }

    diagnostic.help.push_back("did you mean " + quoted(prefix + suggestion->name) + "?");

    if (const auto span = at ? at : diagnostic.primary ? diagnostic.primary->span : std::nullopt) {
        diagnostic.fixes.push_back(Fix::replace("change to " + quoted(prefix + suggestion->name),
                                                *span,
                                                name,
                                                suggestion->name,
                                                suggestion->certain ? Fix::Safety::Safe : Fix::Safety::Maybe));
    }

    return true;
}

bool semantic::suggestMember(Diagnostic& diagnostic,
                             const std::string& name,
                             const std::vector<std::string>& candidates,
                             const std::string& prefix,
                             const std::optional<Span>& at)
{
    if (suggestName(diagnostic, name, candidates, prefix, at)) {
        return true;
    }

    const auto word = name.substr(0, name.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789"));

    if (word.size() < 3) {
        return false;
    }

    std::vector<std::string> family;
    std::copy_if(candidates.begin(), candidates.end(), std::back_inserter(family), [&](const std::string& candidate) {
        return candidate.compare(0, word.size(), word) == 0;
    });
    std::sort(family.begin(), family.end());
    family.erase(std::unique(family.begin(), family.end()), family.end());

    // More of them are a list to read, not a help.
    if (family.empty() || family.size() > 6) {
        return false;
    }

    std::string list;

    for (std::size_t i = 0; i < family.size(); ++i) {
        list += (i == 0 ? "" : i + 1 == family.size() ? " and " : ", ") + quoted(prefix + family[i]);
    }

    diagnostic.help.push_back((family.size() == 1 ? "there is " : "there are ") + list);
    return true;
}

namespace {

// Whether `.method()` can be written right after the expression.
bool takesMember(const Expr& expr)
{
    switch (expr.type()) {
        case Expr::Type::GROUPING:
        case Expr::Type::LITERAL:
        case Expr::Type::VARIABLE:
        case Expr::Type::CALL:
        case Expr::Type::GET:
        case Expr::Type::INDEX:
        case Expr::Type::LIST:
        case Expr::Type::INTERPOLATION:
        case Expr::Type::PROPAGATE:
            return true;
        default:
            return false;
    }
}

// Whether the result of an expression goes through a division.
bool divides(const Expr& expr)
{
    switch (expr.type()) {
        case Expr::Type::GROUPING:
            return divides(*static_cast<const GroupingExpr&>(expr).expr());
        case Expr::Type::UNARY:
            return divides(*static_cast<const UnaryExpr&>(expr).rightExpr());
        case Expr::Type::BINARY: {
            const auto& binary = static_cast<const BinaryExpr&>(expr);
            return binary.operatorToken()->type() == Token::TokenType::SLASH || divides(*binary.leftExpr()) ||
                   divides(*binary.rightExpr());
        }
        default:
            return false;
    }
}

// T66: the value of a type where another is expected, converted.
void addConversions(Diagnostic& diagnostic, const Expr& value, const Type& expected, const Type& found)
{
    using Safety = Fix::Safety;

    if (value.span().length() <= 0) {
        return;
    }

    if (found.isFunction() && found.parameters().empty() && found.returnType() == expected &&
        (value.type() == Expr::Type::GET || value.type() == Expr::Type::VARIABLE)) {
        // T84: `s.length` for `s.length()`.
        const auto end = value.span().end;
        diagnostic.fixes.push_back(Fix::insert("call it", Span{end, end, value.span().fileId}, "()", Safety::Safe));
    }
    else if (expected.kind() == VariableType::Real && found.kind() == VariableType::Int) {
        // Every int given is meant as that real: what is lost above 2^53 is a matter of the program. But a division of
        // ints that gives a real was probably meant as one of reals.
        diagnostic.fixes.push_back(semantic::callOn(value, "toReal", divides(value) ? Safety::Maybe : Safety::Safe));
    }
    else if (expected.kind() == VariableType::Int && found.kind() == VariableType::Real) {
        if (value.type() == Expr::Type::LITERAL) {
            // `4.0` is the int 4; `4.2` is not one, and nobody writes `4.2.round()`.
            const auto text = static_cast<const LiteralExpr&>(value).literal()->lexeme().toString();
            const auto& token = *static_cast<const LiteralExpr&>(value).literal();
            const auto written = token.written().empty() ? text : token.written();
            const auto point = written.find('.');

            if (point != std::string::npos && written.find_first_not_of('0', point + 1) == std::string::npos) {
                diagnostic.fixes.push_back(Fix::replace("write " + semantic::quoted(written.substr(0, point)),
                                                        value.span(),
                                                        written,
                                                        written.substr(0, point),
                                                        Safety::Safe));
            }

            return;
        }

        diagnostic.fixes.push_back(semantic::callOn(value, "round", Safety::Maybe));
        diagnostic.fixes.push_back(semantic::callOn(value, "trunc", Safety::Maybe));
    }
    else if (found.isEnum() && expected.kind() == VariableType::Int) {
        diagnostic.fixes.push_back(semantic::callOn(value, "toInt", Safety::Maybe));
    }
    else if (found.isEnum() && expected.kind() == VariableType::String) {
        diagnostic.fixes.push_back(semantic::callOn(value, "toString", Safety::Maybe));
    }
}

} // namespace

Fix semantic::callOn(const Expr& expr, const std::string& method, Fix::Safety safety)
{
    const auto& span = expr.span();
    const auto call = "." + method + "()";
    const Span start{span.start, span.start, span.fileId};
    const Span end{span.end, span.end, span.fileId};

    if (takesMember(expr)) {
        return Fix{"convert it with " + quoted(call), {FixEdit{end, call, {}}}, safety};
    }

    return Fix{"convert it with " + quoted(call), {FixEdit{start, "(", {}}, FixEdit{end, ")" + call, {}}}, safety};
}

Fix semantic::removeWord(const Token& word, const std::string& text, Fix::Safety safety)
{
    return Fix{"remove " + quoted(text), {FixEdit{word.span(), "", text, FixEdit::Adjust::WithSpacesAfter}}, safety};
}

Span semantic::declarationStart(const Stmt& stmt)
{
    const auto start = stmt.attributes().empty() ? stmt.span().start : stmt.attributes().back().span.end;
    return Span{start, start, stmt.span().fileId};
}

Diagnostic semantic::undefinedName(const std::shared_ptr<Token>& name,
                                   const std::string& what,
                                   const std::vector<std::string>& visibleNames)
{
    auto diagnostic = Diagnostic::error("E0200", "undefined " + what + " " + quoted(nameOf(name)));
    diagnostic.primary = Label::at(name->span(), "not found in this scope");

    suggestName(diagnostic, nameOf(name), visibleNames);
    return diagnostic;
}

namespace {

std::string kindName(Symbol::Kind kind)
{
    switch (kind) {
        case Symbol::Kind::Variable:
            return "variable";
        case Symbol::Kind::Parameter:
            return "parameter";
        case Symbol::Kind::Function:
            return "function";
        case Symbol::Kind::Constant:
            return "constant";
        case Symbol::Kind::Namespace:
            return "namespace";
        case Symbol::Kind::Native:
            return "function";
        case Symbol::Kind::Alias:
            return "name";
        case Symbol::Kind::Class:
            return "class";
        case Symbol::Kind::Field:
            return "field";
        case Symbol::Kind::TypeAlias:
            return "type alias";
        case Symbol::Kind::Enum:
            return "enum";
        case Symbol::Kind::EnumFunction:
            return "function";
        case Symbol::Kind::TypeParameter:
            return "type parameter";
        case Symbol::Kind::Variant:
            return "variant";
    }

    return "name";
}

} // namespace

Diagnostic semantic::redefinition(const std::shared_ptr<Token>& name, const Symbol& previous)
{
    auto diagnostic = Diagnostic::error("E0201", "the name " + quoted(nameOf(name)) + " is defined multiple times");
    diagnostic.primary = Label::at(name->span(), quoted(nameOf(name)) + " redefined here");
    diagnostic.secondary.push_back(Label::at(previous.declToken->span(),
                                             "previous definition of the " +
                                                 (previous.library       ? std::string("library")
                                                  : previous.moduleAlias ? std::string("module")
                                                                         : kindName(previous.kind)) +
                                                 " " + quoted(nameOf(name))));

    // T66: `_` before one of the two leaves the other.
    previous.underscore = Symbol::Underscore::Several;

    if (previous.kind == Symbol::Kind::Parameter) {
        diagnostic.notes.push_back("the parameters and the body of a function are the same scope");
    }
    else {
        diagnostic.notes.push_back("variables, parameters and functions share one namespace in each scope");
    }

    return diagnostic;
}

Diagnostic semantic::mismatchedTypes(const char* code, const Label& value, const Type& expected, const Type& found)
{
    auto diagnostic = Diagnostic::error(code, "mismatched types");
    diagnostic.primary = value;
    diagnostic.primary->message = "expected " + quoted(expected) + ", found " + quoted(found);

    const auto numeric = [](const Type& t) {
        return t.kind() == VariableType::Int || t.kind() == VariableType::Real;
    };

    if (numeric(expected) && numeric(found)) {
        // T58: the conversions are methods.
        diagnostic.help.push_back(expected.kind() == VariableType::Real
                                      ? "there are no implicit conversions between `int` and `real`: convert the int, "
                                        "`x.toReal()`"
                                      : "there are no implicit conversions between `int` and `real`: convert the "
                                        "real, `x.round()` or `x.trunc()`");
    }

    // T31: the conversions of the enums are explicit.
    if (expected.isEnum() && found.kind() == VariableType::Int) {
        diagnostic.help.push_back("an int becomes a value of the enum with `" + expected.className() +
                                  "::fromInt(...)`");
    }
    else if (found.isEnum() && expected.kind() == VariableType::Int) {
        diagnostic.help.push_back("the int of a value of the enum is `.toInt()`");
    }
    else if (found.isEnum() && expected.kind() == VariableType::String) {
        diagnostic.help.push_back("the text of a value of the enum is `.toString()` (`" + found.className() +
                                  "::...`), or `.name()` for the name alone");
    }

    return diagnostic;
}

Diagnostic semantic::mismatchedTypes(const char* code, const ExprLabel& value, const Type& expected, const Type& found)
{
    auto diagnostic = mismatchedTypes(code, static_cast<const Label&>(value), expected, found);

    if (value.expr) {
        addConversions(diagnostic, *value.expr, expected, found);
    }

    return diagnostic;
}

void semantic::addDeclaredType(Diagnostic& diagnostic, const Symbol& symbol)
{
    if (!symbol.type) {
        return;
    }

    const auto name = quoted(nameOf(symbol.declToken));

    if (symbol.typeSpan) {
        diagnostic.secondary.push_back(Label::at(*symbol.typeSpan, "expected due to the type of " + name));
    }
    else {
        diagnostic.secondary.push_back(
            Label::at(symbol.declToken->span(), name + " is declared here with type " + quoted(*symbol.type)));
    }
}

void semantic::addTruthinessHelp(Diagnostic& diagnostic, const Type& found)
{
    switch (found.kind()) {
        case VariableType::Int:
            diagnostic.help.push_back("there is no truthiness: compare the value explicitly, for example `n != 0`");
            break;
        case VariableType::Real:
            diagnostic.help.push_back("there is no truthiness: compare the value explicitly, for example `x != 0.0`");
            break;
        case VariableType::String:
            diagnostic.help.push_back("there is no truthiness: compare the value explicitly, for example `s != ''`");
            break;
        default:
            break;
    }
}

std::string semantic::arguments(std::size_t count)
{
    return std::to_string(count) + (count == 1 ? " argument" : " arguments");
}

namespace {

// "the overloads of `io::println` are:" followed by one line per overload.
std::string overloadList(const std::string& name, const std::vector<const NativeFunction*>& overloads, bool method)
{
    std::string text = "the overloads of " + semantic::quoted(name) + " are:";

    for (const auto* overload : overloads) {
        text += "\n  " + semantic::quoted(method ? methodType(overload->type) : overload->type);
    }

    return text;
}

// T91: `io::println("total:", x)`, as in other languages, as one text: `io::println($"total: {x}")`.
Fix joinArguments(const CallExpr& call)
{
    Fix fix{"write one text", {}, Fix::Safety::Maybe};
    const auto& arguments = *call.arguments();
    const auto isText = [](const Expr& argument) {
        if (argument.type() != Expr::Type::LITERAL) {
            return false;
        }

        const auto& literal = *static_cast<const LiteralExpr&>(argument).literal();
        return literal.type() == Token::TokenType::STRING &&
               literal.lexeme().toString().find_first_of("{}") == std::string::npos;
    };
    // A string literal is written without its quotes, anything else as a placeholder.
    std::string written = "$\"";
    std::string replaced;
    std::int32_t from = arguments.front()->span().start;

    for (const auto& argument : arguments) {
        const auto& span = argument->span();
        const bool text = isText(*argument);
        const std::int32_t quote = text ? 1 : 0;
        fix.edits.push_back(FixEdit{
            Span{from, span.start + quote, span.fileId}, written + (text ? "" : "{"), replaced + (text ? "\"" : "")});
        from = span.end - quote;
        written = text ? " " : "} ";
        replaced = text ? "\", " : ", ";
    }

    const auto& last = arguments.back()->span();
    const bool text = isText(*arguments.back());
    fix.edits.push_back(FixEdit{Span{from, last.end, last.fileId}, text ? "\"" : "}\"", text ? "\"" : ""});
    return fix;
}

} // namespace

Diagnostic semantic::noMatchingOverload(const CallExpr& call,
                                        const std::shared_ptr<Token>& name,
                                        const std::vector<const NativeFunction*>& overloads,
                                        const std::vector<Type>& argumentTypes,
                                        bool method)
{
    std::string types;

    for (const auto& type : argumentTypes) {
        types += (types.empty() ? "" : ", ") + type.toString();
    }

    auto diagnostic = Diagnostic::error("E0307",
                                        "no overload of " + std::string(method ? "method " : "function ") +
                                            quoted(nameOf(name)) + " takes the arguments `(" + types + ")`");
    diagnostic.primary = labelOn(call, call.paren(), "no matching overload");
    diagnostic.notes.push_back(overloadList(nameOf(name), overloads, method));

    // T33a: the functions that print their argument.
    const bool printing = std::any_of(
        overloads.begin(), overloads.end(), [](const NativeFunction* overload) { return overload->convertsToText; });
    const bool ofOneValue = std::all_of(overloads.begin(), overloads.end(), [](const NativeFunction* overload) {
        return overload->type.parameters().size() <= 1;
    });

    if (printing && ofOneValue && argumentTypes.size() > 1) {
        diagnostic.help.push_back(quoted(nameOf(name)) + " takes one value: write several in a text, `$\"{a} {b}\"`");
        diagnostic.fixes.push_back(joinArguments(call));
        return diagnostic;
    }

    // T33b: an enum where an overload takes a string; an int and a real together.
    for (std::size_t i = 0; i < argumentTypes.size(); ++i) {
        const bool text = std::any_of(overloads.begin(), overloads.end(), [&](const NativeFunction* overload) {
            const auto type = method ? methodType(overload->type) : overload->type;
            const auto& parameters = type.parameters();
            return parameters.size() == argumentTypes.size() && parameters[i].kind() == VariableType::String;
        });

        if (argumentTypes[i].isEnum() && text) {
            diagnostic.help.push_back(
                "only the functions that print take the value of an enum as its name: pass "
                "its name, `c.toString()`");
            return diagnostic;
        }
    }

    const auto kindIn = [&](VariableType kind) {
        return std::any_of(
            argumentTypes.begin(), argumentTypes.end(), [kind](const Type& type) { return type.kind() == kind; });
    };

    if (kindIn(VariableType::Int) && kindIn(VariableType::Real)) {
        diagnostic.help.push_back(
            "there are no implicit conversions between `int` and `real`: convert the int, `x.toReal()`");
        return diagnostic;
    }

    // T33b: a type parameter given to a generic overload needs its constraint.
    const auto generic = std::find_if(overloads.begin(), overloads.end(), [](const NativeFunction* overload) {
        return overload->type.isGeneric() && !overload->type.typeParameters().front().constraints().empty();
    });
    const bool typeParameter = std::any_of(
        argumentTypes.begin(), argumentTypes.end(), [](const Type& type) { return type.containsTypeParameter(); });
    if (generic != overloads.end() && typeParameter) {
        const auto constraint = typeConstraintsName((*generic)->type.typeParameters().front().constraints());
        diagnostic.help.push_back("a type parameter can be any type: give it the constraint `" + constraint +
                                  "` (`<T : " + constraint + ">`)");
        return diagnostic;
    }

    // They also take the printable values known only at run time.
    if (printing) {
        for (const auto& type : argumentTypes) {
            if (type.containsTypeParameter()) {
                diagnostic.help.push_back(
                    "a type parameter can be any type: give it the constraint `printable` (`<T : printable>`)");
                break;
            }

            if (!satisfies(type, TypeConstraint::Printable)) {
                // T44h.
                diagnostic.help.push_back("for any value, to look for a mistake: `debug::inspect(value)`");
                break;
            }
        }
    }

    return diagnostic;
}

Diagnostic semantic::ambiguousOverload(const std::shared_ptr<Token>& name,
                                       const std::vector<const NativeFunction*>& overloads,
                                       const std::optional<Type>& expected)
{
    auto diagnostic =
        Diagnostic::error("E0308", "function " + quoted(nameOf(name)) + " has several overloads: which one is meant?");
    diagnostic.primary = Label::at(name->span(), expected ? "no overload of type " + quoted(*expected) : "ambiguous");
    diagnostic.notes.push_back(overloadList(nameOf(name), overloads, false));

    if (!expected && !overloads.empty()) {
        // The example: an overload with a parameter that is not `none`, when there is one.
        const auto* example = overloads.front();

        for (const auto* overload : overloads) {
            const auto& parameters = overload->type.parameters();

            if (!parameters.empty() && parameters.front().kind() != VariableType::None) {
                example = overload;
                break;
            }
        }

        diagnostic.help.push_back("declare the type of the value to choose one, for example `var f : " +
                                  example->type.toString() + " = " + nameOf(name) + ";`");
    }

    return diagnostic;
}

Diagnostic semantic::errorFieldAssignment(const Token& name)
{
    auto diagnostic =
        Diagnostic::error("E0202", "cannot assign to the field " + quoted(name.lexeme().toString()) + " of an error");
    diagnostic.primary = Label::at(name.span(), "the fields of an error are read-only");
    diagnostic.help.push_back("make another error: `error(message, code)`");
    return diagnostic;
}
