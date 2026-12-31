#include <ikizama/core/common/nativedeclarations.h>

#include <ikizama/core/common/json.h>

#include <algorithm>
#include <map>
#include <set>
#include <utility>

using namespace ikizama::core::common;

namespace {

using json::Value;

constexpr std::pair<AttributeTarget, const char*> TARGET_NAMES[] = {
    {AttributeTarget::Function, "function"},
    {AttributeTarget::Method, "method"},
    {AttributeTarget::Class, "class"},
    {AttributeTarget::Field, "field"},
    {AttributeTarget::Enum, "enum"},
    {AttributeTarget::EnumValue, "enumValue"},
    {AttributeTarget::Variable, "variable"},
    {AttributeTarget::Constant, "constant"},
    {AttributeTarget::TypeAlias, "typeAlias"},
    {AttributeTarget::Statement, "statement"},
};

constexpr std::pair<NativeAttribute::Parameter::Kind, const char*> PARAMETER_KINDS[] = {
    {NativeAttribute::Parameter::Kind::String, "string"},
    {NativeAttribute::Parameter::Kind::Name, "name"},
    {NativeAttribute::Parameter::Kind::Int, "int"},
    {NativeAttribute::Parameter::Kind::Real, "real"},
    {NativeAttribute::Parameter::Kind::Bool, "bool"},
};

// U18: `"tracking": "followed"` (not written: dynamic).
constexpr std::pair<PropertyTracking, const char*> TRACKING_NAMES[] = {
    {PropertyTracking::Followed, "followed"},
    {PropertyTracking::Constant, "constant"},
};

// The constraints that a class can implement (NativeClass::implements()), in the order they are declared again.
constexpr TypeConstraint CLASS_CONSTRAINTS[] = {TypeConstraint::Printable,
                                                TypeConstraint::Equatable,
                                                TypeConstraint::Ordered,
                                                TypeConstraint::Key,
                                                TypeConstraint::Add,
                                                TypeConstraint::Subtract,
                                                TypeConstraint::Multiply,
                                                TypeConstraint::Divide,
                                                TypeConstraint::Remainder,
                                                TypeConstraint::Negate};

bool hasConstraint(const ClassConstraints& constraints, TypeConstraint constraint)
{
    switch (constraint) {
        case TypeConstraint::Printable:
            return constraints.printable;
        case TypeConstraint::Equatable:
            return constraints.equatable;
        case TypeConstraint::Ordered:
            return constraints.ordered;
        case TypeConstraint::Key:
            return constraints.key;
        default:
            return constraints.operators.contains(constraint);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Writing

// A constant (none, bool, int, real, string) as a JSON value: a real always has a fraction or an exponent (json.cpp),
// so it is read back as a real.
Value constantValue(const Variant& value)
{
    return std::visit(
        [](const auto& v) -> Value {
            using T = std::decay_t<decltype(v)>;

            if constexpr (std::is_same_v<T, std::monostate>) {
                return nullptr;
            }
            else if constexpr (std::is_same_v<T, ikibool_t>) {
                return static_cast<bool>(v);
            }
            else if constexpr (std::is_same_v<T, ikiint64_t>) {
                return static_cast<std::int64_t>(v);
            }
            else if constexpr (std::is_same_v<T, ikireal64_t>) {
                return static_cast<double>(v);
            }
            else if constexpr (std::is_same_v<T, RawString>) {
                return std::string(v);
            }
            else {
                std::string text;
                v.toUTF8String(text);
                return text;
            }
        },
        static_cast<const Variant::variant&>(value));
}

void setDocumentation(Value& object, const RawString& documentation)
{
    if (!documentation.empty()) {
        object.set("documentation", documentation);
    }
}

// The parameters of a function (names and default values), without the instance of a method when skipThis.
void setParameters(Value& object, const std::vector<NativeParameter>& parameters, bool skipThis)
{
    if (parameters.empty()) {
        return;
    }

    auto list = Value::makeArray();

    for (std::size_t i = skipThis ? 1 : 0; i < parameters.size(); ++i) {
        auto parameter = Value::makeObject({{"name", parameters[i].name}});

        if (parameters[i].defaultValue) {
            parameter.set("default", constantValue(*parameters[i].defaultValue));
        }

        if (parameters[i].resource) {
            parameter.set("resource", true);
        }

        if (parameters[i].regex) {
            parameter.set("regex", true);
        }

        list.push(std::move(parameter));
    }

    object.set("parameters", std::move(list));
}

// The type of a method or of a static function without the instance (`(string) -> none`).
Type withoutInstance(const Type& type)
{
    const auto& parameters = type.parameters();
    return Type::genericFunction(
        type.typeParameters(), std::vector<Type>(parameters.begin() + 1, parameters.end()), type.returnType());
}

Value writeClass(const NativeClass& klass)
{
    auto object = Value::makeObject({{"name", klass.name()}});
    setDocumentation(object, klass.documentation());

    if (klass.isGeneric()) {
        auto parameters = Value::makeArray();

        for (const auto& signature : klass.typeParameterSignatures()) {
            parameters.push(signature);
        }

        object.set("typeParameters", std::move(parameters));
    }

    if (klass.baseClass()) {
        object.set("base", klass.ancestorTypes().front().signature());
    }

    if (!klass.ownChildren().empty()) {
        object.set("children", klass.ownChildren());
    }

    if (!klass.ownContainer().empty()) {
        object.set("container", klass.ownContainer());
    }

    if (klass.isImmutable()) {
        object.set("immutable", true);
    }

    const auto* base = klass.baseClass();
    auto implements = Value::makeArray();

    for (const auto constraint : CLASS_CONSTRAINTS) {
        if (hasConstraint(klass.constraints(), constraint) &&
            (!base || !hasConstraint(base->constraints(), constraint))) {
            implements.push(typeConstraintName(constraint));
        }
    }

    if (!implements.asArray().empty()) {
        object.set("implements", std::move(implements));
    }

    if (const auto* constructor = klass.constructorFunction()) {
        auto parameterTypes = Value::makeArray();

        for (const auto& parameter : constructor->type.parameters()) {
            parameterTypes.push(parameter.signature());
        }

        auto value = Value::makeObject({{"parameterTypes", std::move(parameterTypes)}});
        setParameters(value, constructor->parameters, false);

        if (constructor->pure) {
            value.set("pure", true);
        }

        setDocumentation(value, constructor->documentation);
        object.set("constructor", std::move(value));
    }

    auto properties = Value::makeArray();

    for (const auto* property : klass.ownProperties()) {
        auto value = Value::makeObject({{"name", property->name}, {"type", property->type.signature()}});

        if (property->isReadOnly()) {
            value.set("readOnly", true);
        }

        for (const auto& [tracking, trackingName] : TRACKING_NAMES) {
            if (property->tracking == tracking) {
                value.set("tracking", trackingName);
            }
        }

        setDocumentation(value, property->documentation);
        // U10: the metadata for the tools.
        const auto& metadata = property->metadata;

        if (!metadata.group.empty()) {
            value.set("group", metadata.group);
        }

        if (metadata.defaultValue) {
            value.set("default", constantValue(*metadata.defaultValue));
        }

        if (metadata.minimum) {
            value.set("minimum", *metadata.minimum);
        }

        if (metadata.maximum) {
            value.set("maximum", *metadata.maximum);
        }

        if (metadata.step) {
            value.set("step", *metadata.step);
        }

        if (!metadata.editor.empty()) {
            value.set("editor", metadata.editor);
        }

        properties.push(std::move(value));
    }

    if (!properties.asArray().empty()) {
        object.set("properties", std::move(properties));
    }

    auto methods = Value::makeArray();

    for (const auto* method : klass.ownMethods()) {
        auto value = Value::makeObject({{"name", method->member}, {"type", withoutInstance(method->type).signature()}});
        setParameters(value, method->parameters, true);

        if (method->overridable) {
            value.set("overridable", true);
        }

        setDocumentation(value, method->documentation);
        methods.push(std::move(value));
    }

    if (!methods.asArray().empty()) {
        object.set("methods", std::move(methods));
    }

    auto statics = Value::makeArray();

    for (const auto& name : klass.staticNames()) {
        for (const auto* function : klass.staticOverloads(name)) {
            auto value = Value::makeObject({{"name", name}, {"type", function->type.signature()}});
            setParameters(value, function->parameters, false);

            if (function->pure) {
                value.set("pure", true);
            }

            setDocumentation(value, function->documentation);
            statics.push(std::move(value));
        }
    }

    if (!statics.asArray().empty()) {
        object.set("staticFunctions", std::move(statics));
    }

    auto constants = Value::makeArray();

    for (const auto& [name, value] : klass.constants()) {
        auto constant = Value::makeObject({{"name", name}, {"value", constantValue(value)}});
        setDocumentation(constant, klass.constantDocumentation(name));
        constants.push(std::move(constant));
    }

    if (!constants.asArray().empty()) {
        object.set("constants", std::move(constants));
    }

    return object;
}

Value writeModule(const NativeModule& module)
{
    auto object = Value::makeObject({{"name", module.name()}});
    setDocumentation(object, module.documentation());

    if (const auto& components = module.components()) {
        auto declared = Value::makeObject(
            {{"item", components->item}, {"property", components->property}, {"signal", components->signal}});
        // U15.
        if (!components->motion.empty()) {
            declared.set("motion", components->motion);
        }

        for (const auto& [key, names] :
             {std::pair{"animated", &components->animated}, {"objects", &components->objects}}) {
            if (!names->empty()) {
                auto list = Value::makeArray();

                for (const auto& className : *names) {
                    list.push(className);
                }

                declared.set(key, std::move(list));
            }
        }

        // U23.
        for (const auto& [key, className] : {std::pair{"view", &components->view},
                                             std::pair{"model", &components->model},
                                             std::pair{"metadata", &components->metadata},
                                             std::pair{"palette", &components->palette}}) {
            if (!className->empty()) {
                declared.set(key, *className);
            }
        }

        object.set("components", std::move(declared));
    }

    auto enums = Value::makeArray();

    for (const auto& name : module.enumNames()) {
        const auto* enumeration = module.findEnum(name);
        auto members = Value::makeArray();

        for (const auto& [member, value] : enumeration->members) {
            members.push(Value::makeArray({member, static_cast<std::int64_t>(value)}));
        }

        auto value = Value::makeObject({{"name", name}, {"members", std::move(members)}});
        setDocumentation(value, enumeration->documentation);
        enums.push(std::move(value));
    }

    if (!enums.asArray().empty()) {
        object.set("enums", std::move(enums));
    }

    // The classes with their bases first (a base in another module is declared by that module, read before).
    std::vector<const NativeClass*> classes;
    std::set<const NativeClass*> placed;
    const auto place = [&](const auto& self, const NativeClass* klass) -> void {
        if (placed.contains(klass)) {
            return;
        }

        placed.insert(klass);

        if (klass->baseClass() && klass->baseClass()->module() == module.name()) {
            self(self, klass->baseClass());
        }

        classes.push_back(klass);
    };

    for (const auto& name : module.classNames()) {
        place(place, module.findClass(name));
    }

    auto classList = Value::makeArray();

    for (const auto* klass : classes) {
        classList.push(writeClass(*klass));
    }

    if (!classList.asArray().empty()) {
        object.set("classes", std::move(classList));
    }

    auto functions = Value::makeArray();

    for (const auto& name : module.names()) {
        for (const auto* function : module.overloads(name)) {
            auto value = Value::makeObject({{"name", name}, {"type", function->type.signature()}});
            setParameters(value, function->parameters, false);

            if (function->convertsToText) {
                value.set("convertsToText", true);
            }

            if (function->pure) {
                value.set("pure", true);
            }

            setDocumentation(value, function->documentation);
            functions.push(std::move(value));
        }
    }

    if (!functions.asArray().empty()) {
        object.set("functions", std::move(functions));
    }

    auto constants = Value::makeArray();

    for (const auto& [name, value] : module.constants()) {
        auto constant = Value::makeObject({{"name", name}, {"value", constantValue(value)}});
        setDocumentation(constant, module.constantDocumentation(name));
        constants.push(std::move(constant));
    }

    if (!constants.asArray().empty()) {
        object.set("constants", std::move(constants));
    }

    auto attributes = Value::makeArray();

    for (const auto& [name, attribute] : module.attributes()) {
        auto targets = Value::makeArray();

        for (const auto& [target, targetName] : TARGET_NAMES) {
            if (attribute.targets & static_cast<unsigned>(target)) {
                targets.push(targetName);
            }
        }

        auto parameters = Value::makeArray();

        for (const auto& parameter : attribute.parameters) {
            const auto* kind = "string";

            for (const auto& [k, kindName] : PARAMETER_KINDS) {
                if (k == parameter.kind) {
                    kind = kindName;
                }
            }

            auto value = Value::makeObject({{"name", parameter.name}, {"kind", kind}});

            if (parameter.positional) {
                value.set("positional", true);
            }

            if (parameter.required) {
                value.set("required", true);
            }

            parameters.push(std::move(value));
        }

        auto value = Value::makeObject({{"name", name}, {"targets", std::move(targets)}});

        if (!attribute.parameters.empty()) {
            value.set("parameters", std::move(parameters));
        }

        setDocumentation(value, attribute.description);
        attributes.push(std::move(value));
    }

    if (!attributes.asArray().empty()) {
        object.set("attributes", std::move(attributes));
    }

    return object;
}

// The text of a value on one line, with a space after the commas and the colons.
void inline_(const Value& value, std::string& out)
{
    if (value.isArray()) {
        out += '[';
        const auto& items = value.asArray();

        for (std::size_t i = 0; i < items.size(); ++i) {
            out += i ? ", " : "";
            inline_(items[i], out);
        }

        out += ']';
        return;
    }

    if (value.isObject()) {
        out += '{';
        const auto& members = value.asObject();

        for (std::size_t i = 0; i < members.size(); ++i) {
            out += (i ? ", " : "") + json::quote(members[i].first) + ": ";
            inline_(members[i].second, out);
        }

        out += '}';
        return;
    }

    value.dump(out);
}

// The text of a value: an array or an object on one line when it is short (starting at column), else one member per
// line, indented by indent.
void pretty(const Value& value, std::string& out, std::size_t indent, std::size_t column)
{
    std::string line;
    inline_(value, line);

    if ((!value.isArray() && !value.isObject()) || line.size() + column <= 120) {
        out += line;
        return;
    }

    const std::string inner(indent + 2, ' ');
    const std::string outer(indent, ' ');

    if (value.isArray()) {
        out += "[\n";
        const auto& items = value.asArray();

        for (std::size_t i = 0; i < items.size(); ++i) {
            out += inner;
            pretty(items[i], out, indent + 2, indent + 2);
            out += i + 1 < items.size() ? ",\n" : "\n";
        }

        out += outer + "]";
        return;
    }

    out += "{\n";
    const auto& members = value.asObject();

    for (std::size_t i = 0; i < members.size(); ++i) {
        out += inner + json::quote(members[i].first) + ": ";
        pretty(members[i].second, out, indent + 2, indent + 6 + members[i].first.size());
        out += i + 1 < members.size() ? ",\n" : "\n";
    }

    out += outer + "}";
}

// ---------------------------------------------------------------------------------------------------------------------
// Reading

class Reader
{
public:
    Reader(NativeRegistry& registry, std::string source, bool skipKnownModules)
        : m_registry(registry)
        , m_source(std::move(source))
        , m_skipKnownModules(skipKnownModules)
    {
    }

    void read(const Value& root)
    {
        if (!root.isObject()) {
            fail("the declarations are not a JSON object");
        }

        const auto& version = root["ikizama-natives"];

        if (version.kind() != Value::Kind::Integer) {
            fail("not a file of declarations of native modules (\"ikizama-natives\" is missing)");
        }

        if (version.asInteger() != NATIVE_DECLARATIONS_VERSION) {
            fail("version " + std::to_string(version.asInteger()) + " of the declarations is not supported (this " +
                 "version reads version " + std::to_string(NATIVE_DECLARATIONS_VERSION) + ")");
        }

        const auto& modules = array(root["modules"], "modules");
        std::set<std::string> read;

        // The modules, their enums and their classes first: the types of the members name them.
        for (const auto& module : modules) {
            const auto& name = string(module["name"], "the name of a module");

            if (m_registry.findModule(name)) {
                if (m_skipKnownModules && !read.contains(name)) {
                    continue;
                }

                fail("the module '" + name + "' is declared twice");
            }

            read.insert(name);
            auto& declared = m_registry.module(name);
            m_modules.emplace_back(&declared, &module);

            for (const auto& enumeration : array(module["enums"])) {
                readEnum(declared, enumeration);
            }

            for (const auto& klass : array(module["classes"])) {
                const auto& className = string(klass["name"], "the name of a class");

                if (declared.findClass(className)) {
                    fail("the class '" + name + "::" + className + "' is declared twice");
                }

                auto& created = declared.addClass(className);
                m_classes.emplace_back(&created, &klass);

                if (const auto* parameters = klass.find("typeParameters")) {
                    created.typeParameters(readTypeParameters(*parameters, created.qualifiedName()));
                }
            }
        }

        // The bases, in the order of the file (a base is declared before its subclasses).
        for (const auto& [klass, object] : m_classes) {
            if (const auto* base = object->find("base")) {
                const auto type = readType(*base, "the base of '" + klass->qualifiedName() + "'", klass);
                const auto* baseClass = type.isClass() ? m_registry.findClass(type.classId()) : nullptr;

                if (!baseClass || baseClass == klass || baseClass->isOrDerivesFrom(klass->qualifiedName())) {
                    fail("the base of the class '" + klass->qualifiedName() + "' is not a class of the host");
                }

                if (std::find_if(m_based.begin(), m_based.end(), [&](const auto* c) { return c == baseClass; }) ==
                        m_based.end() &&
                    hasBase(*baseClass)) {
                    fail("the base '" + baseClass->qualifiedName() + "' of the class '" + klass->qualifiedName() +
                         "' is declared after it");
                }

                if (type.typeArguments().size() != baseClass->typeParameters().size()) {
                    fail("the base of the class '" + klass->qualifiedName() + "' has the wrong type arguments");
                }

                klass->base(*baseClass, type.typeArguments());
            }

            m_based.push_back(klass);
        }

        for (const auto& [klass, object] : m_classes) {
            readMembers(*klass, *object);
        }

        for (const auto& [module, object] : m_modules) {
            readModuleMembers(*module, *object);
        }
    }

private:
    NativeRegistry& m_registry;
    std::string m_source;
    bool m_skipKnownModules;
    std::vector<std::pair<NativeModule*, const Value*>> m_modules;
    std::vector<std::pair<NativeClass*, const Value*>> m_classes;
    std::vector<const NativeClass*> m_based;

    [[noreturn]] void fail(const std::string& message) const
    {
        throw NativeDeclarationsError(m_source.empty() ? message : m_source + ": " + message);
    }

    bool hasBase(const NativeClass& klass) const
    {
        for (const auto& [declared, object] : m_classes) {
            if (declared == &klass) {
                return object->find("base") != nullptr;
            }
        }

        return false;
    }

    const Value::Array& array(const Value& value, const char* what = nullptr) const
    {
        static const Value::Array EMPTY;

        if (value.isNull() && !what) {
            return EMPTY;
        }

        if (!value.isArray()) {
            fail(std::string(what ? what : "a list") + " is not a JSON array");
        }

        return value.asArray();
    }

    const std::string& string(const Value& value, const std::string& what) const
    {
        if (!value.isString() || value.asString().empty()) {
            fail(what + " is missing");
        }

        return value.asString();
    }

    std::string documentation(const Value& object) const
    {
        const auto& value = object["documentation"];
        return value.isString() ? value.asString() : std::string();
    }

    Variant constant(const Value& value, const std::string& what) const
    {
        switch (value.kind()) {
            case Value::Kind::Null:
                return Variant();
            case Value::Kind::Bool:
                return Variant(static_cast<ikibool_t>(value.asBool()));
            case Value::Kind::Integer:
                return Variant(static_cast<ikiint64_t>(value.asInteger()));
            case Value::Kind::Double:
                return Variant(static_cast<ikireal64_t>(value.asDouble()));
            case Value::Kind::String:
                return Variant(RawString(value.asString()));
            default:
                fail(what + " is not a none, bool, int, real or string");
        }
    }

    // `'T`, `'T:ordered+add`: the type parameters of a generic class (their unique names are their names).
    std::vector<Type> readTypeParameters(const Value& value, const std::string& owner) const
    {
        std::vector<Type> parameters;
        std::set<std::string> names;

        for (const auto& item : array(value, "the type parameters")) {
            const auto& text = string(item, "a type parameter of '" + owner + "'");
            const auto colon = text.find(':');
            const auto name = text.substr(0, colon);

            if (name.size() < 2 || name[0] != '\'' || !names.insert(name).second) {
                fail("the type parameter '" + text + "' of '" + owner + "' is not valid");
            }

            TypeConstraints constraints;

            if (colon != std::string::npos) {
                std::string_view rest = std::string_view(text).substr(colon + 1);

                while (!rest.empty()) {
                    const auto plus = rest.find('+');
                    const auto constraint = typeConstraintNamed(rest.substr(0, plus));

                    if (!constraint) {
                        fail("the type parameter '" + text + "' of '" + owner + "' has an unknown constraint");
                    }

                    constraints.insert(*constraint);
                    rest = plus == std::string_view::npos ? std::string_view() : rest.substr(plus + 1);
                }
            }

            parameters.push_back(Type::typeParameter(name.substr(1), name.substr(1), constraints));
        }

        return parameters;
    }

    // A type written as its signature, with the classes and the enums of the registry (their bases, constraints and
    // generics) and the type parameters of the class.
    Type readType(const Value& value, const std::string& what, const NativeClass* owner) const
    {
        const auto& text = string(value, "the type of " + what);
        const auto parsed = Type::parse(text);

        if (!parsed) {
            fail("the type '" + text + "' of " + what + " cannot be read");
        }

        std::map<RawString, Type> parameters;

        if (owner) {
            for (const auto& parameter : owner->typeParameters()) {
                parameters.emplace(parameter.className(), parameter);
            }
        }

        return resolve(*parsed, parameters, text, what);
    }

    Type resolve(const Type& type,
                 const std::map<RawString, Type>& parameters,
                 const std::string& text,
                 const std::string& what) const
    {
        const auto all = [&](const std::vector<Type>& types) {
            std::vector<Type> result;

            for (const auto& t : types) {
                result.push_back(resolve(t, parameters, text, what));
            }

            return result;
        };

        switch (type.kind()) {
            case VariableType::Class: {
                const auto* klass = m_registry.findClass(type.classId());

                if (!klass) {
                    fail("the type '" + text + "' of " + what + " names the class '" + type.classId() +
                         "', which is not a class of the host declared here");
                }

                if (type.typeArguments().size() != klass->typeParameters().size()) {
                    fail("the type '" + text + "' of " + what + " gives the class '" + type.classId() +
                         "' the wrong number of type arguments");
                }

                return klass->isGeneric() ? klass->type().withTypeArguments(all(type.typeArguments())) : klass->type();
            }
            case VariableType::Enum: {
                const auto* enumeration = m_registry.findEnum(type.classId());

                if (!enumeration) {
                    fail("the type '" + text + "' of " + what + " names the enum '" + type.classId() +
                         "', which is not an enum of a native module declared here");
                }

                return enumeration->type();
            }
            case VariableType::Sum:
                fail("the type '" + text + "' of " + what + " is an enum with data of a script");
            case VariableType::TypeParameter: {
                const auto it = parameters.find(type.className());
                return it == parameters.end() ? type : it->second;
            }
            case VariableType::Function: {
                // The type parameters of a generic function hide the ones of the class with the same name.
                auto inner = parameters;

                for (const auto& parameter : type.typeParameters()) {
                    inner.erase(parameter.className());
                }

                std::vector<Type> params;

                for (const auto& parameter : type.parameters()) {
                    params.push_back(resolve(parameter, inner, text, what));
                }

                return Type::genericFunction(
                    type.typeParameters(), std::move(params), resolve(type.returnType(), inner, text, what));
            }
            case VariableType::List:
                return Type::list(resolve(type.element(), parameters, text, what));
            case VariableType::Map:
                return Type::map(resolve(type.key(), parameters, text, what),
                                 resolve(type.value(), parameters, text, what));
            case VariableType::Set:
            case VariableType::Deque:
            case VariableType::Heap:
            case VariableType::Generator:
                return Type::sequence(type.kind(), resolve(type.element(), parameters, text, what));
            case VariableType::Tuple:
                return Type::tuple(all(type.elements()));
            case VariableType::Union:
                return Type::unionOf(all(type.members()));
            default:
                return type;
        }
    }

    Type readFunctionType(const Value& value, const std::string& what, const NativeClass* owner) const
    {
        auto type = readType(value, what, owner);

        if (!type.isFunction()) {
            fail("the type of " + what + " is not a function type");
        }

        return type;
    }

    std::vector<NativeParameter> readParameters(const Value& object,
                                                const std::vector<Type>& types,
                                                const std::string& what) const
    {
        std::vector<NativeParameter> parameters;
        const auto& list = array(object["parameters"]);

        if (list.empty()) {
            return parameters;
        }

        if (list.size() != types.size()) {
            fail("the parameters of " + what + " are not one per parameter of its type");
        }

        bool defaults = false;

        for (std::size_t i = 0; i < list.size(); ++i) {
            const auto& name = string(list[i]["name"], "the name of a parameter of " + what);

            if (const auto* value = list[i].find("default")) {
                auto defaultValue = constant(*value, "the default value of '" + name + "' of " + what);
                const Type valueType(defaultValue.variableType());
                const auto members = types[i].members();

                if (std::find(members.begin(), members.end(), valueType) == members.end()) {
                    fail("the default value of '" + name + "' of " + what + " is not of the type of the parameter");
                }

                parameters.emplace_back(name, std::move(defaultValue));
                defaults = true;
            }
            else {
                if (defaults) {
                    fail("the parameter '" + name + "' of " + what + " has no default value after one that has");
                }

                parameters.emplace_back(name);
            }

            if (const auto* resource = list[i].find("resource"); resource != nullptr && resource->isBool()) {
                parameters.back().resource = resource->asBool();
            }

            if (const auto* regex = list[i].find("regex"); regex != nullptr && regex->isBool()) {
                parameters.back().regex = regex->asBool();
            }
        }

        return parameters;
    }

    // The implementation of a declared function: the program runs only in the application that defines it.
    NativeImplementation declaredOnly(const std::string& name) const
    {
        auto message = "'" + name + "' is only declared" + (m_source.empty() ? "" : " (by " + m_source + ")") +
                       ": the program runs in the application that defines its module";
        return [message = std::move(message)](NativeContext&, std::span<const Constant>) -> Constant {
            throw NativeError("E0516", message);
        };
    }

    void readEnum(NativeModule& module, const Value& object)
    {
        const auto& name = string(object["name"], "the name of an enum of '" + module.name() + "'");
        const auto qualified = module.name() + "::" + name;

        if (module.findEnum(name)) {
            fail("the enum '" + qualified + "' is declared twice");
        }

        std::vector<std::pair<RawString, ikiint64_t>> members;
        std::set<RawString> names;
        std::set<ikiint64_t> values;

        for (const auto& member : array(object["members"], "the values of an enum")) {
            if (!member.isArray() || member.asArray().size() != 2 || !member[0].isString() ||
                member[1].kind() != Value::Kind::Integer) {
                fail("a value of the enum '" + qualified + "' is not a pair [name, int]");
            }

            if (!names.insert(member[0].asString()).second || !values.insert(member[1].asInteger()).second) {
                fail("the enum '" + qualified + "' has two values with the same name or int");
            }

            members.emplace_back(member[0].asString(), member[1].asInteger());
        }

        module.addEnum(name, std::move(members));

        if (const auto text = documentation(object); !text.empty()) {
            module.document(name, text);
        }
    }

    void readMembers(NativeClass& klass, const Value& object)
    {
        const auto qualified = klass.qualifiedName();

        if (const auto text = documentation(object); !text.empty()) {
            klass.document({}, text);
        }

        if (const auto& children = object["children"]; children.isString()) {
            klass.children(children.asString());
        }

        if (const auto* constructor = object.find("constructor")) {
            std::vector<Type> types;

            for (const auto& item : array((*constructor)["parameterTypes"], "the parameter types of a constructor")) {
                types.push_back(readType(item, "the constructor of '" + qualified + "'", &klass));
            }

            auto parameters = readParameters(*constructor, types, "the constructor of '" + qualified + "'");
            klass.constructor(types, declaredOnly(qualified), std::move(parameters));

            // The static functions are read later, with their own flag.
            if ((*constructor)["pure"].asBool()) {
                klass.pure();
            }

            if (const auto text = documentation(*constructor); !text.empty()) {
                klass.document("init", text);
            }
        }

        if (object["immutable"].asBool()) {
            klass.immutable();
        }

        std::set<RawString> names;
        const auto unique = [&](const std::string& name) {
            if (!names.insert(name).second) {
                fail("the member '" + name + "' of the class '" + qualified + "' is declared twice");
            }
        };

        for (const auto& property : array(object["properties"])) {
            const auto& name = string(property["name"], "the name of a property of '" + qualified + "'");
            unique(name);
            const auto what = "the property '" + qualified + "::" + name + "'";
            const auto type = readType(property["type"], what, &klass);

            if (const auto* inherited = klass.baseClass() ? klass.baseClass()->findProperty(name) : nullptr) {
                const auto view = klass.type().asClass(inherited->owner->qualifiedName());
                const auto expected = view ? inherited->type.substituted(view->typeBindings()) : inherited->type;
                const bool readOnly = property["readOnly"].asBool();
                // U14: a read-only one may have a more specific type (NativeClass::property()).
                const bool covariant = inherited->isReadOnly() && readOnly && isAssignable(expected, type);

                if ((expected != type && !covariant) || (!inherited->isReadOnly() && readOnly)) {
                    fail(what + " redefines the property of its base with another type or without a setter");
                }
            }

            klass.property(
                name,
                type,
                declaredOnly(qualified + "::" + name),
                property["readOnly"].asBool() ? NativeImplementation() : declaredOnly(qualified + "::" + name),
                documentation(property));
            // U10: the metadata for the tools.
            PropertyMetadata metadata;

            if (const auto& group = property["group"]; group.isString()) {
                metadata.group = group.asString();
            }

            if (const auto* value = property.find("default")) {
                metadata.defaultValue = constant(*value, "the default of " + what);
            }

            const auto number = [&](const char* key) -> std::optional<double> {
                const auto& value = property[key];

                if (value.isNull()) {
                    return std::nullopt;
                }

                if (!value.isNumber()) {
                    fail("the " + std::string(key) + " of " + what + " is not a number");
                }

                return value.asDouble();
            };
            metadata.minimum = number("minimum");
            metadata.maximum = number("maximum");
            metadata.step = number("step");

            if (const auto& editor = property["editor"]; editor.isString()) {
                metadata.editor = editor.asString();
            }

            if (!metadata.empty()) {
                klass.metadata(name, std::move(metadata));
            }

            if (const auto& tracking = property["tracking"]; !tracking.isNull()) {
                const auto it =
                    std::find_if(std::begin(TRACKING_NAMES), std::end(TRACKING_NAMES), [&](const auto& entry) {
                        return tracking.isString() && tracking.asString() == entry.second;
                    });
                if (it == std::end(TRACKING_NAMES)) {
                    fail("the tracking of " + what + " is unknown");
                }

                klass.tracking(name, it->first);
            }
        }

        if (const auto& container = object["container"]; container.isString()) {
            if (!klass.findProperty(container.asString())) {
                fail("the container of the class '" + qualified + "' is not one of its properties");
            }

            klass.container(container.asString());
        }

        for (const auto& method : array(object["methods"])) {
            const auto& name = string(method["name"], "the name of a method of '" + qualified + "'");
            unique(name);
            const auto what = "the method '" + qualified + "::" + name + "'";
            const auto type = readFunctionType(method["type"], what, &klass);

            if (const auto* inherited = klass.baseClass() ? klass.baseClass()->findMethod(name) : nullptr) {
                const auto view = klass.type().asClass(inherited->ofClass->qualifiedName());
                const auto expected =
                    withoutInstance(view ? inherited->type.substituted(view->typeBindings()) : inherited->type);
                if (expected != type) {
                    fail(what + " redefines the method of its base with another type");
                }
            }

            if (klass.baseClass() && klass.baseClass()->findProperty(name)) {
                fail(what + " has the name of a property of its base");
            }

            auto parameters = readParameters(method, type.parameters(), what);
            klass.method(name, type, declaredOnly(qualified + "::" + name), std::move(parameters));

            if (method["overridable"].asBool() && !klass.findMethod(name)->overridable) {
                klass.overridable({name.c_str()});
            }

            if (const auto text = documentation(method); !text.empty()) {
                klass.document(name, text);
            }
        }

        std::map<RawString, std::vector<Type>> statics;

        for (const auto& function : array(object["staticFunctions"])) {
            const auto& name = string(function["name"], "the name of a static function of '" + qualified + "'");
            const auto what = "the static function '" + qualified + "::" + name + "'";

            if (klass.findMethod(name) || klass.findProperty(name)) {
                fail(what + " has the name of a method or a property");
            }

            const auto type = readFunctionType(function["type"], what, nullptr);
            auto& types = statics[name];

            if (std::find(types.begin(), types.end(), type) != types.end()) {
                fail(what + " is declared twice with the same type");
            }

            types.push_back(type);
            auto parameters = readParameters(function, type.parameters(), what);
            klass.staticFunction(name, type, declaredOnly(qualified + "::" + name), std::move(parameters));

            if (function["pure"].asBool()) {
                const_cast<NativeFunction*>(klass.staticOverloads(name).back())->pure = true;
            }

            if (const auto text = documentation(function); !text.empty()) {
                klass.document(name, text);
            }
        }

        for (const auto& constant : array(object["constants"])) {
            const auto& name = string(constant["name"], "the name of a constant of '" + qualified + "'");

            if (klass.findMethod(name) || statics.contains(name) || klass.constants().contains(name)) {
                fail("the constant '" + qualified + "::" + name + "' has the name of another member");
            }

            klass.constant(name, this->constant(constant["value"], "the constant '" + qualified + "::" + name + "'"));

            if (const auto text = documentation(constant); !text.empty()) {
                klass.document(name, text);
            }
        }

        for (const auto& item : array(object["implements"])) {
            const auto& name = string(item, "a constraint of '" + qualified + "'");
            const auto constraint = typeConstraintNamed(name);

            if (!constraint || std::find(std::begin(CLASS_CONSTRAINTS), std::end(CLASS_CONSTRAINTS), *constraint) ==
                                   std::end(CLASS_CONSTRAINTS)) {
                fail("the class '" + qualified + "' implements the unknown constraint '" + name + "'");
            }

            checkImplements(klass, *constraint);
            klass.implements(*constraint);
        }
    }

    // What NativeClass::implements() asserts, as an error of the file.
    void checkImplements(const NativeClass& klass, TypeConstraint constraint) const
    {
        const auto has = [&](const char* name, std::vector<Type> parameters, VariableType returns) {
            const auto* method = klass.findMethod(name);
            std::vector<Type> withThis{klass.type()};
            withThis.insert(withThis.end(), parameters.begin(), parameters.end());
            return method && method->type == Type::function(std::move(withThis), Type(returns));
        };
        bool valid = true;

        switch (constraint) {
            case TypeConstraint::Printable:
                valid = has("toString", {}, VariableType::String);
                break;
            case TypeConstraint::Ordered:
                valid = has("compare", {klass.type()}, VariableType::Int) &&
                        has("equals", {klass.type()}, VariableType::Bool);
                break;
            case TypeConstraint::Equatable:
                valid = has("equals", {klass.type()}, VariableType::Bool);
                break;
            case TypeConstraint::Key:
                valid = has("hash", {}, VariableType::Int) && has("equals", {klass.type()}, VariableType::Bool);
                break;
            case TypeConstraint::Negate:
                valid = klass.findMethod("negate") != nullptr;
                break;
            default: {
                const auto name = typeConstraintName(constraint);
                valid = klass.findMethod(name) || klass.findMethod(name + "Right");
                break;
            }
        }

        if (!valid) {
            fail("the class '" + klass.qualifiedName() + "' implements '" + typeConstraintName(constraint) +
                 "' without its methods");
        }
    }

    void readModuleMembers(NativeModule& module, const Value& object)
    {
        const auto& name = module.name();

        if (const auto text = documentation(object); !text.empty()) {
            module.document({}, text);
        }

        std::map<RawString, std::vector<Type>> functions;

        for (const auto& function : array(object["functions"])) {
            const auto& functionName = string(function["name"], "the name of a function of '" + name + "'");
            const auto what = "the function '" + name + "::" + functionName + "'";

            if (module.findClass(functionName) || module.findEnum(functionName)) {
                fail(what + " has the name of a class or an enum");
            }

            const auto type = readFunctionType(function["type"], what, nullptr);
            auto& types = functions[functionName];

            if (std::find(types.begin(), types.end(), type) != types.end()) {
                fail(what + " is declared twice with the same type");
            }

            types.push_back(type);
            auto parameters = readParameters(function, type.parameters(), what);
            module.add(functionName, type, declaredOnly(name + "::" + functionName), std::move(parameters));

            if (function["convertsToText"].asBool()) {
                module.convertToText(functionName, type);
            }

            if (function["pure"].asBool()) {
                const_cast<NativeFunction*>(module.overloads(functionName).back())->pure = true;
            }

            if (const auto text = documentation(function); !text.empty()) {
                for (const auto* overload : module.overloads(functionName)) {
                    if (overload->type == type) {
                        const_cast<NativeFunction*>(overload)->documentation = text;
                    }
                }
            }
        }

        if (const auto& components = object["components"]; components.isObject()) {
            NativeComponents declared{string(components["item"], "the class of the items of '" + name + "'"),
                                      string(components["property"], "the class of the properties of '" + name + "'"),
                                      string(components["signal"], "the class of the signals of '" + name + "'")};
            // U15.
            if (components["motion"].isString()) {
                declared.motion = string(components["motion"], "the class of the motions of '" + name + "'");
            }

            for (const auto& value : array(components["animated"])) {
                declared.animated.push_back(string(value, "a class of values animated by '" + name + "'"));
            }

            for (const auto& value : array(components["objects"])) {
                declared.objects.push_back(string(value, "a class of the objects of the trees of '" + name + "'"));
            }

            // U23.
            if (components["view"].isString()) {
                declared.view = string(components["view"], "the class of the views of '" + name + "'");
            }

            if (components["model"].isString()) {
                declared.model = string(components["model"], "the class of the models of '" + name + "'");
            }

            // U35.
            if (components["metadata"].isString()) {
                declared.metadata = string(components["metadata"], "the attribute of the metadata of '" + name + "'");
            }

            if (components["palette"].isString()) {
                declared.palette = string(components["palette"], "the attribute of the palette of '" + name + "'");
            }

            std::vector<RawString> classes{declared.item, declared.property, declared.signal};

            for (const auto* className : {&declared.motion, &declared.view, &declared.model}) {
                if (!className->empty()) {
                    classes.push_back(*className);
                }
            }

            classes.insert(classes.end(), declared.animated.begin(), declared.animated.end());
            classes.insert(classes.end(), declared.objects.begin(), declared.objects.end());

            for (const auto& className : classes) {
                if (!module.findClass(className)) {
                    fail("the module '" + name + "' has no class '" + className + "' for its components");
                }
            }

            module.components(std::move(declared));
        }

        for (const auto& constant : array(object["constants"])) {
            const auto& constantName = string(constant["name"], "the name of a constant of '" + name + "'");

            if (functions.contains(constantName) || module.findClass(constantName) || module.findEnum(constantName) ||
                module.constants().contains(constantName)) {
                fail("the constant '" + name + "::" + constantName + "' has the name of another member");
            }

            module.constant(constantName,
                            this->constant(constant["value"], "the constant '" + name + "::" + constantName + "'"));
            if (const auto text = documentation(constant); !text.empty()) {
                module.document(constantName, text);
            }
        }

        for (const auto& attribute : array(object["attributes"])) {
            NativeAttribute declared;
            declared.name = string(attribute["name"], "the name of an attribute of '" + name + "'");
            const auto what = "the attribute '" + name + "::" + declared.name + "'";

            if (module.findAttribute(declared.name)) {
                fail(what + " is declared twice");
            }

            declared.description = documentation(attribute);

            for (const auto& target : array(attribute["targets"], "the targets of an attribute")) {
                const auto it = std::find_if(std::begin(TARGET_NAMES), std::end(TARGET_NAMES), [&](const auto& entry) {
                    return target.isString() && target.asString() == entry.second;
                });

                if (it == std::end(TARGET_NAMES)) {
                    fail(what + " has an unknown target");
                }

                declared.targets |= static_cast<unsigned>(it->first);
            }

            if (declared.targets == 0) {
                fail(what + " has no target");
            }

            for (const auto& parameter : array(attribute["parameters"])) {
                NativeAttribute::Parameter p;
                p.name = string(parameter["name"], "the name of a parameter of " + what);
                const auto& kind = parameter["kind"];
                const auto it =
                    std::find_if(std::begin(PARAMETER_KINDS), std::end(PARAMETER_KINDS), [&](const auto& entry) {
                        return kind.isString() && kind.asString() == entry.second;
                    });
                if (it == std::end(PARAMETER_KINDS)) {
                    fail("the parameter '" + p.name + "' of " + what + " has an unknown kind");
                }

                p.kind = it->first;
                p.positional = parameter["positional"].asBool();
                p.required = parameter["required"].asBool();
                declared.parameters.push_back(std::move(p));
            }

            module.attribute(std::move(declared));
        }
    }
};

} // namespace

std::string ikizama::core::common::writeNativeDeclarations(const NativeRegistry& registry,
                                                           const std::vector<RawString>& modules)
{
    // The modules whose classes extend the classes of another module after that module.
    std::vector<RawString> order;
    std::set<RawString> placed;
    const auto place = [&](const auto& self, const RawString& name) -> void {
        if (!placed.insert(name).second) {
            return;
        }

        const auto* module = registry.findModule(name);

        for (const auto& className : module->classNames()) {
            for (const auto* base = module->findClass(className)->baseClass(); base; base = base->baseClass()) {
                if (base->module() != name) {
                    self(self, base->module());
                }
            }
        }

        order.push_back(name);
    };

    for (const auto& name : registry.moduleNames()) {
        if (modules.empty() || std::find(modules.begin(), modules.end(), name) != modules.end()) {
            place(place, name);
        }
    }

    auto list = Value::makeArray();

    for (const auto& name : order) {
        if (modules.empty() || std::find(modules.begin(), modules.end(), name) != modules.end()) {
            list.push(writeModule(*registry.findModule(name)));
        }
    }

    const auto root =
        Value::makeObject({{"ikizama-natives", NATIVE_DECLARATIONS_VERSION}, {"modules", std::move(list)}});
    std::string out;
    pretty(root, out, 0, 0);
    out += "\n";
    return out;
}

void ikizama::core::common::readNativeDeclarations(std::string_view text,
                                                   NativeRegistry& registry,
                                                   const std::string& source,
                                                   bool skipKnownModules)
{
    Value root;

    try {
        root = json::parse(text);
    } catch (const json::ParseError& error) {
        throw NativeDeclarationsError((source.empty() ? std::string() : source + ": ") + error.what());
    }

    Reader(registry, source, skipKnownModules).read(root);
}
