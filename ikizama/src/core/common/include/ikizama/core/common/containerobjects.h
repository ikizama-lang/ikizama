#pragma once

// The containers as heap objects (T35): lists (also the heaps), tuples (also the variants of the enums with data), maps
// (also the sets), deques.
#include <ikizama/core/common/constant.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

// T35a: a `list<T>`. version changes with every change of the length (insertions, removals): a `for (x in list)` stops
// with an error when it changes during the loop.
class ListObject : public ikiobject
{
public:
    explicit ListObject(std::vector<Constant> items = {}) : ikiobject(IkiObjectType::List), m_items(std::move(items))
    {
    }
    // T35: a heap (IkiObjectType::Heap), its items already in the order of a heap.
    ListObject(IkiObjectType kind, std::vector<Constant> items) : ikiobject(kind), m_items(std::move(items))
    {
    }

    ~ListObject() override = default;

    [[nodiscard]] std::vector<Constant>& items()
    {
        return m_items;
    }

    [[nodiscard]] const std::vector<Constant>& items() const
    {
        return m_items;
    }

    [[nodiscard]] std::uint64_t version() const
    {
        return m_version;
    }

    void changed()
    {
        ++m_version;
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        return sizeof(*this) + m_items.capacity() * sizeof(Constant);
    }

private:
    std::vector<Constant> m_items;
    std::uint64_t m_version = 0;
};

// T62: a tuple, immutable (its elements are only replaced by tagged copies of themselves, T32b). T64: also the value of
// an enum with data: its enum (1 + its index in the enum tags of the VM, 0 for a tuple), its variant and its fields.
class TupleObject : public ikiobject
{
public:
    explicit TupleObject(std::vector<Constant> items) : ikiobject(IkiObjectType::Tuple), m_items(std::move(items))
    {
    }

    TupleObject(std::vector<Constant> items, std::uint32_t enumTag, std::uint32_t variant)
        : ikiobject(IkiObjectType::Tuple)
        , m_items(std::move(items))
        , m_enum(enumTag)
        , m_variant(variant)
    {
    }

    // T64: 0 for a tuple.
    [[nodiscard]] std::uint32_t enumTag() const
    {
        return m_enum;
    }

    [[nodiscard]] std::uint32_t variant() const
    {
        return m_variant;
    }

    [[nodiscard]] bool isVariant() const
    {
        return m_enum != 0;
    }

    ~TupleObject() override = default;

    [[nodiscard]] const std::vector<Constant>& items() const
    {
        return m_items;
    }

    [[nodiscard]] std::vector<Constant>& items()
    {
        return m_items;
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        return sizeof(*this) + m_items.capacity() * sizeof(Constant);
    }

private:
    std::vector<Constant> m_items;
    std::uint32_t m_enum = 0;
    std::uint32_t m_variant = 0;
};

// T35a: a `map<K, V>`, in the order of insertion of its keys. version changes when a key is added or removed. T34c: the
// keys are found by their hash, computed by the VM (which calls `hash` for the keys that are instances of a class), and
// told apart by the VM (which calls `equals`): the map gives the positions of the keys with a hash.
//
// T88: an entry removed leaves a hole, so that a removal does not move the others; who asks for the entries by their order
// closes the holes first (entries()). A position given by find() is valid until then: `layout` tells when they moved. The
// index is a table with open addressing, a power of 2 long, at most 3/4 full.
class MapObject : public ikiobject
{
public:
    using Entry = std::pair<Constant, Constant>;

    static constexpr std::size_t NOT_FOUND = static_cast<std::size_t>(-1);

    // Where a search has arrived in the index.
    struct Search
    {
        std::uint64_t hash;
        std::size_t bucket;
    };

    // T35: also a set (IkiObjectType::Set): its keys, with `none` values.
    explicit MapObject(IkiObjectType kind = IkiObjectType::Map) : ikiobject(kind)
    {
    }

    ~MapObject() override = default;

    [[nodiscard]] std::size_t size() const
    {
        return m_size;
    }

    // The entries in the order of insertion.
    [[nodiscard]] const std::vector<Entry>& entries() const
    {
        if (m_entries.size() != m_size) {
            closeHoles();
        }

        return m_entries;
    }

    // The i-th entry in the order of insertion (i < size()): the first one does not close the holes, a queue takes it
    // again and again.
    [[nodiscard]] const Entry& entryAt(std::size_t i) const
    {
        return i == 0 ? m_entries[m_first] : entries()[i];
    }

    // The entries and the holes, whose key and value are none (for the collector, which must not move anything).
    [[nodiscard]] const std::vector<Entry>& slots() const
    {
        return m_entries;
    }

    // The entry at a position given by next().
    [[nodiscard]] const Entry& found(std::size_t position) const
    {
        return m_entries[position];
    }

    // The positions of the keys with this hash, one at each call of next(), then NOT_FOUND.
    [[nodiscard]] Search search(std::uint64_t hash) const
    {
        const auto mixed = mix(hash);
        return {mixed, m_buckets.empty() ? 0 : bucketOf(mixed)};
    }

    [[nodiscard]] std::size_t next(Search& search) const
    {
        if (m_buckets.empty()) {
            return NOT_FOUND;
        }

        while (true) {
            const auto slot = m_buckets[search.bucket];

            if (slot == EMPTY) {
                return NOT_FOUND;
            }

            search.bucket = (search.bucket + 1) & (m_buckets.size() - 1);

            if (slot != REMOVED && m_hashes[slot] == search.hash) {
                return slot;
            }
        }
    }

    // Adds a key (not in the map) at the end.
    void add(const Constant& key, const Constant& value, std::uint64_t hash)
    {
        if (m_entries.size() > 16 && m_entries.size() > 2 * m_size) {
            closeHoles();
        }

        if ((m_usedBuckets + 1) * 4 > m_buckets.size() * 3) {
            makeIndex(m_size + 1);
        }

        const auto mixed = mix(hash);
        insert(mixed, m_entries.size());
        m_entries.emplace_back(key, value);
        m_hashes.push_back(mixed);
        ++m_size;
        ++m_version;
    }

    void setValue(std::size_t position, const Constant& value)
    {
        m_entries[position].second = value;
    }

    void removeAt(std::size_t position)
    {
        auto bucket = bucketOf(m_hashes[position]);

        while (m_buckets[bucket] != position) {
            bucket = (bucket + 1) & (m_buckets.size() - 1);
        }

        m_buckets[bucket] = REMOVED;
        m_entries[position] = Entry(createConstant(), createConstant());
        m_hashes[position] = HOLE;
        --m_size;
        ++m_version;

        if (m_size == 0) {
            forgetAll();
        }
        else {
            while (m_hashes[m_first] == HOLE) {
                ++m_first;
            }
        }
    }

    // T82: the entries of another map or set, in an empty one.
    void copyFrom(const MapObject& other)
    {
        m_entries = other.entries();
        m_hashes = other.m_hashes;
        m_buckets = other.m_buckets;
        m_usedBuckets = other.m_usedBuckets;
        m_size = other.m_size;
        m_first = 0;
        ++m_version;
    }

    // T82: removes the entries at some positions of entries() (`removed`: one flag per entry).
    void removeAll(const std::vector<bool>& removed)
    {
        closeHoles();

        for (std::size_t i = 0; i < removed.size(); ++i) {
            if (removed[i]) {
                m_hashes[i] = HOLE;
                --m_size;
            }
        }

        closeHoles();
        ++m_version;
    }

    void clear()
    {
        forgetAll();
        ++m_version;
    }

    [[nodiscard]] std::uint64_t version() const
    {
        return m_version;
    }

    // It changes when the positions do.
    [[nodiscard]] std::uint64_t layout() const
    {
        return m_layout;
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        return sizeof(*this) + m_entries.capacity() * (sizeof(Entry) + sizeof(std::uint64_t)) +
               m_buckets.capacity() * sizeof(std::uint32_t);
    }

private:
    // The slots of the index; the hash kept for a hole (the ones of the entries are odd).
    static constexpr std::uint32_t EMPTY = 0xffffffff;
    static constexpr std::uint32_t REMOVED = 0xfffffffe;
    static constexpr std::uint64_t HOLE = 0;

    // The hash of an int is its value, the one of a class whatever its author wrote: the bits are spread.
    static std::uint64_t mix(std::uint64_t hash)
    {
        hash ^= hash >> 32;
        hash *= 0x9e3779b97f4a7c15;
        return hash | 1;
    }

    [[nodiscard]] std::size_t bucketOf(std::uint64_t mixed) const
    {
        return static_cast<std::size_t>(mixed >> 32) & (m_buckets.size() - 1);
    }

    // Holes and searches can move them while the map does not change for its users: they are its way of keeping them.
    void insert(std::uint64_t mixed, std::size_t position) const
    {
        auto bucket = bucketOf(mixed);

        while (m_buckets[bucket] != EMPTY) {
            bucket = (bucket + 1) & (m_buckets.size() - 1);
        }

        m_buckets[bucket] = static_cast<std::uint32_t>(position);
        ++m_usedBuckets;
    }

    // The index made again, for `count` entries and as many to come.
    void makeIndex(std::size_t count) const
    {
        std::size_t length = 8;

        while (length < 2 * count) {
            length *= 2;
        }

        m_buckets.assign(length, EMPTY);
        m_usedBuckets = 0;

        for (std::size_t i = 0; i < m_hashes.size(); ++i) {
            if (m_hashes[i] != HOLE) {
                insert(m_hashes[i], i);
            }
        }
    }

    void closeHoles() const
    {
        std::size_t kept = 0;

        for (std::size_t i = 0; i < m_entries.size(); ++i) {
            if (m_hashes[i] != HOLE) {
                m_entries[kept] = m_entries[i];
                m_hashes[kept] = m_hashes[i];
                ++kept;
            }
        }

        m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(kept), m_entries.end());
        m_hashes.resize(kept);
        m_first = 0;
        ++m_layout;
        makeIndex(kept);
    }

    void forgetAll()
    {
        m_entries.clear();
        m_hashes.clear();
        m_buckets.clear();
        m_usedBuckets = 0;
        m_size = 0;
        m_first = 0;
        ++m_layout;
    }

    mutable std::vector<Entry> m_entries;
    mutable std::vector<std::uint64_t> m_hashes;
    mutable std::vector<std::uint32_t> m_buckets;
    mutable std::size_t m_usedBuckets = 0; // with the removed ones
    mutable std::size_t m_first = 0;       // the first entry that is not a hole
    std::size_t m_size = 0;
    std::uint64_t m_version = 0;
    mutable std::uint64_t m_layout = 0;
};

// T35: a `deque<T>`: a list that grows and shrinks at both ends.
class DequeObject : public ikiobject
{
public:
    explicit DequeObject(std::deque<Constant> items = {}) : ikiobject(IkiObjectType::Deque), m_items(std::move(items))
    {
    }

    ~DequeObject() override = default;

    [[nodiscard]] std::deque<Constant>& items()
    {
        return m_items;
    }

    [[nodiscard]] const std::deque<Constant>& items() const
    {
        return m_items;
    }

    [[nodiscard]] std::uint64_t version() const
    {
        return m_version;
    }

    void changed()
    {
        ++m_version;
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        return sizeof(*this) + m_items.size() * sizeof(Constant);
    }

private:
    std::deque<Constant> m_items;
    std::uint64_t m_version = 0;
};

} // namespace common
} // namespace core
} // namespace ikizama
