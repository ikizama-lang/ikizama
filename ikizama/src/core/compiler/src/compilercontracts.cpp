// Compiler: the constraints that a class satisfies (T34c: `#[derive]`, `#[implements]`), the operators (T34d).
#include <ikizama/core/compiler/compiler.h>
#include <ikizama/core/compiler/exprutils.h>
#include "classsupport.h"

#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/token.h>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using exprutils::defaultValue;
using semantic::nameOf;
using semantic::quoted;

namespace {

// T34c: the method of each constraint of the classes.
struct Contract
{
    const char* constraint;
    const char* method;
    // Takes `other` (of the class).
    bool other;
    VariableType returns;
    DeriveOperation operation;
};

constexpr Contract CONTRACTS[] = {
    {"equatable", "equals", true, VariableType::Bool, DeriveOperation::Equals},
    {"ordered", "compare", true, VariableType::Int, DeriveOperation::Compare},
    {"key", "hash", false, VariableType::Int, DeriveOperation::Hash},
    {"printable", "toString", false, VariableType::String, DeriveOperation::Text},
};

// T34d: `+` for `add`, ...
std::string operatorText(const OperatorContract& contract)
{
    switch (contract.constraint) {
        case TypeConstraint::Add:
            return "+";
        case TypeConstraint::Subtract:
        case TypeConstraint::Negate:
            return "-";
        case TypeConstraint::Multiply:
            return "*";
        case TypeConstraint::Divide:
            return "/";
        default:
            return "%";
    }
}

} // namespace

std::optional<std::size_t> Compiler::operatorSlot(const ClassInfo& klass, const OperatorContract& contract) const
{
    // The first overload (the one of the class nearest to the root) whose operand takes an instance: the same index in
    // every subclass.
    for (const auto slot : klass.overloadSlots(contract.name)) {
        const auto* declaration = klass.vtable[slot].declaration;

        if (!declaration || !declaration->typeParameters().empty()) {
            continue;
        }

        auto parameters = methodParameters(*declaration);

        // T35: an inherited method of a generic class, as this class sees it.
        if (const auto view = klass.type.asClass(declaration->methodOf())) {
            for (auto& parameter : parameters) {
                parameter = parameter.substituted(view->typeBindings());
            }
        }

        if (contract.constraint == TypeConstraint::Negate
                ? parameters.empty()
                : parameters.size() == 1 && isAssignable(parameters[0], klass.type)) {
            return slot;
        }
    }

    return std::nullopt;
}

void Compiler::resolveOperators(ClassInfo& klass)
{
    if (klass.host) {
        return;
    }

    // A type parameter with the constraint of an operator takes the class when its method takes an instance of the
    // class and returns one (`'T + 'T` is a `'T`).
    for (const auto& contract : OPERATOR_CONTRACTS) {
        bool self = false;

        if (klass.constraints->operators.contains(contract.constraint)) {
            if (const auto slot = operatorSlot(klass, contract)) {
                const auto* declaration = klass.vtable[*slot].declaration;
                const auto view = declaration ? klass.type.asClass(declaration->methodOf()) : std::nullopt;
                self = declaration && isAssignable(klass.type,
                                                   view ? declaration->returnType().substituted(view->typeBindings())
                                                        : declaration->returnType());
            }
        }

        setOperator(*klass.constraints, contract.constraint, self);
    }
}

void Compiler::declareContracts(ClassInfo& klass,
                                const ClassStmt& classStmt,
                                const AddMethod& addMethod,
                                std::vector<std::shared_ptr<FunDeclarationStmt>>& functions)
{
    // T34c: the constraints written in `#[derive(...)]` and `#[implements(...)]` (checkAttributes() reported the wrong
    // ones), each once; a constraint in both is reported here.
    for (const auto& attribute : classStmt.attributes()) {
        const auto attributeName = nameOf(attribute.name);

        if (attributeName != "derive" && attributeName != "implements") {
            continue;
        }

        auto& written = attributeName == "derive" ? klass.derives : klass.implements;
        auto& other = attributeName == "derive" ? klass.implements : klass.derives;

        for (const auto& argument : attribute.arguments) {
            const auto constraint = argument.value->lexeme().toString();

            // T44d: `json` is derived only (checkAttributes() reported it in `implements`): the methods of the module
            // `json`, not a constraint.
            if (constraint == "json") {
                if (attributeName == "derive" && !argument.name &&
                    argument.value->type() == Token::TokenType::IDENTIFIER && !klass.derives.contains("json")) {
                    klass.derives.emplace("json", argument.value);
                    declareJson(klass, argument.value, addMethod, functions);
                }

                continue;
            }

            // T34d: the operators are implemented only (checkAttributes() reported them in `derive`).
            const bool isOperator = operatorContract(constraint) != nullptr;

            if (argument.name || argument.value->type() != Token::TokenType::IDENTIFIER ||
                (isOperator && attributeName == "derive") ||
                (!isOperator && std::none_of(std::begin(CONTRACTS), std::end(CONTRACTS), [&](const Contract& c) {
                    return constraint == c.constraint;
                }))) {
                continue;
            }

            if (const auto previous = other.find(constraint); previous != other.end()) {
                auto diagnostic = Diagnostic::error("E0248",
                                                    "the constraint " + quoted(constraint) + " of " +
                                                        quoted(klass.type) + " is both derived and implemented");
                diagnostic.primary = Label::at(argument.value->span(), "here");
                diagnostic.secondary.push_back(Label::at(previous->second->span(), "and here"));
                diagnostic.help.push_back("keep one: `#[derive(" + constraint +
                                          ")]` generates its method, `#[implements(" + constraint +
                                          ")]` uses the one the class writes");
                report(std::move(diagnostic));
                // The methods written by the class are used.
                klass.derives.erase(constraint);
                klass.implements.try_emplace(constraint, argument.value);
                continue;
            }

            written.try_emplace(constraint, argument.value);
        }
    }

    // `ordered` and `key` need `equatable`: from the same attribute when it is not written (derived when either is
    // derived).
    if (!klass.derives.contains("equatable") && !klass.implements.contains("equatable")) {
        for (auto* set : {&klass.derives, &klass.implements}) {
            for (const char* needs : {"ordered", "key"}) {
                if (const auto it = set->find(needs); it != set->end() && !klass.derives.contains("equatable") &&
                                                      !klass.implements.contains("equatable")) {
                    set->emplace("equatable", it->second);
                }
            }
        }
    }

    // The derived methods, public, at the name of their constraint.
    for (const auto& contract : CONTRACTS) {
        const auto derived = klass.derives.find(contract.constraint);

        if (derived == klass.derives.end()) {
            continue;
        }

        const auto& at = *derived->second;

        if (const auto written = klass.methods.find(contract.method); written != klass.methods.end()) {
            auto diagnostic = Diagnostic::error(
                "E0248",
                "the method " + quoted(contract.method) + " of " + quoted(klass.type) + " is both written and derived");
            diagnostic.primary = Label::at(written->second->name()->span(), "written here");
            diagnostic.secondary.push_back(
                Label::at(at.span(), "derived by `" + std::string(contract.constraint) + "`"));
            diagnostic.help.push_back(std::string("remove the method, or write `#[implements(") + contract.constraint +
                                      ")]` to use it");
            report(std::move(diagnostic));
            continue;
        }

        const auto token = nameToken(contract.method, at.span(), at.line(), at.column());
        auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();

        if (contract.other) {
            parameters->emplace_back(nameToken("other", at.span(), at.line(), at.column()), klass.type);
        }

        auto body = std::make_shared<BlockStmt>(std::make_shared<std::vector<std::shared_ptr<Stmt>>>(),
                                                nameToken("}", at.span(), at.line(), at.column()));
        body->setSpan(at.span());
        klass.methodFlags[contract.method] = ClassInfo::MethodFlags{Function::Visibility::Public, false, false, true};
        const auto before = m_generatedMethods.size();
        addMethod(token, parameters, Type(contract.returns), body, at.span(), std::nullopt, {}, {});

        if (m_generatedMethods.size() > before) {
            m_generatedMethods[before]->setDerived(contract.operation);
        }
    }
}

void Compiler::resolveConstraints()
{
    for (auto& [id, klass] : m_classes) {
        klass.constraintsResolved = false;
    }

    for (auto& [id, klass] : m_classes) {
        resolveConstraints(klass);
    }
}

void Compiler::resolveConstraints(ClassInfo& klass)
{
    if (klass.constraintsResolved || klass.host) {
        return;
    }

    klass.constraintsResolved = true;
    ClassConstraints constraints;

    if (const auto base = m_classes.find(klass.base); !klass.base.empty() && base != m_classes.end()) {
        resolveConstraints(base->second);

        // T78c: the constraints of a class of the host that the class extends, but its operators (the operators of the
        // classes of the program are their methods).
        if (const auto* host = base->second.host) {
            constraints = host->constraints();
            constraints.operators = {};
        }
        else {
            constraints = *base->second.constraints;
        }
    }

    for (const auto* set : {&klass.derives, &klass.implements}) {
        for (const auto& [name, token] : *set) {
            constraints.equatable = constraints.equatable || name == "equatable";
            constraints.ordered = constraints.ordered || name == "ordered";
            constraints.key = constraints.key || name == "key";
            constraints.printable = constraints.printable || name == "printable";

            // T34d.
            if (const auto* contract = operatorContract(name)) {
                constraints.operators.insert(contract->constraint);
            }
        }
    }

    // T34d: the flags of the operators are set by resolveOperators(), once the table is complete.
    for (const auto& contract : OPERATOR_CONTRACTS) {
        setOperator(constraints, contract.constraint, false);
    }

    *klass.constraints = constraints;
}

void Compiler::checkContracts(const ClassInfo& klass)
{
    if (!klass.declaration) {
        return;
    }

    const auto shown = quoted(klass.type);

    for (const auto& contract : CONTRACTS) {
        const auto expected = contract.other
                                  ? std::string(contract.method) + "(other : " + klass.type.className() +
                                        ") : " + variableTypeToRawString(contract.returns)
                                  : std::string(contract.method) + "() : " + variableTypeToRawString(contract.returns);

        // The methods written for `#[implements(...)]`, own or inherited.
        if (const auto implemented = klass.implements.find(contract.constraint);
            implemented != klass.implements.end()) {
            const auto index = klass.methodIndex(contract.method);

            if (!index || !klass.vtable[*index].declaration) {
                auto diagnostic =
                    Diagnostic::error("E0247",
                                      "the class " + shown + " implements " + quoted(contract.constraint) +
                                          " but has no method " + quoted(contract.method));
                diagnostic.primary = Label::at(implemented->second->span(), "needs `" + expected + "`");
                diagnostic.help.push_back("write `fun " + expected + " { ... }`, or `#[derive(" + contract.constraint +
                                          ")]` to generate it from the fields");
                report(std::move(diagnostic));
                continue;
            }

            const auto& method = klass.vtable[*index];
            const auto& declaration = *method.declaration;
            const auto parameters = methodParameters(declaration);
            const bool parametersMatch = contract.other ? parameters.size() == 1 && parameters[0].isClass() &&
                                                              klass.isOrDerivesFrom(parameters[0].classId())
                                                        : parameters.empty();
            const bool returnMatches = declaration.returnType() == Type(contract.returns);

            if (!parametersMatch || !returnMatches || declaration.typeParameters().size() > 0) {
                auto diagnostic =
                    Diagnostic::error("E0247",
                                      "the method " + quoted(contract.method) + " of " + shown +
                                          " does not have the type that " + quoted(contract.constraint) + " needs");
                diagnostic.primary = Label::at(declaration.signatureSpan().value_or(declaration.name()->span()),
                                               "of type " + quoted(methodType(declaration)));
                diagnostic.secondary.push_back(Label::at(implemented->second->span(), "implemented here"));
                diagnostic.notes.push_back(
                    quoted(contract.constraint) + " needs `" + expected + "`" +
                    (contract.other ? " (`other` of the class or of one of its base classes)" : ""));
                report(std::move(diagnostic));
                continue;
            }

            if (method.visibility != Function::Visibility::Public) {
                auto diagnostic = Diagnostic::error(
                    "E0247", "the method " + quoted(contract.method) + " of " + shown + " is not public");
                diagnostic.primary = Label::at(declaration.name()->span(),
                                               std::string("`") + contract.constraint + "` needs a public method");
                diagnostic.secondary.push_back(Label::at(implemented->second->span(), "implemented here"));
                diagnostic.help.push_back("remove `private` or `protected`");
                report(std::move(diagnostic));
            }
        }

        // The fields of a derived constraint.
        const auto derived = klass.derives.find(contract.constraint);

        if (derived == klass.derives.end()) {
            continue;
        }

        const auto constraint = *typeConstraintNamed(contract.constraint);

        for (const auto& field : klass.fields) {
            if (!field.type) {
                continue;
            }

            const bool own = field.owner == klass.id;
            const auto at = own && field.token ? field.token->span() : derived->second->span();
            const auto fieldName = quoted(field.name);

            // T78c: the part of the host is compared, hashed and printed by the methods of the class of the host.
            if (field.name == HOST_FIELD) {
                if (!satisfies(*field.type, constraint)) {
                    auto diagnostic = Diagnostic::error("E0249",
                                                        "cannot derive " + quoted(contract.constraint) + " for " +
                                                            shown + ": its class of the host " + quoted(*field.type) +
                                                            " is not " + contract.constraint);
                    diagnostic.primary = Label::at(derived->second->span(), "derived here");
                    diagnostic.notes.push_back(std::string("the derived `") + contract.method +
                                               "` uses the data of the host too, through the methods of its class");
                    diagnostic.help.push_back(std::string("write the method and `#[implements(") + contract.constraint +
                                              ")]` instead");
                    report(std::move(diagnostic));
                }

                continue;
            }

            if (!satisfies(*field.type, constraint)) {
                auto diagnostic = Diagnostic::error("E0249",
                                                    "cannot derive " + quoted(contract.constraint) + " for " + shown +
                                                        ": its field " + fieldName + " of type " + quoted(*field.type) +
                                                        " is not " + contract.constraint);
                diagnostic.primary = Label::at(at,
                                               own ? "of type " + quoted(*field.type)
                                                   : "inherited from " + quoted(Type::shownClassName(field.owner)));
                if (own) {
                    diagnostic.secondary.push_back(Label::at(derived->second->span(), "derived here"));
                }

                diagnostic.notes.push_back(std::string("the derived `") + contract.method +
                                           "` uses every field of the class");
                diagnostic.help.push_back(std::string("write the method and `#[implements(") + contract.constraint +
                                          ")]` instead");
                report(std::move(diagnostic));
            }
            else if (constraint == TypeConstraint::Key && !field.isConst) {
                auto diagnostic = Diagnostic::error(
                    "E0249", "cannot derive `key` for " + shown + ": its field " + fieldName + " is not `const`");
                diagnostic.primary = Label::at(
                    at, own ? "it can change" : "inherited from " + quoted(Type::shownClassName(field.owner)));
                if (own) {
                    diagnostic.secondary.push_back(Label::at(derived->second->span(), "derived here"));
                }

                diagnostic.notes.push_back(
                    "a key that changes inside a map is never found again: the fields of a derived key are `const`");
                diagnostic.help.push_back("declare it `const " + field.name +
                                          " : ...`, or write `hash` and "
                                          "`#[implements(key)]`");
                report(std::move(diagnostic));
            }
        }
    }

    // A derived `compare` or `hash` agrees with the derived `equals` only.
    if (const auto equals = klass.implements.find("equatable"); equals != klass.implements.end()) {
        for (const char* needs : {"ordered", "key"}) {
            if (const auto derived = klass.derives.find(needs); derived != klass.derives.end()) {
                auto diagnostic = Diagnostic::error(
                    "E0248", "the derived " + quoted(needs) + " of " + shown + " needs a derived `equatable`");
                diagnostic.primary = Label::at(derived->second->span(), "derived from the fields");
                diagnostic.secondary.push_back(Label::at(equals->second->span(), "`equals` written by the class"));
                diagnostic.notes.push_back(std::string("the derived `") +
                                           (std::string(needs) == "ordered" ? "compare" : "hash") +
                                           "` uses every field: it would not agree with an `equals` written by hand");
                diagnostic.help.push_back(std::string("derive `equatable` too, or implement `") + needs + "`");
                report(std::move(diagnostic));
            }
        }
    }

    checkOperators(klass);
}

void Compiler::checkOperators(const ClassInfo& klass)
{
    const auto shown = quoted(klass.type);

    for (const auto& contract : OPERATOR_CONTRACTS) {
        const bool implemented = klass.constraints->operators.contains(contract.constraint);
        const auto written = klass.implements.find(contract.name);
        std::vector<std::size_t> slots = klass.overloadSlots(contract.name);

        if (contract.rightMethod) {
            const auto right = klass.overloadSlots(contract.rightMethod);
            slots.insert(slots.end(), right.begin(), right.end());
        }

        const bool negate = contract.constraint == TypeConstraint::Negate;
        const std::string methods =
            negate ? "`negate`" : std::string("`") + contract.name + "` or `" + contract.rightMethod + "`";

        // Overloads only for the operators that the class implements (written here or inherited).
        if (!implemented || negate) {
            for (const auto* name : {contract.name, contract.rightMethod}) {
                if (!name) {
                    continue;
                }

                const auto own = klass.overloadSlots(name);

                if (own.size() < 2) {
                    continue;
                }

                for (std::size_t i = 1; i < own.size(); ++i) {
                    const auto* declaration = klass.vtable[own[i]].declaration;

                    if (!declaration || klass.vtable[own[i]].implementedBy != klass.id) {
                        continue;
                    }

                    const auto* first = klass.vtable[own[0]].declaration;
                    auto diagnostic = Diagnostic::error(
                        "E0201", "name " + quoted(std::string(name)) + " is already defined in this scope");
                    diagnostic.primary = Label::at(declaration->name()->span(), "redefined here");

                    if (first && m_classes.at(klass.vtable[own[0]].implementedBy).declaration) {
                        diagnostic.secondary.push_back(Label::at(first->name()->span(), "first defined here"));
                    }

                    diagnostic.notes.push_back(
                        negate ? std::string("`negate` takes no operand: it has one method")
                               : "a method has overloads only when it is the method of an operator that the class "
                                 "implements");
                    if (!negate) {
                        diagnostic.help.push_back(std::string("write `#[implements(") + contract.name +
                                                  ")]` before the class, or rename the method");
                    }

                    report(std::move(diagnostic));
                }
            }
        }

        if (!implemented) {
            continue;
        }

        if (written != klass.implements.end() && slots.empty()) {
            auto diagnostic = Diagnostic::error(
                "E0247",
                "the class " + shown + " implements " + quoted(contract.name) + " but has no method " + methods);
            diagnostic.primary = Label::at(written->second->span(),
                                           negate ? std::string("needs `negate() : ") + klass.type.className() + "`"
                                                  : std::string("needs `") + contract.name + "(other : ...) : ...`");
            diagnostic.notes.push_back(negate ? std::string("`-v` calls `v.negate()`")
                                              : std::string("`a ") + operatorText(contract) + " b` calls `a." +
                                                    contract.name + "(b)`; `x " + operatorText(contract) +
                                                    " a`, with `x` of a type that has no `" + operatorText(contract) +
                                                    "` for `a`, calls `a." + contract.rightMethod + "(x)`");
            report(std::move(diagnostic));
            continue;
        }

        // The methods of the class (the inherited ones were checked with their class).
        std::vector<std::pair<std::vector<Type>, const FunDeclarationStmt*>> seen;

        for (const auto slot : slots) {
            const auto& method = klass.vtable[slot];

            if (!method.declaration || method.implementedBy != klass.id) {
                continue;
            }

            const auto& declaration = *method.declaration;
            const auto parameters = methodParameters(declaration);
            const bool returnsValue =
                declaration.returnType().kind() != VariableType::None || declaration.returnType().isUnion();
            const auto wrongType = [&](const std::string& needs) {
                auto diagnostic =
                    Diagnostic::error("E0247",
                                      "the method " + quoted(writtenMethodName(method.name)) + " of " + shown +
                                          " does not have the type that " + quoted(contract.name) + " needs");
                diagnostic.primary = Label::at(declaration.signatureSpan().value_or(declaration.name()->span()),
                                               "of type " + quoted(methodType(declaration)));
                if (written != klass.implements.end()) {
                    diagnostic.secondary.push_back(Label::at(written->second->span(), "implemented here"));
                }

                diagnostic.notes.push_back(needs);
                report(std::move(diagnostic));
            };

            if (!declaration.typeParameters().empty()) {
                wrongType("the method of an operator is not generic");
            }
            else if (negate ? !parameters.empty() : parameters.size() != 1) {
                wrongType(negate ? "`negate` takes no parameter: `fun negate() : " + klass.type.className() + "`"
                                 : "the method of an operator takes one parameter, its other operand: `fun " +
                                       writtenMethodName(method.name) + "(other : ...) : ...`");
            }
            else if (!returnsValue) {
                wrongType("the method of an operator returns a value: its result");
            }
            else if (method.visibility != Function::Visibility::Public) {
                auto diagnostic = Diagnostic::error(
                    "E0247",
                    "the method " + quoted(writtenMethodName(method.name)) + " of " + shown + " is not public");
                diagnostic.primary =
                    Label::at(declaration.name()->span(), std::string("`") + contract.name + "` needs a public method");
                if (written != klass.implements.end()) {
                    diagnostic.secondary.push_back(Label::at(written->second->span(), "implemented here"));
                }

                diagnostic.help.push_back("remove `private` or `protected`");
                report(std::move(diagnostic));
            }
            else if (declaration.hasDefaults()) {
                wrongType("the method of an operator has no default values");
            }
            else {
                // Two overloads with the same operand.
                const auto name = writtenMethodName(method.name);
                const auto same = std::find_if(seen.begin(), seen.end(), [&](const auto& other) {
                    return other.first == parameters && writtenMethodName(nameOf(other.second->name())) == name;
                });

                if (same != seen.end()) {
                    auto diagnostic =
                        Diagnostic::error("E0201", "name " + quoted(name) + " is already defined in this scope");
                    diagnostic.primary = Label::at(declaration.name()->span(), "redefined here");
                    diagnostic.secondary.push_back(Label::at(same->second->name()->span(), "first defined here"));
                    diagnostic.notes.push_back("the overloads of an operator method take operands of different types");
                    report(std::move(diagnostic));
                }
                else {
                    seen.emplace_back(parameters, &declaration);
                }
            }
        }
    }
}
