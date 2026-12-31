// VirtualMachine: the types of the values at run time (T32, T32b, T35b), the enums and their variants.
#include <ikizama/core/vm/virtualmachine.h>

#include <ikizama/core/common/bytes.h>

#include <algorithm>
#include <cstddef>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

bool VirtualMachine::hasType(const Constant& value, const Type& type, bool exact) const
{
    const auto& data = value.p.data;
    const auto isObject = [&data](IkiObjectType kind) {
        return data.type == ConstantType::IkiObject && data.as.ikiObject && data.as.ikiObject->type() == kind;
    };
    // T32b: the type tag of a list, a map or a function, when it has one.
    const auto taggedAs = [this, &data, exact](const Type& t) {
        const auto tag = data.as.ikiObject->m_typeTag;
        return !exact || tag == 0 || m_typeTags[tag - 1] == t;
    };

    switch (type.kind()) {
        case VariableType::None:
            return data.type == ConstantType::IkiNone;
        case VariableType::Bool:
            return data.type == ConstantType::IkiBool;
        case VariableType::Int:
            // T32b: not the value of an enum.
            return data.type == ConstantType::IkiInt64 && (!exact || data.tag == 0);
        case VariableType::Enum:
            // T31: an int in the VM; T32b: tagged with its enum.
            return data.type == ConstantType::IkiInt64 && (!exact || (data.tag != 0 && data.tag <= m_enumTags.size() &&
                                                                      m_enumTags[data.tag - 1].id == type.classId()));
        case VariableType::Real:
            return data.type == ConstantType::IkiReal64;
        case VariableType::String:
            return isObject(IkiObjectType::RawString);
        case VariableType::Function:
            return (isObject(IkiObjectType::Closure) || isObject(IkiObjectType::NativeFunction) ||
                    isObject(IkiObjectType::BoundMethod)) &&
                   taggedAs(type);
        case VariableType::Class:
            if (data.type != ConstantType::IkiObject || !data.as.ikiObject) {
                return false;
            }

            if (data.as.ikiObject->type() == IkiObjectType::Instance) {
                // T34: an instance of a subclass too; T35b: with the type arguments (not when they name a type
                // parameter: the compiler tests only the class then).
                const auto* instance = static_cast<const Instance*>(data.as.ikiObject);
                return instance->klass()->isOrDerivesFrom(type.classId()) &&
                       (!exact || type.typeArguments().empty() || type.containsTypeParameter() ||
                        hasTypeArguments(*instance, type));
            }

            if (data.as.ikiObject->type() == IkiObjectType::HostInstance) {
                // T78a: an instance of a subclass too; T78b: with the type arguments.
                const auto* instance = static_cast<const HostInstance*>(data.as.ikiObject);
                return instance->klass()->isOrDerivesFrom(type.classId()) &&
                       (!exact || type.typeArguments().empty() || type.containsTypeParameter() ||
                        hasTypeArguments(*instance, type));
            }

            return false;
        case VariableType::Union:
            // T32: a value of one of the members.
            for (const auto& member : type.members()) {
                if (hasType(value, member, exact)) {
                    return true;
                }
            }

            return false;
        case VariableType::Error:
            return isObject(IkiObjectType::Error);
        case VariableType::TypeParameter:
            // T33: any value (the compiler never tests a type parameter, E0326).
            return true;
        case VariableType::List:
            return isObject(IkiObjectType::List) && taggedAs(type);
        case VariableType::Map:
            return isObject(IkiObjectType::Map) && taggedAs(type);
        // T35.
        case VariableType::Set:
            return isObject(IkiObjectType::Set) && taggedAs(type);
        case VariableType::Deque:
            return isObject(IkiObjectType::Deque) && taggedAs(type);
        case VariableType::Heap:
            return isObject(IkiObjectType::Heap) && taggedAs(type);
        case VariableType::Generator:
            // T43: by its kind only (two generator types in a union are E0317).
            return isObject(IkiObjectType::Generator);
        case VariableType::Bytes:
            return isObject(IkiObjectType::Bytes);
        case VariableType::Sum: {
            // T64: its enum and, for a variant, its variant.
            if (!isObject(IkiObjectType::Tuple)) {
                return false;
            }

            const auto* object = static_cast<const TupleObject*>(data.as.ikiObject);

            if (!object->isVariant() || object->enumTag() > m_enumTags.size()) {
                return false;
            }

            const auto& descriptor = m_enumTags[object->enumTag() - 1];
            // T35b: the type arguments of a generic enum, from the type tag (when it has one).
            const auto tag = object->m_typeTag;
            return descriptor.id == type.classId() &&
                   (type.variant().empty() || (object->variant() < descriptor.variants.size() &&
                                               descriptor.variants[object->variant()].name == type.variant())) &&
                   (!exact || tag == 0 || type.typeArguments().empty() || type.containsTypeParameter() ||
                    m_typeTags[tag - 1].typeArguments() == type.typeArguments());
        }
        case VariableType::Tuple: {
            // T62: element by element (T64: not the value of an enum with data).
            if (!isObject(IkiObjectType::Tuple) || static_cast<const TupleObject*>(data.as.ikiObject)->isVariant()) {
                return false;
            }

            const auto& items = static_cast<const TupleObject*>(data.as.ikiObject)->items();
            const auto& elements = type.elements();

            if (items.size() != elements.size()) {
                return false;
            }

            for (std::size_t i = 0; i < items.size(); ++i) {
                if (!hasType(items[i], elements[i], exact)) {
                    return false;
                }
            }

            return true;
        }
    }

    return false;
}

bool VirtualMachine::isArgumentOfType(const Constant& value, const Type& type) const
{
    if (!hasType(value, type, false)) {
        return false;
    }

    const auto* object = value.p.data.type == ConstantType::IkiObject ? value.p.data.as.ikiObject : nullptr;

    switch (type.kind()) {
        case VariableType::List:
        case VariableType::Heap:
            for (const auto& item : static_cast<const ListObject*>(object)->items()) {
                if (!isArgumentOfType(item, type.element())) {
                    return false;
                }
            }

            return true;
        case VariableType::Deque:
            for (const auto& item : static_cast<const DequeObject*>(object)->items()) {
                if (!isArgumentOfType(item, type.element())) {
                    return false;
                }
            }

            return true;
        case VariableType::Set:
            for (const auto& [key, entry] : static_cast<const MapObject*>(object)->entries()) {
                if (!isArgumentOfType(key, type.element())) {
                    return false;
                }
            }

            return true;
        case VariableType::Map:
            for (const auto& [key, entry] : static_cast<const MapObject*>(object)->entries()) {
                if (!isArgumentOfType(key, type.key()) || !isArgumentOfType(entry, type.value())) {
                    return false;
                }
            }

            return true;
        case VariableType::Tuple: {
            const auto& items = static_cast<const TupleObject*>(object)->items();

            for (std::size_t i = 0; i < items.size(); ++i) {
                if (!isArgumentOfType(items[i], type.elements()[i])) {
                    return false;
                }
            }

            return true;
        }
        case VariableType::Union:
            for (const auto& member : type.members()) {
                if (isArgumentOfType(value, member)) {
                    return true;
                }
            }

            return false;
        case VariableType::Class:
            // T78c: an instance of a class of the program that extends a class of the host, with its part of the host
            // (the native code reads its data).
            return object->type() != IkiObjectType::Instance ||
                   !static_cast<const Instance*>(object)->klass()->hostClass() || hostInstanceOf(value) != nullptr;
        default:
            return true;
    }
}

void VirtualMachine::tagValue(Constant& value, const Type& type)
{
    // T32b: a list, a map or a function of the kind of the type takes it as its tag; a function is copied (the same
    // function can be a value of several types, through a generic function), a container is tagged in place (its
    // elements have one type). T62: a tuple tags its elements with the types of the elements.
    auto& data = value.p.data;

    if (data.type != ConstantType::IkiObject || !data.as.ikiObject) {
        return;
    }

    auto* object = data.as.ikiObject;
    const auto kind = object->type();

    if (type.containsTypeParameter()) {
        return;
    }

    if ((kind == IkiObjectType::Instance || kind == IkiObjectType::HostInstance) && type.isClass() &&
        !type.typeArguments().empty()) {
        // T35b: an instance keeps the most specific of the types it is given (the class nearest to its own): a type
        // of one of its base classes tells less. T78b: an instance of a class of the host too.
        RawString own;
        const std::vector<RawString>* ancestors = nullptr;

        if (kind == IkiObjectType::Instance) {
            const auto* descriptor = static_cast<const Instance*>(object)->klass();
            own = descriptor->id();
            ancestors = &descriptor->ancestors();
        }
        else {
            const auto* klass = static_cast<const HostInstance*>(object)->klass();
            own = klass->qualifiedName();
            ancestors = &klass->ancestors();
        }

        if (own != type.classId() &&
            std::find(ancestors->begin(), ancestors->end(), type.classId()) == ancestors->end()) {
            return;
        }

        const auto depth = [&own, ancestors](const RawString& id) {
            return id == own ? 0 : 1 + (std::find(ancestors->begin(), ancestors->end(), id) - ancestors->begin());
        };

        if (object->m_typeTag == 0 || depth(type.classId()) < depth(m_typeTags[object->m_typeTag - 1].classId())) {
            object->m_typeTag = typeTag(type);
        }

        return;
    }

    if (kind == IkiObjectType::Tuple && type.isSum() && !type.typeArguments().empty()) {
        // T35b: a value of a generic enum: a variant with data is tagged in place, a variant without data (made once,
        // the value of every type of the enum) is copied once per type.
        auto* tuple = static_cast<TupleObject*>(object);

        if (!tuple->isVariant()) {
            return;
        }

        const auto tag = typeTag(type.sumOfVariant());

        if (object->m_typeTag == tag) {
            return;
        }

        if (!tuple->items().empty()) {
            object->m_typeTag = tag;
            return;
        }

        const auto key = std::make_pair(static_cast<const ikiobject*>(object), tag);
        auto& copy = m_taggedUnitVariants[key];

        if (!copy) {
            copy = m_heap.allocate<TupleObject>(std::vector<Constant>{}, tuple->enumTag(), tuple->variant());
            copy->m_typeTag = tag;
        }

        data.as.ikiObject = copy;
        return;
    }

    if (kind == IkiObjectType::Tuple && type.isTuple()) {
        auto& items = static_cast<TupleObject*>(object)->items();
        const auto& elements = type.elements();

        for (std::size_t i = 0; i < items.size() && i < elements.size(); ++i) {
            if (!elements[i].isUnion()) {
                tagValue(items[i], elements[i]);
            }
        }

        return;
    }

    const bool container = (kind == IkiObjectType::List && type.kind() == VariableType::List) ||
                           (kind == IkiObjectType::Map && type.kind() == VariableType::Map) ||
                           (kind == IkiObjectType::Set && type.kind() == VariableType::Set) ||
                           (kind == IkiObjectType::Deque && type.kind() == VariableType::Deque) ||
                           (kind == IkiObjectType::Heap && type.kind() == VariableType::Heap);
    const bool function =
        type.kind() == VariableType::Function &&
        (kind == IkiObjectType::Closure || kind == IkiObjectType::NativeFunction || kind == IkiObjectType::BoundMethod);
    if ((!container && !function) || type.containsTypeParameter()) {
        return;
    }

    const auto tag = typeTag(type);

    if (object->m_typeTag == tag) {
        return;
    }

    if (container) {
        object->m_typeTag = tag;
        return;
    }

    ikiobject* copy = nullptr;

    if (kind == IkiObjectType::Closure) {
        const auto* closure = static_cast<const Closure*>(object);
        auto* tagged = m_heap.allocate<Closure>(closure->function());
        tagged->upvalues() = closure->upvalues();
        copy = tagged;
    }
    else if (kind == IkiObjectType::NativeFunction) {
        copy = m_heap.allocate<NativeFunctionObject>(static_cast<const NativeFunctionObject*>(object)->function());
    }
    else {
        const auto* bound = static_cast<const BoundMethod*>(object);
        copy = m_heap.allocate<BoundMethod>(bound->method(), bound->receiver());
    }

    copy->m_typeTag = tag;
    data.as.ikiObject = copy;
}

const VirtualMachine::ClassGenerics& VirtualMachine::classGenerics(const ClassDescriptor& descriptor) const
{
    if (const auto it = m_classGenerics.find(&descriptor); it != m_classGenerics.end()) {
        return it->second;
    }

    // The signatures were checked by the reader.
    ClassGenerics generics;
    std::vector<Type> parameters;

    for (const auto& signature : descriptor.typeParameters()) {
        parameters.push_back(Type::parse(signature).value_or(Type()));
    }

    generics.self = Type::classType(descriptor.id(), descriptor.name()).withTypeArguments(std::move(parameters));

    for (const auto& signature : descriptor.ancestorTypes()) {
        generics.ancestors.push_back(Type::parse(signature).value_or(Type()));
    }

    return m_classGenerics.emplace(&descriptor, std::move(generics)).first->second;
}

bool VirtualMachine::hasTypeArguments(const Instance& instance, const Type& type) const
{
    const auto* descriptor = instance.klass();
    const auto& generics = classGenerics(*descriptor);
    return hasTypeArguments(
        instance.m_typeTag, descriptor->id(), generics.self, descriptor->ancestors(), generics.ancestors, type);
}

bool VirtualMachine::hasTypeArguments(const HostInstance& instance, const Type& type) const
{
    const auto* klass = instance.klass();
    return hasTypeArguments(
        instance.m_typeTag, klass->qualifiedName(), klass->type(), klass->ancestors(), klass->ancestorTypes(), type);
}

bool VirtualMachine::hasTypeArguments(std::uint32_t typeTag,
                                      const RawString& id,
                                      const Type& self,
                                      const std::vector<RawString>& ancestors,
                                      const std::vector<Type>& ancestorTypes,
                                      const Type& type) const
{
    // The class of the instance seen as one of its classes, with its own type parameters (`Box<'T>`), matched with what
    // is known: its type tag (a type given to it by the compiler where it went into a union), then the type tested. A
    // type parameter that neither tells is any type (the compiler tests only what they determine, E0350).
    const auto view = [&](const RawString& other) -> const Type* {
        if (other == id) {
            return &self;
        }

        const auto index =
            static_cast<std::size_t>(std::find(ancestors.begin(), ancestors.end(), other) - ancestors.begin());
        return index < ancestorTypes.size() ? &ancestorTypes[index] : nullptr;
    };
    std::map<RawString, Type> bindings;

    if (typeTag != 0) {
        const auto& tag = m_typeTags[typeTag - 1];

        if (const auto* known = view(tag.classId()); known && !bindTypeParameters(*known, tag, bindings)) {
            return false;
        }
    }

    const auto* tested = view(type.classId());
    return !tested || bindTypeParameters(*tested, type, bindings);
}

std::uint32_t VirtualMachine::enumTag(const EnumDescriptor& descriptor)
{
    const auto& key = descriptor.id.empty() ? descriptor.name : descriptor.id;

    if (const auto it = m_enumTagIndex.find(key); it != m_enumTagIndex.end()) {
        // A tag made for a value of the host before the program used the enum (fromHost()): now with its members.
        if (m_enumTags[it->second - 1].members.empty()) {
            m_enumTags[it->second - 1] = descriptor;
        }

        return it->second;
    }

    m_enumTags.push_back(descriptor);
    const auto tag = static_cast<std::uint32_t>(m_enumTags.size());
    m_enumTagIndex.emplace(key, tag);
    return tag;
}

std::uint32_t VirtualMachine::typeTag(const Type& type)
{
    auto key = type.structuralString();

    if (const auto it = m_typeTagIndex.find(key); it != m_typeTagIndex.end()) {
        return it->second;
    }

    m_typeTags.push_back(type);
    const auto tag = static_cast<std::uint32_t>(m_typeTags.size());
    m_typeTagIndex.emplace(std::move(key), tag);
    return tag;
}

Constant VirtualMachine::fromHost(const Constant& value, const Type& type)
{
    if (value.p.data.type != ConstantType::IkiInt64) {
        return value;
    }

    std::optional<Type> enumType;

    for (const auto& member : type.members()) {
        if (member.kind() == VariableType::Int) {
            return value;
        }

        if (member.isEnum()) {
            if (enumType) {
                return value;
            }

            enumType = member;
        }
    }

    if (!enumType) {
        return value;
    }

    auto tagged = value;

    if (const auto it = m_enumTagIndex.find(enumType->classId()); it != m_enumTagIndex.end()) {
        tagged.p.data.tag = it->second;
    }
    else {
        // The members come with the first value that the program makes (enumTag()).
        tagged.p.data.tag = enumTag(EnumDescriptor{enumType->className(), {}, enumType->classId()});
    }

    return tagged;
}

const EnumDescriptor& VirtualMachine::descriptorOf(const Constant& constant)
{
    const auto* object = constant.p.data.as.ikiObject;
    auto it = m_enumDescriptors.find(object);

    if (it == m_enumDescriptors.end()) {
        auto descriptor = EnumDescriptor::parse(*object->toRawStringPtr());

        if (!descriptor) {
            throw corruptedBinary("invalid enum descriptor");
        }

        it = m_enumDescriptors.emplace(object, std::move(*descriptor)).first;
    }

    return it->second;
}

void VirtualMachine::variantOperation(VariantOperation operation, ikisize_t variant, const Constant& descriptorConstant)
{
    const auto& descriptor = descriptorOf(descriptorConstant);

    if (!descriptor.hasData() || variant < 0 || static_cast<std::size_t>(variant) >= descriptor.variants.size()) {
        throw corruptedBinary("a variant that is not in the descriptor");
    }

    if (operation == VariantOperation::Name) {
        auto& value = m_stack.back();

        if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject ||
            value.p.data.as.ikiObject->type() != IkiObjectType::Tuple ||
            !static_cast<const TupleObject*>(value.p.data.as.ikiObject)->isVariant()) {
            throw corruptedBinary("the variant of a value that is not of an enum with data");
        }

        const auto* object = static_cast<const TupleObject*>(value.p.data.as.ikiObject);
        const auto& variants = m_enumTags[object->enumTag() - 1].variants;
        const auto name = object->variant() < variants.size() ? variants[object->variant()].name : RawString("?");
        value = createConstant(name, m_heap.objects(), IkiObjectType::RawString);
        return;
    }

    const auto tag = enumTag(descriptor);
    const auto count = descriptor.variants[static_cast<std::size_t>(variant)].fieldCount;
    ikiobject* object = nullptr;

    if (count == 0) {
        // Made once: a value without data is always the same.
        auto& unit = m_unitVariants[{tag, variant}];

        if (!unit) {
            unit = m_heap.allocate<TupleObject>(std::vector<Constant>{}, tag, static_cast<std::uint32_t>(variant));
        }

        object = unit;
    }
    else {
        // The verifier checked the stack height.
        const auto first = m_stack.end() - static_cast<std::ptrdiff_t>(count);
        object = m_heap.allocate<TupleObject>(
            std::vector<Constant>(first, m_stack.end()), tag, static_cast<std::uint32_t>(variant));
        m_stack.erase(first, m_stack.end());
    }

    Constant c = createConstant();
    c.p.data.type = ConstantType::IkiObject;
    c.p.data.as.ikiObject = object;
    m_stack.push_back(c);
}

void VirtualMachine::typeTest(TypeTestOperation operation, const Constant& typeConstant)
{
    // T32: the types are parsed once (they were checked by the verifier).
    const auto* object = typeConstant.p.data.as.ikiObject;
    auto it = m_testedTypes.find(object);

    if (it == m_testedTypes.end()) {
        auto type = Type::parse(*object->toRawStringPtr());

        if (!type) {
            throw corruptedBinary("invalid type in a type test");
        }

        it = m_testedTypes.emplace(object, std::move(*type)).first;
    }

    auto& value = m_stack.back();

    if (operation == TypeTestOperation::Is) {
        value = createConstant(static_cast<ikibool_t>(hasType(value, it->second, true)), m_heap.objects());
        return;
    }

    if (operation == TypeTestOperation::Tag) {
        tagValue(value, it->second);
        return;
    }

    for (const auto& member : it->second.members()) {
        if (hasType(value, member, true)) {
            value = createConstant(member.structuralString(), m_heap.objects(), IkiObjectType::RawString);
            return;
        }
    }

    value = createConstant(RawString("?"), m_heap.objects(), IkiObjectType::RawString);
}

void VirtualMachine::enumOperation(EnumOperation operation, const Constant& descriptorConstant)
{
    // T31: the descriptors are parsed once (they were checked by the verifier).
    const auto* object = descriptorConstant.p.data.as.ikiObject;
    auto it = m_enumDescriptors.find(object);

    if (it == m_enumDescriptors.end()) {
        auto descriptor = EnumDescriptor::parse(*object->toRawStringPtr());

        if (!descriptor) {
            throw corruptedBinary("invalid enum descriptor");
        }

        it = m_enumDescriptors.emplace(object, std::move(*descriptor)).first;
    }

    const auto& descriptor = it->second;
    auto& value = m_stack.back();
    const auto number = value.p.data.as.ikiInt64;

    switch (operation) {
        case EnumOperation::QualifiedName:
            value = createConstant(descriptor.qualifiedName(number), m_heap.objects(), IkiObjectType::RawString);
            break;
        case EnumOperation::Name:
            value = createConstant(descriptor.memberName(number), m_heap.objects(), IkiObjectType::RawString);
            break;
        case EnumOperation::FromInt:
            if (!descriptor.memberOf(number)) {
                throw error("E0505",
                            UnicodeString::fromUTF8(descriptor.name + "::fromInt: " + std::to_string(number) +
                                                    " is not a value of `" + descriptor.name + "`"));
            }

            value.p.data.tag = enumTag(descriptor);
            break;
        case EnumOperation::Tag:
            value.p.data.tag = enumTag(descriptor);
            break;
        case EnumOperation::ToInt:
            value.p.data.tag = 0;
            break;
    }
}
