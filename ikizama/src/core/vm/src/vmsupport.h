#pragma once

// What the files of the virtual machine share (T92).
#include "profiler.h"

#include <ikizama/core/common/constantoperation.h>
#include <ikizama/core/vm/heap.h>
#include <ikizama/core/vm/virtualmachine.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::core::vm {

using namespace common;

// A value that refers to an object.
inline Constant objectConstant(ikiobject* object)
{
    Constant c = createConstant();
    c.p.data.type = ConstantType::IkiObject;
    c.p.data.as.ikiObject = object;
    return c;
}

inline Constant intConstant(ikiint64_t value)
{
    GarbageObjectsListType unused;
    return createConstant(value, unused);
}

inline Constant boolConstant(bool value)
{
    GarbageObjectsListType unused;
    return createConstant(static_cast<ikibool_t>(value), unused);
}

// Code of an error reported by the constant operations (division by zero, integer overflow, shift out of range).
inline const char* arithmeticErrorCode(const RawString& error)
{
    return constantoperation::errorCode(error);
}

// T79: a finalizer of the host (inside a collection) cannot use the VM.
inline void checkNotCollecting(const Heap& heap, const char* what)
{
    if (heap.collecting()) {
        throw std::logic_error(std::string(what) + " during a garbage collection (from a finalizer of the host)");
    }
}

// T91: keeps some values alive, whatever the program does, while it is in scope: `equals`, `compare`, `hash` and the
// functions given to the generators may take a value out of the container it came from, or give another one to the
// parameter that held it, and then collect.
class VirtualMachine::Held
{
public:
    Held(VirtualMachine& vm, const Constant& value) : m_values(vm.m_held), m_first(vm.m_held.size())
    {
        m_values.push_back(value);
    }

    Held(VirtualMachine& vm, const Constant& a, const Constant& b) : Held(vm, a)
    {
        m_values.push_back(b);
    }

    ~Held()
    {
        m_values.resize(m_first, createConstant());
    }

    Held(const Held&) = delete;
    Held& operator=(const Held&) = delete;

    // Another value in the place of the first.
    void replace(const Constant& value)
    {
        m_values[m_first] = value;
    }

private:
    std::vector<Constant>& m_values;
    std::size_t m_first;
};

// Lets the values that a native function holds go at its end.
class VirtualMachine::HeldByNative
{
public:
    explicit HeldByNative(VirtualMachine& vm) : m_values(vm.m_held), m_first(vm.m_held.size())
    {
    }

    ~HeldByNative()
    {
        if (m_values.size() > m_first) {
            m_values.resize(m_first, createConstant());
        }
    }

    HeldByNative(const HeldByNative&) = delete;
    HeldByNative& operator=(const HeldByNative&) = delete;

private:
    std::vector<Constant>& m_values;
    std::size_t m_first;
};

// T93: while it lives, a native function (or the collector) is at the top of the stacks.
class VirtualMachine::ProfileScope
{
public:
    ProfileScope(VirtualMachine& vm, const NativeFunction* native)
        : m_vm(vm)
        , m_native(native)
        , m_number(vm.m_profileNumber)
    {
        if (!m_vm.m_profiler) {
            return;
        }

        auto& profiler = *m_vm.m_profiler;
        m_objects = m_vm.m_heap.size();
        m_steps = m_vm.m_heap.statistics().steps;

        if (m_vm.m_profileCalls) {
            // Of a call of the host: nothing of the program is below it.
            if (!m_vm.m_onlyNative &&
                (m_vm.m_profiledFrames != m_vm.m_callFrames.size() || m_vm.m_profiledFunction != m_vm.m_function)) {
                m_vm.profileCalls();
            }

            profiler.account();
            m_size = profiler.opened().size();
            profiler.open(function(), m_vm.m_callFrames.size(), nullptr);
            profiler.resume();

            // T94: for the stacks of the memory.
            if (native) {
                m_natives = profiler.natives().size();
                profiler.natives().push_back({native, m_vm.m_callFrames.size()});
            }

            return;
        }

        if (native) {
            // A wait does not take the time of who called it.
            if (native->waits) {
                m_vm.profileStack(true, Profile::NONE);
                profiler.sample(profiler.stack());
            }

            if (native->waits) {
                profiler.progress(Profiler::Progress::Waiting);
            }

            m_natives = profiler.natives().size();
            profiler.natives().push_back({native, m_vm.m_callFrames.size()});
        }
    }

    ~ProfileScope()
    {
        end();
    }

    void end()
    {
        // A profile started or stopped by the function itself.
        if (std::exchange(m_ended, true) || !m_vm.m_profiler || m_vm.m_profileNumber != m_number) {
            return;
        }

        auto& profiler = *m_vm.m_profiler;

        // T94: what the native function allocated, itself.
        if (m_native && m_vm.m_heap.sampleDue()) {
            m_vm.profileMemory(true,
                               false,
                               m_steps == m_vm.m_heap.statistics().steps ? m_vm.m_heap.objects().since(m_objects)
                                                                         : std::span<ikiobject* const>{});
        }

        if (m_vm.m_profileCalls) {
            profiler.account();
            profiler.opened().resize(std::min(m_size, profiler.opened().size()));
            profiler.natives().resize(std::min(m_natives, profiler.natives().size()));
            profiler.resume();
            return;
        }

        if (m_vm.m_sampleDue.load(std::memory_order_relaxed) || (m_native && m_native->waits)) {
            m_vm.m_sampleDue.store(false, std::memory_order_relaxed);
            m_vm.profileStack(true, m_native ? Profile::NONE : function());
            profiler.sample(profiler.stack());
        }

        if (m_native) {
            profiler.natives().resize(std::min(m_natives, profiler.natives().size()));
        }
    }

    ProfileScope(const ProfileScope&) = delete;
    ProfileScope& operator=(const ProfileScope&) = delete;

private:
    [[nodiscard]] std::uint32_t function() const
    {
        return m_native ? m_vm.m_profiler->functionOf(*m_native)
                        : m_vm.m_profiler->special(Profile::Function::Kind::Collector);
    }

    VirtualMachine& m_vm;
    const NativeFunction* m_native;
    std::uint64_t m_number;
    // The functions open before it: ProfileOptions::calls, and the native ones.
    std::size_t m_size = 0;
    std::size_t m_natives = Profile::NONE;
    // T94: the objects of the heap and the steps of the collector at its start.
    std::size_t m_objects = 0;
    std::uint64_t m_steps = 0;
    bool m_ended = false;
};

// In its place in the loops without a profile.
struct VirtualMachine::NoProfile
{
    NoProfile(VirtualMachine&, const NativeFunction*)
    {
    }
    void end()
    {
    }
};

} // namespace ikizama::core::vm
