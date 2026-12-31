// VirtualMachine: the operations of the containers (T35, T44e).
#include <ikizama/core/vm/virtualmachine.h>

#include "vmsupport.h"

#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/constantoperation.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <cmath>
#include <limits>

using namespace ikizama::core::common;
using namespace ikizama::core::vm;

ikiobject* VirtualMachine::containerOf(const Constant& value) const
{
    if (value.p.data.type == ConstantType::IkiObject && value.p.data.as.ikiObject) {
        // T35a: a list, a map; T35: a set, a deque, a heap.
        switch (value.p.data.as.ikiObject->type()) {
            case IkiObjectType::List:
            case IkiObjectType::Map:
            case IkiObjectType::Set:
            case IkiObjectType::Deque:
            case IkiObjectType::Heap:
                return value.p.data.as.ikiObject;
            default:
                break;
        }
    }

    throw corruptedBinary("a container operation on a value of another kind");
}

void VirtualMachine::containerOperation(ContainerOperation operation)
{
    using Op = ContainerOperation;
    const auto [takes, leaves] = containerOperationEffect(operation);
    const auto base = m_stack.size() - static_cast<std::size_t>(takes);
    // Copies: the result replaces the operands.
    const auto container = m_stack[base];
    const auto operand = [&](std::size_t i) {
        return m_stack[base + i];
    };
    const auto index = [&](const Constant& value, std::size_t size, bool allowEnd, const char* what) {
        if (value.p.data.type != ConstantType::IkiInt64) {
            throw corruptedBinary("an index that is not an int");
        }

        const auto i = value.p.data.as.ikiInt64;

        if (i < 0 || static_cast<std::uint64_t>(i) > size || (!allowEnd && static_cast<std::uint64_t>(i) == size)) {
            throw error("E0509",
                        stringFormat(UnicodeString::fromUTF8(std::string("index {0,number,#} out of range for a ") +
                                                             what + " of length {1,number,#}"),
                                     {i, static_cast<ikiint64_t>(size)}));
        }

        return static_cast<std::size_t>(i);
    };
    const auto keyAt = [&](MapObject* map, const Constant& key) {
        checkKey(key);
        const auto position = mapFind(*map, key);

        if (position < 0) {
            throw error("E0510", UnicodeString::fromUTF8("key " + inspect(key) + " not found in the map"));
        }

        return static_cast<std::size_t>(position);
    };
    // T35: a new container, on the stack until the end (its elements are compared and hashed: methods of classes may
    // run and collect).
    const auto keep = [this](ikiobject* object) {
        const auto value = objectConstant(object);
        m_stack.push_back(value);
        return value;
    };

    // T44e: `range(start, end, step)`: not a container.
    if (operation == Op::Range || operation == Op::RangeLength) {
        const auto start = operand(0);
        const auto end = operand(1);
        const auto step = operand(2);

        if (start.p.data.type != ConstantType::IkiInt64 || end.p.data.type != ConstantType::IkiInt64 ||
            step.p.data.type != ConstantType::IkiInt64) {
            throw corruptedBinary("a range of values that are not ints");
        }

        const auto first = start.p.data.as.ikiInt64;
        const auto last = end.p.data.as.ikiInt64;
        const auto by = step.p.data.as.ikiInt64;

        if (by == 0) {
            throw error("E0505", "the step of a range cannot be 0");
        }

        // The number of the elements, without overflow: the distance as an unsigned number.
        std::uint64_t count = 0;

        if (by > 0 && first < last) {
            const auto distance = static_cast<std::uint64_t>(last) - static_cast<std::uint64_t>(first);
            count = (distance - 1) / static_cast<std::uint64_t>(by) + 1;
        }
        else if (by < 0 && first > last) {
            const auto distance = static_cast<std::uint64_t>(first) - static_cast<std::uint64_t>(last);
            count = (distance - 1) / (static_cast<std::uint64_t>(-(by + 1)) + 1) + 1;
        }

        if (count > static_cast<std::uint64_t>(std::numeric_limits<ikiint64_t>::max())) {
            throw error("E0505", "a range with too many elements");
        }

        Constant made = intConstant(static_cast<ikiint64_t>(count));

        if (operation == Op::Range) {
            // A list of them all: bounded by the memory (a list of 2^28 ints is 4 GB).
            if (count > (std::uint64_t{1} << 28)) {
                throw error("E0505",
                            stringFormat(UnicodeString::fromUTF8("a range of {0,number,#} elements is too long for a "
                                                                 "list (in a `for` loop it is not a list)"),
                                         {static_cast<ikiint64_t>(count)}));
            }

            std::vector<Constant> items;
            items.reserve(static_cast<std::size_t>(count));
            auto value = first;

            for (std::uint64_t i = 0; i < count; ++i) {
                items.push_back(intConstant(value));

                // The last one is not followed: no overflow past the end.
                if (i + 1 < count) {
                    value += by;
                }
            }

            made = objectConstant(m_heap.allocate<ListObject>(std::move(items)));
        }

        m_stack.erase(m_stack.begin() + static_cast<std::ptrdiff_t>(base), m_stack.end());
        m_stack.push_back(made);
        return;
    }

    // T65: bytes are read like a list of ints, and never change (the version of a loop over them is always 0).
    if (container.p.data.type == ConstantType::IkiObject && container.p.data.as.ikiObject &&
        container.p.data.as.ikiObject->type() == IkiObjectType::Bytes) {
        const auto& bytes = *container.p.data.as.ikiObject->toRawStringPtr();
        Constant made = createConstant();

        switch (operation) {
            case Op::Index:
            case Op::KeyAt:
                made = intConstant(
                    static_cast<std::uint8_t>(bytes[index(operand(1), bytes.size(), false, "bytes value")]));
                break;
            case Op::Length:
                made = intConstant(static_cast<ikiint64_t>(bytes.size()));
                break;
            case Op::Version:
                made = intConstant(0);
                break;
            case Op::CheckVersion:
                break;
            default:
                throw corruptedBinary(UnicodeString::fromUTF8(std::string("the container operation ") +
                                                              std::string(magic_enum::enum_name(operation)) +
                                                              " on a bytes value"));
        }

        m_stack.erase(m_stack.begin() + static_cast<std::ptrdiff_t>(base), m_stack.end());

        if (leaves == 1) {
            m_stack.push_back(made);
        }

        return;
    }

    auto* object = containerOf(container);
    const auto kind = object->type();
    // T47: the operations that add to the container: its growth is counted at the end (the memory limit, the pace of
    // the collector). Each write is followed by the write barrier at once (a method of the program may run and collect
    // after it).
    const bool grows = operation == Op::Push || operation == Op::Insert || operation == Op::PushFront ||
                       operation == Op::IndexSet || operation == Op::GetOrInsert || operation == Op::Add ||
                       operation == Op::AddAll || operation == Op::GroupAdd;
    const auto bytesBefore = grows ? object->memorySize() : 0;
    auto* list = kind == IkiObjectType::List ? static_cast<ListObject*>(object) : nullptr;
    auto* heap = kind == IkiObjectType::Heap ? static_cast<ListObject*>(object) : nullptr;
    auto* map = kind == IkiObjectType::Map ? static_cast<MapObject*>(object) : nullptr;
    auto* set = kind == IkiObjectType::Set ? static_cast<MapObject*>(object) : nullptr;
    auto* deque = kind == IkiObjectType::Deque ? static_cast<DequeObject*>(object) : nullptr;
    const auto wrongKind = [&] {
        return corruptedBinary(UnicodeString::fromUTF8(std::string("the container operation ") +
                                                       std::string(magic_enum::enum_name(operation)) +
                                                       " on a value of another kind"));
    };
    const auto only = [&](const void* expected) {
        if (!expected) {
            throw wrongKind();
        }
    };
    const auto otherSet = [&](const Constant& value) {
        auto* other = containerOf(value);

        if (other->type() != IkiObjectType::Set) {
            throw wrongKind();
        }

        return static_cast<MapObject*>(other);
    };

    // T35: the order of a heap (`compare` of the instances of a class may run: a heap changed by it is an error).
    const auto less = [&](const Constant& a, const Constant& b, const ListObject& owner) {
        const auto version = owner.version();
        const bool result = orderedValues(a, b, OpBinaryOperatorType::Less);

        if (owner.version() != version) {
            throw error("E0511", "the heap changed while its elements were compared (by `compare`)");
        }

        return result;
    };
    const auto siftDown = [&](std::vector<Constant>& items, std::size_t i, std::size_t size, const ListObject& owner) {
        while (true) {
            const auto left = 2 * i + 1;
            const auto right = left + 1;
            auto smallest = i;

            if (left < size) {
                const auto a = items[left];
                const auto b = items[smallest];

                if (less(a, b, owner)) {
                    smallest = left;
                }
            }

            if (right < size) {
                const auto a = items[right];
                const auto b = items[smallest];

                if (less(a, b, owner)) {
                    smallest = right;
                }
            }

            if (smallest == i) {
                return;
            }

            std::swap(items[i], items[smallest]);
            i = smallest;
        }
    };
    const auto changedError = [&](const char* what) {
        return error("E0511", UnicodeString::fromUTF8(std::string("the ") + what + " changed during a loop over it"));
    };

    Constant result = createConstant();

    switch (operation) {
        case Op::Index:
            if (list) {
                result = list->items()[index(operand(1), list->items().size(), false, "list")];
            }
            else if (deque) {
                result = deque->items()[index(operand(1), deque->items().size(), false, "deque")];
            }
            else {
                only(map);
                result = map->found(keyAt(map, operand(1))).second;
            }

            break;
        case Op::IndexSet:
            if (list) {
                list->items()[index(operand(1), list->items().size(), false, "list")] = operand(2);
                m_heap.barrier(list);
            }
            else if (deque) {
                deque->items()[index(operand(1), deque->items().size(), false, "deque")] = operand(2);
                m_heap.barrier(deque);
            }
            else {
                only(map);
                checkKey(operand(1));
                mapSet(*map, operand(1), operand(2));
            }

            result = operand(2);
            break;
        case Op::Length: {
            const auto size = list || heap ? static_cast<ListObject*>(object)->items().size()
                              : deque      ? deque->items().size()
                                           : static_cast<MapObject*>(object)->size();
            result = intConstant(static_cast<ikiint64_t>(size));
            break;
        }
        case Op::Push:
            if (list) {
                list->items().push_back(operand(1));
                list->changed();
                m_heap.barrier(list);
            }
            else if (deque) {
                deque->items().push_back(operand(1));
                deque->changed();
                m_heap.barrier(deque);
            }
            else {
                only(heap);
                // T91: the place of the value first (`compare` may fail: the heap is then left as it was).
                auto& items = heap->items();
                const auto value = operand(1);
                auto place = items.size();

                while (place > 0) {
                    const auto above = items[(place - 1) / 2];

                    if (!less(value, above, *heap)) {
                        break;
                    }

                    place = (place - 1) / 2;
                }

                auto hole = items.size();
                items.push_back(value);

                while (hole != place) {
                    const auto parent = (hole - 1) / 2;
                    items[hole] = items[parent];
                    hole = parent;
                }

                items[place] = value;
                heap->changed();
                m_heap.barrier(heap);
            }

            break;
        case Op::Pop:
            if (list) {
                if (list->items().empty()) {
                    throw error("E0509", "pop from an empty list");
                }

                result = list->items().back();
                list->items().pop_back();
                list->changed();
            }
            else if (deque) {
                if (deque->items().empty()) {
                    throw error("E0509", "pop from an empty deque");
                }

                result = deque->items().back();
                deque->items().pop_back();
                deque->changed();
            }
            else {
                only(heap);
                auto& items = heap->items();

                if (items.empty()) {
                    throw error("E0509", "pop from an empty heap");
                }

                // T91: the way down of the last element first, while all of them are still in the heap: `compare` may
                // fail (the heap is then left as it was) or collect the garbage.
                const auto size = items.size() - 1;
                const auto last = items.back();
                std::array<std::size_t, 64> way;
                std::size_t steps = 0;

                for (std::size_t i = 0;;) {
                    auto smallest = i;
                    auto least = last;

                    for (auto child = 2 * i + 1; child <= 2 * i + 2 && child < size; ++child) {
                        const auto candidate = items[child];

                        if (less(candidate, least, *heap)) {
                            smallest = child;
                            least = candidate;
                        }
                    }

                    if (smallest == i) {
                        break;
                    }

                    way[steps++] = smallest;
                    i = smallest;
                }

                result = items.front();
                std::size_t hole = 0;

                for (std::size_t i = 0; i < steps; ++i) {
                    items[hole] = items[way[i]];
                    hole = way[i];
                }

                items[hole] = last;
                items.pop_back();
                heap->changed();
            }

            break;
        case Op::Insert: {
            only(list);
            const auto i = index(operand(1), list->items().size(), true, "list");
            list->items().insert(list->items().begin() + static_cast<std::ptrdiff_t>(i), operand(2));
            list->changed();
            m_heap.barrier(list);
            break;
        }
        case Op::RemoveAt: {
            only(list);
            const auto i = index(operand(1), list->items().size(), false, "list");
            result = list->items()[i];
            list->items().erase(list->items().begin() + static_cast<std::ptrdiff_t>(i));
            list->changed();
            break;
        }
        case Op::Contains:
        case Op::IndexOf: {
            if (map || set) {
                checkKey(operand(1));
                result = boolConstant(mapFind(*static_cast<MapObject*>(object), operand(1)) >= 0);
                break;
            }

            if (!list && !deque) {
                throw wrongKind();
            }

            // Equality of the values, as `==` (T34c: `equals` of the instances of an `equatable` class, which may change
            // the list: its size is read again).
            ikiint64_t found = -1;
            const auto value = operand(1);

            for (std::size_t i = 0; i < (list ? list->items().size() : deque->items().size()); ++i) {
                const auto item = list ? list->items()[i] : deque->items()[i];

                if (equalValues(item, value)) {
                    found = static_cast<ikiint64_t>(i);
                    break;
                }
            }

            result = operation == Op::Contains ? boolConstant(found >= 0) : intConstant(found);
            break;
        }
        case Op::Clear:
            if (list || heap) {
                static_cast<ListObject*>(object)->items().clear();
                static_cast<ListObject*>(object)->changed();
            }
            else if (deque) {
                deque->items().clear();
                deque->changed();
            }
            else {
                static_cast<MapObject*>(object)->clear();
            }

            break;
        case Op::Get: {
            only(map);
            checkKey(operand(1));
            const auto position = mapFind(*map, operand(1));
            result = position < 0 ? operand(2) : map->found(static_cast<std::size_t>(position)).second;
            break;
        }
        case Op::GetOrInsert: {
            // T35: the value of the key, or the default after adding it.
            only(map);
            checkKey(operand(1));
            const auto position = mapFind(*map, operand(1));

            if (position >= 0) {
                result = map->found(static_cast<std::size_t>(position)).second;
            }
            else {
                mapSet(*map, operand(1), operand(2));
                result = operand(2);
            }

            break;
        }
        case Op::Remove:
            if (list || deque) {
                // T82: the first element equal to the value (`equals` may change the container).
                const auto value = operand(1);
                const auto version = list ? list->version() : deque->version();
                bool removed = false;

                for (std::size_t i = 0; i < (list ? list->items().size() : deque->items().size()); ++i) {
                    const auto item = list ? list->items()[i] : deque->items()[i];
                    const bool equal = equalValues(item, value);

                    if ((list ? list->version() : deque->version()) != version) {
                        throw changedError(list ? "list" : "deque");
                    }

                    if (equal) {
                        if (list) {
                            list->items().erase(list->items().begin() + static_cast<std::ptrdiff_t>(i));
                            list->changed();
                        }
                        else {
                            deque->items().erase(deque->items().begin() + static_cast<std::ptrdiff_t>(i));
                            deque->changed();
                        }

                        removed = true;
                        break;
                    }
                }

                result = boolConstant(removed);
                break;
            }

            if (!map && !set) {
                throw wrongKind();
            }

            checkKey(operand(1));
            result = boolConstant(mapRemove(*static_cast<MapObject*>(object), operand(1)));
            break;
        case Op::Add: {
            // T35: whether the element is new.
            only(set);
            checkKey(operand(1));
            const bool added = mapFind(*set, operand(1)) < 0;

            if (added) {
                mapSet(*set, operand(1), createConstant());
            }

            result = boolConstant(added);
            break;
        }
        case Op::Keys:
        case Op::Values: {
            only(map);
            std::vector<Constant> items;

            for (const auto& [key, value] : map->entries()) {
                items.push_back(operation == Op::Keys ? key : value);
            }

            result = objectConstant(m_heap.allocate<ListObject>(std::move(items)));
            break;
        }
        case Op::Version:
            result = intConstant(static_cast<ikiint64_t>(list    ? list->version()
                                                         : deque ? deque->version()
                                                         : heap  ? heap->version()
                                                                 : static_cast<MapObject*>(object)->version()));
            break;
        case Op::CheckVersion: {
            const auto version = list    ? list->version()
                                 : deque ? deque->version()
                                 : heap  ? heap->version()
                                         : static_cast<MapObject*>(object)->version();
            if (operand(1).p.data.type != ConstantType::IkiInt64 ||
                static_cast<std::uint64_t>(operand(1).p.data.as.ikiInt64) != version) {
                throw changedError(list ? "list" : deque ? "deque" : set ? "set" : "map");
            }

            break;
        }
        case Op::KeyAt:
            if (list) {
                result = list->items()[index(operand(1), list->items().size(), false, "list")];
            }
            else if (deque) {
                result = deque->items()[index(operand(1), deque->items().size(), false, "deque")];
            }
            else if (map || set) {
                const auto* keys = static_cast<const MapObject*>(object);
                result = keys->entryAt(index(operand(1), keys->size(), false, set ? "set" : "map")).first;
            }
            else {
                throw wrongKind();
            }

            break;
        case Op::ValueAt:
            only(map);
            result = map->entryAt(index(operand(1), map->size(), false, "map")).second;
            break;
        case Op::PushFront:
            only(deque);
            deque->items().push_front(operand(1));
            deque->changed();
            m_heap.barrier(deque);
            break;
        case Op::PopFront:
            only(deque);

            if (deque->items().empty()) {
                throw error("E0509", "pop from an empty deque");
            }

            result = deque->items().front();
            deque->items().pop_front();
            deque->changed();
            break;
        case Op::Peek:
        case Op::PeekFront:
            if (deque) {
                // T82.
                if (deque->items().empty()) {
                    throw error("E0509", "peek at an empty deque");
                }

                result = operation == Op::Peek ? deque->items().back() : deque->items().front();
                break;
            }

            only(operation == Op::Peek ? heap : nullptr);

            if (heap->items().empty()) {
                throw error("E0509", "peek at an empty heap");
            }

            result = heap->items().front();
            break;
        case Op::ToList:
            if (list || deque) {
                // T44e: a copy (`sorted()`, `reversed()`).
                result = objectConstant(m_heap.allocate<ListObject>(
                    list ? list->items() : std::vector<Constant>(deque->items().begin(), deque->items().end())));
            }
            else if (set) {
                std::vector<Constant> items;

                for (const auto& [key, value] : set->entries()) {
                    items.push_back(key);
                }

                result = objectConstant(m_heap.allocate<ListObject>(std::move(items)));
            }
            else {
                // A heap: its elements sorted (the smallest taken out of a copy, one by one).
                only(heap);
                auto items = heap->items();
                std::vector<Constant> sorted;
                sorted.reserve(items.size());

                for (auto size = items.size(); size > 0; --size) {
                    sorted.push_back(items.front());
                    items.front() = items[size - 1];
                    siftDown(items, 0, size - 1, *heap);
                }

                result = objectConstant(m_heap.allocate<ListObject>(std::move(sorted)));
            }

            break;
        case Op::Union:
        case Op::Intersection:
        case Op::Difference: {
            only(set);
            auto* other = otherSet(operand(1));
            const auto made = keep(m_heap.allocate<MapObject>(IkiObjectType::Set));
            auto* target = static_cast<MapObject*>(made.p.data.as.ikiObject);
            const auto version = set->version();
            const auto otherVersion = other->version();
            const auto check = [&] {
                if (set->version() != version || other->version() != otherVersion) {
                    throw error("E0511", "the set changed while its elements were compared (by `equals` or `hash`)");
                }
            };

            for (std::size_t i = 0; i < set->size(); ++i) {
                const auto element = set->entries()[i].first;
                const bool inOther = operation != Op::Union && mapFind(*other, element) >= 0;
                check();

                if (operation == Op::Union || (operation == Op::Intersection) == inOther) {
                    mapSet(*target, element, createConstant());
                    check();
                }
            }

            if (operation == Op::Union) {
                for (std::size_t i = 0; i < other->size(); ++i) {
                    const auto element = other->entries()[i].first;
                    mapSet(*target, element, createConstant());
                    check();
                }
            }

            m_stack.pop_back();
            result = made;
            break;
        }
        case Op::ToSet: {
            only(list);
            const auto made = keep(m_heap.allocate<MapObject>(IkiObjectType::Set));
            auto* target = static_cast<MapObject*>(made.p.data.as.ikiObject);
            const auto version = list->version();

            for (std::size_t i = 0; i < list->items().size(); ++i) {
                const auto element = list->items()[i];
                checkKey(element);
                mapSet(*target, element, createConstant());

                if (list->version() != version) {
                    throw error("E0511", "the list changed while its elements were compared (by `equals` or `hash`)");
                }
            }

            m_stack.pop_back();
            result = made;
            break;
        }
        case Op::ToDeque:
            only(list);
            result = objectConstant(
                m_heap.allocate<DequeObject>(std::deque<Constant>(list->items().begin(), list->items().end())));
            break;
        case Op::ToHeap: {
            only(list);
            // The elements in the order of a heap, in a copy (they stay reachable through the list).
            auto items = list->items();

            for (auto i = items.size() / 2; i > 0; --i) {
                siftDown(items, i - 1, items.size(), *list);
            }

            result = objectConstant(m_heap.allocate<ListObject>(IkiObjectType::Heap, std::move(items)));
            break;
        }
        case Op::Sort:
        case Op::SortWith:
        case Op::SortByKeys:
            only(list);
            sortList(*list, operation, operation == Op::Sort ? createConstant() : operand(1));
            break;
        case Op::Reverse:
            if (list) {
                std::reverse(list->items().begin(), list->items().end());
            }
            else {
                only(deque);
                std::reverse(deque->items().begin(), deque->items().end());
            }

            break;
        case Op::Slice: {
            only(list);
            const auto size = list->items().size();
            const auto start = index(operand(1), size, true, "list");
            const auto end = index(operand(2), size, true, "list");

            if (start > end) {
                throw error("E0509",
                            stringFormat(UnicodeString::fromUTF8("a slice from {0,number,#} to {1,number,#}: the start "
                                                                 "is after the end"),
                                         {static_cast<ikiint64_t>(start), static_cast<ikiint64_t>(end)}));
            }

            result = objectConstant(m_heap.allocate<ListObject>(
                std::vector<Constant>(list->items().begin() + static_cast<std::ptrdiff_t>(start),
                                      list->items().begin() + static_cast<std::ptrdiff_t>(end))));
            break;
        }
        case Op::Min:
        case Op::Max:
        case Op::Sum:
        case Op::Join:
        case Op::Counts: {
            // The elements of a list, a deque or a set, read again at each step (the methods of the classes that
            // compare, add, hash or print them may change the container: E0511).
            if (!list && !deque && !set) {
                throw wrongKind();
            }

            const auto size = [&] {
                return list ? list->items().size() : deque ? deque->items().size() : set->size();
            };
            const auto at = [&](std::size_t i) {
                return list ? list->items()[i] : deque ? deque->items()[i] : set->entries()[i].first;
            };
            const auto version = list ? list->version() : deque ? deque->version() : set->version();
            const char* what = list ? "list" : deque ? "deque" : "set";
            const auto check = [&] {
                if ((list ? list->version() : deque ? deque->version() : set->version()) != version) {
                    throw error("E0511",
                                UnicodeString::fromUTF8(std::string("the ") + what +
                                                        " changed while its elements were read (by a method of their "
                                                        "class)"));
                }
            };

            if (operation == Op::Min || operation == Op::Max) {
                if (size() == 0) {
                    throw error("E0509",
                                UnicodeString::fromUTF8(std::string(operation == Op::Min ? "min" : "max") +
                                                        " of an empty " + what));
                }

                // The first of the smallest (largest) ones; not a number as soon as an element is not, wherever it is.
                result = at(0);
                Held held(*this, result);

                for (std::size_t i = 1; i < size() && !constantoperation::isNaN(result); ++i) {
                    const auto item = at(i);

                    if (constantoperation::isNaN(item)) {
                        result = item;
                        break;
                    }

                    const Held other(*this, item);
                    const bool better = operation == Op::Min ? orderedValues(item, result, OpBinaryOperatorType::Less)
                                                             : orderedValues(result, item, OpBinaryOperatorType::Less);
                    check();

                    // Not the one that `compare` may have put there meanwhile (`list[i] = x`).
                    if (better) {
                        result = item;
                        held.replace(item);
                    }
                }
            }
            else if (operation == Op::Sum) {
                result = operand(1);

                for (std::size_t i = 0; i < size(); ++i) {
                    Constant sum = createConstant();
                    RawString failure;
                    constantoperation::binaryOperator(
                        sum, result, at(i), OpBinaryOperatorType::Plus, m_heap.objects(), failure);
                    if (!failure.empty()) {
                        throw error(arithmeticErrorCode(failure), UnicodeString::fromUTF8(failure));
                    }

                    result = sum;
                }
            }
            else if (operation == Op::Join) {
                const auto* separator =
                    operand(1).p.data.type == ConstantType::IkiObject ? operand(1).p.data.as.ikiObject : nullptr;
                if (!separator || separator->type() != IkiObjectType::RawString) {
                    throw corruptedBinary("the separator of `join` is not a string");
                }

                RawString text;

                for (std::size_t i = 0; i < size(); ++i) {
                    if (i > 0) {
                        text += *separator->toRawStringPtr();
                    }

                    text += printable(at(i)).toString();
                    check();
                }

                result = makeString(std::move(text));
            }
            else {
                const auto made = keep(m_heap.allocate<MapObject>(IkiObjectType::Map));
                auto* counts = static_cast<MapObject*>(made.p.data.as.ikiObject);

                for (std::size_t i = 0; i < size(); ++i) {
                    const auto element = at(i);
                    const Held held(*this, element);
                    checkKey(element);
                    const auto position = mapFind(*counts, element);
                    check();
                    const auto count =
                        position < 0 ? 0 : counts->found(static_cast<std::size_t>(position)).second.p.data.as.ikiInt64;
                    mapSet(*counts, element, intConstant(count + 1));
                    check();
                }

                m_stack.pop_back();
                result = made;
            }

            break;
        }
        case Op::Items: {
            only(map);
            std::vector<Constant> items;
            items.reserve(map->size());

            for (const auto& [key, value] : map->entries()) {
                items.push_back(objectConstant(m_heap.allocate<TupleObject>(std::vector<Constant>{key, value})));
            }

            result = objectConstant(m_heap.allocate<ListObject>(std::move(items)));
            break;
        }
        // T82: the operations of the 4.28.
        case Op::Copy:
            if (list || heap) {
                const auto* from = static_cast<const ListObject*>(object);
                result = objectConstant(
                    list ? m_heap.allocate<ListObject>(from->items())
                         : m_heap.allocate<ListObject>(IkiObjectType::Heap, std::vector<Constant>(from->items())));
            }
            else if (deque) {
                result = objectConstant(m_heap.allocate<DequeObject>(std::deque<Constant>(deque->items())));
            }
            else {
                auto* made = m_heap.allocate<MapObject>(kind);
                made->copyFrom(*static_cast<MapObject*>(object));
                m_heap.grew(made->memorySize() - sizeof(MapObject), made);
                result = objectConstant(made);
            }

            break;
        case Op::First:
        case Op::Last:
        case Op::Take:
        case Op::Drop: {
            if (!list && !deque && !set) {
                throw wrongKind();
            }

            const auto size = list ? list->items().size() : deque ? deque->items().size() : set->size();
            const auto at = [&](std::size_t i) {
                return list ? list->items()[i] : deque ? deque->items()[i] : set->entries()[i].first;
            };

            if (operation == Op::First || operation == Op::Last) {
                if (size > 0) {
                    result = at(operation == Op::First ? 0 : size - 1);
                }

                break;
            }

            if (operand(1).p.data.type != ConstantType::IkiInt64) {
                throw corruptedBinary("the count of `take` or `drop` is not an int");
            }

            const auto count = operand(1).p.data.as.ikiInt64;

            if (count < 0) {
                throw error("E0505",
                            stringFormat(operation == Op::Take ? u"take: the count {0,number,#} is negative"
                                                               : u"drop: the count {0,number,#} is negative",
                                         {count}));
            }

            const auto middle = static_cast<std::uint64_t>(count) < size ? static_cast<std::size_t>(count) : size;
            const auto start = operation == Op::Take ? 0 : middle;
            const auto end = operation == Op::Take ? middle : size;
            std::vector<Constant> items;
            items.reserve(end - start);

            for (auto i = start; i < end; ++i) {
                items.push_back(at(i));
            }

            result = objectConstant(m_heap.allocate<ListObject>(std::move(items)));
            break;
        }
        case Op::AddAll: {
            auto* other = containerOf(operand(1));

            if (map) {
                if (other->type() != IkiObjectType::Map) {
                    throw wrongKind();
                }

                auto* from = static_cast<MapObject*>(other);

                if (from == map) {
                    break;
                }

                const auto version = from->version();

                for (std::size_t i = 0; i < from->size(); ++i) {
                    const auto [key, value] = from->entries()[i];
                    mapSet(*map, key, value);

                    if (from->version() != version) {
                        throw changedError("map");
                    }
                }

                break;
            }

            if (other->type() != IkiObjectType::List || heap) {
                throw wrongKind();
            }

            auto* from = static_cast<ListObject*>(other);

            if (set) {
                const auto version = from->version();

                for (std::size_t i = 0; i < from->items().size(); ++i) {
                    const auto element = from->items()[i];
                    checkKey(element);
                    mapSet(*set, element, createConstant());

                    if (from->version() != version) {
                        throw changedError("list");
                    }
                }
            }
            else if (!from->items().empty()) {
                if (list) {
                    // By position: the list may be added to itself.
                    const auto count = from->items().size();
                    auto& items = list->items();
                    items.reserve(std::max(items.size() + count, std::min(items.capacity() * 2, items.max_size())));

                    for (std::size_t i = 0; i < count; ++i) {
                        items.push_back(from->items()[i]);
                    }

                    list->changed();
                    m_heap.barrier(list);
                }
                else {
                    only(deque);
                    deque->items().insert(deque->items().end(), from->items().begin(), from->items().end());
                    deque->changed();
                    m_heap.barrier(deque);
                }
            }

            break;
        }
        case Op::RemovePositions: {
            auto* other = containerOf(operand(1));

            if (other->type() != IkiObjectType::List || heap) {
                throw wrongKind();
            }

            const auto& positions = static_cast<ListObject*>(other)->items();
            const auto size = list    ? list->items().size()
                              : deque ? deque->items().size()
                                      : static_cast<MapObject*>(object)->size();
            std::vector<bool> removed(size, false);
            ikiint64_t count = 0;

            for (const auto& position : positions) {
                const auto i = index(position, size, false, "container");
                count += removed[i] ? 0 : 1;
                removed[i] = true;
            }

            result = intConstant(count);

            if (count == 0) {
                break;
            }

            const auto keepOthers = [&](auto& items) {
                std::size_t kept = 0;

                for (std::size_t i = 0; i < size; ++i) {
                    if (!removed[i]) {
                        items[kept++] = items[i];
                    }
                }

                items.resize(kept, createConstant());
            };

            if (list) {
                keepOthers(list->items());
                list->changed();
            }
            else if (deque) {
                keepOthers(deque->items());
                deque->changed();
            }
            else {
                static_cast<MapObject*>(object)->removeAll(removed);
            }

            break;
        }
        case Op::LastIndexOf: {
            only(list);
            const auto value = operand(1);
            const auto version = list->version();
            result = intConstant(-1);

            for (auto i = list->items().size(); i > 0; --i) {
                const auto item = list->items()[i - 1];
                const bool equal = equalValues(item, value);

                if (list->version() != version) {
                    throw changedError("list");
                }

                if (equal) {
                    result = intConstant(static_cast<ikiint64_t>(i - 1));
                    break;
                }
            }

            break;
        }
        case Op::BinarySearch:
        case Op::InsertionIndex: {
            only(list);
            const auto value = operand(1);
            const auto version = list->version();
            // The order of `sort()`: NaN after the numbers.
            const auto before = [&](const Constant& a, const Constant& b) {
                if (a.p.data.type == ConstantType::IkiReal64 && b.p.data.type == ConstantType::IkiReal64) {
                    const auto x = a.p.data.as.ikiReal64;
                    const auto y = b.p.data.as.ikiReal64;
                    return !std::isnan(x) && (std::isnan(y) || x < y);
                }

                const bool answer = orderedValues(a, b, OpBinaryOperatorType::Less);

                if (list->version() != version) {
                    throw changedError("list");
                }

                return answer;
            };
            std::size_t low = 0;
            auto high = list->items().size();

            while (low < high) {
                const auto middle = low + (high - low) / 2;
                const auto item = list->items()[middle];
                // BinarySearch: the first one not before the value; InsertionIndex: the first one after it.
                const bool right = operation == Op::BinarySearch ? before(item, value) : !before(value, item);

                if (right) {
                    low = middle + 1;
                }
                else {
                    high = middle;
                }
            }

            if (operation == Op::BinarySearch) {
                const bool found = low < list->items().size() && !before(value, Constant(list->items()[low]));
                result = intConstant(found ? static_cast<ikiint64_t>(low) : -1);
            }
            else {
                result = intConstant(static_cast<ikiint64_t>(low));
            }

            break;
        }
        case Op::Fill:
            only(list);
            std::fill(list->items().begin(), list->items().end(), operand(1));
            m_heap.barrier(list);
            break;
        case Op::Swap: {
            only(list);
            const auto i = index(operand(1), list->items().size(), false, "list");
            const auto j = index(operand(2), list->items().size(), false, "list");
            std::swap(list->items()[i], list->items()[j]);
            m_heap.barrier(list);
            break;
        }
        case Op::Zip: {
            only(list);
            auto* other = containerOf(operand(1));

            if (other->type() != IkiObjectType::List) {
                throw wrongKind();
            }

            const auto& right = static_cast<ListObject*>(other)->items();
            const auto size = std::min(list->items().size(), right.size());
            std::vector<Constant> items;
            items.reserve(size);

            for (std::size_t i = 0; i < size; ++i) {
                items.push_back(
                    objectConstant(m_heap.allocate<TupleObject>(std::vector<Constant>{list->items()[i], right[i]})));
            }

            result = objectConstant(m_heap.allocate<ListObject>(std::move(items)));
            break;
        }
        case Op::Flatten: {
            only(list);
            std::vector<Constant> items;

            for (const auto& item : list->items()) {
                auto* inner = containerOf(item);

                if (inner->type() != IkiObjectType::List) {
                    throw wrongKind();
                }

                const auto& elements = static_cast<ListObject*>(inner)->items();
                items.insert(items.end(), elements.begin(), elements.end());
            }

            result = objectConstant(m_heap.allocate<ListObject>(std::move(items)));
            break;
        }
        case Op::GroupAdd: {
            only(map);
            const auto key = operand(1);
            checkKey(key);
            const auto position = mapFind(*map, key);
            ListObject* group = nullptr;

            if (position < 0) {
                const auto made = keep(m_heap.allocate<ListObject>(std::vector<Constant>()));
                mapSet(*map, key, made);
                m_stack.pop_back();
                group = static_cast<ListObject*>(made.p.data.as.ikiObject);
            }
            else {
                auto* found = containerOf(map->found(static_cast<std::size_t>(position)).second);

                if (found->type() != IkiObjectType::List) {
                    throw wrongKind();
                }

                group = static_cast<ListObject*>(found);
            }

            const auto before = group->memorySize();
            group->items().push_back(operand(2));
            group->changed();
            m_heap.barrier(group);

            if (const auto after = group->memorySize(); after > before) {
                m_heap.grew(after - before, group);
            }

            break;
        }
        case Op::Chunked:
        case Op::Windowed: {
            only(list);
            const char* name = operation == Op::Chunked ? "chunked" : "windowed";
            const auto positive = [&](const Constant& value, const char* what) {
                if (value.p.data.type != ConstantType::IkiInt64) {
                    throw corruptedBinary("the size of a part of a list is not an int");
                }

                const auto number = value.p.data.as.ikiInt64;

                if (number <= 0) {
                    throw error("E0505",
                                UnicodeString::fromUTF8(std::string(name) + ": the " + what + " " +
                                                        std::to_string(number) + " is not positive"));
                }

                return static_cast<std::uint64_t>(number);
            };
            const std::uint64_t length = list->items().size();
            const auto size = positive(operand(1), "size");
            const auto step = operation == Op::Chunked ? size : positive(operand(2), "step");
            std::vector<Constant> parts;

            for (std::uint64_t start = 0; start < length;) {
                const auto left = length - start;

                if (operation == Op::Windowed && left < size) {
                    break;
                }

                const auto first = list->items().begin() + static_cast<std::ptrdiff_t>(start);
                parts.push_back(objectConstant(m_heap.allocate<ListObject>(
                    std::vector<Constant>(first, first + static_cast<std::ptrdiff_t>(std::min(size, left))))));

                if (step >= left) {
                    break;
                }

                start += step;
            }

            result = objectConstant(m_heap.allocate<ListObject>(std::move(parts)));
            break;
        }
        case Op::MinBy:
        case Op::MaxBy: {
            if (!list && !deque && !set) {
                throw wrongKind();
            }

            auto* other = containerOf(operand(1));

            if (other->type() != IkiObjectType::List) {
                throw wrongKind();
            }

            const char* what = list ? "list" : deque ? "deque" : "set";
            const auto size = [&] {
                return list ? list->items().size() : deque ? deque->items().size() : set->size();
            };
            // The list of the keys was made for this operation: the program cannot change it.
            const auto& keys = static_cast<const ListObject*>(other)->items();
            const auto check = [&] {
                if (keys.size() != size()) {
                    throw changedError(what);
                }
            };
            check();

            if (keys.empty()) {
                throw error("E0509",
                            UnicodeString::fromUTF8(std::string(operation == Op::MinBy ? "minBy" : "maxBy") +
                                                    " of an empty " + what));
            }

            std::size_t best = 0;

            for (std::size_t i = 1; i < keys.size(); ++i) {
                const bool better = operation == Op::MinBy
                                        ? orderedValues(keys[i], keys[best], OpBinaryOperatorType::Less)
                                        : orderedValues(keys[best], keys[i], OpBinaryOperatorType::Less);

                if (better) {
                    best = i;
                }
            }

            check();
            result = list ? list->items()[best] : deque ? deque->items()[best] : set->entries()[best].first;
            break;
        }
        case Op::Average: {
            if (!list && !deque && !set) {
                throw wrongKind();
            }

            const auto size = list ? list->items().size() : deque ? deque->items().size() : set->size();

            if (size == 0) {
                throw error("E0509",
                            UnicodeString::fromUTF8(std::string("average of an empty ") + (list    ? "list"
                                                                                           : deque ? "deque"
                                                                                                   : "set")));
            }

            // The ints are added exactly while their sum fits.
            ikireal64_t total = 0.0;
            ikiint64_t whole = 0;

            for (std::size_t i = 0; i < size; ++i) {
                const auto item = list ? list->items()[i] : deque ? deque->items()[i] : set->entries()[i].first;

                if (item.p.data.type == ConstantType::IkiReal64) {
                    total += item.p.data.as.ikiReal64;
                    continue;
                }

                if (item.p.data.type != ConstantType::IkiInt64) {
                    throw corruptedBinary("the average of values that are not numbers");
                }

                const auto number = item.p.data.as.ikiInt64;
                constexpr auto MAX = std::numeric_limits<ikiint64_t>::max();
                constexpr auto MIN = std::numeric_limits<ikiint64_t>::min();

                if (number > 0 ? whole > MAX - number : whole < MIN - number) {
                    total += static_cast<ikireal64_t>(whole);
                    whole = 0;
                }

                whole += number;
            }

            total += static_cast<ikireal64_t>(whole);
            GarbageObjectsListType unused;
            result = createConstant(total / static_cast<ikireal64_t>(size), unused);
            break;
        }
        case Op::ToMap: {
            only(list);
            const auto made = keep(m_heap.allocate<MapObject>(IkiObjectType::Map));
            auto* target = static_cast<MapObject*>(made.p.data.as.ikiObject);
            const auto version = list->version();

            for (std::size_t i = 0; i < list->items().size(); ++i) {
                const auto& item = list->items()[i];
                const auto* pair = item.p.data.type == ConstantType::IkiObject && item.p.data.as.ikiObject &&
                                           item.p.data.as.ikiObject->type() == IkiObjectType::Tuple
                                       ? static_cast<const TupleObject*>(item.p.data.as.ikiObject)
                                       : nullptr;

                if (!pair || pair->items().size() != 2) {
                    throw corruptedBinary("`toMap` of values that are not pairs");
                }

                const auto key = pair->items()[0];
                const auto value = pair->items()[1];
                checkKey(key);
                mapSet(*target, key, value);

                if (list->version() != version) {
                    throw changedError("list");
                }
            }

            m_stack.pop_back();
            result = made;
            break;
        }
        case Op::SymmetricDifference: {
            only(set);
            auto* other = otherSet(operand(1));
            const auto made = keep(m_heap.allocate<MapObject>(IkiObjectType::Set));
            auto* target = static_cast<MapObject*>(made.p.data.as.ikiObject);
            const auto addMissing = [&](const MapObject& from, const MapObject& in) {
                const auto version = from.version();

                for (std::size_t i = 0; i < from.size(); ++i) {
                    const auto element = from.entries()[i].first;
                    const Held held(*this, element);

                    if (mapFind(in, element) < 0) {
                        mapSet(*target, element, createConstant());
                    }

                    if (from.version() != version) {
                        throw changedError("set");
                    }
                }
            };
            addMissing(*set, *other);
            addMissing(*other, *set);
            m_stack.pop_back();
            result = made;
            break;
        }
        case Op::IsSubset:
        case Op::IsDisjoint: {
            only(set);
            auto* other = otherSet(operand(1));
            const auto version = set->version();
            bool answer = operation == Op::IsDisjoint || set->size() <= other->size();

            for (std::size_t i = 0; answer && i < set->size(); ++i) {
                const auto element = set->entries()[i].first;
                answer = (mapFind(*other, element) >= 0) == (operation == Op::IsSubset);

                if (set->version() != version) {
                    throw changedError("set");
                }
            }

            result = boolConstant(answer);
            break;
        }
        case Op::Range:
        case Op::RangeLength:
            // Above.
            break;
    }

    if (grows) {
        if (const auto bytesAfter = object->memorySize(); bytesAfter > bytesBefore) {
            m_heap.grew(bytesAfter - bytesBefore, object);
        }
    }

    m_stack.erase(m_stack.begin() + static_cast<std::ptrdiff_t>(base), m_stack.end());

    if (leaves == 1) {
        m_stack.push_back(result);
    }
}
