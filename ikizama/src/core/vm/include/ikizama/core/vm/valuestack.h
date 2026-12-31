#pragma once

#include <ikizama/core/common/constant.h>

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <new>

namespace ikizama {
namespace core {
namespace vm {

// T38: the stack of the values of the VM: an array and a pointer to its top. The interpreter loop keeps the top in a
// local variable and pushes without checking the capacity: the frame of every function gets room for its maximum
// height (Function::maxStackHeight(), computed by the verifier) when it is entered (reserve()). The other code uses
// push_back(), insert() and append(), which grow the array when needed. A growth moves the values: nothing keeps a
// pointer into the stack across one (the loop reloads its top after anything that may push).
class ValueStack
{
public:
    using Constant = ::ikizama::core::common::Constant;

    ValueStack()
    {
        reserve(INITIAL_CAPACITY);
    }

    ~ValueStack()
    {
        std::free(m_data);
    }

    ValueStack(const ValueStack&) = delete;
    ValueStack& operator=(const ValueStack&) = delete;

    [[nodiscard]] std::size_t size() const
    {
        return static_cast<std::size_t>(m_top - m_data);
    }

    [[nodiscard]] bool empty() const
    {
        return m_top == m_data;
    }

    [[nodiscard]] std::size_t capacity() const
    {
        return static_cast<std::size_t>(m_end - m_data);
    }

    [[nodiscard]] Constant* data()
    {
        return m_data;
    }

    [[nodiscard]] Constant* begin()
    {
        return m_data;
    }

    [[nodiscard]] Constant* end()
    {
        return m_top;
    }

    [[nodiscard]] const Constant* begin() const
    {
        return m_data;
    }

    [[nodiscard]] const Constant* end() const
    {
        return m_top;
    }

    Constant& operator[](std::size_t index)
    {
        assert(m_data + index < m_top);
        return m_data[index];
    }

    const Constant& operator[](std::size_t index) const
    {
        assert(m_data + index < m_top);
        return m_data[index];
    }

    Constant& back()
    {
        assert(m_top > m_data);
        return m_top[-1];
    }

    // The top as the interpreter loop keeps it (one past the last value), and its value written back.
    [[nodiscard]] Constant* top() const
    {
        return m_top;
    }

    void setTop(Constant* top)
    {
        assert(top >= m_data && top <= m_end);
        m_top = top;
    }

    void push_back(const Constant& value)
    {
        if (m_top == m_end) [[unlikely]] {
            // A copy: value may be in the stack.
            const auto copy = value;
            grow(size() + 1);
            *m_top++ = copy;
            return;
        }

        *m_top++ = value;
    }

    void pop_back()
    {
        assert(m_top > m_data);
        --m_top;
    }

    // Removes the values from first to the top (last must be the top).
    void erase(Constant* first, [[maybe_unused]] Constant* last)
    {
        assert(last == m_top && first >= m_data && first <= m_top);
        m_top = first;
    }

    void truncate(std::size_t size)
    {
        assert(size <= this->size());
        m_top = m_data + size;
    }

    void clear()
    {
        m_top = m_data;
    }

    // Inserts a value at position (the values above move up).
    void insert(Constant* position, const Constant& value)
    {
        const auto index = static_cast<std::size_t>(position - m_data);
        const auto copy = value;

        if (m_top == m_end) {
            grow(size() + 1);
        }

        std::memmove(m_data + index + 1, m_data + index, (size() - index) * sizeof(Constant));
        m_data[index] = copy;
        ++m_top;
    }

    // Pushes the values from first to last (which may be values of the stack).
    void append(const Constant* first, const Constant* last)
    {
        const auto count = static_cast<std::size_t>(last - first);

        if (count > static_cast<std::size_t>(m_end - m_top)) {
            if (first >= m_data && first < m_top) {
                const auto offset = static_cast<std::size_t>(first - m_data);
                grow(size() + count);
                first = m_data + offset;
            }
            else {
                grow(size() + count);
            }
        }

        if (count != 0) {
            std::memcpy(m_top, first, count * sizeof(Constant));
        }

        m_top += count;
    }

    // Room for capacity values in all (the values below the top kept).
    void reserve(std::size_t capacity)
    {
        if (capacity > this->capacity()) {
            grow(capacity);
        }
    }

private:
    static constexpr std::size_t INITIAL_CAPACITY = 1024;

    void grow(std::size_t needed)
    {
        auto capacity = this->capacity() == 0 ? INITIAL_CAPACITY : this->capacity();

        while (capacity < needed) {
            capacity *= 2;
        }

        const auto count = size();
        // Constant is trivially copyable: raw memory and memcpy (its objects are created implicitly).
        auto* data = static_cast<Constant*>(std::malloc(capacity * sizeof(Constant)));

        if (!data) {
            throw std::bad_alloc();
        }

        if (count != 0) {
            std::memcpy(data, m_data, count * sizeof(Constant));
        }

        std::free(m_data);
        m_data = data;
        m_top = data + count;
        m_end = data + capacity;
    }

    Constant* m_data = nullptr;
    Constant* m_top = nullptr;
    Constant* m_end = nullptr;
};

} // namespace vm
} // namespace core
} // namespace ikizama
