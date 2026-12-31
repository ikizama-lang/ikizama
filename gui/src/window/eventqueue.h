#pragma once

// U02: the queue of the events from the main thread to the VM thread (DU5): one producer, one consumer, first in first
// out. The common case takes no lock: a ring of fixed capacity with two atomic indexes. When the ring is full (the VM
// is busy and the user goes on moving the mouse) the events go to an overflow list under a mutex, in order, until the
// consumer has taken it; nothing is lost and the producer never waits. The consumer sleeps in wait() on an atomic
// (std::atomic::wait) and the producer wakes it only when it sleeps.
// The other threads (the answers of the dialogs of SDL, the calls of the preview and of an embedding application, the
// end of a drag to other applications) push with pushShared(): a list under a mutex of its own, which the consumer takes
// before the ring. The events of a thread stay in their order; between two threads there is none.
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

namespace ikizama::gui {

template <typename T, std::size_t Capacity = 1024>
class EventQueue
{
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0, "the capacity is a power of two");

public:
    // Any thread but the producer, any number of them.
    void pushShared(T value)
    {
        {
            std::lock_guard lock(m_sharedMutex);
            m_shared.push_back(std::move(value));
            m_sharedPending.store(true, std::memory_order_relaxed);
        }
        wake();
    }

    // The producer's side (one thread).
    void push(T value)
    {
        if (!m_overflowing.load(std::memory_order_relaxed) && tryPushRing(value)) {
            wake();
            return;
        }

        {
            std::lock_guard lock(m_overflowMutex);

            // The consumer may have taken the whole overflow in the meantime: the ring again, if it has room.
            if (m_overflow.empty() && tryPushRing(value)) {
                m_overflowing.store(false, std::memory_order_relaxed);
            }
            else {
                m_overflow.push_back(std::move(value));
                m_overflowing.store(true, std::memory_order_relaxed);
            }
        }
        wake();
    }

    // The consumer's side (one thread): the oldest event, if any.
    std::optional<T> pop()
    {
        if (m_sharedPending.load(std::memory_order_acquire)) {
            std::lock_guard lock(m_sharedMutex);

            if (!m_shared.empty()) {
                T value = std::move(m_shared.front());
                m_shared.pop_front();
                m_sharedPending.store(!m_shared.empty(), std::memory_order_relaxed);
                return value;
            }
        }

        if (m_taken.empty()) {
            if (auto value = tryPopRing()) {
                return value;
            }

            // The overflow holds only events newer than the ones in the ring (while the overflow is not empty the
            // producer does not use the ring). The ring is read again under the lock: since the read above the
            // producer may have filled it and gone on into the overflow.
            std::lock_guard lock(m_overflowMutex);

            if (auto value = tryPopRing()) {
                return value;
            }

            m_taken.swap(m_overflow);
            m_overflowing.store(false, std::memory_order_relaxed);

            if (m_taken.empty()) {
                return std::nullopt;
            }
        }

        T value = std::move(m_taken.front());
        m_taken.pop_front();
        return value;
    }

    // The consumer's side: returns at once if an event waits, else sleeps until one is pushed.
    void wait()
    {
        while (empty()) {
            m_sleeping.store(true, std::memory_order_seq_cst);
            std::atomic_thread_fence(std::memory_order_seq_cst);
            const std::uint32_t seen = m_wakes.load(std::memory_order_seq_cst);

            if (!empty()) {
                m_sleeping.store(false, std::memory_order_relaxed);
                return;
            }

            m_wakes.wait(seen, std::memory_order_seq_cst);
            m_sleeping.store(false, std::memory_order_relaxed);
        }
    }

    // The consumer's side.
    [[nodiscard]] bool empty() const
    {
        if (!m_taken.empty() || m_sharedPending.load(std::memory_order_seq_cst)) {
            return false;
        }

        if (m_head.load(std::memory_order_relaxed) != m_tail.load(std::memory_order_acquire)) {
            return false;
        }

        std::lock_guard lock(m_overflowMutex);
        return m_overflow.empty();
    }

private:
    bool tryPushRing(T& value)
    {
        const std::size_t tail = m_tail.load(std::memory_order_relaxed);

        if (tail - m_head.load(std::memory_order_acquire) == Capacity) {
            return false;
        }

        m_ring[tail & (Capacity - 1)] = std::move(value);
        m_tail.store(tail + 1, std::memory_order_release);
        return true;
    }

    std::optional<T> tryPopRing()
    {
        const std::size_t head = m_head.load(std::memory_order_relaxed);

        if (head == m_tail.load(std::memory_order_acquire)) {
            return std::nullopt;
        }

        std::optional<T> value(std::move(m_ring[head & (Capacity - 1)]));
        m_head.store(head + 1, std::memory_order_release);
        return value;
    }

    // Dekker with wait(): a producer writes the event then reads m_sleeping, the consumer writes m_sleeping then reads
    // the queue, a sequentially consistent fence between the two on both sides: one of the two sees the other.
    void wake()
    {
        std::atomic_thread_fence(std::memory_order_seq_cst);

        if (m_sleeping.load(std::memory_order_seq_cst)) {
            m_wakes.fetch_add(1, std::memory_order_seq_cst);
            m_wakes.notify_one();
        }
    }

    // (No alignas against false sharing: MSVC warns about the padding at /W4, and a few events per frame do not need
    // it.)
    std::array<T, Capacity> m_ring{};
    std::atomic<std::size_t> m_head{0};
    std::atomic<std::size_t> m_tail{0};
    std::atomic<bool> m_sleeping{false};
    std::atomic<std::uint32_t> m_wakes{0};
    std::atomic<bool> m_overflowing{false};
    mutable std::mutex m_overflowMutex;
    std::deque<T> m_overflow;
    // The overflow taken by the consumer, emptied before the ring is read again.
    std::deque<T> m_taken;
    // pushShared(); pending: the list is not empty (written under its mutex).
    std::mutex m_sharedMutex;
    std::deque<T> m_shared;
    std::atomic<bool> m_sharedPending{false};
};

} // namespace ikizama::gui
