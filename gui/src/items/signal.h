#pragma once

// U09: the signals of the C++ items (MouseArea::clicked, Flickable::contentMoved, ...): a list of functions called in
// the order they were connected. The module ui (U10) connects the closures of the scripts to them; the reactive core
// (U13, U14) brings the properties and the signals of the scripts. A function may connect or disconnect while the
// signal is being emitted: the ones connected during an emission are called from the next one.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace ikizama::gui {

template <typename... Arguments>
class Signal
{
public:
    using Function = std::function<void(Arguments...)>;
    // 0 is no connection.
    using Connection = std::uint64_t;

    Connection connect(Function function)
    {
        if (!function) {
            return 0;
        }

        const Connection connection = ++m_lastConnection;
        m_slots.push_back({connection, std::move(function)});
        return connection;
    }
    void disconnect(Connection connection)
    {
        for (Slot& slot : m_slots) {
            if (slot.connection == connection) {
                slot.function = nullptr;
                slot.connection = 0;
                m_removed = true;
            }
        }

        if (m_emitting == 0) {
            compact();
        }
    }
    [[nodiscard]] bool connected() const
    {
        for (const Slot& slot : m_slots) {
            if (slot.connection != 0) {
                return true;
            }
        }

        return false;
    }

    template <typename... Values>
    void emit(Values&&... values)
    {
        ++m_emitting;
        const std::size_t count = m_slots.size();

        for (std::size_t index = 0; index < count; ++index) {
            if (m_slots[index].connection != 0) {
                // A copy: the function may disconnect itself.
                const Function function = m_slots[index].function;
                function(values...);
            }
        }

        if (--m_emitting == 0) {
            compact();
        }
    }

private:
    struct Slot
    {
        Connection connection;
        Function function;
    };

    void compact()
    {
        if (m_removed) {
            std::erase_if(m_slots, [](const Slot& slot) { return slot.connection == 0; });
            m_removed = false;
        }
    }

    std::vector<Slot> m_slots;
    Connection m_lastConnection = 0;
    int m_emitting = 0;
    bool m_removed = false;
};

} // namespace ikizama::gui
