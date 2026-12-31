#include <ikizama/core/common/types.h>

#include <algorithm>
#include <iterator>

using namespace ::ikizama::core::common;

// -----------------------------------------------------------------------------------------------------------------
// Type
// -----------------------------------------------------------------------------------------------------------------

Type::Type(VariableType kind) : m_kind(kind)
{
    // A function type needs parameters and return type: use Type::function().
    assert(kind != VariableType::Function);
}

Type Type::function(std::vector<Type> parameters, Type returnType)
{
    Type t;
    t.m_kind = VariableType::Function;
    t.m_function = std::make_shared<const FunctionData>(FunctionData{std::move(parameters), std::move(returnType)});
    return t;
}

Type Type::genericFunction(std::vector<Type> typeParameters, std::vector<Type> parameters, Type returnType)
{
    Type t;
    t.m_kind = VariableType::Function;
    t.m_function = std::make_shared<const FunctionData>(
        FunctionData{std::move(parameters), std::move(returnType), std::move(typeParameters)});
    return t;
}

Type Type::typeParameter(const RawString& id, const RawString& name, TypeConstraints constraints)
{
    Type t;
    t.m_kind = VariableType::TypeParameter;
    t.m_class = std::make_shared<const ClassData>(ClassData{id, name, true, {}, constraints});
    return t;
}

TypeConstraints Type::constraints() const
{
    return isTypeParameter() ? m_class->typeConstraints : TypeConstraints();
}

std::vector<TypeConstraint> TypeConstraints::list() const
{
    std::vector<TypeConstraint> constraints;

    for (const auto constraint : magic_enum::enum_values<TypeConstraint>()) {
        if (contains(constraint)) {
            constraints.push_back(constraint);
        }
    }

    return constraints;
}

const std::vector<Type>& Type::typeParameters() const
{
    static const std::vector<Type> empty;
    return m_function && isFunction() ? m_function->typeParameters : empty;
}

bool Type::containsTypeParameter() const
{
    if (isTypeParameter()) {
        return true;
    }

    if (!m_function) {
        return false;
    }

    if (!m_function->typeParameters.empty() || m_function->returnType.containsTypeParameter()) {
        return true;
    }

    return std::any_of(m_function->parameters.begin(), m_function->parameters.end(), [](const Type& t) {
        return t.containsTypeParameter();
    });
}

Type Type::substituted(const std::map<RawString, Type>& replacements) const
{
    if (replacements.empty() || !containsTypeParameter()) {
        return *this;
    }

    const auto all = [&](const std::vector<Type>& types) {
        std::vector<Type> result;
        result.reserve(types.size());

        for (const auto& t : types) {
            result.push_back(t.substituted(replacements));
        }

        return result;
    };

    switch (m_kind) {
        case VariableType::TypeParameter: {
            const auto it = replacements.find(m_class->id);
            return it != replacements.end() ? it->second : *this;
        }
        case VariableType::Function: {
            std::vector<Type> kept;

            for (const auto& parameter : m_function->typeParameters) {
                if (!replacements.contains(parameter.classId())) {
                    kept.push_back(parameter);
                }
            }

            return Type::genericFunction(
                std::move(kept), all(m_function->parameters), m_function->returnType.substituted(replacements));
        }
        case VariableType::List:
        case VariableType::Set:
        case VariableType::Deque:
        case VariableType::Heap:
        case VariableType::Generator:
            return Type::sequence(m_kind, element().substituted(replacements));
        case VariableType::Map:
            return Type::map(key().substituted(replacements), value().substituted(replacements));
        case VariableType::Union:
            return Type::unionOf(all(m_function->parameters));
        case VariableType::Tuple:
            return Type::tuple(all(m_function->parameters));
        case VariableType::Class:
        case VariableType::Sum:
            // T35: the type arguments of a generic class or enum.
            return withTypeArguments(all(m_function->parameters));
        default:
            return *this;
    }
}

RawString ikizama::core::common::typeConstraintName(TypeConstraint constraint)
{
    switch (constraint) {
        case TypeConstraint::None:
            return "";
        case TypeConstraint::Equatable:
            return "equatable";
        case TypeConstraint::Ordered:
            return "ordered";
        case TypeConstraint::Key:
            return "key";
        case TypeConstraint::Printable:
            return "printable";
        case TypeConstraint::Numeric:
            return "numeric";
        case TypeConstraint::Add:
            return "add";
        case TypeConstraint::Subtract:
            return "subtract";
        case TypeConstraint::Multiply:
            return "multiply";
        case TypeConstraint::Divide:
            return "divide";
        case TypeConstraint::Remainder:
            return "remainder";
        case TypeConstraint::Negate:
            return "negate";
    }

    return "";
}

std::optional<TypeConstraint> ikizama::core::common::typeConstraintNamed(std::string_view name)
{
    for (const auto constraint : magic_enum::enum_values<TypeConstraint>()) {
        if (constraint != TypeConstraint::None && name == typeConstraintName(constraint)) {
            return constraint;
        }
    }

    return std::nullopt;
}

RawString ikizama::core::common::typeConstraintsName(const TypeConstraints& constraints, std::string_view separator)
{
    RawString s;

    for (const auto constraint : constraints.list()) {
        s += (s.empty() ? RawString() : RawString(separator)) + typeConstraintName(constraint);
    }

    return s;
}

namespace {

bool* operatorFlag(ClassConstraints& constraints, TypeConstraint constraint)
{
    switch (constraint) {
        case TypeConstraint::Add:
            return &constraints.add;
        case TypeConstraint::Subtract:
            return &constraints.subtract;
        case TypeConstraint::Multiply:
            return &constraints.multiply;
        case TypeConstraint::Divide:
            return &constraints.divide;
        case TypeConstraint::Remainder:
            return &constraints.remainder;
        case TypeConstraint::Negate:
            return &constraints.negate;
        default:
            return nullptr;
    }
}

} // namespace

void ikizama::core::common::setOperator(ClassConstraints& constraints, TypeConstraint constraint, bool value)
{
    if (auto* flag = operatorFlag(constraints, constraint)) {
        *flag = value;
    }
}

bool ikizama::core::common::hasOperator(const ClassConstraints& constraints, TypeConstraint constraint)
{
    const auto* flag = operatorFlag(const_cast<ClassConstraints&>(constraints), constraint);
    return flag && *flag;
}

bool ikizama::core::common::isOperatorConstraint(TypeConstraint constraint)
{
    return constraint >= TypeConstraint::Add && constraint <= TypeConstraint::Negate;
}

TypeConstraint ikizama::core::common::operatorConstraint(OpBinaryOperatorType op)
{
    switch (op) {
        case OpBinaryOperatorType::Plus:
            return TypeConstraint::Add;
        case OpBinaryOperatorType::Minus:
            return TypeConstraint::Subtract;
        case OpBinaryOperatorType::Star:
            return TypeConstraint::Multiply;
        case OpBinaryOperatorType::Slash:
            return TypeConstraint::Divide;
        case OpBinaryOperatorType::Percent:
            return TypeConstraint::Remainder;
        default:
            return TypeConstraint::None;
    }
}

Type Type::classType(const RawString& id,
                     const RawString& name,
                     std::shared_ptr<const std::vector<RawString>> ancestors,
                     std::shared_ptr<const ClassConstraints> constraints,
                     std::weak_ptr<const ClassGenerics> generics)
{
    Type t;
    t.m_kind = VariableType::Class;
    ClassData data{id, name, true, std::move(ancestors)};
    data.constraints = std::move(constraints);
    data.generics = std::move(generics);
    t.m_class = std::make_shared<const ClassData>(std::move(data));
    return t;
}

const std::vector<Type>& Type::typeArguments() const
{
    static const std::vector<Type> empty;
    // T35: kept as the "parameters" of the shared data, like the element of a list.
    return (isClass() || isSum()) && m_function ? m_function->parameters : empty;
}

Type Type::withTypeArguments(std::vector<Type> arguments) const
{
    Type t = *this;
    t.m_alias.reset();

    if (arguments.empty()) {
        t.m_function.reset();
    }
    else {
        t.m_function = std::make_shared<const FunctionData>(FunctionData{std::move(arguments), Type()});
    }

    return t;
}

std::shared_ptr<const ClassGenerics> Type::generics() const
{
    return isClass() && m_class ? m_class->generics.lock() : nullptr;
}

std::map<RawString, Type> Type::typeBindings() const
{
    std::map<RawString, Type> bindings;
    const auto& arguments = typeArguments();
    // T35: the type parameters of an enum with data are in its layout.
    const auto layout = this->layout();
    const auto generics = this->generics();
    const auto* parameters = layout ? &layout->typeParameters : generics ? &generics->typeParameters : nullptr;

    if (!parameters) {
        return bindings;
    }

    for (std::size_t i = 0; i < parameters->size() && i < arguments.size(); ++i) {
        bindings.emplace((*parameters)[i].classId(), arguments[i]);
    }

    return bindings;
}

std::optional<Type> Type::asClass(const RawString& id) const
{
    if (!isClass() || !m_class) {
        return std::nullopt;
    }

    if (m_class->id == id) {
        return *this;
    }

    const auto& ancestors = this->ancestors();
    const auto it = std::find(ancestors.begin(), ancestors.end(), id);
    const auto generics = this->generics();

    if (it == ancestors.end() || !generics) {
        return std::nullopt;
    }

    const auto index = static_cast<std::size_t>(it - ancestors.begin());

    if (index >= generics->ancestors.size()) {
        return std::nullopt;
    }

    return generics->ancestors[index].substituted(typeBindings());
}

const ClassConstraints* Type::classConstraints() const
{
    return isClass() && m_class ? m_class->constraints.get() : nullptr;
}

const std::vector<RawString>& Type::ancestors() const
{
    static const std::vector<RawString> none;
    return isClass() && m_class && m_class->ancestors ? *m_class->ancestors : none;
}

bool Type::isClassOrSubclassOf(const RawString& id) const
{
    if (!isClass() || !m_class) {
        return false;
    }

    const auto& ancestors = this->ancestors();
    return m_class->id == id || std::find(ancestors.begin(), ancestors.end(), id) != ancestors.end();
}

Type Type::enumType(const RawString& id, const RawString& name)
{
    Type t;
    t.m_kind = VariableType::Enum;
    t.m_class = std::make_shared<const ClassData>(ClassData{id, name, true});
    return t;
}

Type Type::sumType(const RawString& id,
                   const RawString& name,
                   const RawString& variant,
                   std::weak_ptr<const SumLayout> layout)
{
    Type t;
    t.m_kind = VariableType::Sum;
    auto data = ClassData{id, name, true};
    data.variant = variant;
    data.layout = std::move(layout);
    t.m_class = std::make_shared<const ClassData>(std::move(data));
    return t;
}

const RawString& Type::variant() const
{
    static const RawString none;
    return isSum() && m_class ? m_class->variant : none;
}

Type Type::sumOfVariant() const
{
    if (!isSum() || m_class->variant.empty()) {
        return *this;
    }

    // T35: with the type arguments.
    return sumType(m_class->id, m_class->name, {}, m_class->layout).withTypeArguments(typeArguments());
}

Type Type::variantType(const RawString& variant) const
{
    return sumType(m_class->id, m_class->name, variant, m_class->layout).withTypeArguments(typeArguments());
}

std::shared_ptr<const SumLayout> Type::layout() const
{
    return isSum() && m_class ? m_class->layout.lock() : nullptr;
}

std::optional<std::size_t> SumLayout::variantIndex(const RawString& name) const
{
    for (std::size_t i = 0; i < variants.size(); ++i) {
        if (variants[i].name == name) {
            return i;
        }
    }

    return std::nullopt;
}

Type Type::unionOf(std::vector<Type> members)
{
    std::vector<Type> flat;

    for (auto& member : members) {
        for (auto& part : member.members()) {
            if (std::find(flat.begin(), flat.end(), part) == flat.end()) {
                flat.push_back(std::move(part));
            }
        }
    }

    // T34: a subclass of a member adds no value (`Shape | Circle` is `Shape`). T64: nor a variant of an enum with data
    // that is a member (`Shape | Shape::Circle` is `Shape`).
    // (Decided on every member before any is removed: the test reads the others.)
    std::vector<bool> absorbed;
    absorbed.reserve(flat.size());

    for (const auto& candidate : flat) {
        absorbed.push_back([&flat](const Type& member) {
            if (member.isSum() && !member.variant().empty()) {
                return std::any_of(flat.begin(), flat.end(), [&member](const Type& other) {
                    return other.isSum() && other.variant().empty() && other.classId() == member.classId() &&
                           other.typeArguments() == member.typeArguments();
                });
            }

            // T35: a subclass of a generic class only with the type arguments of the member (`Box<int> | Box<string>` stays).
            return member.isClass() && std::any_of(flat.begin(), flat.end(), [&member](const Type& other) {
                       return other.isClass() && other != member &&
                              (other.typeArguments().empty() ? member.isClassOrSubclassOf(other.classId())
                                                             : member.asClass(other.classId()) == other);
                   });
        }(candidate));
    }

    std::vector<Type> kept;

    for (std::size_t i = 0; i < flat.size(); ++i) {
        if (!absorbed[i]) {
            kept.push_back(std::move(flat[i]));
        }
    }

    flat = std::move(kept);

    if (flat.size() == 1) {
        return flat.front();
    }

    // A canonical order: by signature, `none` last.
    std::stable_sort(flat.begin(), flat.end(), [](const Type& a, const Type& b) {
        const bool aNone = a.kind() == VariableType::None;
        const bool bNone = b.kind() == VariableType::None;

        if (aNone != bNone) {
            return bNone;
        }

        return a.signature() < b.signature();
    });
    Type t;
    t.m_kind = VariableType::Union;
    t.m_function = std::make_shared<const FunctionData>(FunctionData{std::move(flat), Type()});
    return t;
}

std::vector<Type> Type::members() const
{
    if (m_kind == VariableType::Union) {
        return m_function->parameters;
    }

    return {*this};
}

Type Type::named(const RawString& name, std::vector<Type> typeArguments, const RawString& variant)
{
    Type t;
    t.m_kind = VariableType::Class;
    auto data = ClassData{name, name, false};
    data.variant = variant;
    t.m_class = std::make_shared<const ClassData>(std::move(data));
    return typeArguments.empty() ? t : t.withTypeArguments(std::move(typeArguments));
}

const RawString& Type::writtenVariant() const
{
    static const RawString none;
    return isClass() && m_class && !m_class->resolved ? m_class->variant : none;
}

Type Type::list(Type element)
{
    Type t;
    t.m_kind = VariableType::List;
    // The element is stored as the single "parameter" of the shared data.
    t.m_function = std::make_shared<const FunctionData>(FunctionData{{std::move(element)}, Type()});
    return t;
}

Type Type::sequence(VariableType kind, Type element)
{
    Type t;
    t.m_kind = kind;
    t.m_function = std::make_shared<const FunctionData>(FunctionData{{std::move(element)}, Type()});
    return t;
}

Type Type::set(Type element)
{
    return sequence(VariableType::Set, std::move(element));
}

Type Type::deque(Type element)
{
    return sequence(VariableType::Deque, std::move(element));
}

Type Type::heap(Type element)
{
    return sequence(VariableType::Heap, std::move(element));
}

Type Type::generator(Type element)
{
    return sequence(VariableType::Generator, std::move(element));
}

Type Type::map(Type key, Type value)
{
    Type t;
    t.m_kind = VariableType::Map;
    t.m_function = std::make_shared<const FunctionData>(FunctionData{{std::move(key), std::move(value)}, Type()});
    return t;
}

Type Type::tuple(std::vector<Type> elements)
{
    assert(elements.size() >= 2);
    Type t;
    t.m_kind = VariableType::Tuple;
    t.m_function = std::make_shared<const FunctionData>(FunctionData{std::move(elements), Type()});
    return t;
}

const std::vector<Type>& Type::elements() const
{
    static const std::vector<Type> empty;
    return m_kind == VariableType::Tuple && m_function ? m_function->parameters : empty;
}

const Type& Type::element() const
{
    assert(hasElements() || isGenerator());
    return m_function->parameters[0];
}

const Type& Type::key() const
{
    assert(m_kind == VariableType::Map);
    return m_function->parameters[0];
}

const Type& Type::value() const
{
    assert(m_kind == VariableType::Map);
    return m_function->parameters[1];
}

const RawString& Type::classId() const
{
    static const RawString empty;
    return m_class ? m_class->id : empty;
}

const RawString& Type::className() const
{
    static const RawString empty;
    return m_class ? m_class->name : empty;
}

bool Type::isUnresolved() const
{
    if (m_class && !m_class->resolved) {
        return true;
    }

    // T35: also the type arguments of a class.
    if (m_function) {
        // Functions and containers (T35a).
        for (const auto& parameter : m_function->parameters) {
            if (parameter.isUnresolved()) {
                return true;
            }
        }

        return m_function->returnType.isUnresolved();
    }

    return false;
}

const std::vector<Type>& Type::parameters() const
{
    static const std::vector<Type> empty;
    return m_function && isFunction() ? m_function->parameters : empty;
}

const Type& Type::returnType() const
{
    assert(m_function && "returnType() called on a non-function type");
    static const Type none;
    return m_function ? m_function->returnType : none;
}

RawString Type::toString() const
{
    return text(true);
}

RawString Type::structuralString() const
{
    return text(false);
}

Type Type::withAlias(const RawString& name) const
{
    Type result = *this;
    result.m_alias = std::make_shared<const RawString>(name);
    return result;
}

const RawString& Type::alias() const
{
    static const RawString none;
    return m_alias ? *m_alias : none;
}

RawString Type::text(bool aliases) const
{
    if (aliases && m_alias) {
        return *m_alias;
    }

    if (m_kind == VariableType::Union) {
        // A function type in a union is parenthesized (its return type would take the rest); `T | none` is `T?`.
        const auto member = [aliases](const Type& t) {
            return t.isFunction() && !(aliases && t.m_alias) ? "(" + t.text(aliases) + ")" : t.text(aliases);
        };
        const auto& parts = m_function->parameters;

        if (parts.size() == 2 && parts[1].kind() == VariableType::None) {
            return member(parts[0]) + "?";
        }

        RawString s;

        for (std::size_t i = 0; i < parts.size(); ++i) {
            s += (i > 0 ? " | " : "") + member(parts[i]);
        }

        return s;
    }

    if (isClass() && !typeArguments().empty()) {
        // T35: `Box<int>`.
        RawString s;

        for (const auto& argument : typeArguments()) {
            s += (s.empty() ? "<" : ", ") + argument.text(aliases);
        }

        // T35b: `Option<int>::Some` as written.
        return className() + s + ">" + (writtenVariant().empty() ? RawString() : "::" + writtenVariant());
    }

    if (isClass() || isEnum() || isTypeParameter()) {
        return className();
    }

    if (isSum()) {
        // T64: `Shape`, `Shape::Circle`; T35: `Option<int>`, `Option<int>::Some`.
        RawString arguments;

        for (const auto& argument : typeArguments()) {
            arguments += (arguments.empty() ? "<" : ", ") + argument.text(aliases);
        }

        if (!arguments.empty()) {
            arguments += ">";
        }

        return className() + arguments + (variant().empty() ? RawString() : "::" + variant());
    }

    if (hasElements() || isGenerator()) {
        // T35a: `list<int>`; T35: `set<int>`, `deque<int>`, `heap<int>`; T43: `generator<int>`.
        return variableTypeToRawString(m_kind) + "<" + element().text(aliases) + ">";
    }

    if (m_kind == VariableType::Map) {
        return "map<" + key().text(aliases) + ", " + value().text(aliases) + ">";
    }

    if (m_kind == VariableType::Tuple) {
        // T62: `(int, string)`.
        RawString s;

        for (const auto& element : elements()) {
            s += (s.empty() ? "(" : ", ") + element.text(aliases);
        }

        return s + ")";
    }

    if (!isFunction()) {
        return variableTypeToRawString(m_kind);
    }

    // T33: `<T, U : ordered>(T, U) -> T`.
    RawString s;

    for (const auto& parameter : typeParameters()) {
        s += (s.empty() ? "<" : ", ") + parameter.className();

        if (!parameter.constraints().empty()) {
            s += " : " + typeConstraintsName(parameter.constraints());
        }
    }

    s += s.empty() ? "(" : ">(";

    for (size_t i = 0; i < parameters().size(); ++i) {
        if (i > 0) {
            s += ", ";
        }

        s += parameters()[i].text(aliases);
    }

    return s + ") -> " + returnType().text(aliases);
}

RawString Type::signature() const
{
    if (isClass()) {
        // The unique name: `$1::geo::Point`, `stage::Actor`; T35: with the type arguments, `$1::Box<int,string>`.
        RawString s;

        for (const auto& argument : typeArguments()) {
            s += (s.empty() ? "<" : ",") + argument.signature();
        }

        return classId() + (s.empty() ? s : s + ">");
    }

    if (isEnum()) {
        // T31: `#$1::geo::Color`.
        return "#" + classId();
    }

    if (isSum()) {
        // T64: `+$1::geo::Shape`, `+$1::geo::Shape.Circle`; T35: `+$1::Option.Some<int>`.
        RawString arguments;

        for (const auto& argument : typeArguments()) {
            arguments += (arguments.empty() ? "<" : ",") + argument.signature();
        }

        return "+" + classId() + (variant().empty() ? "" : "." + variant()) +
               (arguments.empty() ? arguments : arguments + ">");
    }

    if (isTypeParameter()) {
        // T33: `'T`, by its name (the unique name exists only in a compilation).
        return "'" + className();
    }

    if (isUnion()) {
        // T32: `int|string|none`, the function types parenthesized.
        RawString s;

        for (const auto& part : m_function->parameters) {
            s += (s.empty() ? "" : "|") + (part.isFunction() ? "(" + part.signature() + ")" : part.signature());
        }

        return s;
    }

    if (hasElements() || isGenerator()) {
        return variableTypeToRawString(m_kind) + "<" + element().signature() + ">";
    }

    if (m_kind == VariableType::Map) {
        return "map<" + key().signature() + "," + value().signature() + ">";
    }

    if (m_kind == VariableType::Tuple) {
        // T62: `(int,string)` (a function type has `->` after the parentheses).
        RawString s;

        for (const auto& element : elements()) {
            s += (s.empty() ? "(" : ",") + element.signature();
        }

        return s + ")";
    }

    if (!isFunction()) {
        return variableTypeToRawString(m_kind);
    }

    // T33: `<'T,'U:ordered>('T,'U)->'T`.
    RawString s;

    for (const auto& parameter : typeParameters()) {
        s += (s.empty() ? "<" : ",") + parameter.signature();

        if (!parameter.constraints().empty()) {
            // T34d: `'T:add+divide`.
            s += ":" + typeConstraintsName(parameter.constraints(), "+");
        }
    }

    s += s.empty() ? "(" : ">(";

    for (size_t i = 0; i < parameters().size(); ++i) {
        if (i > 0) {
            s += ",";
        }

        s += parameters()[i].signature();
    }

    return s + ")->" + returnType().signature();
}

RawString Type::shownClassName(const RawString& id)
{
    // `%geo::$1::util::Point` -> `geo::util::Point`.
    RawString shown;
    std::size_t position = id.starts_with("%") ? 1 : 0;

    while (position <= id.size()) {
        auto separator = id.find("::", position);

        if (separator == RawString::npos) {
            separator = id.size();
        }

        const auto part = id.substr(position, separator - position);

        if (!part.starts_with("$") || separator == id.size()) {
            shown += (shown.empty() ? "" : "::") + part;
        }

        position = separator + 2;
    }

    return shown;
}

bool Type::operator==(const Type& other) const
{
    if (m_kind != other.m_kind) {
        return false;
    }

    if (isClass()) {
        // T35: and the type arguments.
        return m_class->id == other.m_class->id && m_class->resolved == other.m_class->resolved &&
               m_class->variant == other.m_class->variant && typeArguments() == other.typeArguments();
    }

    if (isEnum() || isTypeParameter()) {
        return m_class->id == other.m_class->id && m_class->resolved == other.m_class->resolved;
    }

    if (isSum()) {
        return m_class->id == other.m_class->id && m_class->variant == other.m_class->variant &&
               typeArguments() == other.typeArguments();
    }

    if (!m_function || m_function == other.m_function) {
        return true;
    }

    return m_function->parameters == other.m_function->parameters &&
           m_function->returnType == other.m_function->returnType &&
           m_function->typeParameters == other.m_function->typeParameters;
}

// -----------------------------------------------------------------------------------------------------------------
// Operators
// -----------------------------------------------------------------------------------------------------------------

namespace {

constexpr ikibyte_t INV = static_cast<ikibyte_t>(-1);
constexpr ikibyte_t BOO = static_cast<ikibyte_t>(VariableType::Bool);
constexpr ikibyte_t INT = static_cast<ikibyte_t>(VariableType::Int);
constexpr ikibyte_t REA = static_cast<ikibyte_t>(VariableType::Real);
constexpr ikibyte_t STR = static_cast<ikibyte_t>(VariableType::String);

// The kinds of the tables: the ones before Class (classes are handled before the tables, only `==` and `!=`).
constexpr size_t KINDS = static_cast<size_t>(VariableType::Class);
// T34c: the operators of the tables (not `===` and `!==`, which compare objects).
constexpr size_t BINARY_OPS = static_cast<size_t>(OpBinaryOperatorType::ShiftRight) + 1;
constexpr size_t UNARY_OPS = magic_enum::enum_count<OpUnaryOperatorType>();

// [left kind][operator][right kind] -> result kind
// clang-format off
constexpr ikibyte_t BINARY_TABLE[] = {
    // ---- left: none
    /*                     NON, BOO, INT, REA, STR, FUN */
    /* BangEqual        */ BOO, INV, INV, INV, INV, INV,
    /* EqualEqual       */ BOO, INV, INV, INV, INV, INV,
    /* Greater          */ INV, INV, INV, INV, INV, INV,
    /* GreaterEqual     */ INV, INV, INV, INV, INV, INV,
    /* Less             */ INV, INV, INV, INV, INV, INV,
    /* LessEqual        */ INV, INV, INV, INV, INV, INV,
    /* Minus            */ INV, INV, INV, INV, INV, INV,
    /* Slash            */ INV, INV, INV, INV, INV, INV,
    /* Star             */ INV, INV, INV, INV, INV, INV,
    /* Plus             */ INV, INV, INV, INV, STR, INV,
    /* Percent          */ INV, INV, INV, INV, INV, INV,
    /* Ampersand        */ INV, INV, INV, INV, INV, INV,
    /* Pipe             */ INV, INV, INV, INV, INV, INV,
    /* Caret            */ INV, INV, INV, INV, INV, INV,
    /* ShiftLeft        */ INV, INV, INV, INV, INV, INV,
    /* ShiftRight       */ INV, INV, INV, INV, INV, INV,
    // ---- left: bool
    /*                     NON, BOO, INT, REA, STR, FUN */
    /* BangEqual        */ INV, BOO, INV, INV, INV, INV,
    /* EqualEqual       */ INV, BOO, INV, INV, INV, INV,
    /* Greater          */ INV, INV, INV, INV, INV, INV,
    /* GreaterEqual     */ INV, INV, INV, INV, INV, INV,
    /* Less             */ INV, INV, INV, INV, INV, INV,
    /* LessEqual        */ INV, INV, INV, INV, INV, INV,
    /* Minus            */ INV, INV, INV, INV, INV, INV,
    /* Slash            */ INV, INV, INV, INV, INV, INV,
    /* Star             */ INV, INV, INV, INV, INV, INV,
    /* Plus             */ INV, INV, INV, INV, STR, INV,
    /* Percent          */ INV, INV, INV, INV, INV, INV,
    /* Ampersand        */ INV, INV, INV, INV, INV, INV,
    /* Pipe             */ INV, INV, INV, INV, INV, INV,
    /* Caret            */ INV, INV, INV, INV, INV, INV,
    /* ShiftLeft        */ INV, INV, INV, INV, INV, INV,
    /* ShiftRight       */ INV, INV, INV, INV, INV, INV,
    // ---- left: int
    /*                     NON, BOO, INT, REA, STR, FUN */
    /* BangEqual        */ INV, INV, BOO, INV, INV, INV,
    /* EqualEqual       */ INV, INV, BOO, INV, INV, INV,
    /* Greater          */ INV, INV, BOO, INV, INV, INV,
    /* GreaterEqual     */ INV, INV, BOO, INV, INV, INV,
    /* Less             */ INV, INV, BOO, INV, INV, INV,
    /* LessEqual        */ INV, INV, BOO, INV, INV, INV,
    /* Minus            */ INV, INV, INT, INV, INV, INV,
    /* Slash            */ INV, INV, INT, INV, INV, INV,
    /* Star             */ INV, INV, INT, INV, INV, INV,
    /* Plus             */ INV, INV, INT, INV, STR, INV,
    /* Percent          */ INV, INV, INT, INV, INV, INV,
    /* Ampersand        */ INV, INV, INT, INV, INV, INV,
    /* Pipe             */ INV, INV, INT, INV, INV, INV,
    /* Caret            */ INV, INV, INT, INV, INV, INV,
    /* ShiftLeft        */ INV, INV, INT, INV, INV, INV,
    /* ShiftRight       */ INV, INV, INT, INV, INV, INV,
    // ---- left: real
    /*                     NON, BOO, INT, REA, STR, FUN */
    /* BangEqual        */ INV, INV, INV, BOO, INV, INV,
    /* EqualEqual       */ INV, INV, INV, BOO, INV, INV,
    /* Greater          */ INV, INV, INV, BOO, INV, INV,
    /* GreaterEqual     */ INV, INV, INV, BOO, INV, INV,
    /* Less             */ INV, INV, INV, BOO, INV, INV,
    /* LessEqual        */ INV, INV, INV, BOO, INV, INV,
    /* Minus            */ INV, INV, INV, REA, INV, INV,
    /* Slash            */ INV, INV, INV, REA, INV, INV,
    /* Star             */ INV, INV, INV, REA, INV, INV,
    /* Plus             */ INV, INV, INV, REA, STR, INV,
    /* Percent          */ INV, INV, INV, REA, INV, INV,
    /* Ampersand        */ INV, INV, INV, INV, INV, INV,
    /* Pipe             */ INV, INV, INV, INV, INV, INV,
    /* Caret            */ INV, INV, INV, INV, INV, INV,
    /* ShiftLeft        */ INV, INV, INV, INV, INV, INV,
    /* ShiftRight       */ INV, INV, INV, INV, INV, INV,
    // ---- left: string
    /*                     NON, BOO, INT, REA, STR, FUN */
    /* BangEqual        */ INV, INV, INV, INV, BOO, INV,
    /* EqualEqual       */ INV, INV, INV, INV, BOO, INV,
    /* Greater          */ INV, INV, INV, INV, BOO, INV,
    /* GreaterEqual     */ INV, INV, INV, INV, BOO, INV,
    /* Less             */ INV, INV, INV, INV, BOO, INV,
    /* LessEqual        */ INV, INV, INV, INV, BOO, INV,
    /* Minus            */ INV, INV, INV, INV, INV, INV,
    /* Slash            */ INV, INV, INV, INV, INV, INV,
    /* Star             */ INV, INV, INV, INV, INV, INV,
    /* Plus             */ STR, STR, STR, STR, STR, INV,
    /* Percent          */ INV, INV, INV, INV, INV, INV,
    /* Ampersand        */ INV, INV, INV, INV, INV, INV,
    /* Pipe             */ INV, INV, INV, INV, INV, INV,
    /* Caret            */ INV, INV, INV, INV, INV, INV,
    /* ShiftLeft        */ INV, INV, INV, INV, INV, INV,
    /* ShiftRight       */ INV, INV, INV, INV, INV, INV,
    // ---- left: function
    /*                     NON, BOO, INT, REA, STR, FUN */
    /* BangEqual        */ INV, INV, INV, INV, INV, INV,
    /* EqualEqual       */ INV, INV, INV, INV, INV, INV,
    /* Greater          */ INV, INV, INV, INV, INV, INV,
    /* GreaterEqual     */ INV, INV, INV, INV, INV, INV,
    /* Less             */ INV, INV, INV, INV, INV, INV,
    /* LessEqual        */ INV, INV, INV, INV, INV, INV,
    /* Minus            */ INV, INV, INV, INV, INV, INV,
    /* Slash            */ INV, INV, INV, INV, INV, INV,
    /* Star             */ INV, INV, INV, INV, INV, INV,
    /* Plus             */ INV, INV, INV, INV, INV, INV,
    /* Percent          */ INV, INV, INV, INV, INV, INV,
    /* Ampersand        */ INV, INV, INV, INV, INV, INV,
    /* Pipe             */ INV, INV, INV, INV, INV, INV,
    /* Caret            */ INV, INV, INV, INV, INV, INV,
    /* ShiftLeft        */ INV, INV, INV, INV, INV, INV,
    /* ShiftRight       */ INV, INV, INV, INV, INV, INV,
};

// [operand kind][operator] -> result kind
constexpr ikibyte_t UNARY_TABLE[] = {
    /*               Bang, Minus, Tilde */
    /* none     */   INV,  INV,   INV,
    /* bool     */   BOO,  INV,   INV,
    /* int      */   INV,  INT,   INT,
    /* real     */   INV,  REA,   INV,
    /* string   */   INV,  INV,   INV,
    /* function */   INV,  INV,   INV,
};
// clang-format on

static_assert(std::size(BINARY_TABLE) == KINDS * BINARY_OPS * KINDS, "BINARY_TABLE size mismatch");
static_assert(std::size(UNARY_TABLE) == KINDS * UNARY_OPS, "UNARY_TABLE size mismatch");

std::optional<VariableType> toResult(ikibyte_t value)
{
    if (value == INV) {
        return std::nullopt;
    }

    return static_cast<VariableType>(value);
}

} // namespace

std::optional<VariableType> ikizama::core::common::binaryResultType(OpBinaryOperatorType op,
                                                                    VariableType left,
                                                                    VariableType right)
{
    // T34c: the identity of objects, checked by the analyzer.
    if (static_cast<size_t>(op) >= BINARY_OPS) {
        return std::nullopt;
    }

    // T65: bytes like strings: compared byte by byte, joined by `+`.
    if (left == VariableType::Bytes || right == VariableType::Bytes) {
        if (left != right) {
            return std::nullopt;
        }

        switch (op) {
            case OpBinaryOperatorType::EqualEqual:
            case OpBinaryOperatorType::BangEqual:
            case OpBinaryOperatorType::Less:
            case OpBinaryOperatorType::LessEqual:
            case OpBinaryOperatorType::Greater:
            case OpBinaryOperatorType::GreaterEqual:
                return VariableType::Bool;
            case OpBinaryOperatorType::Plus:
                return VariableType::Bytes;
            default:
                return std::nullopt;
        }
    }

    // Instances of classes (T34a) and containers (T35a): only compared by identity (the analyzer checks that the types
    // are the same).
    if (left >= VariableType::Class || right >= VariableType::Class) {
        // T43: generators only by identity (`===`).
        const bool equality = (op == OpBinaryOperatorType::EqualEqual || op == OpBinaryOperatorType::BangEqual) &&
                              left != VariableType::Generator;
        return left == right && equality ? std::optional(VariableType::Bool) : std::nullopt;
    }

    const auto index =
        (static_cast<size_t>(left) * BINARY_OPS + static_cast<size_t>(op)) * KINDS + static_cast<size_t>(right);
    return toResult(BINARY_TABLE[index]);
}

std::optional<VariableType> ikizama::core::common::unaryResultType(OpUnaryOperatorType op, VariableType operand)
{
    if (operand >= VariableType::Class) {
        return std::nullopt;
    }

    return toResult(UNARY_TABLE[static_cast<size_t>(operand) * UNARY_OPS + static_cast<size_t>(op)]);
}
