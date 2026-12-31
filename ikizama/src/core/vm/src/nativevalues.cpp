// VirtualMachine: what the native functions ask (NativeContext): the values that they make, the calls of the methods.
#include <ikizama/core/vm/virtualmachine.h>

#include "vmsupport.h"

#include <ikizama/core/common/bytes.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <functional>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

Constant VirtualMachine::makeString(RawString value)
{
    checkNotCollecting(m_heap, "NativeContext::makeString()");
    return createConstant(std::move(value), m_heap.objects(), IkiObjectType::RawString);
}

Constant VirtualMachine::makeBytes(RawString value)
{
    checkNotCollecting(m_heap, "NativeContext::makeBytes()");
    return createConstant(std::move(value), m_heap.objects(), IkiObjectType::Bytes);
}

Constant VirtualMachine::makeError(const RawString& code, const RawString& message)
{
    checkNotCollecting(m_heap, "NativeContext::makeError()");
    // The stack trace of the call of the native function.
    return makeError(error(code.c_str(), UnicodeString::fromUTF8(message)));
}

Constant VirtualMachine::makeList(std::vector<Constant> items)
{
    checkNotCollecting(m_heap, "NativeContext::makeList()");
    Constant c = createConstant();
    c.p.data.type = ConstantType::IkiObject;
    c.p.data.as.ikiObject = m_heap.allocate<ListObject>(std::move(items));
    return c;
}

Constant VirtualMachine::makeGenerator(std::function<std::optional<Constant>(NativeContext&)> next)
{
    checkNotCollecting(m_heap, "NativeContext::makeGenerator()");
    auto* generator = m_heap.allocate<GeneratorObject>(GeneratorObject::Kind::Native);
    generator->next = std::move(next);
    return objectConstant(generator);
}

Constant VirtualMachine::makeMap(std::vector<std::pair<Constant, Constant>> entries)
{
    checkNotCollecting(m_heap, "NativeContext::makeMap()");
    auto* map = m_heap.allocate<MapObject>();
    const Held held(*this, objectConstant(map));

    for (const auto& [key, value] : entries) {
        checkKey(key);
        mapSet(*map, key, value);
    }

    m_heap.grew(map->memorySize() - sizeof(MapObject), map);
    return objectConstant(map);
}

Constant VirtualMachine::makeEnumValue(const EnumDescriptor& descriptor, ikiint64_t value)
{
    GarbageObjectsListType unused;
    Constant c = createConstant(value, unused);
    c.p.data.tag = enumTag(descriptor);
    return c;
}

Constant VirtualMachine::makeObject(const Constant& classObject, std::vector<Constant> fields)
{
    checkNotCollecting(m_heap, "NativeContext::makeObject()");
    const auto* object = classObject.p.data.type == ConstantType::IkiObject ? classObject.p.data.as.ikiObject : nullptr;

    if (!object || object->type() != IkiObjectType::ClassObject) {
        throw NativeError("E0508", "NativeContext::makeObject() of a value that is not a class");
    }

    const auto* klass = static_cast<const ClassObject*>(object);

    if (klass->descriptor()->fields().size() != fields.size() || klass->descriptor()->hostClass()) {
        throw NativeError(
            "E0508", "NativeContext::makeObject(): `" + klass->descriptor()->name() + "` does not have these fields");
    }

    auto* instance = Instance::create(klass);
    std::copy(fields.begin(), fields.end(), instance->fields().begin());
    return objectConstant(m_heap.adopt(instance));
}

Constant VirtualMachine::makeEnum(const NativeEnum& enumeration, ikiint64_t value)
{
    GarbageObjectsListType unused;
    Constant c = createConstant(value, unused);
    c.p.data.tag =
        enumTag(EnumDescriptor{enumeration.qualifiedName(), enumeration.members, enumeration.qualifiedName(), {}});
    return c;
}

Constant VirtualMachine::makeInstance(const NativeClass& klass, std::shared_ptr<void> data)
{
    checkNotCollecting(m_heap, "NativeContext::makeInstance()");
    Constant c = createConstant();
    c.p.data.type = ConstantType::IkiObject;
    c.p.data.as.ikiObject = m_heap.allocate<HostInstance>(&klass, std::move(data));

    // T78c: the constructor of the host runs for an instance of a class of the program (its `super.init(...)`): the
    // first instance of the class it makes is the part of the host of that instance, which it gets instead.
    if (auto* construction = m_baseConstruction; construction && !construction->made && &klass == construction->klass) {
        auto* instance = static_cast<Instance*>(construction->instance.p.data.as.ikiObject);
        instance->fields()[0] = c;
        m_heap.barrier(instance);
        construction->made = true;
        return construction->instance;
    }

    return c;
}

Constant VirtualMachine::constructBase(const NativeFunction& constructor,
                                       const Constant& instance,
                                       std::span<const Constant> arguments)
{
    // The verifier does not check the types: the instance of a class that extends the class of the constructor, made by
    // NewInstance and not constructed yet.
    auto* object = instance.p.data.type == ConstantType::IkiObject ? instance.p.data.as.ikiObject : nullptr;
    const auto* klass = object && object->type() == IkiObjectType::Instance
                            ? static_cast<const Instance*>(object)->klass()->hostClass()
                            : nullptr;
    if (!klass || klass->constructorFunction() != &constructor || static_cast<Instance*>(object)->fields().empty()) {
        throw corruptedBinary(UnicodeString::fromUTF8("`super.init` of `" + constructor.qualifiedName() +
                                                      "` on a value that is not an instance of a subclass"));
    }

    if (hostInstanceOf(instance)) {
        throw corruptedBinary(UnicodeString::fromUTF8("`super.init` of `" + constructor.qualifiedName() + "` twice"));
    }

    BaseConstruction construction{instance, klass, false};
    auto* const saved = std::exchange(m_baseConstruction, &construction);
    struct Restore
    {
        BaseConstruction*& current;
        BaseConstruction* saved;
        ~Restore()
        {
            current = saved;
        }
    } restore{m_baseConstruction, saved};
    std::ignore = constructor.implementation(*this, arguments);

    if (!construction.made) {
        throw NativeError("E0508",
                          "the constructor of `" + klass->qualifiedName() +
                              "` did not make an instance of its class (NativeContext::makeInstance())");
    }

    return createConstant();
}

const Constant* VirtualMachine::overrideOf(const Instance& instance, const RawString& name)
{
    const auto& names = instance.klass()->methods();
    const auto& methods = instance.classObject()->methods();

    for (std::size_t i = 0; i < names.size() && i < methods.size(); ++i) {
        if (names[i] == name) {
            return &methods[i];
        }
    }

    return nullptr;
}

void VirtualMachine::redirectToOverride(ikisize_t newBase, ikisize_t argCount)
{
    const auto* native = nativeFunctionOf(m_stack[newBase - 1]);

    if (!native || !native->overridable || argCount == 0) [[likely]] {
        return;
    }

    const auto& receiver = m_stack[newBase].p.data;

    if (receiver.type != ConstantType::IkiObject || !receiver.as.ikiObject ||
        receiver.as.ikiObject->type() != IkiObjectType::Instance) {
        return;
    }

    if (const auto* method = overrideOf(*static_cast<const Instance*>(receiver.as.ikiObject), native->member)) {
        m_stack[newBase - 1] = *method;
    }
}

Constant VirtualMachine::callMethod(const Constant& instance,
                                    const RawString& name,
                                    std::span<const Constant> arguments)
{
    // The method of the table of a class of the program (an override of a method of the host, or its own), else the
    // method of the class of the host (callNative() takes the redefinition of the class of the instance).
    const auto* object = instance.p.data.type == ConstantType::IkiObject ? instance.p.data.as.ikiObject : nullptr;
    Constant callee = createConstant();
    RawString className;

    if (object && object->type() == IkiObjectType::Instance) {
        const auto* script = static_cast<const Instance*>(object);
        className = script->klass()->name();

        if (const auto* method = overrideOf(*script, name)) {
            callee = *method;
        }
    }

    if (callee.p.data.type == ConstantType::IkiNone) {
        const auto* part = hostInstanceOf(instance);
        const auto* klass = part ? part->klass()
                            : object && object->type() == IkiObjectType::Instance
                                ? static_cast<const Instance*>(object)->klass()->hostClass()
                                : nullptr;
        const auto* native = klass ? klass->findMethod(name) : nullptr;

        if (!native) {
            throw NativeError(
                "E0508",
                (object && (object->type() == IkiObjectType::Instance || object->type() == IkiObjectType::HostInstance)
                     ? "the class `" + (className.empty() && klass ? klass->qualifiedName() : className) +
                           "` has no method `" + name + "`"
                     : "`" + name + "` called on a value that is not an instance"));
        }

        callee = objectConstant(m_heap.allocate<NativeFunctionObject>(native));
    }

    std::vector<Constant> all{instance};
    all.insert(all.end(), arguments.begin(), arguments.end());
    return call(callee, all);
}

Constant VirtualMachine::callFunction(const Constant& function, std::span<const Constant> arguments, const Type& result)
{
    const auto value = call(function, arguments);

    // The verifier does not check the types, as for the arguments of a native function (callNative).
    if (!isArgumentOfType(value, result)) [[unlikely]] {
        throw corruptedBinary(
            UnicodeString::fromUTF8("a function called by a native function returned a value that is "
                                    "not a `" +
                                    result.toString() + "`"));
    }

    return value;
}

Variant VirtualMachine::printableValue(const Constant& value)
{
    return printable(value);
}
