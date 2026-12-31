#pragma once

#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/opcode.h>
#include <ikizama/core/common/string.h>
#include <ikizama/core/common/variant.h>
#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/source.h>

#include <new>
#include <vector>
#include <iterator>

namespace ikizama {
namespace core {
namespace common {

// T91: an allocator of blocks that start a line of the cache of the processor.
template <typename T>
struct CacheLineAllocator
{
    using value_type = T;
    static constexpr std::align_val_t ALIGNMENT{64};

    CacheLineAllocator() = default;
    template <typename U>
    CacheLineAllocator(const CacheLineAllocator<U>&)
    {
    }

    [[nodiscard]] T* allocate(std::size_t count)
    {
        return static_cast<T*>(::operator new(count * sizeof(T), ALIGNMENT));
    }

    void deallocate(T* block, std::size_t)
    {
        ::operator delete(block, ALIGNMENT);
    }

    bool operator==(const CacheLineAllocator&) const = default;
};

// The code of a function: where it starts does not depend on what was allocated before it. An operand across two lines of
// the cache in a short loop costs a third of its time (benchmarks/loop.iki went from 70 to 96 ms with the name of its file).
using CodeBytes = std::vector<ikibyte_t, CacheLineAllocator<ikibyte_t>>;

class ChunkVisitor;
class Function;

class Chunk
{
    // Restores the content of a chunk read from a .ikb file (T18).
    friend class BytecodeReaderImpl;

public:
    explicit Chunk();

    void clear();

    void write(ikibyte_t byte, ikisize_t line);
    void write(OpCode op, ikisize_t line);
    void write(ikisize_t value, ikisize_t line);

    void writeCodeAt(ikibyte_t op, ikisize_t pos);
    void writeCodeAt(ikisize_t value, ikisize_t pos);

    [[nodiscard]] ikisize_t writeConstant(const Constant& value);

    [[nodiscard]] ikisize_t currentLine() const;

    [[nodiscard]] ::ikizama::core::common::Variant accept(ChunkVisitor& visitor) const;

    [[nodiscard]] const ikibyte_t* code() const;
    [[nodiscard]] ikisize_t codeSize() const;

    [[nodiscard]] const Constant* constants() const;
    [[nodiscard]] ikisize_t constantsSize() const;

    [[nodiscard]] const ikisize_t* lines() const;
    [[nodiscard]] ikisize_t linesSize() const;

    [[nodiscard]] std::optional<ikisize_t> line(ikisize_t offset) const;

    // Source span of the instruction starting at offset, for the instructions that can fail at run time
    // (operators, calls). Spans are added in increasing offset order.
    void addSpan(ikisize_t offset, const Span& span);
    [[nodiscard]] std::optional<Span> span(ikisize_t offset) const;

    // Owner of the objects of the constant pool (freed with the chunk).
    [[nodiscard]] GarbageObjectsListType& constantObjects();

    [[nodiscard]] std::vector<std::shared_ptr<::ikizama::core::common::Function>> functions() const;

    [[nodiscard]] std::optional<OpCode> lastOpCode() const;

    // T53b: the lines and spans of `other`, a chunk with the same code (Function::takePositions()).
    void takePositions(Chunk& other)
    {
        m_lines = std::move(other.m_lines);
        m_spans = std::move(other.m_spans);
    }

    class Iterator
    {
        friend class ::ikizama::core::common::Chunk;

        const Chunk& m_chunk;
        CodeBytes::const_iterator m_itCode;
        ikisize_t m_offset;

    public:
        class End
        {
        };

        explicit Iterator(const Chunk& chunk);
        Iterator& operator++();
        Iterator operator++(int);

        bool operator==(const End&) const;
        bool operator!=(const End&) const;

        [[nodiscard]] const ikisize_t& offset() const;
        [[nodiscard]] const ikibyte_t& byte() const;

        using iterator_category = std::forward_iterator_tag;
        using value_type = ikibyte_t;
        using difference_type = std::ptrdiff_t;
        using pointer = const ikibyte_t*;
        using reference = const ikibyte_t&;

        static End end;
    };

    class IteratorWithLine
    {
        friend class ::ikizama::core::common::Chunk;

        const Chunk& m_chunk;
        CodeBytes::const_iterator m_itCode;
        std::vector<ikisize_t>::const_iterator m_itLine;
        ikisize_t m_offset;
        ikisize_t m_lineCount;

    public:
        class End
        {
        };

        explicit IteratorWithLine(const Chunk& chunk);
        IteratorWithLine& operator++();
        IteratorWithLine operator++(int);

        bool operator==(const End&) const;
        bool operator!=(const End&) const;

        [[nodiscard]] const ikisize_t& offset() const;
        [[nodiscard]] const ikibyte_t* byte() const;
        [[nodiscard]] const ikisize_t& line() const;

        using iterator_category = std::forward_iterator_tag;
        using value_type = ikibyte_t;
        using difference_type = std::ptrdiff_t;
        using pointer = const ikibyte_t*;
        using reference = const ikibyte_t&;

        static End end;
    };

    [[nodiscard]] Iterator cbegin() const;
    [[nodiscard]] const Iterator::End& cend() const;
    [[nodiscard]] IteratorWithLine clbegin() const;
    [[nodiscard]] const IteratorWithLine::End& clend() const;

    [[nodiscard]] const CodeBytes& codeAsStdVector() const
    {
        return m_code;
    }

    [[nodiscard]] const std::vector<Constant>& constantsAsStdVector() const
    {
        return m_constants;
    }

    [[nodiscard]] const std::vector<ikisize_t>& linesAsStdVector() const
    {
        return m_lines;
    }

    [[nodiscard]] const std::vector<std::pair<ikisize_t, Span>>& spansAsStdVector() const
    {
        return m_spans;
    }

private:
    CodeBytes m_code;
    std::vector<Constant> m_constants;
    std::vector<ikisize_t> m_lines;
    std::vector<std::pair<ikisize_t, Span>> m_spans;
    GarbageObjectsListType m_constantObjects{true};
    std::optional<OpCode> m_lastOpCode;
};

} // namespace common
} // namespace core
} // namespace ikizama
