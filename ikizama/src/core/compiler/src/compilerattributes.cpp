// T34b: the attributes of the declarations (attributes.h).
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/exprutils.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

// The span of what the attributes are written before, from the first attribute to the end of the declaration.
Span declarationSpan(const Attributes& attributes, const Span& declaration)
{
    return Span{attributes.front().span.start, declaration.end, declaration.fileId};
}

} // namespace

void Compiler::deprecate(const Token* name, Deprecation deprecation)
{
    if (m_recorder) {
        m_recorder->deprecated(name, deprecation);
    }

    m_deprecations.add(name, std::move(deprecation));
}

void Compiler::checkAttributes(const std::vector<std::shared_ptr<Stmt>>& statements)
{
    for (const auto& stmt : statements) {
        if (stmt) {
            checkAttributes(*stmt);
        }
    }
}

void Compiler::checkAttributes(const Stmt& stmt)
{
    // T56: the statements in the bodies of the anonymous functions of the statement.
    std::function<void(const FunctionExpr&)> anonymous = [&](const FunctionExpr& function) {
        ++m_attributeNesting;

        if (function.isShort()) {
            exprutils::forEachFunction(*function.expression(), anonymous);
        }
        else if (function.declaration()->body()) {
            checkAttributes(*function.declaration()->body());
        }

        --m_attributeNesting;
    };
    exprutils::forEachFunction(stmt, anonymous);

    // The attributes of one declaration: checked, and its deprecation recorded under the token of its name.
    const auto declare = [this](const Attributes& attributes,
                                AttributeTarget target,
                                const std::shared_ptr<Token>& name,
                                const std::string& what,
                                const Span& span) -> std::map<std::string, AttributeArguments> {
        if (attributes.empty()) {
            return {};
        }

        if (m_recorder) {
            for (const auto& attribute : attributes) {
                const auto it = m_moduleAttributes.find(attribute.fullName());
                m_recorder->attribute(attribute, it != m_moduleAttributes.end() ? &it->second : nullptr);
            }
        }

        const auto valid =
            ::ikizama::core::compiler::checkAttributes(attributes, target, *m_diagnostics, &m_moduleAttributes);
        // T78a: the attributes of the modules, kept for the exports (and the tools).
        if (name) {
            for (const auto& [attributeName, arguments] : valid) {
                if (attributeName.find("::") == std::string::npos) {
                    continue;
                }

                Function::Attribute kept{attributeName, {}};

                for (const auto& [parameter, value] : arguments) {
                    kept.arguments.emplace_back(parameter, value);
                }

                m_moduleAttributeValues[name.get()].push_back(std::move(kept));
            }
        }

        if (const auto deprecated = valid.find("deprecated"); deprecated != valid.end() && name) {
            const auto& arguments = deprecated->second;
            Deprecation deprecation;
            deprecation.what = what;

            if (const auto note = arguments.find("note"); note != arguments.end()) {
                deprecation.note = note->second;
            }

            if (const auto since = arguments.find("since"); since != arguments.end()) {
                deprecation.since = since->second;
            }

            deprecation.declaration = declarationSpan(attributes, span);

            for (const auto& attribute : attributes) {
                if (attribute.name->lexeme().toString() == "deprecated") {
                    deprecation.attribute = attribute.span;
                }
            }

            deprecate(name.get(), std::move(deprecation));
        }

        return valid;
    };
    const auto quoted = [](const std::string& text) {
        return "`" + text + "`";
    };
    // U21: `#[container]` and `#[input]` are of the components and of their properties only.
    const auto onlyOfComponents = [this](const Attributes& attributes, const char* name, const std::string& where) {
        for (const auto& attribute : attributes) {
            if (attribute.fullName() == name) {
                auto diagnostic = Diagnostic::error(
                    "E0243", "the attribute `#[" + std::string(name) + "]` cannot be written before " + where);
                diagnostic.primary = Label::at(attribute.span, "not allowed here");
                diagnostic.notes.push_back(std::string(name) == "container"
                                               ? "`#[container]` is written before a component (of a `.ikui` file)"
                                               : "`#[input]` is written before a property of a component");
                m_diagnostics->add(std::move(diagnostic));
            }
        }
    };
    const auto nameOf = [](const std::shared_ptr<Token>& token) {
        return token->lexeme().toString();
    };
    const auto statements = [this](const std::shared_ptr<Stmt>& nested) {
        if (nested) {
            checkAttributes(*nested);
        }
    };
    // The statements of the body of a function or of a class.
    const auto nested = [&](const std::shared_ptr<Stmt>& body) {
        ++m_attributeNesting;
        statements(body);
        --m_attributeNesting;
    };

    switch (stmt.type()) {
        case Stmt::Type::FunDeclaration: {
            const auto& function = static_cast<const FunDeclarationStmt&>(stmt);
            const auto valid = declare(stmt.attributes(),
                                       AttributeTarget::Function,
                                       function.name(),
                                       "function " + quoted(nameOf(function.name())),
                                       stmt.span());
            // T44f: a test, checked by checkTests() once the types are known.
            if (const auto test = valid.find("test"); test != valid.end() && function.name()) {
                if (m_attributeNesting > 0) {
                    auto diagnostic = Diagnostic::error(
                        "E0253", "the test " + quoted(nameOf(function.name())) + " is not declared at the top level");
                    diagnostic.primary = Label::at(function.name()->span(), "declared inside a function or a block");
                    diagnostic.notes.push_back("a test is a function of the file or of one of its namespaces");
                    m_diagnostics->add(std::move(diagnostic));
                }
                else {
                    const auto name = test->second.find("name");
                    m_tests[function.name().get()] =
                        TestFunction{&function, name != test->second.end() ? name->second : std::string()};
                }
            }

            nested(function.body());
            return;
        }
        case Stmt::Type::VarDeclaration: {
            const auto& variable = static_cast<const VarDeclarationStmt&>(stmt);
            declare(stmt.attributes(),
                    variable.isConstant() ? AttributeTarget::Constant : AttributeTarget::Variable,
                    variable.name(),
                    (variable.isConstant() ? "constant " : "variable ") + quoted(nameOf(variable.name())),
                    stmt.span());
            return;
        }
        case Stmt::Type::Class: {
            const auto& klass = static_cast<const ClassStmt&>(stmt);
            const auto className = nameOf(klass.name());
            declare(stmt.attributes(), AttributeTarget::Class, klass.name(), "class " + quoted(className), stmt.span());
            onlyOfComponents(stmt.attributes(), "container", "a class");

            for (const auto& field : klass.fields()) {
                onlyOfComponents(field.attributes, "input", "a field of a class");
                const auto end = field.initializer ? field.initializer->span().end
                                 : field.typeSpan  ? field.typeSpan->end
                                                   : field.name->span().end;
                // T61: a static member is a variable or a constant of the class.
                declare(field.attributes,
                        field.isStatic() ? (field.constKeyword ? AttributeTarget::Constant : AttributeTarget::Variable)
                                         : AttributeTarget::Field,
                        field.name,
                        field.isStatic() ? (field.constKeyword ? "constant " : "variable ") +
                                               quoted(className + "::" + nameOf(field.name))
                                         : "field " + quoted(className + "." + nameOf(field.name)),
                        Span{field.name->span().start, end, field.name->span().fileId});
            }

            for (const auto& method : klass.methods()) {
                const auto valid =
                    declare(method->attributes(),
                            method->modifiers().staticKeyword ? AttributeTarget::Function : AttributeTarget::Method,
                            method->name(),
                            (nameOf(method->name()) == "init" ? "constructor of " + quoted(className)
                             : method->modifiers().staticKeyword
                                 ? "function " + quoted(className + "::" + nameOf(method->name()))
                                 : "method " + quoted(className + "." + nameOf(method->name()))),
                            method->span());
                // T44f: a static function is not a test.
                if (valid.contains("test")) {
                    auto diagnostic = Diagnostic::error(
                        "E0253",
                        "the test " + quoted(className + "::" + nameOf(method->name())) + " is a function of a class");
                    diagnostic.primary = Label::at(method->name()->span(), "not at the top level or in a namespace");
                    diagnostic.notes.push_back("a test is a function of the file or of one of its namespaces");
                    m_diagnostics->add(std::move(diagnostic));
                }

                nested(method->body());
            }

            return;
        }
        case Stmt::Type::Component: {
            // U18: as a class; the functions in its tree were visited above.
            const auto& component = static_cast<const ComponentStmt&>(stmt);
            const auto componentName = nameOf(component.name());
            declare(stmt.attributes(),
                    AttributeTarget::Class,
                    component.name(),
                    "component " + quoted(componentName),
                    stmt.span());
            for (const auto& property : component.properties) {
                declare(property.attributes,
                        AttributeTarget::Field,
                        property.name,
                        "property " + quoted(componentName + "." + nameOf(property.name)),
                        property.span);
            }

            for (const auto& signal : component.signals) {
                onlyOfComponents(signal.attributes, "input", "a signal");
                declare(signal.attributes,
                        AttributeTarget::Field,
                        signal.name,
                        "signal " + quoted(componentName + "." + nameOf(signal.name)),
                        signal.span);
            }

            for (const auto& field : component.fields) {
                onlyOfComponents(field.attributes, "input", "a field");
                declare(field.attributes,
                        AttributeTarget::Field,
                        field.name,
                        "field " + quoted(componentName + "." + nameOf(field.name)),
                        field.name->span());
            }

            for (const auto& method : component.methods) {
                declare(method->attributes(),
                        AttributeTarget::Method,
                        method->name(),
                        "method " + quoted(componentName + "." + nameOf(method->name())),
                        method->span());
                nested(method->body());
            }

            return;
        }
        case Stmt::Type::Enum: {
            const auto& enumeration = static_cast<const EnumStmt&>(stmt);
            const auto enumName = nameOf(enumeration.name());
            declare(
                stmt.attributes(), AttributeTarget::Enum, enumeration.name(), "enum " + quoted(enumName), stmt.span());
            for (const auto& member : enumeration.members()) {
                declare(member.attributes,
                        AttributeTarget::EnumValue,
                        member.name,
                        "value " + quoted(enumName + "::" + nameOf(member.name)),
                        member.name->span());
            }

            return;
        }
        case Stmt::Type::TypeAlias: {
            const auto& alias = static_cast<const TypeAliasStmt&>(stmt);
            declare(stmt.attributes(),
                    AttributeTarget::TypeAlias,
                    alias.name(),
                    "type alias " + quoted(nameOf(alias.name())),
                    stmt.span());
            return;
        }
        default:
            break;
    }

    // Not a declaration with a name: the attributes are not allowed, the nested statements may have some.
    declare(stmt.attributes(), AttributeTarget::Statement, nullptr, "", stmt.span());

    if (stmt.type() == Stmt::Type::Namespace) {
        if (const auto& members = static_cast<const NamespaceStmt&>(stmt).members()) {
            checkAttributes(*members);
        }

        return;
    }

    // T44f: the declarations of a block are not at the top level.
    ++m_attributeNesting;

    switch (stmt.type()) {
        case Stmt::Type::Block:
            if (const auto& inner = static_cast<const BlockStmt&>(stmt).statements()) {
                checkAttributes(*inner);
            }

            break;
        case Stmt::Type::If: {
            const auto& ifStmt = static_cast<const IfStmt&>(stmt);

            if (ifStmt.ifBranches()) {
                for (const auto& branch : *ifStmt.ifBranches()) {
                    statements(branch.second);
                }
            }

            statements(ifStmt.elseBranch());
            break;
        }
        case Stmt::Type::While: {
            const auto& loop = static_cast<const WhileStmt&>(stmt);
            statements(loop.body());
            statements(loop.elseBranch());
            break;
        }
        case Stmt::Type::For: {
            const auto& loop = static_cast<const ForStmt&>(stmt);
            statements(loop.initializer());
            statements(loop.body());
            statements(loop.elseBranch());
            break;
        }
        case Stmt::Type::Try: {
            const auto& tryStmt = static_cast<const TryStmt&>(stmt);
            statements(tryStmt.body());
            statements(tryStmt.catchBody());
            statements(tryStmt.finallyBody());
            break;
        }
        case Stmt::Type::Match:
            // T32a.
            for (const auto& arm : static_cast<const MatchStmt&>(stmt).arms()) {
                statements(arm.body);
            }

            break;
        default:
            break;
    }

    --m_attributeNesting;
}

void Compiler::checkTests()
{
    // T44f: a test is called by the test runner without arguments, and passes when it returns.
    for (const auto& [token, test] : m_tests) {
        const auto& function = *test.declaration;
        const auto name = "`" + function.name()->lexeme().toString() + "`";
        std::optional<Diagnostic> diagnostic;

        if (function.parameters() && !function.parameters()->empty()) {
            diagnostic = Diagnostic::error("E0253", "the test " + name + " has parameters");
            diagnostic->primary = Label::at(function.signatureSpan().value_or(function.name()->span()),
                                            "called without arguments by the test runner");
        }
        else if (!function.typeParameters().empty()) {
            diagnostic = Diagnostic::error("E0253", "the test " + name + " is generic");
            diagnostic->primary =
                Label::at(function.signatureSpan().value_or(function.name()->span()), "a test has no type parameters");
        }
        else {
            const auto& type = function.returnType();
            const Type none(VariableType::None);
            const auto optionalError = Type::unionOf({none, Type(VariableType::Error)});

            if (!(type == none) && !(type == optionalError)) {
                diagnostic = Diagnostic::error(
                    "E0253", "the test " + name + " returns " + semantic::quoted(type) + ", not `none` or `error?`");
                diagnostic->primary = Label::at(function.returnTypeSpan().value_or(function.name()->span()),
                                                "a test returns nothing, or an error when it fails");
            }
        }

        if (diagnostic) {
            report(std::move(*diagnostic));
        }
    }
}
