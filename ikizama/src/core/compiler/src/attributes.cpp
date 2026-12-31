#include <ikizama/core/compiler/attributes.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/suggestions.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

constexpr unsigned NAMED_DECLARATIONS =
    static_cast<unsigned>(AttributeTarget::Function) | static_cast<unsigned>(AttributeTarget::Method) |
    static_cast<unsigned>(AttributeTarget::Class) | static_cast<unsigned>(AttributeTarget::Field) |
    static_cast<unsigned>(AttributeTarget::Enum) | static_cast<unsigned>(AttributeTarget::EnumValue) |
    static_cast<unsigned>(AttributeTarget::Variable) | static_cast<unsigned>(AttributeTarget::Constant) |
    static_cast<unsigned>(AttributeTarget::TypeAlias);

std::string quoted(const std::string& text)
{
    return "`" + text + "`";
}

// `#[deprecated]` as written, for the labels.
std::string written(const Attribute& attribute)
{
    return quoted("#[" + attribute.fullName() + "]");
}

// How an argument of the kind is written, for the messages.
std::string example(AttributeDefinition::Parameter::Kind kind)
{
    switch (kind) {
        case AttributeDefinition::Parameter::Kind::String:
            return "\"...\"";
        case AttributeDefinition::Parameter::Kind::Name:
            return "name";
        case AttributeDefinition::Parameter::Kind::Int:
            return "0";
        case AttributeDefinition::Parameter::Kind::Real:
            return "0.0";
        case AttributeDefinition::Parameter::Kind::Bool:
            return "true";
    }

    return "...";
}

// "a string", "an int", ...
std::string kindName(AttributeDefinition::Parameter::Kind kind)
{
    switch (kind) {
        case AttributeDefinition::Parameter::Kind::String:
            return "a string";
        case AttributeDefinition::Parameter::Kind::Name:
            return "a name";
        case AttributeDefinition::Parameter::Kind::Int:
            return "an int";
        case AttributeDefinition::Parameter::Kind::Real:
            return "a number";
        case AttributeDefinition::Parameter::Kind::Bool:
            return "`true` or `false`";
    }

    return "a value";
}

// Whether the token is a value of the kind.
bool isOfKind(const Token& value, AttributeDefinition::Parameter::Kind kind)
{
    switch (kind) {
        case AttributeDefinition::Parameter::Kind::String:
            return value.type() == Token::TokenType::STRING;
        case AttributeDefinition::Parameter::Kind::Name:
            return value.type() == Token::TokenType::IDENTIFIER;
        case AttributeDefinition::Parameter::Kind::Int:
            return value.type() == Token::TokenType::NUMBER && value.lexeme().variableType() == VariableType::Int;
        case AttributeDefinition::Parameter::Kind::Real:
            return value.type() == Token::TokenType::NUMBER;
        case AttributeDefinition::Parameter::Kind::Bool:
            return value.type() == Token::TokenType::TRUE || value.type() == Token::TokenType::FALSE;
    }

    return false;
}

// "a function, a method or a class".
std::string targetList(unsigned targets)
{
    std::vector<std::string> names;

    for (unsigned bit = 1; bit <= static_cast<unsigned>(AttributeTarget::Statement); bit <<= 1) {
        if (targets & bit) {
            names.push_back(attributeTargetName(static_cast<AttributeTarget>(bit)));
        }
    }

    std::string text;

    for (std::size_t i = 0; i < names.size(); ++i) {
        text += (i == 0 ? "" : i + 1 == names.size() ? " or " : ", ") + names[i];
    }

    return text;
}

} // namespace

std::string ikizama::core::compiler::attributeTargetName(AttributeTarget target)
{
    switch (target) {
        case AttributeTarget::Function:
            return "a function";
        case AttributeTarget::Method:
            return "a method";
        case AttributeTarget::Class:
            return "a class";
        case AttributeTarget::Field:
            return "a field";
        case AttributeTarget::Enum:
            return "an enum";
        case AttributeTarget::EnumValue:
            return "a value of an enum";
        case AttributeTarget::Variable:
            return "a variable";
        case AttributeTarget::Constant:
            return "a constant";
        case AttributeTarget::TypeAlias:
            return "a type alias";
        case AttributeTarget::Statement:
            return "a statement";
    }

    return "a declaration";
}

const std::vector<AttributeDefinition>& ikizama::core::compiler::knownAttributes()
{
    static const std::vector<AttributeDefinition> attributes{
        {"deprecated",
         "Marks a declaration as deprecated: every use of it is a warning (W0009). `#[deprecated(\"use area\")]`, "
         "`#[deprecated(note = \"use area\", since = \"1.2\")]`.",
         NAMED_DECLARATIONS,
         {{"note", AttributeDefinition::Parameter::Kind::String, true},
          {"since", AttributeDefinition::Parameter::Kind::String, false}}},
        {"derive",
         "Makes a class satisfy constraints with methods generated from its fields: `equals` (`equatable`), `compare` "
         "(`ordered`, field by field in their order), `hash` (`key`, its fields `const`), `toString` (`printable`, "
         "`Point(x: 1, y: 2)`). `#[derive(equatable, key)]`.",
         static_cast<unsigned>(AttributeTarget::Class),
         {},
         {{"equatable", "`equals(other) : bool` from the fields: `==` compares the values of the fields."},
          {"ordered", "`compare(other) : int` from the fields, in their order: `<`, `math::max`; also `equatable`."},
          {"key", "`hash() : int` from the fields, all `const`: the instances are keys of maps; also `equatable`."},
          {"printable", "`toString() : string` from the fields, `Point(x: 1, y: 2)`: `println`, `$\"{p}\"`."},
          {"json",
           "`toJson() : json::Value` and `static fromJson(value : json::Value) : C | error` from the fields, by their "
           "names."}}},
        {"implements",
         "Makes a class satisfy constraints with the methods it writes: `equals(other : C) : bool` (`equatable`), "
         "`compare(other : C) : int` (`ordered`), `hash() : int` (`key`), `toString() : string` (`printable`). "
         "`#[implements(printable)]`. Also the arithmetic operators with the methods `add`, `subtract`, `multiply`, "
         "`divide`, `remainder` (`a + b` is `a.add(b)`; `addRight`... for `2.0 * v`) and `negate` (`-v`). "
         "`#[implements(add, negate)]`.",
         static_cast<unsigned>(AttributeTarget::Class),
         {},
         {{"equatable", "The class writes `equals(other : C) : bool`: `==` calls it."},
          {"ordered", "The class writes `compare(other : C) : int` (and `equals`): `<` calls it."},
          {"key", "The class writes `hash() : int` (and `equals`): its instances are keys of maps."},
          {"printable", "The class writes `toString() : string`: `println` and `$\"{x}\"` call it."},
          {"add",
           "The class writes `add(other) : R` (`a + b`) and/or `addRight(other) : R` (`x + a`), with overloads."},
          {"subtract",
           "The class writes `subtract(other) : R` (`a - b`) and/or `subtractRight(other) : R` (`x - a`), with "
           "overloads."},
          {"multiply",
           "The class writes `multiply(other) : R` (`a * b`) and/or `multiplyRight(other) : R` (`x * a`), with "
           "overloads."},
          {"divide",
           "The class writes `divide(other) : R` (`a / b`) and/or `divideRight(other) : R` (`x / a`), with overloads."},
          {"remainder",
           "The class writes `remainder(other) : R` (`a % b`) and/or `remainderRight(other) : R` (`x % a`), with "
           "overloads."},
          {"negate", "The class writes `negate() : R`: `-a` calls it."}}},
        {"test",
         "Marks a function as a test, run by `ikizama-dev test`: declared at the top level or in a namespace, "
         "without parameters, returning `none` or `error?` (an error returned fails the test). `#[test]`, "
         "`#[test(\"adds two numbers\")]` (the name shown).",
         static_cast<unsigned>(AttributeTarget::Function),
         {{"name", AttributeDefinition::Parameter::Kind::String, true}}},
        {"container",
         "On a component: the objects written in an instance of it go into the object of its tree with this "
         "`id`, which is also their `parent`. `#[container(content)]`.",
         static_cast<unsigned>(AttributeTarget::Class),
         {{"id", AttributeDefinition::Parameter::Kind::Name, true, true}}},
        {"input",
         "On a property of a component: the value that the user changes through the component. What the component "
         "itself writes does not break the binding that the property was given. `#[input] property checked : bool = "
         "false;`.",
         static_cast<unsigned>(AttributeTarget::Field),
         {}},
    };
    return attributes;
}

AttributeDefinition AttributeDefinition::fromNative(const NativeAttribute& attribute, const std::string& module)
{
    AttributeDefinition definition;
    definition.name = module + "::" + attribute.name;
    definition.description = attribute.description;
    definition.targets = attribute.targets;

    for (const auto& parameter : attribute.parameters) {
        Parameter converted;
        converted.name = parameter.name;
        converted.positional = parameter.positional;
        converted.required = parameter.required;

        switch (parameter.kind) {
            case NativeAttribute::Parameter::Kind::String:
                converted.kind = Parameter::Kind::String;
                break;
            case NativeAttribute::Parameter::Kind::Name:
                converted.kind = Parameter::Kind::Name;
                break;
            case NativeAttribute::Parameter::Kind::Int:
                converted.kind = Parameter::Kind::Int;
                break;
            case NativeAttribute::Parameter::Kind::Real:
                converted.kind = Parameter::Kind::Real;
                break;
            case NativeAttribute::Parameter::Kind::Bool:
                converted.kind = Parameter::Kind::Bool;
                break;
        }

        definition.parameters.push_back(std::move(converted));
    }

    return definition;
}

const AttributeDefinition* ikizama::core::compiler::findAttribute(const std::string& name)
{
    const auto& attributes = knownAttributes();
    const auto it = std::find_if(attributes.begin(), attributes.end(), [&name](const AttributeDefinition& attribute) {
        return attribute.name == name;
    });
    return it == attributes.end() ? nullptr : &*it;
}

std::map<std::string, AttributeArguments> ikizama::core::compiler::checkAttributes(
    const Attributes& attributes,
    AttributeTarget target,
    DiagnosticBag& diagnostics,
    const ModuleAttributes* moduleAttributes)
{
    std::map<std::string, AttributeArguments> result;
    std::map<std::string, const Attribute*> seen;

    for (const auto& attribute : attributes) {
        const auto writtenName = attribute.fullName();
        const AttributeDefinition* definition = nullptr;

        if (attribute.qualifier.empty()) {
            definition = findAttribute(writtenName);
        }
        else if (moduleAttributes) {
            const auto it = moduleAttributes->find(writtenName);
            definition = it != moduleAttributes->end() ? &it->second : nullptr;
        }

        if (!definition && !attribute.qualifier.empty()) {
            // T78a: an attribute of a module.
            const auto module = writtenName.substr(0, writtenName.rfind("::"));
            auto diagnostic = Diagnostic::error("E0242", "unknown attribute " + quoted(writtenName));
            diagnostic.primary = Label::at(attribute.nameSpan(), "not an attribute of an imported module");
            std::vector<std::string> names;
            bool imported = false;

            if (moduleAttributes) {
                for (const auto& [known, unused] : *moduleAttributes) {
                    names.push_back(known);
                    imported = imported || known.starts_with(module + "::");
                }
            }

            if (!semantic::suggestName(diagnostic, writtenName, names) && !imported) {
                diagnostic.notes.push_back(
                    "the attributes of a native module are written where the module is imported "
                    "(`import " +
                    module + ";`), qualified by its name");
            }

            diagnostics.add(std::move(diagnostic));
            continue;
        }

        const auto name = definition ? definition->name : writtenName;

        if (!definition) {
            auto diagnostic = Diagnostic::error("E0242", "unknown attribute " + quoted(name));
            diagnostic.primary = Label::at(attribute.name->span(), "not an attribute of the language");
            std::vector<std::string> names;

            for (const auto& known : knownAttributes()) {
                names.push_back(known.name);
            }

            if (!semantic::suggestName(diagnostic, name, names)) {
                diagnostic.notes.push_back("the attributes are: " + [&names] {
                    std::string text;

                    for (const auto& known : names) {
                        text += (text.empty() ? "" : ", ") + quoted(known);
                    }

                    return text;
                }());
            }

            diagnostics.add(std::move(diagnostic));
            continue;
        }

        if (!(definition->targets & static_cast<unsigned>(target))) {
            auto diagnostic = Diagnostic::error(
                "E0243",
                "the attribute " + written(attribute) + " cannot be written before " + attributeTargetName(target));
            diagnostic.primary = Label::at(attribute.span, "not allowed here");
            diagnostic.notes.push_back(written(attribute) + " can be written before " +
                                       targetList(definition->targets));
            diagnostics.add(std::move(diagnostic));
            continue;
        }

        if (const auto previous = seen.find(name); previous != seen.end()) {
            auto diagnostic = Diagnostic::error("E0245", "the attribute " + written(attribute) + " is written twice");
            diagnostic.primary = Label::at(attribute.span, "again");
            diagnostic.secondary.push_back(Label::at(previous->second->span, "already here"));
            diagnostics.add(std::move(diagnostic));
            continue;
        }

        seen[name] = &attribute;

        // The arguments: the positional ones first, in the order of the parameters, then by name.
        AttributeArguments arguments;
        bool valid = true;
        std::size_t position = 0;
        const auto wrong = [&](const Span& span, std::string message, std::string label) {
            auto diagnostic = Diagnostic::error("E0244", std::move(message));
            diagnostic.primary = Label::at(span, std::move(label));
            std::string usage;
            bool required = false;

            for (const auto& parameter : definition->parameters) {
                usage += (usage.empty() ? "" : ", ") + parameter.name + " = " + example(parameter.kind);
                required = required || parameter.required;
            }

            std::string requiredNames;

            for (const auto& parameter : definition->parameters) {
                if (parameter.required) {
                    requiredNames += (requiredNames.empty() ? "" : ", ") + quoted(parameter.name);
                }
            }

            diagnostic.notes.push_back(
                usage.empty() ? written(attribute) + " has no arguments"
                : required
                    ? "the arguments of " + written(attribute) + ": `" + usage + "` (required: " + requiredNames + ")"
                    : "the arguments of " + written(attribute) + " (all optional): `" + usage + "`");
            diagnostics.add(std::move(diagnostic));
            valid = false;
        };

        // T34c: a list of names.
        if (!definition->names.empty()) {
            std::string allowed;
            std::vector<std::string> names;

            for (const auto& known : definition->names) {
                allowed += (allowed.empty() ? "" : ", ") + quoted(known.name);
                names.push_back(known.name);
            }

            const auto wrongName =
                [&](const Span& span, std::string message, std::string label, std::optional<Fix> fix = {}) {
                    auto diagnostic = Diagnostic::error("E0244", std::move(message));
                    diagnostic.primary = Label::at(span, std::move(label));
                    diagnostic.notes.push_back("the arguments of " + written(attribute) + " are one or more of " +
                                               allowed);

                    if (fix) {
                        diagnostic.fixes.push_back(std::move(*fix));
                    }

                    diagnostics.add(std::move(diagnostic));
                    valid = false;
                };

            if (attribute.arguments.empty()) {
                wrongName(attribute.span,
                          written(attribute) + " needs at least one argument",
                          "write `#[" + name + "(" + names.front() + ")]`");
            }

            for (const auto& argument : attribute.arguments) {
                const auto value = argument.value->lexeme().toString();
                if (argument.name) {
                    wrongName(argument.name->span(),
                              "the arguments of " + written(attribute) + " have no names",
                              "write only the name of a constraint");
                }
                else if (argument.value->type() != Token::TokenType::IDENTIFIER ||
                         std::find(names.begin(), names.end(), value) == names.end()) {
                    auto label = std::string("not one of them");
                    std::optional<Fix> fix;

                    if (argument.value->type() == Token::TokenType::IDENTIFIER) {
                        if (const auto suggestion = closestSuggestion(value, names)) {
                            label = "did you mean " + quoted(suggestion->name) + "?";
                            fix = Fix::replace("change to " + quoted(suggestion->name),
                                               argument.value->span(),
                                               value,
                                               suggestion->name,
                                               suggestion->certain ? Fix::Safety::Safe : Fix::Safety::Maybe);
                        }
                    }

                    wrongName(
                        argument.value->span(),
                        quoted(argument.value->lexeme().toString()) + " is not an argument of " + written(attribute),
                        label,
                        std::move(fix));
                }
                else if (arguments.contains(value)) {
                    wrongName(
                        argument.value->span(), quoted(value) + " is written twice in " + written(attribute), "again");
                }
                else {
                    arguments[value] = "";
                }
            }

            if (valid) {
                result[name] = std::move(arguments);
            }

            continue;
        }

        if (attribute.parentheses && attribute.arguments.empty() && definition->parameters.empty()) {
            wrong(attribute.span, written(attribute) + " has no arguments", "write it without parentheses");
        }

        for (const auto& argument : attribute.arguments) {
            const AttributeDefinition::Parameter* parameter = nullptr;

            if (argument.name) {
                const auto argumentName = argument.name->lexeme().toString();

                for (const auto& candidate : definition->parameters) {
                    if (candidate.name == argumentName) {
                        parameter = &candidate;
                    }
                }

                if (!parameter) {
                    wrong(argument.name->span(),
                          written(attribute) + " has no argument " + quoted(argumentName),
                          "unknown argument");
                    continue;
                }
            }
            else {
                // The next positional parameter.
                while (position < definition->parameters.size() && !definition->parameters[position].positional) {
                    ++position;
                }

                if (position >= definition->parameters.size()) {
                    wrong(argument.value->span(),
                          "too many arguments for " + written(attribute),
                          definition->parameters.empty() ? "it has no arguments" : "write it with its name");
                    continue;
                }

                parameter = &definition->parameters[position++];
            }

            if (arguments.contains(parameter->name)) {
                wrong(argument.value->span(),
                      "the argument " + quoted(parameter->name) + " of " + written(attribute) + " is given twice",
                      "again");
                continue;
            }

            if (!isOfKind(*argument.value, parameter->kind)) {
                wrong(argument.value->span(),
                      "the argument " + quoted(parameter->name) + " of " + written(attribute) + " is " +
                          kindName(parameter->kind),
                      "expected " + kindName(parameter->kind));
                continue;
            }

            arguments[parameter->name] = argument.value->lexeme().toString();
        }

        // T78a: the required arguments.
        for (const auto& parameter : definition->parameters) {
            if (parameter.required && valid && !arguments.contains(parameter.name)) {
                wrong(attribute.span,
                      "the argument " + quoted(parameter.name) + " of " + written(attribute) + " is required",
                      "without " + quoted(parameter.name));
            }
        }

        if (valid) {
            result[name] = std::move(arguments);
        }
    }

    return result;
}

std::string Deprecation::describe() const
{
    std::string text = "deprecated";

    if (!since.empty()) {
        text += " since " + since;
    }

    if (!note.empty()) {
        text += ": " + note;
    }

    return text;
}

const Deprecation* Deprecations::find(const Token* name) const
{
    const auto it = m_byName.find(name);
    return it == m_byName.end() ? nullptr : &it->second;
}

void Deprecations::use(const Token& at, const Token* name, DiagnosticBag& diagnostics) const
{
    const auto* deprecation = find(name);

    if (!deprecation) {
        return;
    }

    const auto& span = at.span();

    if (deprecation->declaration && deprecation->declaration->fileId == span.fileId &&
        deprecation->declaration->start <= span.start && span.end <= deprecation->declaration->end) {
        return;
    }

    if (!m_warned.insert({span.fileId, span.start}).second) {
        return;
    }

    auto diagnostic = Diagnostic::warning("W0009", "use of the deprecated " + deprecation->what);
    diagnostic.primary = Label::at(span, deprecation->note.empty() ? "deprecated" : deprecation->note);

    if (deprecation->attribute) {
        diagnostic.secondary.push_back(Label::at(*deprecation->attribute, "deprecated here"));
    }

    if (!deprecation->since.empty() || deprecation->note.empty()) {
        diagnostic.notes.push_back(deprecation->what + " is " + deprecation->describe());
    }

    diagnostics.add(std::move(diagnostic));
}
