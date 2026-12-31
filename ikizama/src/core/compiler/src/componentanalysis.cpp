// U18: the analysis of the components (gui/docs/ikui.md): the names of a component inside it (`count` is `this.count`),
// the steps of its code (ComponentExpr, made by compilercomponents.cpp): the values and the bindings of the properties
// with what they depend on, the handlers of the signals, the children. The classes of the host are known only through
// the protocol of their module (NativeModule::components()).
#include <ikizama/core/compiler/component.h>
#include "componentsupport.h"
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/exprutils.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>

#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;
using ComponentField = Function::ComponentField;

namespace {

// U21: how deep a container can be inside the one of another component.
constexpr int MAXIMUM_CONTAINERS = 64;

} // namespace

const NativeModule* ExpressionAnalyzer::componentsModule() const
{
    return (m_natives ? *m_natives : ::ikizama::core::stdlib::standardLibrary()).componentsModule();
}

const ClassInfo* ExpressionAnalyzer::currentComponent() const
{
    for (auto context = m_context; context; context = context->enclosing) {
        if (context->declaration && !context->declaration->memberOf().empty()) {
            if (!context->declaration->isMethod() || !m_classes) {
                return nullptr;
            }

            const auto it = m_classes->find(context->declaration->memberOf());
            return it != m_classes->end() && it->second.isComponent ? &it->second : nullptr;
        }
    }

    return nullptr;
}

bool ExpressionAnalyzer::isLocalName(const RawString& name) const
{
    std::shared_ptr<const Environment> env = m_env;

    for (auto context = m_context;; context = context->enclosing) {
        for (const auto* scope = env.get(); scope; scope = scope->enclosing().get()) {
            if (scope->prefix().empty() && scope->symbols().contains(name)) {
                return true;
            }

            if (scope->isFunctionBoundary()) {
                break;
            }
        }

        if (!context || !context->declaration || !context->declaration->memberOf().empty()) {
            return false;
        }

        env = context->enclosingEnv;
    }
}

std::shared_ptr<Expr> ExpressionAnalyzer::componentMember(const std::shared_ptr<Token>& name) const
{
    const auto text = nameOf(name);

    if (text == "this" || text.find("::") != std::string::npos) {
        return nullptr;
    }

    const auto* component = currentComponent();

    if (!component || isLocalName(text)) {
        return nullptr;
    }

    const auto index = component->fieldIndex(text);
    const bool field = index && component->fields[*index].owner == component->id;

    if (!field && (text == "init" || !component->methods.contains(text))) {
        return nullptr;
    }

    return placed(std::make_shared<GetExpr>(variable("this", *name), name), name->span());
}

void ExpressionAnalyzer::checkInFieldValue(const std::shared_ptr<Token>& name)
{
    const auto* component = currentComponent();

    if (!component) {
        return;
    }

    const auto& fields = component->fields;
    const auto field = std::find_if(fields.begin(), fields.end(), [&](const ClassInfo::Field& candidate) {
        if (candidate.owner != component->id || candidate.component != Function::ComponentField::None ||
            !candidate.initializer) {
            return false;
        }

        // Also in the functions written in the value, which may be called at once.
        const auto& value = candidate.initializer->span();
        return value.start <= name->span().start && name->span().end <= value.end;
    });

    if (field == fields.end()) {
        return;
    }

    const auto text = nameOf(name);
    const auto used = component->fieldIndex(text);
    const auto kind = used ? fields[*used].component : Function::ComponentField::None;
    const bool plain = used && kind == Function::ComponentField::None;

    if (plain && *used < static_cast<std::size_t>(field - fields.begin())) {
        return;
    }

    const std::string what = !used                                        ? "method"
                             : plain                                      ? "field"
                             : kind == Function::ComponentField::Property ? "property"
                             : kind == Function::ComponentField::Signal   ? "signal"
                                                                          : "object";
    auto diagnostic = Diagnostic::error(
        "E0220",
        "the " + what + " " + quoted(text) + " cannot be used in the value of the field " + quoted(field->name));
    diagnostic.primary = Label::at(name->span(), used ? "it has no value yet" : "the component is not ready yet");
    diagnostic.notes.push_back(
        "the fields get their values in the order they are written, before the properties, the "
        "signals and the objects of the component are made");
    if (plain && fields[*used].name != field->name) {
        diagnostic.secondary.push_back(
            Label::at(fields[*used].token->span(), "declared here, after " + quoted(field->name)));
        diagnostic.help.push_back("declare " + quoted(text) + " before " + quoted(field->name));
    }
    else if (!plain) {
        diagnostic.help.push_back("make it a property, which follows what its value reads: `property " + field->name +
                                  (field->type ? " : " + field->type->toString() : "") + " = ...;`");
    }

    report(std::move(diagnostic));
}

std::shared_ptr<Expr> ExpressionAnalyzer::followedElement(const std::shared_ptr<Token>& name)
{
    auto holder = std::make_shared<VariableExpr>(name);
    holder->setHolder();
    holder->setSpan(name->span());
    const auto value = hiddenToken("value", *name);
    return placed(std::make_shared<GetExpr>(std::move(holder), value), name->span());
}

const ClassInfo* ExpressionAnalyzer::hostedClass(const std::optional<Type>& type) const
{
    if (!type || !type->isClass() || !m_classes) {
        return nullptr;
    }

    const auto it = m_classes->find(type->classId());
    return it != m_classes->end() ? &it->second : nullptr;
}

bool ExpressionAnalyzer::isItem(const ClassInfo& klass) const
{
    const auto* module = componentsModule();
    const auto* host = klass.host ? klass.host : klass.hostBase;
    return module && host && host->isOrDerivesFrom(module->name() + "::" + module->components()->item);
}

bool ExpressionAnalyzer::isTreeObject(const ClassInfo& klass) const
{
    const auto* module = componentsModule();
    const auto* host = klass.host ? klass.host : klass.hostBase;

    if (!module || !host) {
        return false;
    }

    const auto& objects = module->components()->objects;
    return std::any_of(objects.begin(), objects.end(), [&](const RawString& root) {
        return host->isOrDerivesFrom(module->name() + "::" + root);
    });
}

std::shared_ptr<Expr> ExpressionAnalyzer::objectExpr(const ObjectNode& node, const Token& at) const
{
    const auto name = node.variable();

    if (!node.isRoot() && node.id()) {
        // An object that always exists is a field of the component; the others are constants of the function that makes
        // them.
        if (const auto* component = currentComponent()) {
            const auto index = component->fieldIndex(name);

            if (index && Function::isTreeObject(component->fields[*index].component) &&
                component->fields[*index].token == node.id()->name) {
                const auto token = hiddenToken(name, at);
                return placed(std::make_shared<GetExpr>(variable("this", at), token), token->span());
            }
        }
    }

    return variable(name, at);
}

const ClassInfo::Field* ExpressionAnalyzer::containerField(const ClassInfo& klass, bool own)
{
    // The one of the most derived component that has one.
    for (auto field = klass.fields.rbegin(); field != klass.fields.rend(); ++field) {
        if (field->component == ComponentField::Container && !(own && field->owner == klass.id)) {
            return &*field;
        }
    }

    return nullptr;
}

std::shared_ptr<Expr> ExpressionAnalyzer::containerOf(const std::shared_ptr<Expr>& object, const Token& at)
{
    auto found = object;
    const auto* variable = dynamic_cast<const VariableExpr*>(object.get());
    bool own = variable && !variable->object() && nameOf(variable->name()) == "this";

    // A container can be a component with its own (a bound: a component that contains itself).
    for (int depth = 0; depth < MAXIMUM_CONTAINERS; ++depth) {
        const auto* klass = hostedClass(analyze(*found));

        if (!klass) {
            return found;
        }

        std::shared_ptr<Token> token;
        if (const auto* field = containerField(*klass, own)) {
            token = hiddenToken(field->name, at);
        }
        else if (const auto* host = klass->host ? klass->host : klass->hostBase;
                 host && !host->containerProperty().empty()) {
            token = hiddenToken(host->containerProperty(), at);
        }
        else {
            return found;
        }
        found = placed(std::make_shared<GetExpr>(found, token), token->span());
        own = false;
    }

    return found;
}

const ClassInfo* ExpressionAnalyzer::containerClass(const ClassInfo* klass, bool own) const
{
    for (int depth = 0; klass && depth < MAXIMUM_CONTAINERS; ++depth) {
        if (const auto* field = containerField(*klass, own)) {
            klass = hostedClass(field->type);
        }
        else if (const auto* host = klass->host ? klass->host : klass->hostBase;
                 host && !host->containerProperty().empty()) {
            const auto* property = host->findProperty(host->containerProperty());
            klass = property ? hostedClass(property->type) : nullptr;
        }
        else {
            return klass;
        }
        own = false;
    }

    return klass;
}

bool ExpressionAnalyzer::writesOwnInput(const SetExpr& expr, const MemberAccess& member) const
{
    const auto* component = member.throughField ? currentComponent() : nullptr;
    const auto* object = dynamic_cast<const VariableExpr*>(expr.object().get());
    const auto index = static_cast<std::size_t>(member.field);
    return component && object && nameOf(object->name()) == "this" && index < component->fields.size() &&
           component->fields[index].isInput;
}

void ExpressionAnalyzer::replace(const Expr& expr,
                                 std::shared_ptr<Expr> replacement,
                                 const std::optional<Type>& expected)
{
    const auto& type = analyze(*replacement, expected);

    if (type) {
        expr.setAnalysis(*type, replacement->constantValue());
    }
    else {
        expr.setErrorType();
    }

    expr.setReplacement(std::move(replacement));
}

// ---------------------------------------------------------------------------------------------------------------------
// The values

const ClassInfo* ExpressionAnalyzer::objectClass(const ObjectNode& node) const
{
    if (node.isRoot()) {
        return currentComponent();
    }

    const auto resolution = resolve(node.type, m_env, m_context, false);

    if (resolution.kind == Resolution::Kind::NotFound || resolution.symbol->kind != Symbol::Kind::Class || !m_classes) {
        return nullptr;
    }

    const auto it = m_classes->find(resolution.symbol->classId);
    return it != m_classes->end() ? &it->second : nullptr;
}

bool ExpressionAnalyzer::isConstantValue(const Expr& expr, bool objects) const
{
    const auto below = [&] {
        const auto children = exprutils::children(expr);
        return std::all_of(
            children.begin(), children.end(), [&](const Expr* child) { return isConstantValue(*child, objects); });
    };

    switch (expr.type()) {
        case Expr::Type::LITERAL:
            return true;
        case Expr::Type::BINARY:
        case Expr::Type::LOGICAL: {
            // With a loop on the left spine (T16b).
            const auto spine = leftSpine(expr);
            return isConstantValue(*chainLeft(*spine.front()), objects) &&
                   std::all_of(spine.begin(), spine.end(), [&](const Expr* node) {
                       return isConstantValue(*chainRight(*node), objects);
                   });
        }
        case Expr::Type::GROUPING:
        case Expr::Type::UNARY:
        case Expr::Type::LIST:
        case Expr::Type::MAP:
        case Expr::Type::TUPLE:
        case Expr::Type::INTERPOLATION:
        case Expr::Type::IF:
            return below();
        case Expr::Type::FUNCTION:
            // The function itself is the value: what it reads, it reads when it is called.
            return true;
        case Expr::Type::VARIABLE: {
            const auto& name = static_cast<const VariableExpr&>(expr);

            if (name.object()) {
                return objects;
            }

            const auto text = nameOf(name.name());

            if (text == "this") {
                return objects;
            }

            if (componentMember(name.name())) {
                const auto* component = currentComponent();
                const auto index = component->fieldIndex(text);
                return objects && index && Function::isTreeObject(component->fields[*index].component);
            }

            const auto resolution = resolve(name.name(), m_env, m_context, false);

            if (resolution.kind == Resolution::Kind::NotFound) {
                return true; // reported
            }

            // A variable can change: a binding does not follow it, and says so. U23: the element of a view does too, and is
            // followed.
            return resolution.symbol->kind != Symbol::Kind::Variable && !resolution.symbol->followedType;
        }
        case Expr::Type::CALL: {
            const auto& call = static_cast<const CallExpr&>(expr);
            const auto* callee = dynamic_cast<const VariableExpr*>(call.callee().get());

            if (!callee || callee->object() || componentMember(callee->name())) {
                return false;
            }

            const auto resolution = resolve(callee->name(), m_env, m_context, false);

            if (resolution.kind == Resolution::Kind::NotFound) {
                return false;
            }

            const auto& symbol = *resolution.symbol;
            bool pure = symbol.kind == Symbol::Kind::Variant;

            if (symbol.kind == Symbol::Kind::Native) {
                pure = std::all_of(
                    symbol.overloads.begin(), symbol.overloads.end(), [](const NativeFunction* f) { return f->pure; });
            }
            else if (symbol.kind == Symbol::Kind::Class && m_classes && m_classes->contains(symbol.classId)) {
                const auto* host = m_classes->at(symbol.classId).host;
                pure = host && host->constructorFunction() && host->constructorFunction()->pure;
            }

            return pure && (!call.arguments() ||
                            std::all_of(call.arguments()->begin(), call.arguments()->end(), [&](const auto& argument) {
                                return isConstantValue(*argument, objects);
                            }));
        }
        case Expr::Type::GET: {
            // `icon.right`: a property of the host that never changes, of an object of the tree.
            const auto& get = static_cast<const GetExpr&>(expr);
            const auto* object = dynamic_cast<const VariableExpr*>(get.object().get());

            if (!objects || !object || get.superKeyword()) {
                return false;
            }

            const ClassInfo* klass = nullptr;
            if (object->object()) {
                klass = objectClass(*object->object());

                // `parent` of an object in a window is the content of the window.
                if (nameOf(object->name()) == "parent") {
                    klass = containerClass(klass, object->object()->isRoot());
                }
            }
            else if (nameOf(object->name()) == "this") {
                klass = currentComponent();
            }
            else if (const auto* component = componentMember(object->name()) ? currentComponent() : nullptr) {
                const auto index = component->fieldIndex(nameOf(object->name()));

                if (index && Function::isTreeObject(component->fields[*index].component)) {
                    klass = hostedClass(component->fields[*index].type);
                }
            }
            else if (const auto resolution = resolve(object->name(), m_env, m_context, false);
                     resolution.kind != Resolution::Kind::NotFound &&
                     resolution.symbol->kind == Symbol::Kind::Constant) {
                klass = hostedClass(resolution.symbol->type);
            }
            const auto* host = klass ? (klass->host ? klass->host : klass->hostBase) : nullptr;

            if (!host || klass->fieldIndex(nameOf(get.name()))) {
                return false;
            }

            const auto* property = host->findProperty(nameOf(get.name()));
            return property && property->tracking == PropertyTracking::Constant;
        }
        default:
            return false;
    }
}

void ExpressionAnalyzer::warnNotFollowed(const std::vector<std::shared_ptr<Token>>& names)
{
    for (const auto& name : names) {
        const auto text = quoted(nameOf(name));
        auto diagnostic = Diagnostic::warning("W0012", "the binding does not follow " + text);
        diagnostic.primary = Label::at(name->span(), "read, but not followed");
        diagnostic.notes.push_back(
            "a binding follows the properties of the components and of the items: when a variable "
            "or a field changes, the value is not computed again");
        diagnostic.help.push_back("declare it as a property of the component (`property " + nameOf(name) + " : ...;`)");
        warn(std::move(diagnostic));
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The steps

std::shared_ptr<FunctionExpr> ExpressionAnalyzer::valueFunction(const ComponentExpr& expr,
                                                                const std::shared_ptr<Expr>& value,
                                                                const std::shared_ptr<Token>& name,
                                                                std::string boundTo)
{
    auto declaration = std::make_shared<FunDeclarationStmt>(
        name, std::make_shared<FunDeclarationStmt::ParametersListType>(), Type(VariableType::None), nullptr);
    declaration->setAnonymous();
    declaration->setSpan(value->span());
    auto function = std::make_shared<FunctionExpr>(name, declaration, std::vector<bool>{}, false, nullptr, value);
    function->setBoundTo(std::move(boundTo));
    expr.made.push_back(function);
    return placed(std::move(function), value->span());
}
