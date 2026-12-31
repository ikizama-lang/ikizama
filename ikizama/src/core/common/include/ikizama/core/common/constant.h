#pragma once

#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/string.h>

#include <algorithm>
#include <array>
#include <iostream>
#include <cassert>
#include <vector>
#include <utility>
#include <functional>
#include <cstdint>
#include <unordered_map>
#include <cstddef>
#include <cstring>
#include <deque>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <type_traits>

#ifdef __GNUC__
#define PACK_START
#define PACK_STOP
#define PACK_END __attribute__((__packed__, aligned(1)))
#endif

#ifdef _MSC_VER
#define PACK_START __pragma(pack(push, 1))
#define PACK_STOP __pragma(pack(pop))
#define PACK_END
#endif

namespace ikizama {
namespace core {
namespace common {

class ikiobject;
class Function;
class NativeClass;
class NativeContext;

// A list of heap objects that owns them: the objects are deleted when they are removed from the list (clear(),
// sweep()) or when the list is destroyed. Chunks use one for their constants, the VM heap for the objects
// allocated at run time.
class GarbageObjectsList
{
public:
    GarbageObjectsList() = default;
    // permanent: the objects of a constant pool, never collected; they are marked once when added (T45: the GC of a
    // VM never writes them, so a program can run in several VMs and threads at once).
    explicit GarbageObjectsList(bool permanent) : m_permanent(permanent)
    {
    }
    GarbageObjectsList(const GarbageObjectsList&) = delete;
    GarbageObjectsList& operator=(const GarbageObjectsList&) = delete;
    GarbageObjectsList(GarbageObjectsList&& other) noexcept
        : m_objects(std::move(other.m_objects))
        , m_bytes(other.m_bytes)
        , m_permanent(other.m_permanent)
    {
        other.m_objects.clear();
        other.m_bytes = 0;
    }
    GarbageObjectsList& operator=(GarbageObjectsList&& other) noexcept
    {
        if (this != &other) {
            clear();
            m_objects = std::move(other.m_objects);
            m_bytes = other.m_bytes;
            other.m_objects.clear();
            other.m_bytes = 0;
        }

        return *this;
    }

    inline ~GarbageObjectsList();

    // Defined after ikiobject (it counts the memory of the object).
    inline void push_back(ikiobject* object);

    // Approximate number of bytes of the objects of the list (ikiobject::memorySize(), when they were added): the
    // memory limit of the VM (T45).
    [[nodiscard]] std::size_t bytes() const
    {
        return m_bytes;
    }

    [[nodiscard]] std::size_t size() const
    {
        return m_objects.size();
    }

    [[nodiscard]] bool empty() const
    {
        return m_objects.empty();
    }

    // T94: the objects added since the list had this size, as long as no sweep has gone on meanwhile (one may be waiting:
    // the objects added while it lasts are at the end).
    [[nodiscard]] std::span<ikiobject* const> since(std::size_t size) const
    {
        return std::span(m_objects).subspan(std::min(size, m_objects.size()));
    }

    // Not while a sweep is in progress (T47: the swept part of the list is being compacted).
    [[nodiscard]] std::vector<ikiobject*>::const_iterator begin() const
    {
        assert(!m_sweeping && "the objects of a list iterated during a sweep");
        return m_objects.begin();
    }

    [[nodiscard]] std::vector<ikiobject*>::const_iterator end() const
    {
        return m_objects.end();
    }

    // T47: an object of the list grew (a container whose items were added): its bytes are counted until the next sweep
    // measures the object again.
    void grew(std::size_t bytes)
    {
        m_bytes += bytes;
    }

    // Deletes every object.
    inline void clear();

    // Deletes the objects for which isGarbage returns true; returns how many were deleted.
    template <typename Predicate>
    std::size_t sweep(Predicate isGarbage);

    // T47: an incremental sweep. beginSweep() fixes the objects to visit (the ones in the list now; the objects added
    // meanwhile are not visited), sweepSome() visits up to count of them (deleting the garbage, compacting the list) and
    // returns whether the sweep is over; freed() is the number deleted by the sweep. While a sweep runs, objects may be
    // added but the list may not be iterated.
    void beginSweep()
    {
        assert(!m_sweeping);
        m_sweeping = true;
        m_sweepRead = 0;
        m_sweepWrite = 0;
        m_sweepEnd = m_objects.size();
        m_sweptBytes = 0;
        m_bytesAtSweep = m_bytes;
        m_freed = 0;
    }

    template <typename Predicate>
    bool sweepSome(std::size_t count, Predicate isGarbage);

    [[nodiscard]] bool sweeping() const
    {
        return m_sweeping;
    }

    [[nodiscard]] std::size_t freed() const
    {
        return m_freed;
    }

private:
    std::vector<ikiobject*> m_objects;
    std::size_t m_bytes = 0;
    bool m_permanent = false;
    bool m_sweeping = false;
    // T47: the incremental sweep: the next object to visit, where the next survivor goes, the end of the objects to
    // visit, the bytes of the survivors, the bytes when it began (the ones added since are kept), the objects deleted.
    std::size_t m_sweepRead = 0;
    std::size_t m_sweepWrite = 0;
    std::size_t m_sweepEnd = 0;
    std::size_t m_sweptBytes = 0;
    std::size_t m_bytesAtSweep = 0;
    std::size_t m_freed = 0;
};

typedef GarbageObjectsList GarbageObjectsListType;

// T47: the colors of the incremental marking: white (not reached yet: garbage at the end of the marking), gray (reached,
// its references not traced yet), black (reached and traced). The objects of the constant pools are always black.
enum class GarbageMarkType : unsigned char {
    WHITE,
    GRAY,
    BLACK
};

enum class ConstantType : ikibyte_t {
    IkiNone,
    IkiBool,
    IkiInt64,
    IkiReal64,
    IkiObject
};

enum class IkiObjectType : ikibyte_t {
    None,
    RawString,
    UnicodeString,
    Function,
    Closure,
    Upvalue,
    // A function implemented in C++ (T27, native.h).
    NativeFunction,
    // T34a: the description of a class (a constant), an instance, a method bound to its instance, an instance of a
    // class of the host (native.h).
    Class,
    Instance,
    BoundMethod,
    HostInstance,
    // T35a: `list<T>` and `map<K, V>`.
    List,
    Map,
    // T42: an `error` value.
    Error,
    // T34: a class at run time: its descriptor and its table of methods (closures), made once by NewClass.
    ClassObject,
    // T62: a tuple, immutable.
    Tuple,
    // T35: `set<T>` (a MapObject with its keys only), `deque<T>` (a DequeObject), `heap<T>` (a ListObject whose items are
    // a binary heap, the smallest first).
    Set,
    Deque,
    Heap,
    // T43: a `generator<T>` (GeneratorObject).
    Generator,
    // T65: a `bytes` value: an ikiobjectImpl<RawString> like a string (its bytes, any value), immutable.
    Bytes
};

// A value of the VM: a type tag and an 8-byte payload. Not packed: the payload is naturally aligned, so taking a
// reference to it is well defined.
class Constant
{
    friend constexpr Constant createConstant();

    template <typename T>
    friend constexpr Constant createConstant(T, GarbageObjectsListType&, IkiObjectType);

    friend constexpr Constant createConstant(ikibool_t, GarbageObjectsListType&);
    friend constexpr Constant createConstant(int, GarbageObjectsListType&);
    friend constexpr Constant createConstant(unsigned int, GarbageObjectsListType&);
    friend constexpr Constant createConstant(short, GarbageObjectsListType&);
    friend constexpr Constant createConstant(unsigned short, GarbageObjectsListType&);
    friend constexpr Constant createConstant(unsigned long, GarbageObjectsListType&);
    friend constexpr Constant createConstant(ikiint64_t, GarbageObjectsListType&);
    friend constexpr Constant createConstant(ikireal64_t, GarbageObjectsListType&);

    constexpr Constant()
    {
        p.data.as.ikiInt64 = 0;
        p.data.type = ConstantType::IkiNone;
    }

public:
    // T38: trivially copyable (a copy is two words): the stack of the VM moves values with plain copies.
    constexpr Constant(const Constant& other) = default;
    constexpr Constant& operator=(const Constant& other) = default;
    constexpr ~Constant() = default;

    struct _p_
    {
        struct _data_
        {
            ConstantType type;
            // T32b: of an int, the enum whose value it is (1 + its index in the table of the VM), 0 for an int; in the
            // padding before the payload, so a value stays 16 bytes. Kept by the copies, never compared.
            std::uint32_t tag = 0;
            union {
                ikiobject* ikiObject;
                ikibool_t ikiBool;
                ikiint64_t ikiInt64;
                ikireal64_t ikiReal64;
            } as;
        } data;
    } p;
};

// Recycles the memory of the objects, one pool per thread (T45: VMs of different threads share nothing). An object may
// be freed by another thread than the one that allocated it: its memory then goes to the pool of that thread.
class IkiObjectPool
{
public:
    IkiObjectPool() = default;
    IkiObjectPool(const IkiObjectPool&) = delete;
    IkiObjectPool& operator=(const IkiObjectPool&) = delete;

    ~IkiObjectPool()
    {
        alive() = false;

        for (void* head : m_free) {
            while (head) {
                void* next = *static_cast<void**>(head);
                ::operator delete(head);
                head = next;
            }
        }
    }

    // T40: the blocks of up to MAX_POOLED bytes are recycled, one free list per multiple of 8 bytes; bigger ones come
    // from the system. T91: with AddressSanitizer none is: it sees the use of an object already freed only when its block
    // went back to the system.
    static constexpr std::size_t MAX_POOLED = IKIZAMA_ADDRESS_SANITIZER ? 0 : 512;

    void* allocate(std::size_t size)
    {
        if (size <= MAX_POOLED) {
            if (void*& head = m_free[bucketOf(size)]; head) {
                void* p = head;
                head = *static_cast<void**>(p);
                return p;
            }

            return ::operator new(roundedSize(size));
        }

        return ::operator new(size);
    }

    // False after the pool of the thread was destroyed (objects freed at the end of the thread or of the program, after
    // the pool: they go back to the system). A trivially destructible flag, valid until the end of the thread.
    static bool& alive()
    {
        thread_local bool value = true;
        return value;
    }

    void deallocate(void* p, std::size_t size) noexcept
    {
        if (size <= MAX_POOLED) {
            void*& head = m_free[bucketOf(size)];
            *static_cast<void**>(p) = head;
            head = p;
        }
        else {
            ::operator delete(p);
        }
    }

    // The memory of an object, through the pool of the thread while it is alive.
    static void* allocateObject(std::size_t size)
    {
        return alive() ? pool().allocate(size) : ::operator new(roundedSize(size));
    }

    static void deallocateObject(void* p, std::size_t size) noexcept
    {
        if (!p) {
            return;
        }

        if (alive()) {
            pool().deallocate(p, size);
        }
        else {
            ::operator delete(p);
        }
    }

private:
    static IkiObjectPool& pool()
    {
        thread_local IkiObjectPool value;
        return value;
    }

    static constexpr std::size_t bucketOf(std::size_t size)
    {
        return (size + 7) / 8;
    }

    // A block of a bucket is big enough for every size of the bucket.
    static constexpr std::size_t roundedSize(std::size_t size)
    {
        return std::max<std::size_t>((size + 7) / 8 * 8, sizeof(void*));
    }

    void* m_free[MAX_POOLED / 8 + 1] = {};
};

class ikiobject
{
    friend class Constant;

public:
    constexpr ikiobject(IkiObjectType type) noexcept : m_ikiObjectType(type)
    {
    }

    constexpr virtual ~ikiobject() = default;

    static void* operator new(std::size_t size)
    {
        return IkiObjectPool::allocateObject(size);
    }

    static void operator delete(void* ptr, std::size_t size) noexcept
    {
        IkiObjectPool::deallocateObject(ptr, size);
    }

    // Approximate number of bytes used by the object, for the memory limit of the VM (T45).
    [[nodiscard]] virtual std::size_t memorySize() const
    {
        return sizeof(ikiobject);
    }

    constexpr void markAs(GarbageMarkType mark)
    {
        m_garbageMark = mark;
    }

    constexpr GarbageMarkType mark() const
    {
        return m_garbageMark;
    }

    constexpr IkiObjectType type() const
    {
        return m_ikiObjectType;
    }

    constexpr const ::ikizama::core::common::RawString* toRawStringPtr() const;
    inline const std::shared_ptr<::ikizama::core::common::Function>* toFunctionPtr() const;
    inline const class Closure* toClosure() const;
    inline class Closure* toClosure();
    inline const class Upvalue* toUpvalue() const;
    inline class Upvalue* toUpvalue();

protected:
    constexpr ikiobject() noexcept = default;
    constexpr ikiobject(const ikiobject& other) noexcept = delete;

    IkiObjectType m_ikiObjectType = IkiObjectType::None;
    GarbageMarkType m_garbageMark = GarbageMarkType::WHITE;

public:
    // T94: the profile of the memory wants to know when it is freed (Heap::setWatch()).
    bool m_watched = false;
    // T32b: of a list, a map or a function value, its type when it went into a union that has other members of its kind
    // (1 + its index in the table of the VM; 0: not known), so that `is` and `typeof` tell them apart.
    std::uint32_t m_typeTag = 0;
};

template <typename T>
class ikiobjectImpl : public ikiobject
{
public:
    constexpr ikiobjectImpl(const ikiobjectImpl& other) = delete;

    constexpr ikiobjectImpl(const T& ref, IkiObjectType type) noexcept : ikiobject(type), m_value(ref)
    {
    }

    constexpr ikiobjectImpl(T&& ref, IkiObjectType type) noexcept : ikiobject(type), m_value(std::move(ref))
    {
    }

    constexpr virtual ~ikiobjectImpl() override = default;

    constexpr const T* value() const
    {
        return &m_value;
    }

    // T53b: a function constant made to refer to the function of the running program that it replaces (Vm::reload()).
    constexpr T* mutableValue()
    {
        return &m_value;
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        if constexpr (std::is_same_v<T, ::ikizama::core::common::RawString>) {
            return sizeof(*this) + m_value.capacity();
        }
        else {
            return sizeof(*this);
        }
    }

protected:
    T m_value{};
};

constexpr const ::ikizama::core::common::RawString* ikiobject::toRawStringPtr() const
{
    return static_cast<const ::ikizama::core::common::ikiobjectImpl<::ikizama::core::common::RawString>*>(this)
        ->value();
}

inline const std::shared_ptr<::ikizama::core::common::Function>* ikiobject::toFunctionPtr() const
{
    return static_cast<
               const ::ikizama::core::common::ikiobjectImpl<std::shared_ptr<::ikizama::core::common::Function>>*>(this)
        ->value();
}

constexpr Constant createConstant();

// An upvalue is a captured variable. While the enclosing frame is alive the upvalue is
// "open" and refers to a slot on the value stack by absolute index. When the frame is torn
// down the upvalue is "closed": the value is copied into the upvalue and owned by it.
// T43: an open upvalue of the frame of a generator that is suspended is "parked": it refers to a slot of the frame saved
// in the generator (by index from the base of the frame), until the generator runs again (open again, on the stack) or
// ends (closed).
class Upvalue : public ikiobject
{
public:
    explicit Upvalue(ikisize_t stackIndex)
        : ikiobject(IkiObjectType::Upvalue)
        , m_stackIndex(stackIndex)
        , m_closedValue(createConstant())
        , m_closed(false)
    {
    }

    ~Upvalue() override = default;

    ikisize_t stackIndex() const
    {
        return m_stackIndex;
    }

    bool isClosed() const
    {
        return m_closed;
    }

    // T43: the generator whose saved frame holds the variable (nullptr when it is open on the stack, or closed).
    [[nodiscard]] class GeneratorObject* parkedIn() const
    {
        return m_parkedIn;
    }

    void park(class GeneratorObject* generator, ikisize_t slot)
    {
        m_parkedIn = generator;
        m_stackIndex = slot;
    }

    void unpark(ikisize_t stackIndex)
    {
        m_parkedIn = nullptr;
        m_stackIndex = stackIndex;
    }

    const Constant& closedValue() const
    {
        return m_closedValue;
    }

    void setClosedValue(const Constant& value)
    {
        m_closedValue = value;
    }

    void close(const Constant& value)
    {
        m_closedValue = value;
        m_closed = true;
        m_parkedIn = nullptr;
    }

private:
    ikisize_t m_stackIndex;
    Constant m_closedValue;
    bool m_closed;
    class GeneratorObject* m_parkedIn = nullptr;
};

// A closure is a runtime instance of a function together with the upvalues it captured.
class Closure : public ikiobject
{
public:
    explicit Closure(const std::shared_ptr<::ikizama::core::common::Function>& function)
        : ikiobject(IkiObjectType::Closure)
        , m_function(function)
    {
    }

    ~Closure() override = default;

    const std::shared_ptr<::ikizama::core::common::Function>& function() const
    {
        return m_function;
    }

    std::vector<Upvalue*>& upvalues()
    {
        return m_upvalues;
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        return sizeof(*this) + m_upvalues.capacity() * sizeof(Upvalue*);
    }

    const std::vector<Upvalue*>& upvalues() const
    {
        return m_upvalues;
    }

private:
    std::shared_ptr<::ikizama::core::common::Function> m_function;
    std::vector<Upvalue*> m_upvalues;
};

// T34c: the methods that the VM calls for the constraints of a class (`==`, `<`, the keys of the maps, `$"{x}"`):
// their indexes in the table of the class, -1 when the class does not have the constraint; the unique name of the class
// of the `other` of `equals` and `compare` (an instance of another class is never passed to them).
struct ClassContracts
{
    std::int32_t equals = -1;
    std::int32_t compare = -1;
    std::int32_t hash = -1;
    std::int32_t toString = -1;
    RawString equalsOther;
    RawString compareOther;
    // T34d: the method of each operator (add, subtract, multiply, divide, remainder, negate: TypeConstraint::Add and
    // after) that takes an instance of the class and returns one, called for a type parameter (`'T + 'T`); the unique name
    // of the class of its operand (empty for `negate`).
    std::array<std::int32_t, 6> operators{-1, -1, -1, -1, -1, -1};
    std::array<RawString, 6> operatorOther;

    bool operator==(const ClassContracts& other) const = default;
};

// The description of a class (T34a), a constant of the chunk that declares it: what NewClass needs. T34: also the
// unique names of its base classes (for `is`) and the names of the methods of its table, in the order of their indexes.
// T34c: and its contracts.
class ClassDescriptor : public ikiobject
{
public:
    ClassDescriptor(RawString id,
                    RawString name,
                    std::vector<RawString> fields,
                    std::vector<RawString> ancestors = {},
                    std::vector<RawString> methods = {},
                    ClassContracts contracts = {})
        : ikiobject(IkiObjectType::Class)
        , m_id(std::move(id))
        , m_name(std::move(name))
        , m_fields(std::move(fields))
        , m_ancestors(std::move(ancestors))
        , m_methods(std::move(methods))
        , m_contracts(std::move(contracts))
    {
    }

    [[nodiscard]] const ClassContracts& contracts() const
    {
        return m_contracts;
    }

    ~ClassDescriptor() override = default;

    // The unique name of the class (Type::classId()).
    [[nodiscard]] const RawString& id() const
    {
        return m_id;
    }

    // The name for the messages (Type::className()).
    [[nodiscard]] const RawString& name() const
    {
        return m_name;
    }

    // The names of the fields, in the order of their indexes (the fields of the base classes first).
    [[nodiscard]] const std::vector<RawString>& fields() const
    {
        return m_fields;
    }

    // T34: the unique names of the base classes, the nearest first.
    [[nodiscard]] const std::vector<RawString>& ancestors() const
    {
        return m_ancestors;
    }

    // T34: the names of the methods of the table, in the order of their indexes.
    [[nodiscard]] const std::vector<RawString>& methods() const
    {
        return m_methods;
    }

    // T34: whether this is the class `id` or one of its subclasses.
    [[nodiscard]] bool isOrDerivesFrom(const RawString& id) const
    {
        return m_id == id || std::find(m_ancestors.begin(), m_ancestors.end(), id) != m_ancestors.end();
    }

    // T35b: the signatures of the type parameters of a generic class (`'T`), and of its base classes with their type
    // arguments written with them (`$1::Box<'T>`, in the order of ancestors()); both empty when neither the class nor
    // its base classes are generic. The VM reads in them the type arguments of the base classes of an instance.
    void setGenerics(std::vector<RawString> typeParameters, std::vector<RawString> ancestorTypes)
    {
        m_typeParameters = std::move(typeParameters);
        m_ancestorTypes = std::move(ancestorTypes);
    }

    [[nodiscard]] const std::vector<RawString>& typeParameters() const
    {
        return m_typeParameters;
    }

    [[nodiscard]] const std::vector<RawString>& ancestorTypes() const
    {
        return m_ancestorTypes;
    }

    // T78c: the class of the host that the class extends (the nearest of its ancestors that is one), or nullptr. Its
    // instances then hold the data of the host in their first field (`$host`, a HostInstance made by `super.init(...)`).
    // Set by the compiler and by the reader of a .ikb (from the ancestors, with its registry).
    void setHostClass(const NativeClass* klass)
    {
        m_hostClass = klass;
    }

    [[nodiscard]] const NativeClass* hostClass() const
    {
        return m_hostClass;
    }

private:
    RawString m_id;
    RawString m_name;
    std::vector<RawString> m_fields;
    std::vector<RawString> m_ancestors;
    std::vector<RawString> m_methods;
    ClassContracts m_contracts;
    std::vector<RawString> m_typeParameters;
    std::vector<RawString> m_ancestorTypes;
    const NativeClass* m_hostClass = nullptr;
};

// T34: a class at run time, made by NewClass: its descriptor (a constant) and the functions of its methods (closures,
// or functions of a library), in the order of ClassDescriptor::methods(). A method call on an instance takes the
// function from the class of the instance (dynamic dispatch).
class ClassObject : public ikiobject
{
public:
    ClassObject(const ClassDescriptor* descriptor, std::vector<Constant> methods)
        : ikiobject(IkiObjectType::ClassObject)
        , m_descriptor(descriptor)
        , m_methods(std::move(methods))
    {
    }

    ~ClassObject() override = default;

    [[nodiscard]] const ClassDescriptor* descriptor() const
    {
        return m_descriptor;
    }

    [[nodiscard]] const std::vector<Constant>& methods() const
    {
        return m_methods;
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        return sizeof(*this) + m_methods.capacity() * sizeof(Constant);
    }

private:
    const ClassDescriptor* m_descriptor;
    std::vector<Constant> m_methods;
};

// An instance of a class of the program (T34a): its fields, all `none` when it is created (the constructor assigns
// them). T34: it refers to the class object of its class, for the calls of its methods.
class Instance : public ikiobject
{
public:
    // T40: the fields follow the object in the same block (one allocation per instance), the size of the block before it
    // (for operator delete).
    [[nodiscard]] static Instance* create(const ClassObject* klass)
    {
        const auto count = klass->descriptor()->fields().size();
        const auto size = HEADER + sizeof(Instance) + count * sizeof(Constant);
        auto* block = static_cast<std::byte*>(IkiObjectPool::allocateObject(size));
        ::new (block) std::size_t(size);
        return ::new (block + HEADER) Instance(klass, count);
    }

    static void operator delete(void* ptr) noexcept
    {
        if (ptr) {
            auto* block = static_cast<std::byte*>(ptr) - HEADER;
            IkiObjectPool::deallocateObject(block, *std::launder(reinterpret_cast<std::size_t*>(block)));
        }
    }

    ~Instance() override = default;

    [[nodiscard]] const ClassDescriptor* klass() const
    {
        return m_class->descriptor();
    }

    [[nodiscard]] const ClassObject* classObject() const
    {
        return m_class;
    }

    [[nodiscard]] std::span<Constant> fields()
    {
        return {data(), m_count};
    }

    [[nodiscard]] std::span<const Constant> fields() const
    {
        return {data(), m_count};
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        return HEADER + sizeof(*this) + m_count * sizeof(Constant);
    }

private:
    static constexpr std::size_t HEADER = sizeof(std::size_t);

    Instance(const ClassObject* klass, std::size_t count)
        : ikiobject(IkiObjectType::Instance)
        , m_class(klass)
        , m_count(count)
    {
        std::uninitialized_fill_n(data(), count, createConstant());
    }

    [[nodiscard]] Constant* data()
    {
        return std::launder(reinterpret_cast<Constant*>(reinterpret_cast<std::byte*>(this) + sizeof(Instance)));
    }

    [[nodiscard]] const Constant* data() const
    {
        return std::launder(
            reinterpret_cast<const Constant*>(reinterpret_cast<const std::byte*>(this) + sizeof(Instance)));
    }

    const ClassObject* m_class;
    std::size_t m_count;
};

static_assert(sizeof(Instance) % alignof(Constant) == 0 && alignof(Instance) <= sizeof(std::size_t));

// A method used as a value (T34a, `var f = p.length;`): the method (a closure or a native function, whose first
// parameter is the instance) and the instance. Calling it calls the method with the instance first.
class BoundMethod : public ikiobject
{
public:
    BoundMethod(const Constant& method, const Constant& receiver)
        : ikiobject(IkiObjectType::BoundMethod)
        , m_method(method)
        , m_receiver(receiver)
    {
    }

    ~BoundMethod() override = default;

    [[nodiscard]] const Constant& method() const
    {
        return m_method;
    }

    [[nodiscard]] const Constant& receiver() const
    {
        return m_receiver;
    }

private:
    Constant m_method;
    Constant m_receiver;
};

// T42: an `error` value: made by `error(message, code)`, or a runtime error caught by `catch`. Its code is a catalog
// code for the errors of the VM ("E0500"), "E0513" for a panic, the one given by the program, or "". trace is the stack
// trace as text, one frame per line, innermost first. origin is what `panic(e)` raises again: the runtime error with
// its positions (a VirtualMachineException of the VM, which common does not know).
class ErrorObject : public ikiobject
{
public:
    ErrorObject(RawString code, RawString message, RawString trace, std::shared_ptr<const std::exception> origin)
        : ikiobject(IkiObjectType::Error)
        , m_code(std::move(code))
        , m_message(std::move(message))
        , m_trace(std::move(trace))
        , m_origin(std::move(origin))
    {
    }

    ~ErrorObject() override = default;

    [[nodiscard]] const RawString& code() const
    {
        return m_code;
    }

    [[nodiscard]] const RawString& message() const
    {
        return m_message;
    }

    [[nodiscard]] const RawString& trace() const
    {
        return m_trace;
    }

    [[nodiscard]] const std::shared_ptr<const std::exception>& origin() const
    {
        return m_origin;
    }

    [[nodiscard]] std::size_t memorySize() const override
    {
        return sizeof(*this) + m_code.capacity() + m_message.capacity() + m_trace.capacity();
    }

private:
    RawString m_code;
    RawString m_message;
    RawString m_trace;
    std::shared_ptr<const std::exception> m_origin;
};

// T43: a `generator<T>`. A generator function (Kind::Frame) runs one frame at a time: its slots (the arguments, the
// variables, the temporaries), the next instruction, the handlers of its `try` statements and its open upvalues are kept
// here while it is suspended at a `yield`, and put back on the stack of the VM when it runs again. `map`, `filter` and
// `take` make generators over another one (source), lazily. The VM resumes them (virtualmachine.cpp).
class GeneratorObject : public ikiobject
{
public:
    enum class Kind : std::uint8_t {
        Frame,
        Map,
        Filter,
        Take,
        // T82.
        Drop,
        TakeWhile,
        // T82: the values come from a function of the host (NativeContext::makeGenerator()).
        Native
    };
    enum class State : std::uint8_t {
        Suspended,
        Running,
        Done
    };
    // A handler registered by the frame: its first instruction and the stack height, from the base of the frame.
    struct SavedHandler
    {
        const ikibyte_t* ip;
        ikisize_t stackHeight;
    };

    explicit GeneratorObject(Kind kind) : ikiobject(IkiObjectType::Generator), m_kind(kind)
    {
    }

    ~GeneratorObject() override = default;

    [[nodiscard]] Kind kind() const
    {
        return m_kind;
    }

    State state = State::Suspended;
    // The value of the last `yield` (or of the function of `map`) not taken by `next()` yet.
    bool hasValue = false;
    Constant value = createConstant();

    // Kind::Frame: the closure of the generator function (the callee slot of its frame), the slots of the frame, the
    // instruction where it goes on, the one where it goes when it is closed (the `finally` blocks around the `yield`,
    // nullptr: none), whether it is being closed, its handlers and its parked upvalues.
    Closure* closure = nullptr;
    std::vector<Constant> frame;
    const ikibyte_t* ip = nullptr;
    const ikibyte_t* closeIp = nullptr;
    bool closing = false;
    std::vector<SavedHandler> handlers;
    std::vector<Upvalue*> parked;
    // T53b: the function whose code the frame runs, when it is not the one of the closure any more (the closure's
    // function was given new code while the generator was started: the generator goes on with the old one).
    const ::ikizama::core::common::Function* code = nullptr;

    // Map, Filter, Take: the generator they read, the function, the number of values still to give. T82: for Drop the
    // number of values still to leave out, for TakeWhile 0 once its function returned false.
    GeneratorObject* source = nullptr;
    Constant function = createConstant();
    ikiint64_t remaining = 0;

    // T82: Native: gives the next value, nullopt at the end; released when the generator ends.
    std::function<std::optional<Constant>(NativeContext&)> next;

    [[nodiscard]] std::size_t memorySize() const override
    {
        return sizeof(*this) + frame.capacity() * sizeof(Constant) + handlers.capacity() * sizeof(SavedHandler) +
               parked.capacity() * sizeof(Upvalue*);
    }

private:
    Kind m_kind;
};

inline const Closure* ikiobject::toClosure() const
{
    return static_cast<const Closure*>(this);
}

inline Closure* ikiobject::toClosure()
{
    return static_cast<Closure*>(this);
}

inline const Upvalue* ikiobject::toUpvalue() const
{
    return static_cast<const Upvalue*>(this);
}

inline Upvalue* ikiobject::toUpvalue()
{
    return static_cast<Upvalue*>(this);
}

GarbageObjectsList::~GarbageObjectsList()
{
    clear();
}

void GarbageObjectsList::push_back(ikiobject* object)
{
    if (m_permanent) {
        object->markAs(GarbageMarkType::BLACK);
    }

    m_objects.push_back(object);
    m_bytes += object->memorySize();
}

void GarbageObjectsList::clear()
{
    if (m_sweeping) {
        // The slots between the survivors and the next object to visit were moved or deleted.
        m_objects.erase(m_objects.begin() + static_cast<std::ptrdiff_t>(m_sweepWrite),
                        m_objects.begin() + static_cast<std::ptrdiff_t>(m_sweepRead));
        m_sweeping = false;
    }

    for (auto* object : m_objects) {
        delete object;
    }

    m_objects.clear();
    m_bytes = 0;
}

template <typename Predicate>
std::size_t GarbageObjectsList::sweep(Predicate isGarbage)
{
    beginSweep();
    sweepSome(m_sweepEnd, isGarbage);
    return m_freed;
}

template <typename Predicate>
bool GarbageObjectsList::sweepSome(std::size_t count, Predicate isGarbage)
{
    assert(m_sweeping);

    for (; count > 0 && m_sweepRead < m_sweepEnd; --count) {
        auto* object = m_objects[m_sweepRead++];

        if (isGarbage(object)) {
            delete object;
            ++m_freed;
        }
        else {
            m_sweptBytes += object->memorySize();
            m_objects[m_sweepWrite++] = object;
        }
    }

    if (m_sweepRead < m_sweepEnd) {
        return false;
    }

    // The objects added during the sweep follow the survivors.
    m_objects.erase(m_objects.begin() + static_cast<std::ptrdiff_t>(m_sweepWrite),
                    m_objects.begin() + static_cast<std::ptrdiff_t>(m_sweepEnd));
    m_bytes = m_sweptBytes + (m_bytes - m_bytesAtSweep);
    m_sweeping = false;
    return true;
}

inline void clearGargabeObjectsList(GarbageObjectsListType& objects)
{
    objects.clear();
}

static_assert(std::is_trivially_copyable_v<Constant>);
static_assert(sizeof(Constant) == 16);

// Same type and same payload bits (every createConstant() zeroes the whole payload first).
inline bool operator==(const Constant& c0, const Constant& c1)
{
    return c0.p.data.type == c1.p.data.type && std::memcmp(&c0.p.data.as, &c1.p.data.as, sizeof(c0.p.data.as)) == 0;
}

inline bool operator!=(const Constant& c0, const Constant& c1)
{
    return !(c0 == c1);
}

constexpr Constant createConstant()
{
    Constant c;
    c.p.data.type = ConstantType::IkiNone;
    c.p.data.as.ikiInt64 = 0;
    return c;
}

template <typename T>
constexpr Constant createConstant(T v, GarbageObjectsListType& objects, IkiObjectType type)
{
    Constant c;
    c.p.data.type = ConstantType::IkiObject;
    c.p.data.as.ikiObject = new ikiobjectImpl<T>(std::move(v), type);
    objects.push_back(c.p.data.as.ikiObject);
    return c;
}

constexpr Constant createConstant(ikibool_t v, GarbageObjectsListType&)
{
    Constant c;
    c.p.data.type = ConstantType::IkiBool;
    c.p.data.as.ikiBool = v;
    return c;
}

constexpr Constant createConstant(int v, GarbageObjectsListType&)
{
    Constant c;
    c.p.data.type = ConstantType::IkiInt64;
    c.p.data.as.ikiInt64 = v;
    return c;
}

constexpr Constant createConstant(unsigned int v, GarbageObjectsListType&)
{
    Constant c;
    c.p.data.type = ConstantType::IkiInt64;
    c.p.data.as.ikiInt64 = v;
    return c;
}

constexpr Constant createConstant(short v, GarbageObjectsListType&)
{
    Constant c;
    c.p.data.type = ConstantType::IkiInt64;
    c.p.data.as.ikiInt64 = v;
    return c;
}

constexpr Constant createConstant(unsigned short v, GarbageObjectsListType&)
{
    Constant c;
    c.p.data.type = ConstantType::IkiInt64;
    c.p.data.as.ikiInt64 = v;
    return c;
}

constexpr Constant createConstant(unsigned long v, GarbageObjectsListType&)
{
    Constant c;
    c.p.data.type = ConstantType::IkiInt64;
    c.p.data.as.ikiInt64 = v;
    return c;
}

constexpr Constant createConstant(ikiint64_t v, GarbageObjectsListType&)
{
    Constant c;
    c.p.data.type = ConstantType::IkiInt64;
    c.p.data.as.ikiInt64 = v;
    return c;
}

// Unsigned 64-bit values cannot be represented losslessly: reject them at compile time.
Constant createConstant(unsigned long long, GarbageObjectsListType&) = delete;

constexpr Constant createConstant(ikireal64_t v, GarbageObjectsListType&)
{
    Constant c;
    c.p.data.type = ConstantType::IkiReal64;
    c.p.data.as.ikiReal64 = v;
    return c;
}

} // namespace common
} // namespace core
} // namespace ikizama

std::ostream& operator<<(std::ostream& os, const ::ikizama::core::common::Constant& obj);
