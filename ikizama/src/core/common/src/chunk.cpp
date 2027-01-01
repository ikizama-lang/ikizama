#include <ikizama/core/common/chunk.h>
#include <ikizama/core/common/chunkvisitor.h>
#include <ikizama/core/common/function.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

using namespace ikizama::core::common;

constexpr size_t DATA_RESERVE_SIZE = 10000;
constexpr size_t CONSTANTS_RESERVE_SIZE = 100;

Chunk::Chunk()
{
    m_code.reserve(DATA_RESERVE_SIZE);
    m_constants.reserve(CONSTANTS_RESERVE_SIZE);
}

void Chunk::clear()
{
    m_code.clear();
    m_constants.clear();
    m_lines.clear();
    m_spans.clear();

    m_constantObjects.clear();
}

void Chunk::write(ikibyte_t byte, ikisize_t line)
{
    m_code.push_back(byte);

    if (m_lines.empty() || m_lines.back() != line) {
        m_lines.push_back(1);
        m_lines.push_back(line);
    }
    else {
        assert(m_lines.size() >= 2);
        assert(m_lines.size() % 2 == 0);

        m_lines.at(m_lines.size() - 2)++;
    }
}

void Chunk::write(OpCode op, ikisize_t line)
{
    static_assert(sizeof(op) == 1);
    m_lastOpCode = op;
    write(static_cast<ikibyte_t>(op), line);
}

void Chunk::write(ikisize_t value, ikisize_t line)
{
    static_assert(sizeof(value) == 4);

    auto bytes = static_cast<ikibyte_t*>(static_cast<void*>(&value));

    write(bytes[0], line);
    write(bytes[1], line);
    write(bytes[2], line);
    write(bytes[3], line);
}

void Chunk::writeCodeAt(ikibyte_t op, ikisize_t pos)
{
    m_code[pos] = op;
}

void Chunk::writeCodeAt(ikisize_t value, ikisize_t pos)
{
    assert(sizeof(value) == 4);

    auto bytes = static_cast<ikibyte_t*>(static_cast<void*>(&value));

    m_code[pos + 0] = bytes[0];
    m_code[pos + 1] = bytes[1];
    m_code[pos + 2] = bytes[2];
    m_code[pos + 3] = bytes[3];
}

ikisize_t Chunk::writeConstant(const Constant& value)
{
    // One NaN for all: the sign of the one that the compiler computes (`inf - inf`) depends on the processor, and the
    // compiled file must not (T96).
    if (value.p.data.type == ConstantType::IkiReal64 && std::isnan(value.p.data.as.ikiReal64)) {
        m_constants.push_back(createConstant(std::numeric_limits<ikireal64_t>::quiet_NaN(), m_constantObjects));
    }
    else {
        m_constants.push_back(value);
    }

    return static_cast<ikisize_t>(m_constants.size() - 1);
}

ikisize_t Chunk::currentLine() const
{
    if (m_lines.empty()) {
        return 0;
    }
    else {
        return m_lines.back();
    }
}

ikizama::core::common::Variant Chunk::accept(ChunkVisitor& visitor) const
{
    return visitor.visit(*this);
}

const ikibyte_t* Chunk::code() const
{
    return m_code.data();
}

ikisize_t Chunk::codeSize() const
{
    return static_cast<ikisize_t>(m_code.size());
}

const Constant* Chunk::constants() const
{
    return m_constants.data();
}

ikisize_t Chunk::constantsSize() const
{
    return static_cast<ikisize_t>(m_constants.size());
}

const ikisize_t* Chunk::lines() const
{
    return m_lines.data();
}

ikisize_t Chunk::linesSize() const
{
    return static_cast<ikisize_t>(m_lines.size());
}

std::optional<ikisize_t> Chunk::line(ikisize_t offset) const
{
    for (auto it = m_lines.begin(); it != m_lines.end(); ++it) {
        if (*it <= offset) {
            offset -= *it;

            if (it != m_lines.end()) {
                ++it;
            }
            else {
                return std::nullopt;
            }
        }
        else {
            if (it != m_lines.end()) {
                ++it;
            }
            else {
                return std::nullopt;
            }

            return *it;
        }
    }

    return std::nullopt;
}

void Chunk::addSpan(ikisize_t offset, const Span& span)
{
    assert(m_spans.empty() || m_spans.back().first < offset);
    m_spans.emplace_back(offset, span);
}

std::optional<Span> Chunk::span(ikisize_t offset) const
{
    const auto it = std::lower_bound(
        m_spans.begin(), m_spans.end(), offset, [](const auto& entry, ikisize_t value) { return entry.first < value; });
    if (it != m_spans.end() && it->first == offset) {
        return it->second;
    }

    return std::nullopt;
}

GarbageObjectsListType& Chunk::constantObjects()
{
    return m_constantObjects;
}

std::vector<std::shared_ptr<Function>> Chunk::functions() const
{
    std::vector<std::shared_ptr<::ikizama::core::common::Function>> functions;

    for (const auto& constant : m_constants) {
        if (constant.p.data.type == ConstantType::IkiObject) {
            if (constant.p.data.as.ikiObject->type() == IkiObjectType::Function) {
                functions.push_back(*constant.p.data.as.ikiObject->toFunctionPtr());
            }
        }
    }

    return functions;
}

std::optional<OpCode> Chunk::lastOpCode() const
{
    return m_lastOpCode;
}

Chunk::Iterator Chunk::cbegin() const
{
    return Iterator(*this);
}

const Chunk::Iterator::End& Chunk::cend() const
{
    return Iterator::end;
}

Chunk::IteratorWithLine Chunk::clbegin() const
{
    return IteratorWithLine(*this);
}

const Chunk::IteratorWithLine::End& Chunk::clend() const
{
    return IteratorWithLine::end;
}

Chunk::Iterator::End Chunk::Iterator::end = Chunk::Iterator::End();

Chunk::Iterator::Iterator(const Chunk& chunk) : m_chunk(chunk), m_itCode(chunk.m_code.cbegin()), m_offset(0)
{
}

Chunk::Iterator& Chunk::Iterator::operator++()
{
    m_itCode++;
    m_offset++;

    return *this;
}

Chunk::Iterator Chunk::Iterator::operator++(int)
{
    Iterator retval = *this;
    ++(*this);
    return retval;
}

bool Chunk::Iterator::operator==(const End&) const
{
    return m_itCode == m_chunk.m_code.cend();
}

bool Chunk::Iterator::operator!=(const End&) const
{
    return m_itCode != m_chunk.m_code.cend();
}

const ikisize_t& Chunk::Iterator::offset() const
{
    return m_offset;
}

const ikibyte_t& Chunk::Iterator::byte() const
{
    return *m_itCode;
}

Chunk::IteratorWithLine::End Chunk::IteratorWithLine::end = Chunk::IteratorWithLine::End();

Chunk::IteratorWithLine::IteratorWithLine(const Chunk& chunk)
    : m_chunk(chunk)
    , m_itCode(chunk.m_code.cbegin())
    , m_itLine(chunk.m_lines.cbegin())
    , m_offset(0)
    , m_lineCount(1)
{
}

Chunk::IteratorWithLine& Chunk::IteratorWithLine::operator++()
{
    m_itCode++;
    m_offset++;

    if (m_itCode == m_chunk.m_code.cend()) {
        return *this;
    }

    assert(m_itLine != m_chunk.m_lines.cend());

    ++m_lineCount;

    if (*m_itLine < m_lineCount) {
        ++m_itLine;
        assert(m_itLine != m_chunk.m_lines.cend());
        ++m_itLine;
        assert(m_itLine != m_chunk.m_lines.cend());
        m_lineCount = 1;
    }

    assert((m_itLine + 1) != m_chunk.m_lines.cend());

    return *this;
}

Chunk::IteratorWithLine Chunk::IteratorWithLine::operator++(int)
{
    IteratorWithLine retval = *this;
    ++(*this);
    return retval;
}

bool Chunk::IteratorWithLine::operator==(const End&) const
{
    return m_itCode == m_chunk.m_code.cend();
}

bool Chunk::IteratorWithLine::operator!=(const End&) const
{
    return m_itCode != m_chunk.m_code.cend();
}

const ikisize_t& Chunk::IteratorWithLine::offset() const
{
    return m_offset;
}

const ikibyte_t* Chunk::IteratorWithLine::byte() const
{
    return std::to_address(m_itCode);
}

const ikisize_t& Chunk::IteratorWithLine::line() const
{
    return *(m_itLine + 1);
}
