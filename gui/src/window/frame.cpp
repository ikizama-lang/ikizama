#include "window/frame.h"

#include <iterator>
#include <utility>

namespace ikizama::gui {

void AccessibilityUpdate::follow(AccessibilityUpdate& older)
{
    if (older.empty() || full) {
        return;
    }

    older.nodes.insert(older.nodes.end(), std::make_move_iterator(nodes.begin()), std::make_move_iterator(nodes.end()));
    std::swap(older.nodes, nodes);
    full = older.full;
    changed = true;
    older.clear();
}

void FrameSnapshot::follow(FrameSnapshot& older)
{
    for (WindowContent& content : windows) {
        if (WindowContent* before = older.find(content.window); before != nullptr) {
            // before = before's operations, then these; then swapped in (the older snapshot is reused anyway).
            before->delta.append(content.delta);
            std::swap(before->delta, content.delta);
            content.accessibility.follow(before->accessibility);
        }
    }

    profile.add(older.profile);
}

void FrameExchange::publish()
{
    const std::uint64_t tick = m_back.time.frame;
    {
        std::lock_guard lock(m_mutex);

        if (m_fresh) {
            m_back.follow(m_middle);
        }

        std::swap(m_back, m_middle);
        m_fresh = true;
    }
    answered(tick);
}

void FrameExchange::acknowledge(std::uint64_t tick)
{
    answered(tick);
}

void FrameExchange::answered(std::uint64_t tick)
{
    {
        std::lock_guard lock(m_mutex);

        if (tick > m_answeredTick) {
            m_answeredTick = tick;
        }
    }
    m_answered.notify_all();

    if (m_onAnswer) {
        m_onAnswer();
    }
}

FrameSnapshot* FrameExchange::take()
{
    std::lock_guard lock(m_mutex);

    if (!m_fresh) {
        return nullptr;
    }

    std::swap(m_middle, m_front);
    m_fresh = false;
    return &m_front;
}

std::uint64_t FrameExchange::answeredTick() const
{
    std::lock_guard lock(m_mutex);
    return m_answeredTick;
}

bool FrameExchange::waitForTick(std::uint64_t tick, std::chrono::nanoseconds timeout)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::unique_lock lock(m_mutex);

    for (;;) {
        if (!m_answered.wait_until(lock, deadline, [&] { return m_answeredTick >= tick || m_call; })) {
            return false;
        }

        if (!m_call) {
            return true;
        }

        const std::function<void()> function = std::exchange(m_call, nullptr);
        lock.unlock();
        function();
        lock.lock();
        m_calling = false;
        m_called.notify_all();
    }
}

bool FrameExchange::callMain(std::function<void()> function)
{
    std::unique_lock lock(m_mutex);

    if (m_closed) {
        return false;
    }

    m_call = std::move(function);
    m_calling = true;
    m_answered.notify_all();
    // Closed while the function runs: it ends first.
    m_called.wait(lock, [&] { return !m_calling || (m_closed && m_call); });
    const bool ran = !m_calling;
    m_call = nullptr;
    m_calling = false;
    return ran;
}

void FrameExchange::close()
{
    {
        std::lock_guard lock(m_mutex);
        m_closed = true;
    }
    m_called.notify_all();
}

} // namespace ikizama::gui
