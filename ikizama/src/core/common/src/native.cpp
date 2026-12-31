#include <ikizama/core/common/native.h>

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/constantoperation.h>

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <set>
#include <tuple>

using namespace ikizama::core::common;

namespace {

// T63: the parameters given to a native function match its parameter types; the default values come last and have the
// type of their parameter.
[[maybe_unused]] bool validParameters(const std::vector<NativeParameter>& parameters, const std::vector<Type>& types)
{
    if (parameters.empty()) {
        return true;
    }

    if (parameters.size() != types.size()) {
        return false;
    }

    bool defaults = false;

    for (std::size_t i = 0; i < parameters.size(); ++i) {
        if (parameters[i].name.empty()) {
            return false;
        }

        if (!parameters[i].defaultValue) {
            if (defaults) {
                return false;
            }

            continue;
        }

        defaults = true;
        const Type value(parameters[i].defaultValue->variableType());
        const auto& type = types[i];
        // A copy: one for both ends of the search.
        const auto members = type.isUnion() ? type.members() : std::vector<Type>();

        if (value != type && std::find(members.begin(), members.end(), value) == members.end()) {
            return false;
        }
    }

    return true;
}

} // namespace

NativeClass& NativeClass::method(const RawString& name,
                                 const Type& type,
                                 NativeImplementation implementation,
                                 std::vector<NativeParameter> names)
{
    assert(type.isFunction());
    assert(!m_methods.contains(name) && !findProperty(name));
    assert(validParameters(names, type.parameters()));

    std::vector<Type> parameters{this->type()};
    parameters.insert(parameters.end(), type.parameters().begin(), type.parameters().end());
    auto function = std::make_unique<NativeFunction>();
    function->module = m_module;
    function->name = m_name + "::" + name;
    // T78b: a generic method keeps its own type parameters.
    function->type = Type::genericFunction(type.typeParameters(), std::move(parameters), type.returnType());
    function->implementation = std::move(implementation);
    function->ofClass = this;
    function->member = name;

    if (!names.empty()) {
        names.insert(names.begin(), NativeParameter("this"));
    }

    function->parameters = std::move(names);
    // T78a: a redefinition has the type of the method of the base (the instance aside).
    // T78b: with the type arguments that the class gives to the base.
    [[maybe_unused]] const auto* inherited = m_base ? m_base->findMethod(name) : nullptr;
    [[maybe_unused]] const auto inheritedType =
        inherited ? asSeenHere(inherited->type, *inherited->ofClass) : function->type;
    assert(!inherited || (std::equal(inheritedType.parameters().begin() + 1,
                                     inheritedType.parameters().end(),
                                     function->type.parameters().begin() + 1,
                                     function->type.parameters().end()) &&
                          inheritedType.returnType() == function->type.returnType()));
    // T78c: the redefinition of an overridable method is overridable too.
    if (inherited && inherited->overridable) {
        makeOverridable(*function);
    }

    function->pure = m_immutable;
    m_methods[name] = std::move(function);
    return *this;
}

NativeClass& NativeClass::overridable(std::initializer_list<const char*> names)
{
    for (const auto* name : names) {
        const auto it = m_methods.find(name);
        assert(it != m_methods.end() && "an overridable method is declared by the class, before");

        if (it != m_methods.end() && !it->second->overridable) {
            makeOverridable(*it->second);
        }
    }

    return *this;
}

void NativeClass::makeOverridable(NativeFunction& method)
{
    auto twin = std::make_unique<NativeFunction>(method);
    twin->linkName = m_name + "::super." + method.member;
    method.overridable = true;
    method.direct = twin.get();
    m_directMethods[method.member] = std::move(twin);
}

Type NativeClass::type() const
{
    const auto type = Type::classType(qualifiedName(), qualifiedName(), m_ancestors, m_constraints, m_generics);
    // T78b: a generic class with its own type parameters.
    return isGeneric() ? type.withTypeArguments(m_generics->typeParameters) : type;
}

NativeClass& NativeClass::typeParameters(std::vector<Type> parameters)
{
    assert(!isGeneric() && !m_base && m_methods.empty() && m_properties.empty() && !m_constructor && m_statics.empty());
    [[maybe_unused]] std::set<RawString> names;

    for ([[maybe_unused]] const auto& parameter : parameters) {
        assert(parameter.isTypeParameter() && parameter.classId() == parameter.className());
        assert(names.insert(parameter.className()).second);
    }

    m_generics->typeParameters = std::move(parameters);
    return *this;
}

NativeClass& NativeClass::base(const NativeClass& base, std::vector<Type> typeArguments)
{
    assert(!m_base && &base != this && !base.isOrDerivesFrom(qualifiedName()));
    assert(m_methods.empty() && m_properties.empty());
    assert(typeArguments.size() == base.typeParameters().size());
    m_base = &base;
    m_ancestors->clear();
    m_ancestors->push_back(base.qualifiedName());
    m_ancestors->insert(m_ancestors->end(), base.ancestors().begin(), base.ancestors().end());
    // T78b: the bases as types: the base with these type arguments, its own bases as it sees them with them.
    const auto baseType = base.type().withTypeArguments(std::move(typeArguments));
    const auto bindings = baseType.typeBindings();
    m_generics->ancestors.clear();
    m_generics->ancestors.push_back(baseType);

    for (const auto& ancestor : base.ancestorTypes()) {
        m_generics->ancestors.push_back(ancestor.substituted(bindings));
    }

    // The constraints of the base are the class's too (its methods are inherited).
    *m_constraints = base.constraints();
    return *this;
}

NativeClass& NativeClass::trace(NativeTraceFunction function)
{
    m_trace = std::move(function);
    return *this;
}

void NativeClass::traceData(const void* data, Tracer& tracer) const
{
    if (m_base) {
        m_base->traceData(data, tracer);
    }

    if (m_trace) {
        m_trace(data, tracer);
    }
}

bool NativeClass::isTraced() const
{
    for (const auto* klass = this; klass; klass = klass->m_base) {
        if (klass->m_trace) {
            return true;
        }
    }

    return false;
}

std::vector<RawString> NativeClass::typeParameterSignatures() const
{
    std::vector<RawString> signatures;

    for (const auto& parameter : typeParameters()) {
        const auto constraints = parameter.constraints();
        signatures.push_back(parameter.signature() +
                             (constraints.empty() ? RawString() : ":" + typeConstraintsName(constraints, "+")));
    }

    return signatures;
}

std::vector<RawString> NativeClass::ancestorSignatures() const
{
    std::vector<RawString> signatures;

    for (const auto& ancestor : ancestorTypes()) {
        signatures.push_back(ancestor.signature());
    }

    return signatures;
}

Type NativeClass::asSeenHere(const Type& type, const NativeClass& owner) const
{
    const auto view = this->type().asClass(owner.qualifiedName());
    return view ? type.substituted(view->typeBindings()) : type;
}

bool NativeClass::isOrDerivesFrom(const RawString& qualifiedName) const
{
    return this->qualifiedName() == qualifiedName ||
           std::find(m_ancestors->begin(), m_ancestors->end(), qualifiedName) != m_ancestors->end();
}

NativeClass& NativeClass::property(const RawString& name,
                                   const Type& type,
                                   NativeImplementation getter,
                                   NativeImplementation setter,
                                   RawString documentation)
{
    assert(!m_properties.contains(name) && !findMethod(name) && !m_statics.contains(name) &&
           !m_constants.contains(name));
    assert(getter);
    // T78a: a redefinition has the type of the property of the base, and a setter when the base has one. U14: a
    // read-only one may have a more specific type, assignable to the base's (`ui::Text::properties`, a
    // `ui::TextProperties`, redefines `ui::Item::properties`, a `ui::ItemProperties`).
    [[maybe_unused]] const auto* inherited = m_base ? m_base->findProperty(name) : nullptr;
    assert(!inherited ||
           (asSeenHere(inherited->type, *inherited->owner) == type && (inherited->isReadOnly() || setter)) ||
           (inherited->isReadOnly() && !setter && isAssignable(asSeenHere(inherited->type, *inherited->owner), type)));

    auto property = std::make_unique<NativeProperty>();
    property->name = name;
    property->type = type;
    property->owner = this;
    property->documentation = std::move(documentation);
    const auto accessor = [&](NativeFunction::Accessor kind, std::vector<Type> parameters) {
        auto function = std::make_unique<NativeFunction>();
        function->module = m_module;
        function->name = m_name + "::" + name;
        function->type = Type::function(std::move(parameters), type);
        function->ofClass = this;
        function->member = name;
        function->accessor = kind;
        return function;
    };
    property->getter = accessor(NativeFunction::Accessor::Getter, {this->type()});
    property->getter->implementation = std::move(getter);
    property->getter->parameters = {NativeParameter("this")};

    if (setter) {
        property->setter = accessor(NativeFunction::Accessor::Setter, {this->type(), type});
        // The value of the assignment is the value given.
        property->setter->implementation = [setter = std::move(setter)](NativeContext& context,
                                                                        std::span<const Constant> arguments) {
            std::ignore = setter(context, arguments);
            return arguments[1];
        };
        property->setter->parameters = {NativeParameter("this"), NativeParameter("value")};
    }

    m_properties[name] = std::move(property);
    return *this;
}

const NativeProperty* NativeClass::findProperty(const RawString& name) const
{
    for (const auto* klass = this; klass; klass = klass->m_base) {
        if (const auto it = klass->m_properties.find(name); it != klass->m_properties.end()) {
            return it->second.get();
        }
    }

    return nullptr;
}

std::vector<RawString> NativeClass::propertyNames() const
{
    std::set<RawString> names;

    for (const auto* klass = this; klass; klass = klass->m_base) {
        for (const auto& [name, property] : klass->m_properties) {
            names.insert(name);
        }
    }

    return {names.begin(), names.end()};
}

const NativeFunction* NativeClass::implementationFor(const NativeFunction& function) const
{
    for (const auto* klass = this; klass && klass != function.ofClass; klass = klass->m_base) {
        if (function.accessor == NativeFunction::Accessor::None) {
            if (const auto it = klass->m_methods.find(function.member); it != klass->m_methods.end()) {
                return it->second.get();
            }

            continue;
        }

        if (const auto it = klass->m_properties.find(function.member); it != klass->m_properties.end()) {
            const auto* found = function.accessor == NativeFunction::Accessor::Getter ? it->second->getter.get()
                                                                                      : it->second->setter.get();
            if (found) {
                return found;
            }
        }
    }

    return &function;
}

NativeClass& NativeClass::implements(TypeConstraint constraint)
{
    [[maybe_unused]] const auto has = [this](const char* name, std::vector<Type> parameters, VariableType returns) {
        const auto* method = findMethod(name);
        std::vector<Type> withThis{type()};
        withThis.insert(withThis.end(), parameters.begin(), parameters.end());
        return method && method->type == Type::function(std::move(withThis), Type(returns));
    };

    switch (constraint) {
        case TypeConstraint::Printable:
            assert(has("toString", {}, VariableType::String));
            m_constraints->printable = true;
            break;
        case TypeConstraint::Ordered:
            assert(has("compare", {type()}, VariableType::Int));
            m_constraints->ordered = true;
            [[fallthrough]];
        case TypeConstraint::Equatable:
            assert(has("equals", {type()}, VariableType::Bool));
            m_constraints->equatable = true;
            break;
        case TypeConstraint::Key:
            assert(has("hash", {}, VariableType::Int));
            assert(has("equals", {type()}, VariableType::Bool));
            m_constraints->key = true;
            m_constraints->equatable = true;
            break;
        // T34d: the method of the operator takes an instance and returns one (the overloads of other types are free).
        case TypeConstraint::Add:
        case TypeConstraint::Subtract:
        case TypeConstraint::Multiply:
        case TypeConstraint::Divide:
        case TypeConstraint::Remainder:
        case TypeConstraint::Negate: {
            // T34d: `add` and/or `addRight` (one method per name: no overloads); the type parameters take the class when
            // `add` takes an instance and returns one, `negate` returns one.
            const auto name = typeConstraintName(constraint);
            const auto* method = findMethod(name);
            assert(method || (constraint != TypeConstraint::Negate && findMethod(name + "Right")));
            m_constraints->operators.insert(constraint);
            const auto selfType = constraint == TypeConstraint::Negate ? Type::function({type()}, type())
                                                                       : Type::function({type(), type()}, type());
            if (method && method->type == selfType) {
                setOperator(*m_constraints, constraint);
            }

            break;
        }
        case TypeConstraint::None:
        case TypeConstraint::Numeric:
            assert(false && "a class can implement printable, equatable, ordered, key and the operators");
            break;
    }

    return *this;
}

NativeClass& NativeClass::constructor(std::vector<Type> parameters,
                                      NativeImplementation implementation,
                                      std::vector<NativeParameter> names)
{
    assert(validParameters(names, parameters));
    auto function = std::make_unique<NativeFunction>();
    function->module = m_module;
    function->name = m_name + "::init";
    // T78b: the constructor of a generic class is a generic function, its type arguments inferred from the arguments.
    function->type = Type::genericFunction(typeParameters(), std::move(parameters), type());
    function->implementation = std::move(implementation);
    function->parameters = std::move(names);
    // T78c: `super.init(...)` in a class of the program that extends this class: the instance first, returns none.
    auto base = std::make_unique<NativeFunction>();
    base->module = m_module;
    base->name = function->name;
    base->linkName = m_name + "::super.init";
    base->constructsBase = true;
    std::vector<Type> withInstance{type()};
    withInstance.insert(withInstance.end(), function->type.parameters().begin(), function->type.parameters().end());
    base->type = Type::genericFunction(typeParameters(), std::move(withInstance), Type());
    base->implementation = [constructor = function.get()](NativeContext& context, std::span<const Constant> arguments) {
        return context.constructBase(*constructor, arguments.front(), arguments.subspan(1));
    };

    if (!function->parameters.empty()) {
        base->parameters = function->parameters;
        base->parameters.insert(base->parameters.begin(), NativeParameter("this"));
    }

    m_constructor = std::move(function);
    m_baseConstructor = std::move(base);
    return *this;
}

NativeClass& NativeClass::staticFunction(const RawString& name,
                                         const Type& type,
                                         NativeImplementation implementation,
                                         std::vector<NativeParameter> parameters)
{
    assert(type.isFunction());
    assert(!findMethod(name) && !m_constants.contains(name));
    assert(validParameters(parameters, type.parameters()));
    assert(std::none_of(
        m_statics[name].begin(), m_statics[name].end(), [&type](const auto& f) { return f->type == type; }));

    auto function = std::make_unique<NativeFunction>();
    function->module = m_module;
    function->name = m_name + "::" + name;
    function->type = type;
    function->implementation = std::move(implementation);
    function->parameters = std::move(parameters);
    m_statics[name].push_back(std::move(function));
    return *this;
}

NativeClass& NativeClass::constant(const RawString& name, Variant value)
{
    assert(!findMethod(name) && !m_statics.contains(name));
    m_constants[name] = std::move(value);
    return *this;
}

std::vector<const NativeFunction*> NativeClass::staticOverloads(const RawString& name) const
{
    std::vector<const NativeFunction*> result;

    if (const auto it = m_statics.find(name); it != m_statics.end()) {
        for (const auto& function : it->second) {
            result.push_back(function.get());
        }
    }

    return result;
}

std::vector<RawString> NativeClass::staticNames() const
{
    std::vector<RawString> result;

    for (const auto& [name, functions] : m_statics) {
        result.push_back(name);
    }

    return result;
}

const NativeFunction* NativeClass::findMethod(const RawString& name) const
{
    for (const auto* klass = this; klass; klass = klass->m_base) {
        if (const auto it = klass->m_methods.find(name); it != klass->m_methods.end()) {
            return it->second.get();
        }
    }

    return nullptr;
}

std::vector<RawString> NativeClass::methodNames() const
{
    std::set<RawString> names;

    for (const auto* klass = this; klass; klass = klass->m_base) {
        for (const auto& [name, method] : klass->m_methods) {
            names.insert(name);
        }
    }

    return {names.begin(), names.end()};
}

NativeModule& NativeModule::constant(const RawString& name, Variant value)
{
    m_constants[name] = std::move(value);
    return *this;
}

NativeClass& NativeModule::addClass(const RawString& name)
{
    auto& klass = m_classes[name];

    if (!klass) {
        klass = std::make_unique<NativeClass>(m_name, name);
    }

    return *klass;
}

const NativeEnum& NativeModule::addEnum(const RawString& name, std::vector<std::pair<RawString, ikiint64_t>> members)
{
    assert(!m_enums.contains(name) && !m_classes.contains(name) && !m_functions.contains(name) &&
           !m_constants.contains(name));
    assert(std::all_of(members.begin(), members.end(), [&members](const auto& member) {
        return std::count_if(members.begin(), members.end(), [&member](const auto& other) {
                   return other.first == member.first || other.second == member.second;
               }) == 1;
    }));
    auto enumeration = std::make_unique<NativeEnum>();
    enumeration->module = m_name;
    enumeration->name = name;
    enumeration->members = std::move(members);
    return *(m_enums[name] = std::move(enumeration));
}

const NativeEnum& NativeModule::addEnum(const RawString& name, std::initializer_list<const char*> members)
{
    std::vector<std::pair<RawString, ikiint64_t>> values;

    for (const auto& member : members) {
        values.emplace_back(member, static_cast<ikiint64_t>(values.size()));
    }

    return addEnum(name, std::move(values));
}

NativeModule& NativeModule::attribute(NativeAttribute attribute)
{
    assert(!attribute.name.empty() && !m_attributes.contains(attribute.name) && attribute.targets != 0);
    const auto name = attribute.name;
    m_attributes.emplace(name, std::move(attribute));
    return *this;
}

const NativeAttribute* NativeModule::findAttribute(const RawString& name) const
{
    const auto it = m_attributes.find(name);
    return it == m_attributes.end() ? nullptr : &it->second;
}

const NativeEnum* NativeModule::findEnum(const RawString& name) const
{
    const auto it = m_enums.find(name);
    return it == m_enums.end() ? nullptr : it->second.get();
}

std::vector<RawString> NativeModule::enumNames() const
{
    std::vector<RawString> result;

    for (const auto& [name, enumeration] : m_enums) {
        result.push_back(name);
    }

    return result;
}

const NativeClass* NativeModule::findClass(const RawString& name) const
{
    const auto it = m_classes.find(name);
    return it == m_classes.end() ? nullptr : it->second.get();
}

std::vector<RawString> NativeModule::classNames() const
{
    std::vector<RawString> result;

    for (const auto& [name, klass] : m_classes) {
        result.push_back(name);
    }

    return result;
}

NativeModule& NativeModule::add(const RawString& name,
                                const Type& type,
                                NativeImplementation implementation,
                                std::vector<NativeParameter> parameters)
{
    assert(type.isFunction());
    assert(!find(name, type));
    assert(validParameters(parameters, type.parameters()));

    auto function = std::make_unique<NativeFunction>();
    function->module = m_name;
    function->name = name;
    function->type = type;
    function->implementation = std::move(implementation);
    function->parameters = std::move(parameters);
    m_functions[name].push_back(std::move(function));
    return *this;
}

NativeModule& NativeModule::parameters(const RawString& name, const std::vector<NativeParameter>& parameters)
{
    [[maybe_unused]] bool found = false;

    for (auto& overload : m_functions[name]) {
        if (overload->type.parameters().size() == parameters.size()) {
            assert(validParameters(parameters, overload->type.parameters()));
            overload->parameters = parameters;
            found = true;
        }
    }

    assert(found);
    return *this;
}

bool ikizama::core::common::isConvertedToText(const NativeFunction* function,
                                              const Type& parameter,
                                              const Type& argument)
{
    return function && function->convertsToText && parameter.kind() == VariableType::String &&
           !isAssignable(parameter, argument) && satisfies(argument, TypeConstraint::Printable);
}

NativeModule& NativeModule::convertToText(const RawString& name, const Type& type)
{
    const auto it = m_functions.find(name);
    assert(it != m_functions.end());

    for (auto& function : it->second) {
        if (function->type == type) {
            function->convertsToText = true;
        }
    }

    return *this;
}

NativeModule& NativeModule::permission(const RawString& name, PermissionKind kind)
{
    const auto it = m_functions.find(name);
    assert(it != m_functions.end());

    for (auto& function : it->second) {
        function->permission = kind;
    }

    return *this;
}

NativeModule& NativeModule::waits(const RawString& name)
{
    const auto it = m_functions.find(name);
    assert(it != m_functions.end());

    for (auto& function : it->second) {
        function->waits = true;
    }

    return *this;
}

NativeModule& NativeModule::pure(const RawString& name)
{
    if (name.empty()) {
        for (auto& [functionName, overloads] : m_functions) {
            for (auto& function : overloads) {
                function->pure = true;
            }
        }

        for (auto& [className, klass] : m_classes) {
            klass->pure();
        }

        return *this;
    }

    const auto it = m_functions.find(name);
    assert(it != m_functions.end());

    for (auto& function : it->second) {
        function->pure = true;
    }

    return *this;
}

NativeModule& NativeModule::components(NativeComponents components)
{
    assert(findClass(components.item) && findClass(components.property) && findClass(components.signal));
    m_components = std::move(components);
    return *this;
}

std::vector<const NativeFunction*> NativeModule::overloads(const RawString& name) const
{
    std::vector<const NativeFunction*> result;

    if (const auto it = m_functions.find(name); it != m_functions.end()) {
        for (const auto& function : it->second) {
            result.push_back(function.get());
        }
    }

    return result;
}

const NativeFunction* NativeModule::find(const RawString& name, const Type& type) const
{
    // A method or the constructor of a class (T34a): `Actor::say`, `Actor::init`.
    if (const auto separator = name.find("::"); separator != RawString::npos) {
        const auto* klass = findClass(name.substr(0, separator));

        if (!klass) {
            return nullptr;
        }

        const auto member = name.substr(separator + 2);

        // T78c: the function of `super.init(...)` and the twins of the overridable methods (`super.paint()`).
        if (member.starts_with("super.")) {
            const auto method = member.substr(6);
            const NativeFunction* found = nullptr;

            if (method == "init") {
                found = klass->baseConstructor();
            }
            else if (const auto* overridable = klass->findMethod(method)) {
                found = overridable->direct;
            }

            return found && found->type == type ? found : nullptr;
        }

        const auto* function = member == "init" ? klass->constructorFunction() : klass->findMethod(member);

        if (function && function->type == type) {
            return function;
        }

        // T78a: an accessor of a property, by its type (`(Item) -> int`, `(Item, int) -> int`).
        if (const auto* property = klass->findProperty(member)) {
            if (property->getter->type == type) {
                return property->getter.get();
            }

            if (property->setter && property->setter->type == type) {
                return property->setter.get();
            }
        }

        // T61: a static function.
        for (const auto* overload : klass->staticOverloads(member)) {
            if (overload->type == type) {
                return overload;
            }
        }

        return nullptr;
    }

    for (const auto* function : overloads(name)) {
        if (function->type == type) {
            return function;
        }
    }

    return nullptr;
}

std::vector<RawString> NativeModule::names() const
{
    std::vector<RawString> result;

    for (const auto& [name, functions] : m_functions) {
        result.push_back(name);
    }

    return result;
}

NativeModule& NativeRegistry::module(const RawString& name)
{
    auto& module = m_modules[name];

    if (!module) {
        module = std::make_unique<NativeModule>(name);
    }

    return *module;
}

const NativeModule* NativeRegistry::findModule(const RawString& name) const
{
    const auto it = m_modules.find(name);
    return it == m_modules.end() ? nullptr : it->second.get();
}

const NativeFunction* NativeRegistry::find(const RawString& qualifiedName, const Type& type) const
{
    const auto separator = qualifiedName.find("::");

    if (separator == RawString::npos) {
        return nullptr;
    }

    const auto* module = findModule(qualifiedName.substr(0, separator));
    return module ? module->find(qualifiedName.substr(separator + 2), type) : nullptr;
}

const NativeClass* NativeRegistry::findClass(const RawString& qualifiedName) const
{
    const auto separator = qualifiedName.find("::");

    if (separator == RawString::npos) {
        return nullptr;
    }

    const auto* module = findModule(qualifiedName.substr(0, separator));
    return module ? module->findClass(qualifiedName.substr(separator + 2)) : nullptr;
}

const NativeEnum* NativeRegistry::findEnum(const RawString& qualifiedName) const
{
    const auto separator = qualifiedName.find("::");

    if (separator == RawString::npos) {
        return nullptr;
    }

    const auto* module = findModule(qualifiedName.substr(0, separator));
    return module ? module->findEnum(qualifiedName.substr(separator + 2)) : nullptr;
}

const NativeModule* NativeRegistry::componentsModule() const
{
    for (const auto& [name, module] : m_modules) {
        if (module->components()) {
            return module.get();
        }
    }

    return nullptr;
}

std::vector<RawString> NativeRegistry::moduleNames() const
{
    std::vector<RawString> result;

    for (const auto& [name, module] : m_modules) {
        result.push_back(name);
    }

    return result;
}

bool NativeContext::lessThan(const Constant& a, const Constant& b)
{
    GarbageObjectsListType unused;
    Constant result = createConstant();
    RawString error;
    constantoperation::binaryOperator(result, a, b, OpBinaryOperatorType::Less, unused, error);
    return result.p.data.type == ConstantType::IkiBool && result.p.data.as.ikiBool;
}

RawString NativeContext::inspect(const Constant& value)
{
    const auto text = printableValue(value).toString();
    const bool string =
        value.p.data.type == ConstantType::IkiObject && value.p.data.as.ikiObject->type() == IkiObjectType::RawString;
    return string ? stringLiteral(text) : text;
}

Constant NativeContext::callFunction(const Constant&, std::span<const Constant>, const Type&)
{
    throw NativeError("E0508", "a function of the program cannot be called here");
}

Constant NativeContext::callMethod(const Constant&, const RawString& name, std::span<const Constant>)
{
    throw NativeError("E0508", "the method `" + name + "` cannot be called here");
}

Constant NativeContext::makeError(const RawString& code, const RawString& message)
{
    throw NativeError(code, message);
}

Constant NativeContext::constructBase(const NativeFunction& constructor, const Constant&, std::span<const Constant>)
{
    throw NativeError("E0508",
                      "the constructor of `" + constructor.qualifiedName() + "` cannot extend an instance here");
}

HostReferences& NativeContext::hostReferences()
{
    throw NativeError("E0508", "values of the scripts cannot be held here");
}

const std::vector<std::string>& NativeContext::arguments() const
{
    static const std::vector<std::string> none;
    return none;
}

const Permissions& NativeContext::permissions() const
{
    static const Permissions none;
    return none;
}

std::optional<Constant> NativeContext::require(const Permission& permission)
{
    if (permissions().allows(permission)) {
        return std::nullopt;
    }

    return makeError("E0518", permission.deniedMessage());
}

Constant NativeContext::makeEnum(const NativeEnum&, ikiint64_t value)
{
    GarbageObjectsListType unused;
    return createConstant(value, unused);
}

Constant NativeContext::makeGenerator(std::function<std::optional<Constant>(NativeContext&)>)
{
    throw NativeError("E0508", "NativeContext::makeGenerator() needs a virtual machine");
}

Constant NativeContext::makeMap(std::vector<std::pair<Constant, Constant>>)
{
    throw NativeError("E0508", "maps cannot be made here");
}

Constant NativeContext::makeEnumValue(const EnumDescriptor&, ikiint64_t value)
{
    GarbageObjectsListType unused;
    return createConstant(value, unused);
}

Constant NativeContext::makeObject(const Constant&, std::vector<Constant>)
{
    throw NativeError("E0508", "instances of the classes of the program cannot be made here");
}

NativeClass& NativeClass::metadata(const RawString& property, PropertyMetadata metadata)
{
    const auto it = m_properties.find(property);
    assert(it != m_properties.end());
    it->second->metadata = std::move(metadata);
    return *this;
}

NativeClass& NativeClass::children(RawString qualifiedClass)
{
    m_children = std::move(qualifiedClass);
    return *this;
}

const RawString& NativeClass::childrenClass() const
{
    return m_children.empty() && m_base ? m_base->childrenClass() : m_children;
}

NativeClass& NativeClass::tracking(const RawString& property, PropertyTracking tracking)
{
    const auto it = m_properties.find(property);
    assert(it != m_properties.end());
    it->second->tracking = tracking;
    return *this;
}

NativeClass& NativeClass::container(RawString property)
{
    assert(findProperty(property));
    m_container = std::move(property);
    return *this;
}

const RawString& NativeClass::containerProperty() const
{
    return m_container.empty() && m_base ? m_base->containerProperty() : m_container;
}

NativeClass& NativeClass::pure()
{
    if (m_constructor) {
        m_constructor->pure = true;
    }

    for (auto& [name, overloads] : m_statics) {
        for (auto& function : overloads) {
            function->pure = true;
        }
    }

    return *this;
}

NativeClass& NativeClass::immutable()
{
    m_immutable = true;

    for (auto& [name, method] : m_methods) {
        method->pure = true;
    }

    return *this;
}

NativeClass& NativeClass::document(const RawString& member, RawString text)
{
    if (member.empty()) {
        m_documentation = std::move(text);
        return *this;
    }

    [[maybe_unused]] bool found = false;

    if (member == "init" && m_constructor) {
        m_constructor->documentation = text;
        m_baseConstructor->documentation = text;
        found = true;
    }

    if (const auto it = m_methods.find(member); it != m_methods.end()) {
        it->second->documentation = text;

        if (it->second->direct) {
            m_directMethods[member]->documentation = text;
        }

        found = true;
    }

    if (const auto it = m_properties.find(member); it != m_properties.end()) {
        it->second->documentation = text;
        found = true;
    }

    if (const auto it = m_statics.find(member); it != m_statics.end()) {
        for (auto& function : it->second) {
            function->documentation = text;
        }

        found = true;
    }

    if (m_constants.contains(member)) {
        m_constantDocumentation[member] = text;
        found = true;
    }

    assert(found && "a documented member is declared by the class, before");
    return *this;
}

RawString NativeClass::constantDocumentation(const RawString& name) const
{
    const auto it = m_constantDocumentation.find(name);
    return it == m_constantDocumentation.end() ? RawString() : it->second;
}

std::vector<const NativeFunction*> NativeClass::ownMethods() const
{
    std::vector<const NativeFunction*> result;

    for (const auto& [name, method] : m_methods) {
        result.push_back(method.get());
    }

    return result;
}

std::vector<const NativeProperty*> NativeClass::ownProperties() const
{
    std::vector<const NativeProperty*> result;

    for (const auto& [name, property] : m_properties) {
        result.push_back(property.get());
    }

    return result;
}

NativeModule& NativeModule::document(const RawString& name, RawString text)
{
    if (name.empty()) {
        m_documentation = std::move(text);
        return *this;
    }

    [[maybe_unused]] bool found = false;

    if (const auto it = m_functions.find(name); it != m_functions.end()) {
        for (auto& function : it->second) {
            function->documentation = text;
        }

        found = true;
    }

    if (const auto it = m_classes.find(name); it != m_classes.end()) {
        it->second->document({}, text);
        found = true;
    }

    if (const auto it = m_enums.find(name); it != m_enums.end()) {
        it->second->documentation = text;
        found = true;
    }

    if (m_constants.contains(name)) {
        m_constantDocumentation[name] = text;
        found = true;
    }

    assert(found && "a documented member is declared by the module, before");
    return *this;
}

RawString NativeModule::constantDocumentation(const RawString& name) const
{
    const auto it = m_constantDocumentation.find(name);
    return it == m_constantDocumentation.end() ? RawString() : it->second;
}

std::string ikizama::core::common::resourcePath(std::string_view path, std::string_view file)
{
    const bool named = path.find_first_of("./\\") == std::string_view::npos;

    if (path.empty() || named || path.find(':') != std::string_view::npos || path.front() == '/' ||
        path.front() == '\\') {
        return std::string(path);
    }

    const auto relative = std::filesystem::path(std::u8string(file.begin(), file.end())).parent_path();

    if (relative.empty() || relative.is_absolute() || relative.has_root_name()) {
        return std::string(path);
    }

    const auto joined = (relative / std::filesystem::path(std::u8string(path.begin(), path.end()))).lexically_normal();
    const auto text = joined.generic_u8string();
    return std::string(text.begin(), text.end());
}
