// U18: the steps that make a component (ComponentExpr), analyzed: its properties, its values and bindings, its handlers, its
// states, its tree.
#include <ikizama/core/compiler/component.h>
#include "componentsupport.h"
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/exprutils.h>
#include <ikizama/core/compiler/semanticdiagnostics.h>
#include <ikizama/core/compiler/stmt.h>

#include <algorithm>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

using semantic::nameOf;
using semantic::quoted;
using ComponentField = Function::ComponentField;

namespace {

// `onClicked` -> `clicked`.
std::string signalName(const std::string& handler)
{
    auto name = handler.substr(2);
    name[0] = static_cast<char>(name[0] - 'A' + 'a');
    return name;
}

std::string handlerName(const std::string& signal)
{
    auto name = signal;

    if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') {
        name[0] = static_cast<char>(name[0] - 'a' + 'A');
    }

    return "on" + name;
}

} // namespace

void ExpressionAnalyzer::analyzeProperty(const ComponentExpr& expr)
{
    ComponentExpr::Analysis analysis;
    const auto* klass = hostedClass(analyze(*expr.target()));
    const auto& name = expr.path.front();
    const auto index = klass ? klass->fieldIndex(nameOf(name)) : std::nullopt;
    const auto type = index ? klass->fields[*index].valueType() : std::nullopt;

    if (!index || !type) {
        if (expr.value && isConstantValue(*expr.value, false)) {
            analyze(*expr.value);
        }

        expr.setErrorType();
        return;
    }

    const auto& field = klass->fields[*index];
    analysis.target.field = static_cast<ikisize_t>(*index);
    analysis.type = type;

    if (!expr.value) {
        // The value of an instance never given one: the one of its type.
        auto value = exprutils::defaultValue(*type, *name);

        if (!value) {
            auto diagnostic = Diagnostic::error(
                "E0257", "the property " + quoted(nameOf(name)) + " of type " + quoted(*type) + " needs a value");
            diagnostic.primary = Label::at(name->span(), "no value, and no default value of its type");

            if (field.typeSpan) {
                diagnostic.secondary.push_back(Label::at(*field.typeSpan, "of type " + quoted(*type)));
            }

            diagnostic.help.push_back("give it one (`property " + nameOf(name) + " : " + type->toString() +
                                      " = ...;`), or let it be `none`: `" + type->toString() + "?`");
            report(std::move(diagnostic));
            expr.setErrorType();
            return;
        }

        std::ignore = analyze(*value, type);
        converted(*value, *type);
        analysis.constant = true;
        analysis.defaultValue = std::move(value);
    }
    else if (isConstantValue(*expr.value, false)) {
        analysis.constant = true;
        const auto& valueType = analyze(*expr.value, type);
        converted(*expr.value, *type);

        if (!valueType) {
            expr.setErrorType();
            return;
        }

        if (!isAssignable(*type, *valueType)) {
            auto diagnostic =
                semantic::mismatchedTypes("E0300", semantic::labelOn(*expr.value, name), *type, *valueType);
            if (field.typeSpan) {
                diagnostic.secondary.push_back(Label::at(*field.typeSpan, "expected due to this"));
            }

            report(std::move(diagnostic));
        }
    }

    expr.setAnalysis(std::move(analysis));
    expr.setAnalysis(Type(), std::nullopt);
}

ExpressionAnalyzer::StepProperty ExpressionAnalyzer::stepProperty(const ComponentExpr& expr, const char* example)
{
    const auto& last = expr.path.back();
    StepProperty step;
    // The object of the property: `label`, `label.anchors`.
    step.object = expr.target();

    for (std::size_t i = 0; i + 1 < expr.path.size(); ++i) {
        step.object = placed(std::make_shared<GetExpr>(step.object, expr.path[i]),
                             Span{expr.path.front()->span().start, expr.path[i]->span().end, last->span().fileId});
    }

    step.objectType = analyze(*step.object);

    if (!step.objectType) {
        return step;
    }

    const auto& objectType = *step.objectType;
    const auto* klass = classOf(*step.object, objectType, *last);
    recordMember(
        *step.object, *last, objectType, klass, example ? SemanticRecorder::Role::Read : SemanticRecorder::Role::Write);
    if (!klass) {
        return step;
    }

    std::tie(step.access, step.type) = findMember(*klass, *last, objectType);
    const auto& access = step.access;
    step.found = access.kind == MemberAccess::Kind::NativeProperty;

    if (access.kind != MemberAccess::Kind::None && !step.found) {
        const bool field = access.kind == MemberAccess::Kind::Field;
        const auto component =
            field ? klass->fields[static_cast<std::size_t>(access.field)].component : Function::ComponentField::None;
        const std::string what = !field                                ? "a method"
                                 : component == ComponentField::Signal ? "a signal"
                                 : Function::isTreeObject(component)   ? "an object"
                                                                       : "a field";
        auto diagnostic =
            example
                ? Diagnostic::error("E0254", quoted(nameOf(last)) + " is not a property of " + quoted(objectType))
                : Diagnostic::error(
                      "E0254", quoted(nameOf(last)) + " is " + what + " of " + quoted(objectType) + ", not a property");
        diagnostic.primary = Label::at(last->span(), "not a property");

        if (example) {
            diagnostic.notes.push_back(example);
        }
        else {
            diagnostic.notes.push_back("the tree of a component gives values to properties: `name: value;`");

            if (component == ComponentField::Signal) {
                diagnostic.help.push_back("connect a handler to it: `" + handlerName(nameOf(last)) + " { ... }`");
            }
            else if (field && component == ComponentField::None) {
                diagnostic.help.push_back("declare it `property " + nameOf(last) +
                                          " : ...;`, or assign it in a handler");
            }
        }

        report(std::move(diagnostic));
    }

    step.writable = !step.found || checkWritable(*last, *access.property);
    return step;
}

void ExpressionAnalyzer::setTarget(ComponentExpr::Analysis& analysis,
                                   const ComponentExpr& expr,
                                   const StepProperty& property)
{
    analysis.target.object = property.object;
    analysis.target.name = property.access.throughField ? RawString() : RawString(nameOf(expr.path.back()));

    if (property.access.throughField) {
        analysis.target.field = property.access.field;
    }
}

bool ExpressionAnalyzer::checkAnimated(const Token& name, const Type& type, const char* what)
{
    // A number or one of the values the module animates (a color).
    const auto* module = componentsModule();

    if (type.kind() == VariableType::Real || type.kind() == VariableType::Int) {
        return true;
    }

    if (const auto* valueClass = hostedClass(type)) {
        const auto* host = valueClass->host ? valueClass->host : valueClass->hostBase;

        for (const auto& animated : module->components()->animated) {
            if (host && host->qualifiedName() == module->name() + "::" + animated) {
                return true;
            }
        }
    }

    auto diagnostic = Diagnostic::error(
        "E0262",
        "the property " + quoted(name.lexeme().toString()) + " of type " + quoted(type) + " cannot be animated");
    diagnostic.primary = Label::at(name.span(), "a " + quoted(type));
    std::string values = "`real`, `int`";

    for (const auto& animated : module->components()->animated) {
        values += ", `" + module->name() + "::" + animated + "`";
    }

    diagnostic.notes.push_back(std::string(what) + " animates the properties of type " + values);
    report(std::move(diagnostic));
    return false;
}

std::optional<Type> ExpressionAnalyzer::motionFunctionType() const
{
    const auto* module = componentsModule();

    if (!module || module->components()->motion.empty()) {
        return std::nullopt;
    }

    const auto* motion = module->findClass(module->components()->motion);
    return motion ? std::optional(Type::function({}, Type::unionOf({motion->type(), Type(VariableType::None)})))
                  : std::nullopt;
}

void ExpressionAnalyzer::analyzeAssign(const ComponentExpr& expr)
{
    const auto& last = expr.path.back();

    if (expr.initial && isConstantValue(*expr.value, false)) {
        // Given when the property was made.
        ComponentExpr::Analysis analysis;
        analysis.skipped = true;
        expr.setAnalysis(std::move(analysis));
        expr.setAnalysis(Type(), std::nullopt);
        return;
    }

    const auto step = stepProperty(expr);
    const auto& [object, objectType, access, type, property, writable] = step;

    // U15: a property where a ui::Property is expected: the property itself (`target: ring.rotation;`), given once.
    if (property && writable && type) {
        bool failed = false;
        auto reference = propertyReference(*expr.value, *type, failed);

        if (failed) {
            expr.setErrorType();
            return;
        }

        if (reference) {
            auto set = placed(std::make_shared<SetExpr>(object, last, reference), expr.span());

            if (!analyze(*set)) {
                expr.setErrorType();
                return;
            }

            expr.setAnalysis(Type(), std::nullopt);
            expr.setReplacement(std::move(set));
            return;
        }
    }

    if (isConstantValue(*expr.value, true)) {
        if (!property || !writable) {
            // The errors of the value are independent.
            std::ignore = analyze(*expr.value, type);
            expr.setErrorType();
            return;
        }

        // `this.width = 100.0`.
        auto set = placed(std::make_shared<SetExpr>(object, last, expr.value), expr.span());

        if (!analyze(*set)) {
            expr.setErrorType();
            return;
        }

        expr.setAnalysis(Type(), std::nullopt);
        expr.setReplacement(std::move(set));
        return;
    }

    // A binding.
    ComponentExpr::Analysis analysis;
    const auto what =
        objectType ? "the property " + quoted(nameOf(last)) + " of " + quoted(*objectType) : std::string();
    analysis.function = valueFunction(expr, expr.value, last, what);
    const auto signature = type ? std::optional(Type::function({}, *type)) : std::nullopt;
    const auto& functionType = analyze(*analysis.function, signature);

    // U05: the paths of a resource written in the binding (`source: if (big) "large.png" else "small.png"`).
    if (property && access.property->metadata.editor == "file") {
        resolveResource(*expr.value);
    }

    if (!property || !type || !writable || !functionType || expr.value->hasErrorType()) {
        expr.setErrorType();
        return;
    }

    setTarget(analysis, expr, step);
    Dependencies dependencies(*this);
    analysis.dependencies = dependencies.find(*expr.value);
    warnNotFollowed(dependencies.notFollowed());
    expr.setAnalysis(std::move(analysis));
    expr.setAnalysis(Type(), std::nullopt);
}

std::shared_ptr<Expr> ExpressionAnalyzer::propertyReference(const Expr& value, const Type& expected, bool& failed)
{
    failed = false;
    const auto* module = componentsModule();

    if (!module) {
        return nullptr;
    }

    // A ui::Property<T> (or T?) is expected, and the value names a property.
    const auto propertyClass = module->name() + "::" + module->components()->property;
    const auto isPropertyType = [&](const Type& type) {
        const auto* klass = hostedClass(type);
        const auto* host = klass ? (klass->host ? klass->host : klass->hostBase) : nullptr;
        return host && host->qualifiedName() == propertyClass;
    };
    bool expectsProperty = isPropertyType(expected);

    if (!expectsProperty && expected.isUnion()) {
        for (const auto& member : expected.members()) {
            expectsProperty = expectsProperty || isPropertyType(member);
        }
    }

    const auto* name = dynamic_cast<const VariableExpr*>(&value);
    const auto* get = dynamic_cast<const GetExpr*>(&value);

    if (!expectsProperty || (!name && !get)) {
        return nullptr;
    }

    // What the name is: a property of a component (its field), or of a class of the host (its `properties` view).
    const auto valueType = analyze(value);

    if (!valueType) {
        failed = true;
        return nullptr;
    }

    const Expr* found = &value;

    while (found->replacement()) {
        found = found->replacement().get();
    }

    const auto* access = dynamic_cast<const GetExpr*>(found);

    if (!valueType || !access || access->member().kind != MemberAccess::Kind::NativeProperty ||
        isPropertyType(*valueType)) {
        return nullptr;
    }

    const auto& member = access->member();
    const auto span = value.span();

    if (member.throughField) {
        // The object of the property in its field.
        auto field = std::make_shared<GetExpr>(access->object(), access->name());
        field->setReadsPropertyObject();
        auto placedField = placed(std::move(field), span);

        if (!analyze(*placedField)) {
            return nullptr;
        }

        return placedField;
    }

    // `card.opacity`: `card.properties.opacity` (the property followed by the graph has a view).
    if (member.property && member.property->tracking != PropertyTracking::Followed) {
        return nullptr;
    }

    const auto properties = hiddenToken(RawString("properties"), *access->name());
    auto view = placed(std::make_shared<GetExpr>(access->object(), properties), span);
    auto reference = placed(std::make_shared<GetExpr>(view, access->name()), span);
    const auto type = analyze(*reference);

    if (!type || !isPropertyType(*type)) {
        return nullptr;
    }

    return reference;
}

void ExpressionAnalyzer::analyzeBehavior(const ComponentExpr& expr)
{
    const auto& last = expr.path.back();
    const auto property =
        stepProperty(expr, "a behavior animates the changes of a property: `behavior opacity: ui::Ease(150);`");
    const auto motionType = motionFunctionType();
    const bool valid = property.found && property.type && property.writable && motionType &&
                       checkAnimated(*last, *property.type, "a behavior");

    // The motion: `ui::Motion?`, given once when constant, else followed.
    ComponentExpr::Analysis analysis;
    analysis.function = valueFunction(
        expr, expr.value, last, property.objectType ? "the behavior of " + quoted(nameOf(last)) : std::string());
    const auto& functionType = analyze(*analysis.function, motionType);

    if (!valid || !functionType || expr.value->hasErrorType()) {
        expr.setErrorType();
        return;
    }

    setTarget(analysis, expr, property);

    if (isConstantValue(*expr.value, true)) {
        analysis.dependencies = std::vector<ComponentExpr::Dependency>{};
    }
    else {
        Dependencies dependencies(*this);
        analysis.dependencies = dependencies.find(*expr.value);
        warnNotFollowed(dependencies.notFollowed());
    }

    expr.setAnalysis(std::move(analysis));
    expr.setAnalysis(Type(), std::nullopt);
}

// ---------------------------------------------------------------------------------------------------------------------
// The states (U16)

void ExpressionAnalyzer::analyzeStates(const ComponentExpr& expr)
{
    const auto* module = componentsModule();
    const auto type = analyze(*expr.target());
    const auto* klass = hostedClass(type);

    if (!klass) {
        expr.setErrorType();
        return;
    }

    const auto* host = klass->host ? klass->host : klass->hostBase;
    bool valid = true;

    if (!host || !host->findProperty("state") || module->overloads("$states").empty()) {
        auto diagnostic = Diagnostic::error("E0265", quoted(*type) + " has no states");
        diagnostic.primary = Label::at(expr.at()->span(), "states of an object that takes none");
        diagnostic.notes.push_back("the items and the windows have states");
        report(std::move(diagnostic));
        valid = false;
    }

    ComponentExpr::Analysis analysis;

    if (expr.operation() == ComponentExpr::Operation::States) {
        const auto condition = Type::function({}, Type(VariableType::Bool));

        for (std::size_t i = 0; i < expr.values.size(); ++i) {
            const auto& value = expr.values[i];

            if (!value) {
                analysis.functions.push_back(nullptr);
                continue;
            }

            auto function =
                valueFunction(expr, value, expr.at(), "the condition of the state " + quoted(expr.names[i]));
            if (!analyze(*function, condition) || value->hasErrorType()) {
                valid = false;
                continue;
            }

            Dependencies dependencies(*this);
            std::ignore = dependencies.find(*value);
            warnNotFollowed(dependencies.notFollowed());
            analysis.functions.push_back(std::move(function));
        }
    }
    else {
        // A component has the states of its bases and of its own tree too, which are not known here.
        bool known = !klass->isComponent || (klass == currentComponent() && klass->ancestors);

        if (known && klass->isComponent) {
            for (const auto& ancestor : *klass->ancestors) {
                const auto it = m_classes->find(ancestor);
                known = known && (it == m_classes->end() || it->second.id == klass->id || !it->second.isComponent);
            }
        }

        for (const auto& name : expr.path) {
            const auto text = name->type() == Token::TokenType::STAR ? std::string("*") : nameOf(name);

            if (!known || text == "*" || std::find(expr.known.begin(), expr.known.end(), text) != expr.known.end()) {
                continue;
            }

            auto diagnostic = Diagnostic::error("E0264", "no state is named " + quoted(text));
            diagnostic.primary = Label::at(name->span(), "not a state of the object");

            semantic::suggestName(diagnostic, text, expr.known);

            diagnostic.notes.push_back(
                "the states of an object are those of its `states { ... }`; `*` is any state, and "
                "none");
            report(std::move(diagnostic));
            valid = false;
        }
    }

    if (!valid) {
        expr.setErrorType();
        return;
    }

    expr.setAnalysis(std::move(analysis));
    expr.setAnalysis(Type(), std::nullopt);
}

void ExpressionAnalyzer::analyzeChange(const ComponentExpr& expr)
{
    const auto& last = expr.path.back();
    const auto property = stepProperty(expr);
    const auto groupType = analyze(*expr.group);

    ComponentExpr::Analysis analysis;
    analysis.function = valueFunction(
        expr,
        expr.value,
        last,
        property.objectType ? "the property " + quoted(nameOf(last)) + " of " + quoted(*property.objectType)
                            : std::string());
    const auto& functionType =
        analyze(*analysis.function, property.type ? std::optional(Type::function({}, *property.type)) : std::nullopt);
    if (property.found && property.access.property->metadata.editor == "file") {
        resolveResource(*expr.value);
    }

    if (!groupType || !property.found || !property.type || !property.writable || !functionType ||
        expr.value->hasErrorType()) {
        expr.setErrorType();
        return;
    }

    setTarget(analysis, expr, property);

    if (isConstantValue(*expr.value, true)) {
        analysis.dependencies = std::vector<ComponentExpr::Dependency>{};
    }
    else {
        Dependencies dependencies(*this);
        analysis.dependencies = dependencies.find(*expr.value);
        warnNotFollowed(dependencies.notFollowed());
    }

    expr.setAnalysis(std::move(analysis));
    expr.setAnalysis(Type(), std::nullopt);
}

void ExpressionAnalyzer::analyzeAnimate(const ComponentExpr& expr)
{
    const auto& last = expr.path.back();
    const auto property =
        stepProperty(expr, "a transition animates the properties that the states change: `opacity: ui::Ease(150);`");
    const auto groupType = analyze(*expr.group);
    const auto motionType = motionFunctionType();
    const bool valid = groupType && property.found && property.type && property.writable && motionType &&
                       checkAnimated(*last, *property.type, "a transition");
    ComponentExpr::Analysis analysis;
    analysis.function = valueFunction(
        expr, expr.value, last, property.objectType ? "the motion of " + quoted(nameOf(last)) : std::string());
    const auto& functionType = analyze(*analysis.function, motionType);

    if (!valid || !functionType || expr.value->hasErrorType()) {
        expr.setErrorType();
        return;
    }

    setTarget(analysis, expr, property);
    expr.setAnalysis(std::move(analysis));
    expr.setAnalysis(Type(), std::nullopt);
}

std::shared_ptr<FunctionExpr> ExpressionAnalyzer::handlerFunction(const ComponentExpr& expr,
                                                                  const std::vector<Type>& values,
                                                                  bool asTuple)
{
    const auto& written = *expr.functions.front();
    const auto& declaration = *written.declaration();
    const auto& name = expr.path.front();
    const auto count = declaration.parameters()->size();

    if (count > values.size()) {
        auto diagnostic = Diagnostic::error("E0258",
                                            "the handler " + quoted(nameOf(name)) + " takes " + std::to_string(count) +
                                                " value" + (count == 1 ? "" : "s") + ", the signal gives " +
                                                (values.empty() ? "none" : std::to_string(values.size())));
        diagnostic.primary = Label::at((*declaration.parameters())[values.size()].first->span(), "no value for it");

        if (!values.empty()) {
            std::string types;

            for (const auto& value : values) {
                types += (types.empty() ? "" : ", ") + value.toString();
            }

            diagnostic.notes.push_back("the signal gives `(" + types + ")`");
        }
        else {
            diagnostic.help.push_back("write `" + nameOf(name) + " { ... }`");
        }

        report(std::move(diagnostic));
        return nullptr;
    }

    for (std::size_t i = 0; i < count; ++i) {
        const auto& [token, type] = (*declaration.parameters())[i];

        if (i < written.typedParameters().size() && written.typedParameters()[i] && !type.isUnresolved() &&
            !isAssignable(type, values[i])) {
            auto diagnostic = semantic::mismatchedTypes("E0300", Label::at(token->span()), values[i], type);
            diagnostic.notes.push_back("the signal gives a value of type " + quoted(values[i]));
            diagnostic.help.push_back("leave the type out: `" + nameOf(token) + "`");
            report(std::move(diagnostic));
            return nullptr;
        }
    }

    auto parameters = std::make_shared<FunDeclarationStmt::ParametersListType>();
    std::shared_ptr<Stmt> body = declaration.body();

    if (asTuple && values.size() > 1) {
        // `(x, y)` of one value: `fun (_values) { const (x, y) = _values; { ... } }`.
        const auto tuple = hiddenToken("_values", *name);
        parameters->emplace_back(tuple, Type::tuple(values));

        if (count > 0) {
            Pattern pattern;
            pattern.paren = name;
            pattern.span = Span{declaration.parameters()->front().first->span().start,
                                declaration.parameters()->back().first->span().end,
                                name->span().fileId};
            for (std::size_t i = 0; i < values.size(); ++i) {
                Pattern element;
                element.name = i < count ? (*declaration.parameters())[i].first : hiddenToken("_", *name);
                element.span = element.name->span();
                pattern.elements.push_back(std::move(element));
            }

            auto unpack = std::make_shared<VarDeclarationStmt>(
                hiddenToken("$tuple", *name), Type(VariableType::None), variable("_values", *name), true);
            unpack->setPattern(std::move(pattern));
            unpack->setSpan(Span{name->span().start, name->span().start, name->span().fileId});
            const auto brace =
                body->type() == Stmt::Type::Block ? static_cast<const BlockStmt&>(*body).closingBrace() : nullptr;
            auto block = std::make_shared<BlockStmt>(
                std::make_shared<std::vector<std::shared_ptr<Stmt>>>(std::vector<std::shared_ptr<Stmt>>{unpack, body}),
                brace ? brace : name);
            block->setSpan(body->span());
            body = block;
        }
    }
    else if (asTuple && values.empty()) {
        // A signal without values gives none.
        parameters->emplace_back(hiddenToken("_none", *name), Type(VariableType::None));
    }
    else {
        for (std::size_t i = 0; i < values.size(); ++i) {
            parameters->emplace_back(
                i < count ? (*declaration.parameters())[i].first : hiddenToken("_" + std::to_string(i + 1), *name),
                values[i]);
        }
    }

    const auto parameterCount = parameters->size();
    auto made = std::make_shared<FunDeclarationStmt>(name, parameters, Type(VariableType::None), std::move(body));
    made->setAnonymous();
    made->setSignatureSpans(declaration.signatureSpan().value_or(name->span()), std::nullopt);
    made->setSpan(declaration.span());
    auto function = placed(
        std::make_shared<FunctionExpr>(name, made, std::vector<bool>(parameterCount, false), false, nullptr, nullptr),
        written.span());
    expr.made.push_back(function);
    return function;
}

void ExpressionAnalyzer::analyzeHandler(const ComponentExpr& expr)
{
    const auto& name = expr.path.front();
    const auto text = nameOf(name);
    const auto objectType = analyze(*expr.target());
    const auto* klass = hostedClass(objectType);

    if (!klass) {
        expr.setErrorType();
        return;
    }

    const Type none(VariableType::None);
    const auto arguments = [](const std::shared_ptr<Expr>& argument) {
        return std::make_shared<CallExpr::ArgumentsType>(CallExpr::ArgumentsType{argument});
    };
    // `target.member(function)`, analyzed.
    const auto call = [&](const std::shared_ptr<Expr>& object,
                          const std::shared_ptr<Token>& member,
                          const std::shared_ptr<FunctionExpr>& function) {
        auto callee = placed(std::make_shared<GetExpr>(object, member), member->span());
        auto node = placed(std::make_shared<CallExpr>(callee, name, arguments(function)), expr.span());

        if (analyze(*node)) {
            expr.setAnalysis(Type(), std::nullopt);
            expr.setReplacement(std::move(node));
        }
        else {
            expr.setErrorType();
        }
    };

    // A method that takes the handler (`area.onClicked(handler)`).
    const auto* host = klass->host ? klass->host : klass->hostBase;
    const auto* method = klass->methodIndex(text) ? nullptr : host ? host->findMethod(text) : nullptr;

    if (method || klass->methodIndex(text)) {
        const auto [access, type] = findMember(*klass, *name, *objectType);

        if (!type) {
            expr.setErrorType();
            return;
        }

        if (type->parameters().size() == 1 && type->parameters().front().isFunction()) {
            const auto function = handlerFunction(expr, type->parameters().front().parameters(), false);

            if (!function) {
                expr.setErrorType();
                return;
            }

            call(expr.target(), name, function);
            return;
        }
    }

    // A signal of a component.
    const auto signal = signalName(text);
    const auto index = klass->fieldIndex(signal);

    if (index && klass->fields[*index].component == ComponentField::Signal) {
        const auto& field = klass->fields[*index];

        if (!field.type) {
            expr.setErrorType();
            return;
        }

        const auto function = handlerFunction(expr, signalValues(*field.type), true);

        if (!function) {
            expr.setErrorType();
            return;
        }

        const auto token = std::make_shared<Token>(Token::TokenType::IDENTIFIER,
                                                   name->line(),
                                                   name->column(),
                                                   name->span().start,
                                                   Variant(RawString(signal)),
                                                   name->span());
        const auto object = placed(std::make_shared<GetExpr>(expr.target(), token), name->span());

        if (!analyze(*object)) {
            // Private (reported).
            expr.setErrorType();
            return;
        }

        call(object, hiddenToken("connect", *name), function);
        return;
    }

    // Once everything is made.
    if (text == "onCompleted") {
        const auto function = handlerFunction(expr, {}, false);

        if (!function || !analyze(*function, Type::function({}, none))) {
            expr.setErrorType();
            return;
        }

        ComponentExpr::Analysis analysis;
        analysis.function = function;
        analysis.completed = true;
        expr.setAnalysis(std::move(analysis));
        expr.setAnalysis(Type(), std::nullopt);
        return;
    }

    // The changes of a property.
    if (signal.ends_with("Changed") && signal.size() > 7) {
        const auto property = signal.substr(0, signal.size() - 7);
        const auto own = klass->fieldIndex(property);
        const bool known = (own && klass->fields[*own].component == ComponentField::Property) ||
                           (!own && host && host->findProperty(property));
        if (known) {
            const Token token(Token::TokenType::IDENTIFIER,
                              name->line(),
                              name->column(),
                              name->span().start,
                              Variant(RawString(property)),
                              name->span());
            const auto [access, type] = findMember(*klass, token, *objectType);

            if (!type) {
                expr.setErrorType();
                return;
            }

            recordMember(*expr.target(), token, *objectType, klass, SemanticRecorder::Role::Read);
            ComponentExpr::Analysis analysis;
            analysis.function = handlerFunction(expr, {*type}, false);

            if (!analysis.function || !analyze(*analysis.function, Type::function({*type}, none))) {
                expr.setErrorType();
                return;
            }

            analysis.target.object = expr.target();
            analysis.target.name = access.throughField ? RawString() : RawString(property);

            if (access.throughField) {
                analysis.target.field = access.field;
            }

            expr.setAnalysis(std::move(analysis));
            expr.setAnalysis(Type(), std::nullopt);
            return;
        }
    }

    auto diagnostic = Diagnostic::error("E0255", quoted(*objectType) + " has no signal " + quoted(signal));
    diagnostic.primary = Label::at(name->span(), "a handler of no signal");
    std::vector<std::string> names{"onCompleted"};

    for (const auto& field : klass->fields) {
        if (field.component == ComponentField::Signal) {
            names.push_back(handlerName(field.name));
        }
        else if (field.component == ComponentField::Property) {
            names.push_back(handlerName(field.name) + "Changed");
        }
    }

    if (host) {
        for (const auto& candidate : host->methodNames()) {
            if (candidate.size() > 2 && candidate.starts_with("on") && candidate[2] >= 'A' && candidate[2] <= 'Z') {
                names.push_back(candidate);
            }
        }

        for (const auto& candidate : host->propertyNames()) {
            names.push_back(handlerName(candidate) + "Changed");
        }
    }

    semantic::suggestName(diagnostic, text, names);

    diagnostic.notes.push_back(
        "a handler is named after a signal (`onClicked` for `clicked`), or after a property that changes "
        "(`onWidthChanged`)");
    report(std::move(diagnostic));
    expr.setErrorType();
}

std::vector<Type> ExpressionAnalyzer::signalValues(const Type& signal) const
{
    if (signal.typeArguments().size() != 1 || signal.typeArguments().front().kind() == VariableType::None) {
        return {};
    }

    const auto& value = signal.typeArguments().front();
    return value.isTuple() ? value.elements() : std::vector<Type>{value};
}

void ExpressionAnalyzer::analyzeTreeStep(const ComponentExpr& expr)
{
    ComponentExpr::Analysis analysis;
    const auto done = [&] {
        expr.setAnalysis(std::move(analysis));
        expr.setAnalysis(Type(), std::nullopt);
    };
    const auto* module = componentsModule();
    const auto itemName = module ? module->name() + "::" + module->components()->item : RawString("an item");

    if (expr.operation() == ComponentExpr::Operation::Show) {
        const auto* klass = hostedClass(analyze(*expr.target()));

        if (!klass) {
            expr.setErrorType();
            return;
        }

        analysis.skipped = !klass->host && !klass->hostBase;
        done();
        return;
    }

    if (expr.operation() == ComponentExpr::Operation::Object) {
        const auto type = analyze(*expr.target());
        const auto* klass = hostedClass(type);

        if (!klass) {
            expr.setErrorType();
            return;
        }

        const auto* target = dynamic_cast<const VariableExpr*>(expr.target().get());
        // U31: the component itself also when it is not an item (a window): the host knows where it is written.
        analysis.skipped = !isItem(*klass) && !(target && nameOf(target->name()) == "this");

        // U15: an animation is an object of a tree too.
        if (analysis.skipped && !klass->isComponent && !isTreeObject(*klass) &&
            !(target && nameOf(target->name()) == "this")) {
            auto diagnostic = Diagnostic::error("E0256", quoted(*type) + " cannot be an object of a component");
            diagnostic.primary = Label::at(expr.at()->span(), "not an item, nor a component");
            diagnostic.notes.push_back("the objects of a tree are items (the classes that extend " + quoted(itemName) +
                                       ") and components");
            report(std::move(diagnostic));
            expr.setErrorType();
            return;
        }

        done();
        return;
    }

    // Where the children go.
    const auto parentType = analyze(*expr.target());
    const auto* parent = hostedClass(parentType);

    if (!parent) {
        expr.setErrorType();
        return;
    }

    const auto refused = [&] {
        auto diagnostic = Diagnostic::error("E0256", quoted(*parentType) + " takes no objects");
        diagnostic.primary = Label::at(expr.at()->span(), "an object inside it");
        diagnostic.notes.push_back("the items go inside the items and the windows");
        report(std::move(diagnostic));
        expr.setErrorType();
    };
    analysis.target.object = containerOf(expr.target(), *expr.at());
    const auto* container = hostedClass(analyze(*analysis.target.object));
    const auto* host = container ? (container->host ? container->host : container->hostBase) : nullptr;
    const bool takesItems = host && isItem(*container) && !host->childrenClass().empty();
    // U15: an object that is not an item takes the objects of its children class (the parts of a group of animations).
    const bool takesObjects = host && !isItem(*container) && !host->childrenClass().empty();

    if (expr.operation() == ComponentExpr::Operation::Add) {
        const auto* child = hostedClass(analyze(*expr.value));

        if (!child) {
            expr.setErrorType();
            return;
        }

        if (takesObjects) {
            const auto* childHost = child->host ? child->host : child->hostBase;

            if (!childHost || !childHost->isOrDerivesFrom(host->childrenClass())) {
                auto diagnostic =
                    Diagnostic::error("E0256", quoted(*parentType) + " takes no " + quoted(*analyze(*expr.value)));
                diagnostic.primary = Label::at(expr.at()->span(), "an object inside it");
                diagnostic.notes.push_back(quoted(*parentType) + " takes the instances of `" +
                                           std::string(host->childrenClass()) + "`");
                report(std::move(diagnostic));
                expr.setErrorType();
                return;
            }

            done();
            return;
        }

        if ((isItem(*child) || isTreeObject(*child)) && !takesItems) {
            refused();
            return;
        }

        // An object without items (a component of values, an animation): kept by the item around it.
        analysis.skipped = !takesItems;
        done();
        return;
    }

    if (!takesItems) {
        refused();
        return;
    }

    if (expr.operation() == ComponentExpr::Operation::Select) {
        const Type integer(VariableType::Int);
        analysis.function = valueFunction(expr, expr.value, expr.at(), {});
        bool valid =
            analyze(*analysis.function, Type::function({}, integer)).has_value() && !expr.value->hasErrorType();
        for (const auto& function : expr.functions) {
            valid = analyze(*function, Type::function({}, Type(VariableType::None))).has_value() && valid;
        }

        if (!valid) {
            expr.setErrorType();
            return;
        }

        done();
        return;
    }

    // Repeat.
    analysis.function = valueFunction(expr, expr.value, expr.at(), {});
    const auto source = analyze(*analysis.function);

    if (!source) {
        expr.setErrorType();
        return;
    }

    const auto& elements = source->returnType();
    // U23: a model of the host (`ui::ListModel<Task>`), whose elements the module knows.
    const auto& modelName = module->components()->model;
    const auto model =
        modelName.empty() || !elements.isClass() ? std::nullopt : elements.asClass(module->name() + "::" + modelName);
    if (elements.kind() != VariableType::List && !(model && !model->typeArguments().empty())) {
        auto diagnostic =
            Diagnostic::error("E0314", "cannot repeat an object over a value of type " + quoted(elements));
        diagnostic.primary = semantic::labelOn(*expr.value, expr.at(), "not a list");
        diagnostic.notes.push_back(
            "the repeaters of a component go over a `list<T>` (`range(0, n)` is one)" +
            (modelName.empty() ? std::string() : " or a `" + module->name() + "::" + modelName + "<T>`"));
        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    const Type element = model ? model->typeArguments().front() : elements.element();
    analysis.type = element;
    // U23: a view makes the objects in sight and gives them to other elements: the element and the index are followed.
    const auto& viewName = module->components()->view;
    const auto* parentHost = parent->host ? parent->host : parent->hostBase;
    analysis.view = !expr.nested && !viewName.empty() && parentHost &&
                    parentHost->isOrDerivesFrom(module->name() + "::" + viewName);
    if (analysis.view && expr.repeated) {
        auto diagnostic = Diagnostic::error("E0266", "a view has one `for`: " + quoted(*parentType) + " has two");
        diagnostic.primary = Label::at(expr.at()->span(), "the second one");
        diagnostic.notes.push_back("the rows of a view are the elements of one list or model");
        diagnostic.help.push_back("put the elements in one model, or the others in a view of their own");
        report(std::move(diagnostic));
        expr.setErrorType();
        return;
    }

    std::vector<Type> given{Type(VariableType::Int), element};

    if (analysis.view) {
        const auto property = module->findClass(module->components()->property)->type();

        for (auto& type : given) {
            type = property.withTypeArguments({type});
        }
    }

    expr.functions.front()->declaration()->setFollowedParameters(analysis.view);

    if (!analyze(*expr.functions.front(), Type::function(std::move(given), Type(VariableType::None)))) {
        expr.setErrorType();
        return;
    }

    done();
}

Variant ExpressionAnalyzer::visit(const ComponentExpr& expr)
{
    expr.setAnalysis(ComponentExpr::Analysis{});
    expr.setReplacement(nullptr);
    expr.made.clear();

    switch (expr.operation()) {
        case ComponentExpr::Operation::Property:
            analyzeProperty(expr);
            break;
        case ComponentExpr::Operation::Signal: {
            ComponentExpr::Analysis analysis;
            const auto* klass = hostedClass(analyze(*expr.target()));
            const auto index = klass ? klass->fieldIndex(nameOf(expr.path.front())) : std::nullopt;

            if (!index || !klass->fields[*index].type) {
                expr.setErrorType();
                break;
            }

            analysis.target.field = static_cast<ikisize_t>(*index);
            expr.setAnalysis(std::move(analysis));
            expr.setAnalysis(Type(), std::nullopt);
            break;
        }
        case ComponentExpr::Operation::Assign:
            analyzeAssign(expr);
            break;
        case ComponentExpr::Operation::Behavior:
            analyzeBehavior(expr);
            break;
        case ComponentExpr::Operation::States:
        case ComponentExpr::Operation::Transitions:
            analyzeStates(expr);
            break;
        case ComponentExpr::Operation::Change:
            analyzeChange(expr);
            break;
        case ComponentExpr::Operation::Animate:
            analyzeAnimate(expr);
            break;
        case ComponentExpr::Operation::Handler:
            analyzeHandler(expr);
            break;
        case ComponentExpr::Operation::Object:
        case ComponentExpr::Operation::Add:
        case ComponentExpr::Operation::Repeat:
        case ComponentExpr::Operation::Select:
        case ComponentExpr::Operation::Show:
            analyzeTreeStep(expr);
            break;
    }

    return {};
}
