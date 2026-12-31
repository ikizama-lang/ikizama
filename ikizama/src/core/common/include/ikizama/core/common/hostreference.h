#pragma once

// T79: values of the scripts held by the data of the host, known to the GC.
//
// A `Value` of the embedding API (T45) pins its object: it is a root until the Value goes. A tree of items whose data
// pins the closures of their handlers, which capture the items, is then a cycle that never goes. The handles here are
// not roots:
// - a TracedValue is alive while an instance of the host whose data holds it is alive: its class lists it in its trace
//   function (NativeClass::trace()), which the marking of the instance calls. A cycle host ↔ script is collected;
// - a WeakValue never keeps its value alive: it reads none once the value is collected.
// Both are emptied by a collection that finds their value unreachable (before any finalizer runs), so they never refer
// to a freed object: a TracedValue that its class forgot to trace, or held by data that outlived its instance, reads
// none rather than a dangling value.
//
// The host writes a handle only through set(), copies or assignments: there T47 (the incremental GC) shades the value of
// a traced handle while a marking is in progress (a write barrier: the instance that holds the handle may already be
// traced). The handles belong to the VM of their value and to the thread that runs it (checked in Debug builds).

#include <ikizama/core/common/constant.h>

#include <cstddef>
#include <thread>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

class HostReferences;
class NativeContext;

// What TracedValue and WeakValue share: a value of a VM (none when empty), linked to the registry of its VM while it
// is an object.
class HostReference
{
public:
    // The value; none when empty or collected.
    [[nodiscard]] const Constant& get() const;
    // Whether the value is none (never set, reset, or collected).
    [[nodiscard]] bool empty() const
    {
        return m_value.p.data.type == ConstantType::IkiNone;
    }
    // The value becomes none.
    void reset();

protected:
    enum class Kind : unsigned char {
        Traced,
        Weak
    };

    explicit HostReference(Kind kind) : m_kind(kind)
    {
    }
    HostReference(const HostReference& other);
    HostReference& operator=(const HostReference& other);
    ~HostReference();

    // A value of the VM of context (an object is linked to its registry).
    void assign(NativeContext& context, const Constant& value);

private:
    friend class HostReferences;

    void assign(HostReferences* owner, const Constant& value);
    void link(HostReferences* owner);
    void unlink();

    Constant m_value = createConstant();
    HostReferences* m_owner = nullptr;
    HostReference* m_previous = nullptr;
    HostReference* m_next = nullptr;
    Kind m_kind;
};

// A value of a script held by the data of an instance of the host, alive while the instance is (traced by the trace
// function of its class). Copyable: the copy is another handle to the same value.
class TracedValue : public HostReference
{
public:
    TracedValue() : HostReference(Kind::Traced)
    {
    }
    TracedValue(NativeContext& context, const Constant& value) : HostReference(Kind::Traced)
    {
        assign(context, value);
    }

    void set(NativeContext& context, const Constant& value)
    {
        assign(context, value);
    }
};

// A value of a script that the host observes without keeping it alive: none once the value is collected. Values that
// are not objects (none, bool, int, real) and the constants of the program are never collected.
class WeakValue : public HostReference
{
public:
    WeakValue() : HostReference(Kind::Weak)
    {
    }
    WeakValue(NativeContext& context, const Constant& value) : HostReference(Kind::Weak)
    {
        assign(context, value);
    }

    void set(NativeContext& context, const Constant& value)
    {
        assign(context, value);
    }
};

// Given to the trace function of a class of the host (NativeClass::trace()): marks the traced values of the data of an
// instance as alive. Implemented by the GC.
class Tracer
{
public:
    virtual ~Tracer() = default;

    void operator()(const TracedValue& value)
    {
        mark(value.get());
    }
    // A weak value is not traced.
    void operator()(const WeakValue&) = delete;

protected:
    virtual void mark(const Constant& value) = 0;
};

// The handles of a VM whose value is an object (owned by its heap). Not thread-safe: the handles belong to the thread
// that runs the VM (thread(), updated by the VM when a run or a call from the host starts).
class HostReferences
{
public:
    HostReferences() : m_thread(std::this_thread::get_id())
    {
    }
    HostReferences(const HostReferences&) = delete;
    HostReferences& operator=(const HostReferences&) = delete;
    ~HostReferences()
    {
        detachAll();
    }

    // The handles become empty and unlinked (the VM is going: their values with it).
    void detachAll();

    // After the marking of a collection: the handles whose object is not marked become empty.
    void clearUnmarked();

    // The number of linked handles (tests).
    [[nodiscard]] std::size_t size() const
    {
        return m_size;
    }

    // The thread that runs the VM, the only one that may use its handles.
    void setThread(std::thread::id thread)
    {
        m_thread = thread;
    }
    [[nodiscard]] bool onItsThread() const
    {
        return m_thread == std::this_thread::get_id();
    }

    // T47: while a marking is in progress, the list of the gray objects of the GC (nullptr otherwise): an object written
    // in a traced handle is shaded gray there.
    void setMarking(std::vector<ikiobject*>* gray)
    {
        m_gray = gray;
    }

private:
    friend class HostReference;

    void add(HostReference* reference);
    void remove(HostReference* reference);
    // T47: the write barrier of a traced handle that gets an object.
    void written(const Constant& value)
    {
        if (m_gray) {
            auto* object = value.p.data.as.ikiObject;

            if (object->mark() == GarbageMarkType::WHITE) {
                object->markAs(GarbageMarkType::GRAY);
                m_gray->push_back(object);
            }
        }
    }

    std::vector<ikiobject*>* m_gray = nullptr;
    HostReference* m_first = nullptr;
    std::size_t m_size = 0;
    std::thread::id m_thread;
};

} // namespace common
} // namespace core
} // namespace ikizama
