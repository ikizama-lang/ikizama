// The relations between the types: what can be assigned to what, the types that a test tells apart (T32, T32b), the
// constraints that a type satisfies (T33).
#include <ikizama/core/common/types.h>

#include <algorithm>

using namespace ikizama::core::common;

bool ikizama::core::common::isAssignable(const Type& to, const Type& from)
{
    if (to == from) {
        return true;
    }

    // T34: a subclass is its base class. T62: a tuple is a tuple whose elements take its elements (tuples are
    // immutable, so this is safe, unlike lists).
    const auto memberOf = [](const Type& target, const Type& member) {
        if (target.isTuple() && member.isTuple() && target.elements().size() == member.elements().size()) {
            for (std::size_t i = 0; i < target.elements().size(); ++i) {
                if (!isAssignable(target.elements()[i], member.elements()[i])) {
                    return false;
                }
            }

            return true;
        }

        // T43: a generator gives values that its target takes (its values are only read).
        if (target.isGenerator() && member.isGenerator()) {
            return isAssignable(target.element(), member.element());
        }

        // T64: a variant of an enum with data is the enum (T35: with the same type arguments).
        if (target.isSum() && member.isSum()) {
            return target.classId() == member.classId() &&
                   (target.variant().empty() || target.variant() == member.variant()) &&
                   target.typeArguments() == member.typeArguments();
        }

        if (target.isClass() && member.isClass() && !target.typeArguments().empty()) {
            // T35: a subclass of a generic class, with the same type arguments (the type arguments are invariant).
            const auto view = member.asClass(target.classId());
            return view && *view == target;
        }

        return target == member || (target.isClass() && member.isClassOrSubclassOf(target.classId()));
    };
    const auto targets = to.members();

    for (const auto& member : from.members()) {
        if (std::none_of(
                targets.begin(), targets.end(), [&](const Type& target) { return memberOf(target, member); })) {
            return false;
        }
    }

    return true;
}

namespace {

// T32b, T62: whether no value can be of both types, as the VM sees them (kinds, enums, classes, the tags of lists, maps
// and functions, tuples element by element).
bool toldApart(const Type& a, const Type& b)
{
    if (a.isUnion() || b.isUnion() || a.isTypeParameter() || b.isTypeParameter()) {
        const auto as = a.members();
        const auto bs = b.members();

        if (a.isTypeParameter() || b.isTypeParameter()) {
            return false;
        }

        return std::all_of(as.begin(), as.end(), [&bs](const Type& x) {
            return std::all_of(bs.begin(), bs.end(), [&x](const Type& y) { return toldApart(x, y); });
        });
    }

    if (a.kind() != b.kind()) {
        return true;
    }

    switch (a.kind()) {
        case VariableType::Enum:
            return a.classId() != b.classId();
        case VariableType::Sum:
            // T64: the values know their enum and their variant; T35b: and the type arguments, from the type tag
            // given where they go into a union (not with a type parameter).
            return a.classId() != b.classId() ||
                   (!a.variant().empty() && !b.variant().empty() && a.variant() != b.variant()) ||
                   (a.typeArguments() != b.typeArguments() && !a.containsTypeParameter() && !b.containsTypeParameter());
        case VariableType::Class: {
            const Type* sub = a.isClassOrSubclassOf(b.classId())   ? &a
                              : b.isClassOrSubclassOf(a.classId()) ? &b
                                                                   : nullptr;
            if (!sub) {
                return true;
            }

            // T35b: one class and the same class or one of its subclasses: told apart by the type arguments of the
            // base class (the subclass seen as the base class), kept by the type tag of an instance.
            const Type& base = sub == &a ? b : a;

            if (base.typeArguments().empty() || a.containsTypeParameter() || b.containsTypeParameter()) {
                return false;
            }

            const auto view = sub->asClass(base.classId());
            return view && *view != base;
        }
        case VariableType::List:
        case VariableType::Map:
        case VariableType::Set:
        case VariableType::Deque:
        case VariableType::Heap:
        case VariableType::Function:
            return a != b && !a.containsTypeParameter() && !b.containsTypeParameter();
        case VariableType::Tuple: {
            const auto& as = a.elements();
            const auto& bs = b.elements();

            if (as.size() != bs.size()) {
                return true;
            }

            for (std::size_t i = 0; i < as.size(); ++i) {
                if (toldApart(as[i], bs[i])) {
                    return true;
                }
            }

            return false;
        }
        default:
            return false;
    }
}

} // namespace

std::optional<std::pair<Type, Type>> ikizama::core::common::indistinguishableMembers(const Type& type)
{
    if (!type.isUnion()) {
        return std::nullopt;
    }

    // What the VM knows of a value (T32b): its kind, the enum of an int, the class of an instance, the type tag of a list,
    // a map or a function, the elements of a tuple (T62). A type parameter can be any type: two lists, maps or functions
    // are told apart only when their types have none (`list<T> | list<int>` is not).
    const auto members = type.members();

    for (std::size_t i = 0; i < members.size(); ++i) {
        for (std::size_t j = i + 1; j < members.size(); ++j) {
            const auto& a = members[i];
            const auto& b = members[j];

            if (a.kind() != b.kind() || a.isTypeParameter()) {
                // A type parameter is never reported here (T33).
                continue;
            }

            if (!toldApart(a, b)) {
                return std::make_pair(a, b);
            }
        }
    }

    return std::nullopt;
}

std::vector<Type> ikizama::core::common::entryTags(const Type& from, const Type& to)
{
    if (from == to) {
        return {};
    }

    // T62: a tuple into a tuple: tagged (element by element, by the VM) when one of its elements needs it.
    if (from.isTuple() && to.isTuple() && from.elements().size() == to.elements().size()) {
        for (std::size_t i = 0; i < from.elements().size(); ++i) {
            if (!entryTags(from.elements()[i], to.elements()[i]).empty() && !from.containsTypeParameter()) {
                return {from};
            }
        }

        return {};
    }

    if (!to.isUnion()) {
        return {};
    }

    const auto toMembers = to.members();
    const auto fromMembers = from.isUnion() ? from.members() : std::vector<Type>{from};
    const auto count = [](const std::vector<Type>& members, const Type& like) {
        return std::count_if(members.begin(), members.end(), [&like](const Type& m) {
            return m.kind() == like.kind() && (!like.isTuple() || m.elements().size() == like.elements().size());
        });
    };
    // T35b: the members of one generic class (with its subclasses) or of one generic enum with data.
    const auto related = [](const std::vector<Type>& members, const Type& like) {
        return std::count_if(members.begin(), members.end(), [&like](const Type& m) {
            if (like.isClass()) {
                return m.isClass() && (m.isClassOrSubclassOf(like.classId()) || like.isClassOrSubclassOf(m.classId()));
            }

            return m.isSum() && m.classId() == like.classId();
        });
    };
    std::vector<Type> tags;

    for (const auto& member : fromMembers) {
        const auto kind = member.kind();

        if (member.containsTypeParameter()) {
            continue;
        }

        if (kind == VariableType::Class || kind == VariableType::Sum) {
            // T35b: an instance of a generic class, a value of a generic enum, into a union with other types of its
            // class or enum: the type tag tells its type arguments (a class without type parameters has its base
            // classes with their type arguments in its descriptor).
            if (!member.typeArguments().empty() && related(toMembers, member) > 1 &&
                related(fromMembers, member) == 1) {
                tags.push_back(member);
            }

            continue;
        }

        if ((kind == VariableType::List || kind == VariableType::Map || Type::isSequence(kind) ||
             kind == VariableType::Function || kind == VariableType::Tuple) &&
            count(toMembers, member) > 1 && count(fromMembers, member) == 1) {
            tags.push_back(member);
        }
        else if (kind == VariableType::Tuple) {
            // A tuple into the one tuple of the union with its number of elements: its elements may need tags.
            for (const auto& target : toMembers) {
                if (target.isTuple() && target.elements().size() == member.elements().size() &&
                    !entryTags(member, target).empty()) {
                    tags.push_back(member);
                    break;
                }
            }
        }
    }

    return tags;
}

bool ikizama::core::common::bindTypeParameters(const Type& pattern,
                                               const Type& type,
                                               std::map<RawString, Type>& bindings)
{
    if (pattern.isTypeParameter()) {
        const auto [it, added] = bindings.emplace(pattern.classId(), type);
        return added || it->second == type;
    }

    if (!pattern.containsTypeParameter()) {
        return pattern == type;
    }

    if (pattern.kind() != type.kind()) {
        return false;
    }

    const auto all = [&bindings](const std::vector<Type>& patterns, const std::vector<Type>& types) {
        if (patterns.size() != types.size()) {
            return false;
        }

        for (std::size_t i = 0; i < patterns.size(); ++i) {
            if (!bindTypeParameters(patterns[i], types[i], bindings)) {
                return false;
            }
        }

        return true;
    };

    switch (pattern.kind()) {
        case VariableType::Class:
        case VariableType::Sum:
            return pattern.classId() == type.classId() && all(pattern.typeArguments(), type.typeArguments());
        case VariableType::List:
        case VariableType::Set:
        case VariableType::Deque:
        case VariableType::Heap:
        case VariableType::Generator:
            return bindTypeParameters(pattern.element(), type.element(), bindings);
        case VariableType::Map:
            return bindTypeParameters(pattern.key(), type.key(), bindings) &&
                   bindTypeParameters(pattern.value(), type.value(), bindings);
        case VariableType::Tuple:
            return all(pattern.elements(), type.elements());
        case VariableType::Function:
            return pattern.typeParameters().empty() && type.typeParameters().empty() &&
                   all(pattern.parameters(), type.parameters()) &&
                   bindTypeParameters(pattern.returnType(), type.returnType(), bindings);
        case VariableType::Union: {
            // The members without type parameters are in both; the others are matched in order.
            std::vector<Type> patterns;
            auto types = type.members();

            for (const auto& member : pattern.members()) {
                if (member.containsTypeParameter()) {
                    patterns.push_back(member);
                    continue;
                }

                const auto it = std::find(types.begin(), types.end(), member);

                if (it == types.end()) {
                    return false;
                }

                types.erase(it);
            }

            return all(patterns, types);
        }
        default:
            return false;
    }
}

std::optional<std::pair<Type, Type>> ikizama::core::common::undeterminedTest(const Type& operand, const Type& tested)
{
    for (const auto& member : tested.members()) {
        const auto generics = member.generics();

        if (!member.isClass() || member.typeArguments().empty() || member.containsTypeParameter() || !generics) {
            continue;
        }

        const auto& ancestors = member.ancestors();

        for (const auto& base : operand.members()) {
            if (!base.isClass() || base.classId() == member.classId() || !member.isClassOrSubclassOf(base.classId())) {
                continue;
            }

            const auto index = static_cast<std::size_t>(std::find(ancestors.begin(), ancestors.end(), base.classId()) -
                                                        ancestors.begin());
            if (index >= generics->ancestors.size()) {
                continue;
            }

            // Not a base class of which no value is of the member (`Box<int>` for `Weird<string, bool>`).
            if (const auto seen = member.asClass(base.classId());
                seen && *seen != base && !base.containsTypeParameter()) {
                continue;
            }

            // The class seen as the base class, with its own type parameters: each of them must be in it.
            const auto& view = generics->ancestors[index];

            for (const auto& parameter : generics->typeParameters) {
                if (view.substituted({{parameter.classId(), Type(VariableType::None)}}) == view) {
                    return std::make_pair(member, base);
                }
            }
        }
    }

    return std::nullopt;
}

bool ikizama::core::common::testsTypeParameter(const Type& type)
{
    switch (type.kind()) {
        case VariableType::TypeParameter:
            return true;
        case VariableType::List:
        case VariableType::Map:
        case VariableType::Set:
        case VariableType::Deque:
        case VariableType::Heap:
        case VariableType::Function:
        case VariableType::Generator:
            return type.containsTypeParameter();
        case VariableType::Union: {
            const auto members = type.members();
            return std::any_of(members.begin(), members.end(), [](const Type& m) { return testsTypeParameter(m); });
        }
        case VariableType::Tuple:
            return std::any_of(
                type.elements().begin(), type.elements().end(), [](const Type& e) { return testsTypeParameter(e); });
        default:
            return false;
    }
}

bool ikizama::core::common::foldsAs(const Type& from, const Type& to)
{
    return !from.isEnum() || from == to;
}

bool ikizama::core::common::implies(TypeConstraint have, TypeConstraint want)
{
    if (have == want || want == TypeConstraint::None) {
        return true;
    }

    switch (want) {
        case TypeConstraint::Equatable:
            return have != TypeConstraint::None;
        case TypeConstraint::Ordered:
        case TypeConstraint::Printable:
        case TypeConstraint::Add:
        case TypeConstraint::Subtract:
        case TypeConstraint::Multiply:
        case TypeConstraint::Divide:
        case TypeConstraint::Remainder:
        case TypeConstraint::Negate:
            return have == TypeConstraint::Numeric;
        case TypeConstraint::None:
        case TypeConstraint::Key:
        case TypeConstraint::Numeric:
            break;
    }

    return false;
}

bool ikizama::core::common::implies(const TypeConstraints& have, TypeConstraint want)
{
    if (want == TypeConstraint::None) {
        return true;
    }

    const auto all = have.list();
    return std::any_of(all.begin(), all.end(), [want](TypeConstraint c) { return implies(c, want); });
}

namespace {

// T64: `visiting` holds the enums with data being checked: a field of the enum itself satisfies the constraint when the
// other fields do.
bool satisfiesType(const Type& type, TypeConstraint constraint, std::vector<RawString>& visiting);

bool satisfiesSum(const Type& type, TypeConstraint constraint, std::vector<RawString>& visiting)
{
    // Field by field, never ordered (the variants have no order) nor numeric (T34d: nor an operator).
    if (constraint == TypeConstraint::Ordered || constraint == TypeConstraint::Numeric ||
        isOperatorConstraint(constraint)) {
        return false;
    }

    const auto layout = type.layout();

    if (!layout || !layout->complete || std::find(visiting.begin(), visiting.end(), type.classId()) != visiting.end()) {
        return true;
    }

    visiting.push_back(type.classId());
    bool result = true;
    // T35: the fields of a generic enum with the type arguments of the type.
    const auto bindings = type.typeBindings();

    for (const auto& variant : layout->variants) {
        if (!type.variant().empty() && variant.name != type.variant()) {
            continue;
        }

        for (const auto& field : variant.fieldTypes) {
            if (!satisfiesType(field.substituted(bindings), constraint, visiting)) {
                result = false;
            }
        }
    }

    visiting.pop_back();
    return result;
}

bool satisfiesType(const Type& type, TypeConstraint constraint, std::vector<RawString>& visiting)
{
    if (constraint == TypeConstraint::None) {
        return true;
    }

    if (type.isTypeParameter()) {
        return implies(type.constraints(), constraint);
    }

    if (type.isSum()) {
        return satisfiesSum(type, constraint, visiting);
    }

    if (type.isTuple()) {
        // T62: element by element (lexicographic order); never numeric (T34d: nor an operator).
        const auto& elements = type.elements();
        return constraint != TypeConstraint::Numeric && !isOperatorConstraint(constraint) &&
               std::all_of(elements.begin(), elements.end(), [constraint, &visiting](const Type& element) {
                   return satisfiesType(element, constraint, visiting);
               });
    }

    if (type.isClass()) {
        // T34c: what the class declares; every class is `equatable` (by identity without `equals`).
        const auto* declared = type.classConstraints();

        switch (constraint) {
            case TypeConstraint::None:
            case TypeConstraint::Equatable:
                return true;
            case TypeConstraint::Ordered:
                return declared && declared->ordered;
            case TypeConstraint::Key:
                return declared && declared->key;
            case TypeConstraint::Printable:
                return declared && declared->printable;
            case TypeConstraint::Numeric:
                return false;
            // T34d: with a method that takes and returns an instance of the class.
            case TypeConstraint::Add:
            case TypeConstraint::Subtract:
            case TypeConstraint::Multiply:
            case TypeConstraint::Divide:
            case TypeConstraint::Remainder:
            case TypeConstraint::Negate:
                return declared && hasOperator(*declared, constraint);
        }

        return false;
    }

    if (type.isContainer()) {
        // T35: `==` compares the elements (the keys and the values of a map): equatable when they are; a heap never (its
        // order is not its content); never ordered or keys (a key that changes is lost in its map). T44h: printable when
        // the elements are, but a heap.
        if ((constraint != TypeConstraint::Equatable && constraint != TypeConstraint::Printable) ||
            type.kind() == VariableType::Heap) {
            return false;
        }

        if (type.kind() == VariableType::Map) {
            return satisfiesType(type.key(), constraint, visiting) && satisfiesType(type.value(), constraint, visiting);
        }

        return satisfiesType(type.element(), constraint, visiting);
    }

    if (type.isUnion()) {
        // The order and the keys need values of one type (`int | real` would compare an int with a real); a union of
        // printable values is printed by the type of its value (T33a).
        if (constraint != TypeConstraint::Equatable && constraint != TypeConstraint::Printable) {
            return false;
        }

        const auto members = type.members();
        return std::all_of(members.begin(), members.end(), [constraint, &visiting](const Type& member) {
            return satisfiesType(member, constraint, visiting);
        });
    }

    switch (constraint) {
        case TypeConstraint::None:
            return true;
        case TypeConstraint::Equatable:
            // T43: nor generators (`===` compares them).
            return !type.isFunction() && !type.isGenerator();
        case TypeConstraint::Ordered:
            // T65: bytes like strings, byte by byte.
            return type.kind() == VariableType::Int || type.kind() == VariableType::Real ||
                   type.kind() == VariableType::String || type.kind() == VariableType::Bytes || type.isEnum();
        case TypeConstraint::Key:
            return type.kind() == VariableType::Int || type.kind() == VariableType::String ||
                   type.kind() == VariableType::Bool || type.kind() == VariableType::Bytes || type.isEnum();
        case TypeConstraint::Printable:
            // T32b: an enum too (its values carry their enum, printed by name also in a union or a type parameter).
            // T65: bytes as their literal, `b"GIF\x00"`.
            return type.kind() == VariableType::None || type.kind() == VariableType::Bool ||
                   type.kind() == VariableType::Int || type.kind() == VariableType::Real ||
                   type.kind() == VariableType::String || type.kind() == VariableType::Bytes || type.isEnum();
        case TypeConstraint::Numeric:
        case TypeConstraint::Subtract:
        case TypeConstraint::Multiply:
        case TypeConstraint::Divide:
        case TypeConstraint::Remainder:
        case TypeConstraint::Negate:
            return type.kind() == VariableType::Int || type.kind() == VariableType::Real;
        case TypeConstraint::Add:
            // T34d: `string + string` too; T65: `bytes + bytes`.
            return type.kind() == VariableType::Int || type.kind() == VariableType::Real ||
                   type.kind() == VariableType::String || type.kind() == VariableType::Bytes;
    }

    return false;
}

} // namespace

bool ikizama::core::common::satisfies(const Type& type, TypeConstraint constraint)
{
    std::vector<RawString> visiting;
    return satisfiesType(type, constraint, visiting);
}

bool ikizama::core::common::satisfies(const Type& type, const TypeConstraints& constraints)
{
    const auto all = constraints.list();
    return std::all_of(all.begin(), all.end(), [&type](TypeConstraint c) { return satisfies(type, c); });
}
