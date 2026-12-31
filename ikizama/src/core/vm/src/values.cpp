// VirtualMachine: the values compared, ordered and hashed, the entries of the maps, the methods of the classes that do so (T34c, T34d).
#include <ikizama/core/vm/virtualmachine.h>

#include "vmsupport.h"

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/constantoperation.h>
#include <ikizama/core/common/platform.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <span>
#include <cmath>
#include <functional>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

namespace {

// T44e: the positions of the elements in their sorted order: a stable merge sort that reads only inside its ranges,
// whatever the comparison answers (a function of the program may not be a consistent order: std::stable_sort would
// then be undefined). less(a, b): whether the element at the position a goes before the one at b; it may throw.
template <typename Less>
std::vector<std::size_t> sortedPositions(std::size_t size, const Less& less)
{
    std::vector<std::size_t> order(size);

    for (std::size_t i = 0; i < size; ++i) {
        order[i] = i;
    }

    std::vector<std::size_t> merged(size);

    for (std::size_t width = 1; width < size; width *= 2) {
        for (std::size_t low = 0; low < size; low += 2 * width) {
            const auto middle = std::min(low + width, size);
            const auto high = std::min(low + 2 * width, size);
            auto i = low;
            auto j = middle;
            auto k = low;

            // From the right half only when strictly before: equal elements keep their order.
            while (i < middle && j < high) {
                merged[k++] = less(order[j], order[i]) ? order[j++] : order[i++];
            }

            while (i < middle) {
                merged[k++] = order[i++];
            }

            while (j < high) {
                merged[k++] = order[j++];
            }
        }

        order.swap(merged);
    }

    return order;
}

} // namespace

void VirtualMachine::checkKey(const Constant& key) const
{
    // The compiler allows only int, bool and string keys (T62: and tuples of them); a corrupted file may use others.
    const auto type = key.p.data.type;

    if (type == ConstantType::IkiObject && key.p.data.as.ikiObject &&
        key.p.data.as.ikiObject->type() == IkiObjectType::Tuple) {
        checkNativeStack();

        for (const auto& element : static_cast<const TupleObject*>(key.p.data.as.ikiObject)->items()) {
            checkKey(element);
        }

        return;
    }

    // T34c: also the instances of the classes declared `key`.
    const auto objectType = type == ConstantType::IkiObject && key.p.data.as.ikiObject ? key.p.data.as.ikiObject->type()
                                                                                       : IkiObjectType::None;
    const bool valid = type == ConstantType::IkiInt64 || type == ConstantType::IkiBool ||
                       objectType == IkiObjectType::RawString || objectType == IkiObjectType::Bytes ||
                       objectType == IkiObjectType::Instance || objectType == IkiObjectType::HostInstance;
    if (!valid) {
        throw corruptedBinary("a key of a map that is not an int, a bool or a string");
    }
}

void VirtualMachine::sortList(ListObject& list, ContainerOperation operation, const Constant& argument)
{
    // T44e: `sort()`, `sort(compare)` and `sortBy(key)` (the keys computed by the program, in a list as long).
    using Op = ContainerOperation;
    const auto size = list.items().size();
    const ListObject* keys = nullptr;

    if (operation == Op::SortByKeys) {
        auto* object = containerOf(argument);

        if (object->type() != IkiObjectType::List) {
            throw corruptedBinary("the keys of `sortBy` are not a list");
        }

        keys = static_cast<const ListObject*>(object);

        if (keys->items().size() != size) {
            throw error("E0511", "the list changed while the keys of its elements were computed");
        }
    }

    if (size < 2) {
        return;
    }

    const auto& values = keys ? keys->items() : list.items();
    const auto all = [&](ConstantType type) {
        return std::all_of(values.begin(), values.end(), [type](const Constant& c) { return c.p.data.type == type; });
    };
    // The order of positions by their values, without code of the program: the elements are not copied.
    const auto permute = [&](const std::vector<std::size_t>& order, const std::vector<Constant>& from) {
        std::vector<Constant> sorted;
        sorted.reserve(order.size());

        for (const auto position : order) {
            sorted.push_back(from[position]);
        }

        list.items() = std::move(sorted);
    };

    if (operation != Op::SortWith) {
        // Fast paths: ints, reals (NaN after the numbers: a total order), and values compared without methods.
        std::vector<std::size_t> order(size);

        for (std::size_t i = 0; i < size; ++i) {
            order[i] = i;
        }

        bool sorted = true;

        if (all(ConstantType::IkiInt64)) {
            std::stable_sort(order.begin(), order.end(), [&values](std::size_t a, std::size_t b) {
                return values[a].p.data.as.ikiInt64 < values[b].p.data.as.ikiInt64;
            });
        }
        else if (all(ConstantType::IkiReal64)) {
            std::stable_sort(order.begin(), order.end(), [&values](std::size_t a, std::size_t b) {
                const auto x = values[a].p.data.as.ikiReal64;
                const auto y = values[b].p.data.as.ikiReal64;
                return !std::isnan(x) && (std::isnan(y) || x < y);
            });
        }
        else if (std::none_of(values.begin(), values.end(), [](const Constant& c) { return hasContracts(c); })) {
            std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                return orderedValues(values[a], values[b], OpBinaryOperatorType::Less);
            });
        }
        else {
            sorted = false;
        }

        if (sorted) {
            permute(order, list.items());
            return;
        }
    }

    // The methods of the program run (`compare` of a class, the function of `sort(compare)`): they may change the list
    // and collect. The elements are compared in a copy on the stack (a root), the list is changed at the end.
    const auto version = list.version();
    auto* snapshot = m_heap.allocate<ListObject>(list.items());
    m_stack.push_back(objectConstant(snapshot));
    const auto order = sortedPositions(size, [&](std::size_t a, std::size_t b) {
        const auto x = keys ? keys->items()[a] : snapshot->items()[a];
        const auto y = keys ? keys->items()[b] : snapshot->items()[b];

        if (operation != Op::SortWith) {
            return orderedValues(x, y, OpBinaryOperatorType::Less);
        }

        const std::array<Constant, 2> arguments{x, y};
        m_instructionCall = !m_inNative;
        const auto answer = call(argument, arguments);

        if (answer.p.data.type != ConstantType::IkiInt64) {
            throw corruptedBinary("the function of `sort` did not return an int");
        }

        return answer.p.data.as.ikiInt64 < 0;
    });

    if (list.version() != version || list.items().size() != size) {
        throw error("E0511", "the list changed while it was sorted");
    }

    // T47: no write barrier: the list gets its own items again, in another order.
    permute(order, snapshot->items());
    m_stack.pop_back();
}

namespace {

// The constraint of the method of a contract of a class of the host.
bool hostDeclares(const NativeClass& klass, const char* method)
{
    const auto& constraints = klass.constraints();
    const std::string name(method);
    return (name == "equals" && constraints.equatable) || (name == "compare" && constraints.ordered) ||
           (name == "hash" && constraints.key) || (name == "toString" && constraints.printable) ||
           // T34d.
           (name == "add" && constraints.add) || (name == "subtract" && constraints.subtract) ||
           (name == "multiply" && constraints.multiply) || (name == "divide" && constraints.divide) ||
           (name == "remainder" && constraints.remainder) || (name == "negate" && constraints.negate);
}

std::uint64_t combine(std::uint64_t seed, std::uint64_t value)
{
    return seed ^ (value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2));
}

} // namespace

std::optional<std::size_t> VirtualMachine::arithmeticOperatorIndex(OpBinaryOperatorType op)
{
    switch (op) {
        case OpBinaryOperatorType::Plus:
            return 0;
        case OpBinaryOperatorType::Minus:
            return 1;
        case OpBinaryOperatorType::Star:
            return 2;
        case OpBinaryOperatorType::Slash:
            return 3;
        case OpBinaryOperatorType::Percent:
            return 4;
        default:
            return std::nullopt;
    }
}

bool VirtualMachine::isClassInstance(const Constant& value)
{
    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject) {
        return false;
    }

    const auto type = value.p.data.as.ikiObject->type();
    return type == IkiObjectType::Instance || type == IkiObjectType::HostInstance;
}

Constant VirtualMachine::callOperator(const Constant& instance, const Constant* operand, std::size_t index)
{
    static constexpr const char* NAMES[] = {"add", "subtract", "multiply", "divide", "remainder", "negate"};
    const auto* object = instance.p.data.as.ikiObject;
    std::optional<Constant> result;

    if (object->type() == IkiObjectType::Instance) {
        const auto& contracts = static_cast<const Instance*>(object)->klass()->contracts();
        const auto method = contracts.operators[index];

        if (method < 0) {
            throw corruptedBinary(UnicodeString::fromUTF8(std::string("`") + NAMES[index] +
                                                          "` of an instance of a class without its method"));
        }

        // The method takes only the instances of the class of its operand.
        const auto& other = contracts.operatorOther[index];

        if (operand && !other.empty() &&
            (!isClassInstance(*operand) || operand->p.data.as.ikiObject->type() != IkiObjectType::Instance ||
             !static_cast<const Instance*>(operand->p.data.as.ikiObject)->klass()->isOrDerivesFrom(other))) {
            throw corruptedBinary(
                UnicodeString::fromUTF8(std::string("`") + NAMES[index] + "` with an operand of another class"));
        }

        result = callContract(instance, method, nullptr, operand ? std::span(operand, 1) : std::span<const Constant>());
    }
    else {
        const auto* klass = static_cast<const HostInstance*>(object)->klass();

        if (!hasOperator(klass->constraints(),
                         static_cast<TypeConstraint>(static_cast<std::size_t>(TypeConstraint::Add) + index))) {
            throw corruptedBinary(UnicodeString::fromUTF8(std::string("`") + NAMES[index] +
                                                          "` of an instance of a class without its method"));
        }

        result =
            callContract(instance, -1, NAMES[index], operand ? std::span(operand, 1) : std::span<const Constant>());
    }

    if (!result) {
        throw corruptedBinary(UnicodeString::fromUTF8(std::string("`") + NAMES[index] + "` did not return a value"));
    }

    return *result;
}

bool VirtualMachine::hasContracts(const Constant& value)
{
    if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject) {
        return false;
    }

    const auto type = value.p.data.as.ikiObject->type();
    // T35: the containers are compared by content (their elements may be instances).
    return type == IkiObjectType::Instance || type == IkiObjectType::HostInstance || type == IkiObjectType::Tuple ||
           type == IkiObjectType::List || type == IkiObjectType::Map || type == IkiObjectType::Set ||
           type == IkiObjectType::Deque;
}

std::optional<Constant> VirtualMachine::callContract(const Constant& instance,
                                                     std::int32_t index,
                                                     const char* hostMethod,
                                                     std::span<const Constant> arguments)
{
    const auto* object = instance.p.data.as.ikiObject;
    std::vector<Constant> all{instance};
    all.insert(all.end(), arguments.begin(), arguments.end());

    if (object->type() == IkiObjectType::Instance && index < 0) {
        // T78c: the method of the class of the host that a class of the program extends (its contracts are inherited).
        const auto* part = hostMethod ? hostInstanceOf(instance) : nullptr;
        const auto* native =
            part && hostDeclares(*part->klass(), hostMethod) ? part->klass()->findMethod(hostMethod) : nullptr;
        if (!native) {
            return std::nullopt;
        }

        return call(objectConstant(m_heap.allocate<NativeFunctionObject>(native)), all);
    }

    if (object->type() == IkiObjectType::Instance) {
        const auto& methods = static_cast<const Instance*>(object)->classObject()->methods();

        if (static_cast<std::size_t>(index) >= methods.size()) {
            throw corruptedBinary("the method of a contract is not in the table of the class");
        }

        const auto callee = methods[static_cast<std::size_t>(index)];
        m_instructionCall = !m_inNative;
        return call(callee, all);
    }

    if (object->type() == IkiObjectType::HostInstance && hostMethod) {
        const auto* klass = static_cast<const HostInstance*>(object)->klass();
        const auto* native = hostDeclares(*klass, hostMethod) ? klass->findMethod(hostMethod) : nullptr;

        if (!native) {
            return std::nullopt;
        }

        Constant callee = createConstant();
        callee.p.data.type = ConstantType::IkiObject;
        callee.p.data.as.ikiObject = m_heap.allocate<NativeFunctionObject>(native);
        return call(callee, all);
    }

    return std::nullopt;
}

void VirtualMachine::keepFailure()
{
    m_failure = std::current_exception();
}

void VirtualMachine::throwFailure()
{
    std::rethrow_exception(std::exchange(m_failure, nullptr));
}

void VirtualMachine::checkNativeStack() const
{
    if (platform::stackNearlyExhausted()) [[unlikely]] {
        throw error(
            "E0502",
            u"stack overflow: values too deep, or that hold themselves, or too many nested calls through native "
            u"functions");
    }
}

bool VirtualMachine::equalValues(const Constant& a, const Constant& b)
{
    const auto* x = a.p.data.type == ConstantType::IkiObject ? a.p.data.as.ikiObject : nullptr;
    const auto* y = b.p.data.type == ConstantType::IkiObject ? b.p.data.as.ikiObject : nullptr;

    // Not the strings: they hold nothing, and are compared all the time.
    if (x && y && x->type() != IkiObjectType::RawString) {
        checkNativeStack();
        const auto isTrue = [](const std::optional<Constant>& result) {
            return result && result->p.data.type == ConstantType::IkiBool && result->p.data.as.ikiBool;
        };

        if (x->type() == IkiObjectType::Instance && y->type() == IkiObjectType::Instance) {
            const auto& contracts = static_cast<const Instance*>(x)->klass()->contracts();

            if (contracts.equals >= 0) {
                // `equals` takes only the instances of its class.
                if (!static_cast<const Instance*>(y)->klass()->isOrDerivesFrom(contracts.equalsOther)) {
                    return false;
                }

                return isTrue(callContract(a, contracts.equals, nullptr, std::span(&b, 1)));
            }

            // T78c: the `equals` of the class of the host that both extend.
            if (!static_cast<const Instance*>(x)->klass()->hostClass()) {
                return x == y;
            }
        }

        // T78c: also the instances of the classes of the program that extend a class of the host, by its `equals`.
        if (const auto *hx = hostInstanceOf(a), *hy = hostInstanceOf(b); hx && hy) {
            const auto* klass = hx->klass();

            if (!klass->constraints().equatable) {
                return x == y;
            }

            return klass == hy->klass() && isTrue(callContract(a, -1, "equals", std::span(&b, 1)));
        }

        // T35: the containers by content: the lists and the deques element by element, the maps and the sets by their
        // keys (and values), whatever their order. The elements may be compared by `equals`, which may change the
        // containers: their sizes are read again.
        if (x == y) {
            return true;
        }

        const Held held(*this, a, b);

        if ((x->type() == IkiObjectType::List && y->type() == IkiObjectType::List) ||
            (x->type() == IkiObjectType::Deque && y->type() == IkiObjectType::Deque)) {
            const auto size = [](const ikiobject* o) {
                return o->type() == IkiObjectType::List ? static_cast<const ListObject*>(o)->items().size()
                                                        : static_cast<const DequeObject*>(o)->items().size();
            };
            const auto at = [](const ikiobject* o, std::size_t i) {
                return o->type() == IkiObjectType::List ? static_cast<const ListObject*>(o)->items()[i]
                                                        : static_cast<const DequeObject*>(o)->items()[i];
            };

            if (size(x) != size(y)) {
                return false;
            }

            for (std::size_t i = 0; i < size(x) && i < size(y); ++i) {
                const auto left = at(x, i);
                const auto right = at(y, i);

                if (!equalValues(left, right)) {
                    return false;
                }
            }

            return size(x) == size(y);
        }

        if ((x->type() == IkiObjectType::Map && y->type() == IkiObjectType::Map) ||
            (x->type() == IkiObjectType::Set && y->type() == IkiObjectType::Set)) {
            const auto* s = static_cast<const MapObject*>(x);
            const auto* t = static_cast<const MapObject*>(y);

            if (s->size() != t->size()) {
                return false;
            }

            for (std::size_t i = 0; i < s->size(); ++i) {
                const auto [key, value] = s->entries()[i];
                const Held entry(*this, value);
                const auto position = mapFind(*t, key);

                if (position < 0) {
                    return false;
                }

                const auto other = t->found(static_cast<std::size_t>(position)).second;

                if (x->type() == IkiObjectType::Map && !equalValues(value, other)) {
                    return false;
                }
            }

            return s->size() == t->size();
        }

        if (x->type() == IkiObjectType::Tuple && y->type() == IkiObjectType::Tuple) {
            const auto* s = static_cast<const TupleObject*>(x);
            const auto* t = static_cast<const TupleObject*>(y);

            if (s->enumTag() != t->enumTag() || s->variant() != t->variant() ||
                s->items().size() != t->items().size()) {
                return false;
            }

            for (std::size_t i = 0; i < s->items().size(); ++i) {
                const auto left = s->items()[i];
                const auto right = t->items()[i];

                if (!equalValues(left, right)) {
                    return false;
                }
            }

            return true;
        }
    }

    Constant result = createConstant();
    RawString failure;
    constantoperation::binaryOperator(result, a, b, OpBinaryOperatorType::EqualEqual, m_heap.objects(), failure);
    return result.p.data.type == ConstantType::IkiBool && result.p.data.as.ikiBool;
}

bool VirtualMachine::orderedValues(const Constant& a, const Constant& b, OpBinaryOperatorType op)
{
    const auto* x = a.p.data.type == ConstantType::IkiObject ? a.p.data.as.ikiObject : nullptr;
    const auto* y = b.p.data.type == ConstantType::IkiObject ? b.p.data.as.ikiObject : nullptr;
    const auto fromCompare = [&](const std::optional<Constant>& result) {
        if (!result || result->p.data.type != ConstantType::IkiInt64) {
            throw corruptedBinary("`compare` did not return an int");
        }

        const auto c = result->p.data.as.ikiInt64;

        switch (op) {
            case OpBinaryOperatorType::Less:
                return c < 0;
            case OpBinaryOperatorType::LessEqual:
                return c <= 0;
            case OpBinaryOperatorType::Greater:
                return c > 0;
            default:
                return c >= 0;
        }
    };

    if (x && y && x->type() != IkiObjectType::RawString) {
        checkNativeStack();

        if (x->type() == IkiObjectType::Instance && y->type() == IkiObjectType::Instance &&
            static_cast<const Instance*>(x)->klass()->contracts().compare >= 0) {
            const auto& contracts = static_cast<const Instance*>(x)->klass()->contracts();

            if (!static_cast<const Instance*>(y)->klass()->isOrDerivesFrom(contracts.compareOther)) {
                throw corruptedBinary("the order of instances of a class without `compare`");
            }

            return fromCompare(callContract(a, contracts.compare, nullptr, std::span(&b, 1)));
        }

        // T78c: also the instances of the classes of the program that extend a class of the host, by its `compare`.
        const auto* hx = hostInstanceOf(a);
        const auto* hy = hostInstanceOf(b);

        if (hx && hy) {
            if (hx->klass() != hy->klass()) {
                throw corruptedBinary("the order of instances of different classes of the host");
            }

            return fromCompare(callContract(a, -1, "compare", std::span(&b, 1)));
        }

        if (x->type() == IkiObjectType::Instance && y->type() == IkiObjectType::Instance) {
            throw corruptedBinary("the order of instances of a class without `compare`");
        }

        if (x->type() == IkiObjectType::Tuple && y->type() == IkiObjectType::Tuple) {
            // The first different element decides.
            const Held held(*this, a, b);
            const auto* s = static_cast<const TupleObject*>(x);
            const auto* t = static_cast<const TupleObject*>(y);
            const auto size = std::min(s->items().size(), t->items().size());

            for (std::size_t i = 0; i < size; ++i) {
                const auto left = s->items()[i];
                const auto right = t->items()[i];

                if (!equalValues(left, right)) {
                    return orderedValues(left, right, op);
                }
            }

            return op == OpBinaryOperatorType::LessEqual || op == OpBinaryOperatorType::GreaterEqual;
        }
    }

    Constant result = createConstant();
    RawString failure;
    constantoperation::binaryOperator(result, a, b, op, m_heap.objects(), failure);
    return result.p.data.type == ConstantType::IkiBool && result.p.data.as.ikiBool;
}

bool VirtualMachine::lessThan(const Constant& a, const Constant& b)
{
    return orderedValues(a, b, OpBinaryOperatorType::Less);
}

std::uint64_t VirtualMachine::keyHash(const Constant& key)
{
    const auto& data = key.p.data;

    switch (data.type) {
        case ConstantType::IkiNone:
            return 0;
        case ConstantType::IkiBool:
            return data.as.ikiBool ? 1 : 2;
        case ConstantType::IkiInt64:
            // The tag of an enum is not part of a key (the keys of a map have one type).
            return std::hash<ikiint64_t>{}(data.as.ikiInt64);
        case ConstantType::IkiReal64:
            return std::hash<double>{}(data.as.ikiReal64);
        case ConstantType::IkiObject:
            break;
    }

    const auto* object = data.as.ikiObject;

    switch (object->type()) {
        case IkiObjectType::RawString:
            return std::hash<RawString>{}(*object->toRawStringPtr());
        case IkiObjectType::Bytes:
            // T65: not the hash of the same text (a key `b"a"` and a key `"a"` of a union are different).
            return combine(0x62797465, std::hash<RawString>{}(*object->toRawStringPtr()));
        case IkiObjectType::Tuple: {
            checkNativeStack();
            const Held held(*this, key);
            const auto* tuple = static_cast<const TupleObject*>(object);
            auto hash =
                combine((static_cast<std::uint64_t>(tuple->enumTag()) << 32) | tuple->variant(), tuple->items().size());
            for (std::size_t i = 0; i < tuple->items().size(); ++i) {
                const auto item = tuple->items()[i];
                hash = combine(hash, keyHash(item));
            }

            return hash;
        }
        case IkiObjectType::Instance:
        case IkiObjectType::HostInstance: {
            const auto index = object->type() == IkiObjectType::Instance
                                   ? static_cast<const Instance*>(object)->klass()->contracts().hash
                                   : -1;
            if (const auto result = callContract(key, index, "hash", {})) {
                if (result->p.data.type != ConstantType::IkiInt64) {
                    throw corruptedBinary("`hash` did not return an int");
                }

                return static_cast<std::uint64_t>(result->p.data.as.ikiInt64);
            }

            return std::hash<const void*>{}(object);
        }
        default:
            return std::hash<const void*>{}(object);
    }
}

bool VirtualMachine::equalKeys(const Constant& a, const Constant& b)
{
    const auto& x = a.p.data;
    const auto& y = b.p.data;

    if (x.type != y.type) {
        return false;
    }

    switch (x.type) {
        case ConstantType::IkiNone:
            return true;
        case ConstantType::IkiBool:
            return x.as.ikiBool == y.as.ikiBool;
        case ConstantType::IkiInt64:
            return x.as.ikiInt64 == y.as.ikiInt64;
        case ConstantType::IkiReal64:
            return x.as.ikiReal64 == y.as.ikiReal64;
        case ConstantType::IkiObject:
            break;
    }

    if ((x.as.ikiObject->type() == IkiObjectType::RawString || x.as.ikiObject->type() == IkiObjectType::Bytes) &&
        y.as.ikiObject->type() == x.as.ikiObject->type()) {
        return *x.as.ikiObject->toRawStringPtr() == *y.as.ikiObject->toRawStringPtr();
    }

    if (x.as.ikiObject->type() == IkiObjectType::Tuple && y.as.ikiObject->type() == IkiObjectType::Tuple) {
        const Held held(*this, a, b);
        const auto* s = static_cast<const TupleObject*>(x.as.ikiObject);
        const auto* t = static_cast<const TupleObject*>(y.as.ikiObject);

        if (s->enumTag() != t->enumTag() || s->variant() != t->variant() || s->items().size() != t->items().size()) {
            return false;
        }

        for (std::size_t i = 0; i < s->items().size(); ++i) {
            const auto left = s->items()[i];
            const auto right = t->items()[i];

            if (!equalKeys(left, right)) {
                return false;
            }
        }

        return true;
    }

    return equalValues(a, b);
}

std::ptrdiff_t VirtualMachine::mapFind(const MapObject& map, const Constant& key)
{
    std::optional<Held> held;

    if (hasContracts(key)) {
        held.emplace(*this, key);
    }

    const auto hash = keyHash(key);
    const auto version = map.version();
    auto layout = map.layout();
    auto search = map.search(hash);

    for (auto position = map.next(search); position != MapObject::NOT_FOUND; position = map.next(search)) {
        const auto candidate = map.found(position).first;
        const bool equal = equalKeys(candidate, key);

        if (map.version() != version) {
            throw error("E0511", "the map changed while its keys were compared (by `equals` or `hash`)");
        }

        // T88: an `equals` that goes over the map may have moved the entries: they are searched again.
        if (map.layout() != layout) {
            layout = map.layout();
            search = map.search(hash);
            continue;
        }

        if (equal) {
            return static_cast<std::ptrdiff_t>(position);
        }
    }

    return -1;
}

void VirtualMachine::mapSet(MapObject& map, const Constant& key, const Constant& value)
{
    std::optional<Held> held;

    if (hasContracts(key)) {
        held.emplace(*this, key, value);
    }

    const auto position = mapFind(map, key);

    if (position >= 0) {
        map.setValue(static_cast<std::size_t>(position), value);
    }
    else {
        const auto version = map.version();
        const auto hash = keyHash(key);

        if (map.version() != version) {
            throw error("E0511", "the map changed while its keys were compared (by `equals` or `hash`)");
        }

        map.add(key, value, hash);
    }

    m_heap.barrier(&map);
}

bool VirtualMachine::mapRemove(MapObject& map, const Constant& key)
{
    const auto position = mapFind(map, key);

    if (position < 0) {
        return false;
    }

    map.removeAt(static_cast<std::size_t>(position));
    return true;
}

void VirtualMachine::deriveOperation(DeriveOperation operation, ikisize_t fields)
{
    const bool binary = operation == DeriveOperation::Equals || operation == DeriveOperation::Compare;
    // Copies: the methods of the fields may grow the stack (the operands stay on it until the end).
    const auto self = binary ? *(m_stack.end() - 2) : m_stack.back();
    const auto other = m_stack.back();
    const auto count = static_cast<std::size_t>(fields);
    const auto instanceOf = [count](const Constant& value) -> const Instance* {
        if (value.p.data.type != ConstantType::IkiObject || !value.p.data.as.ikiObject ||
            value.p.data.as.ikiObject->type() != IkiObjectType::Instance) {
            return nullptr;
        }

        const auto* instance = static_cast<const Instance*>(value.p.data.as.ikiObject);
        return instance->fields().size() >= count ? instance : nullptr;
    };
    const auto* instance = instanceOf(self);

    if (!instance) {
        throw corruptedBinary("Derive on a value that is not an instance with the fields");
    }

    Constant result = createConstant();

    switch (operation) {
        case DeriveOperation::Equals: {
            // The same class at run time, then the fields.
            const auto* that = instanceOf(other);
            bool equal = that && that->klass() == instance->klass();

            for (std::size_t i = 0; equal && i < count; ++i) {
                const auto left = instance->fields()[i];
                const auto right = that->fields()[i];
                equal = equalValues(left, right);
            }

            result = createConstant(static_cast<ikibool_t>(equal), m_heap.objects());
            break;
        }
        case DeriveOperation::Compare: {
            const auto* that = instanceOf(other);

            if (!that) {
                throw corruptedBinary("Derive Compare with a value that is not an instance with the fields");
            }

            ikiint64_t order = 0;

            for (std::size_t i = 0; order == 0 && i < count; ++i) {
                const auto left = instance->fields()[i];
                const auto right = that->fields()[i];
                const Held held(*this, left, right);

                if (!equalValues(left, right)) {
                    order = orderedValues(left, right, OpBinaryOperatorType::Less) ? -1 : 1;
                }
            }

            result = createConstant(order, m_heap.objects());
            break;
        }
        case DeriveOperation::Hash: {
            std::uint64_t hash = count;

            for (std::size_t i = 0; i < count; ++i) {
                const auto field = instance->fields()[i];
                hash = combine(hash, keyHash(field));
            }

            result = createConstant(static_cast<ikiint64_t>(hash), m_heap.objects());
            break;
        }
        case DeriveOperation::Text: {
            // `Point(x: 1, y: 2)`: the name of the class of the instance, the fields of the class of the method.
            const auto* descriptor = instance->klass();
            RawString text = descriptor->name() + "(";

            for (std::size_t i = 0; i < count; ++i) {
                const auto field = instance->fields()[i];
                const auto value = inspect(field);
                text += (i > 0 ? ", " : "") +
                        (i < descriptor->fields().size() ? descriptor->fields()[i] : RawString("?")) + ": " + value;
            }

            result = createConstant(text + ")", m_heap.objects(), IkiObjectType::RawString);
            break;
        }
    }

    m_stack.erase(m_stack.end() - (binary ? 2 : 1), m_stack.end());
    m_stack.push_back(result);
}
