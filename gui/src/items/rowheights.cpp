#include "items/rowheights.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace ikizama::gui {

namespace {

constexpr float Unmeasured = -1;

} // namespace

void RowHeights::reset(std::size_t count)
{
    // The estimate goes on from what was measured.
    m_default = estimate();
    m_blocks.clear();
    m_count = 0;
    m_measuredTotal = 0;
    m_measuredCount = 0;
    insert(0, count);
}

RowHeights::Place RowHeights::find(std::size_t index) const
{
    std::size_t start = 0;

    for (std::size_t block = 0; block < m_blocks.size(); ++block) {
        const std::size_t size = m_blocks[block].heights.size();

        if (index < start + size) {
            return {block, index - start};
        }

        start += size;
    }

    return m_blocks.empty() ? Place{} : Place{m_blocks.size() - 1, m_blocks.back().heights.size()};
}

void RowHeights::recount(Block& block)
{
    block.measured = 0;
    block.unmeasured = 0;

    for (const float height : block.heights) {
        if (height < 0) {
            ++block.unmeasured;
        }
        else {
            block.measured += height;
        }
    }
}

void RowHeights::insert(std::size_t index, std::size_t count)
{
    insertHeights(index, std::vector<float>(count, Unmeasured));
}

void RowHeights::insertHeights(std::size_t index, const std::vector<float>& heights)
{
    if (heights.empty()) {
        return;
    }

    index = std::min(index, m_count);
    m_count += heights.size();

    for (const float height : heights) {
        if (height >= 0) {
            m_measuredTotal += height;
            ++m_measuredCount;
        }
    }

    const Place place = find(index);

    // What fits in the block of the place; else the block is cut there and the rows go in blocks of their own.
    if (!m_blocks.empty() && m_blocks[place.block].heights.size() + heights.size() <= 2 * BlockSize) {
        Block& block = m_blocks[place.block];
        block.heights.insert(block.heights.begin() + std::ptrdiff_t(place.row), heights.begin(), heights.end());
        recount(block);
        return;
    }

    std::vector<Block> added;

    for (std::size_t start = 0; start < heights.size(); start += BlockSize) {
        const std::size_t end = std::min(heights.size(), start + BlockSize);
        Block& block = added.emplace_back();
        block.heights.assign(heights.begin() + std::ptrdiff_t(start), heights.begin() + std::ptrdiff_t(end));
        recount(block);
    }

    std::size_t position = 0;

    if (!m_blocks.empty()) {
        Block& block = m_blocks[place.block];
        position = place.block;

        if (place.row > 0) {
            ++position;

            if (place.row < block.heights.size()) {
                Block& rest = added.emplace_back();
                rest.heights.assign(block.heights.begin() + std::ptrdiff_t(place.row), block.heights.end());
                recount(rest);
                block.heights.resize(place.row);
                recount(block);
            }
        }
    }

    m_blocks.insert(m_blocks.begin() + std::ptrdiff_t(position),
                    std::make_move_iterator(added.begin()),
                    std::make_move_iterator(added.end()));
}

void RowHeights::erase(std::size_t index, std::size_t count)
{
    if (index >= m_count) {
        return;
    }

    count = std::min(count, m_count - index);

    if (count == 0) {
        return;
    }

    // A list emptied keeps its estimate for the rows to come.
    const double before = estimate();
    m_count -= count;
    Place place = find(index);

    while (count > 0) {
        Block& block = m_blocks[place.block];
        const std::size_t here = std::min(count, block.heights.size() - place.row);
        const auto first = block.heights.begin() + std::ptrdiff_t(place.row);

        for (auto height = first; height != first + std::ptrdiff_t(here); ++height) {
            if (*height >= 0) {
                m_measuredTotal -= *height;
                --m_measuredCount;
            }
        }

        block.heights.erase(first, first + std::ptrdiff_t(here));
        count -= here;

        if (block.heights.empty()) {
            m_blocks.erase(m_blocks.begin() + std::ptrdiff_t(place.block));
        }
        else {
            recount(block);
            ++place.block;
        }

        place.row = 0;
    }

    if (m_measuredCount == 0) {
        m_measuredTotal = 0;
        m_default = before;
    }
}

void RowHeights::move(std::size_t index, std::size_t count, std::size_t to)
{
    if (index >= m_count || count == 0) {
        return;
    }

    count = std::min(count, m_count - index);
    std::vector<float> heights;
    heights.reserve(count);
    Place place = find(index);

    while (heights.size() < count) {
        const Block& block = m_blocks[place.block];
        heights.push_back(block.heights[place.row]);

        if (++place.row == block.heights.size()) {
            ++place.block;
            place.row = 0;
        }
    }

    erase(index, count);
    insertHeights(to, heights);
}

void RowHeights::remap(const std::vector<std::size_t>& order, std::size_t count)
{
    std::vector<float> heights(count, Unmeasured);
    std::size_t index = 0;

    for (const Block& block : m_blocks) {
        for (const float height : block.heights) {
            if (index < order.size() && order[index] < count) {
                heights[order[index]] = height;
            }

            ++index;
        }
    }

    m_default = estimate();
    m_blocks.clear();
    m_count = 0;
    m_measuredTotal = 0;
    m_measuredCount = 0;
    insertHeights(0, heights);
}

void RowHeights::set(std::size_t index, float height)
{
    if (index >= m_count) {
        return;
    }

    height = std::isfinite(height) ? std::max(height, 0.0f) : 0.0f;
    const Place place = find(index);
    Block& block = m_blocks[place.block];
    float& value = block.heights[place.row];

    if (value == height) {
        return;
    }

    if (value < 0) {
        --block.unmeasured;
        ++m_measuredCount;
    }
    else {
        block.measured -= value;
        m_measuredTotal -= value;
    }

    value = height;
    block.measured += height;
    m_measuredTotal += height;
}

bool RowHeights::measured(std::size_t index) const
{
    if (index >= m_count) {
        return false;
    }

    const Place place = find(index);
    return m_blocks[place.block].heights[place.row] >= 0;
}

void RowHeights::forget()
{
    m_default = estimate();

    for (Block& block : m_blocks) {
        std::fill(block.heights.begin(), block.heights.end(), Unmeasured);
        block.measured = 0;
        block.unmeasured = block.heights.size();
    }

    m_measuredTotal = 0;
    m_measuredCount = 0;
}

void RowHeights::forget(std::size_t index, std::size_t count)
{
    if (index >= m_count) {
        return;
    }

    const double before = estimate();
    count = std::min(count, m_count - index);
    Place place = find(index);

    while (count > 0) {
        Block& block = m_blocks[place.block];

        for (; place.row < block.heights.size() && count > 0; ++place.row, --count) {
            float& value = block.heights[place.row];

            if (value >= 0) {
                m_measuredTotal -= value;
                --m_measuredCount;
                value = Unmeasured;
            }
        }

        recount(block);
        ++place.block;
        place.row = 0;
    }

    if (m_measuredCount == 0) {
        m_measuredTotal = 0;
        m_default = before;
    }
}

void RowHeights::setDefaultEstimate(float height)
{
    m_default = std::isfinite(height) ? std::max(double(height), 1.0) : 1.0;
}

double RowHeights::estimate() const
{
    return m_measuredCount > 0 ? m_measuredTotal / double(m_measuredCount) : m_default;
}

double RowHeights::height(std::size_t index) const
{
    if (index >= m_count) {
        return 0;
    }

    const Place place = find(index);
    const float height = m_blocks[place.block].heights[place.row];
    return height >= 0 ? double(height) : estimate();
}

double RowHeights::offset(std::size_t index) const
{
    index = std::min(index, m_count);
    const double unknown = estimate();
    double offset = 0;
    std::size_t start = 0;

    for (const Block& block : m_blocks) {
        const std::size_t size = block.heights.size();

        if (index >= start + size) {
            offset += block.measured + double(block.unmeasured) * unknown;
            start += size;
            continue;
        }

        for (std::size_t row = 0; row < index - start; ++row) {
            offset += block.heights[row] >= 0 ? double(block.heights[row]) : unknown;
        }

        break;
    }

    const std::size_t gaps = index == m_count && index > 0 ? index - 1 : index;
    return offset + double(gaps) * double(m_spacing);
}

double RowHeights::total() const
{
    return offset(m_count);
}

std::size_t RowHeights::at(double offset) const
{
    if (m_count == 0 || !(offset > 0)) {
        return 0;
    }

    const double unknown = estimate();
    const double spacing = m_spacing;
    std::size_t start = 0;

    for (const Block& block : m_blocks) {
        const double height =
            block.measured + double(block.unmeasured) * unknown + double(block.heights.size()) * spacing;
        if (offset >= height) {
            offset -= height;
            start += block.heights.size();
            continue;
        }

        for (std::size_t row = 0; row < block.heights.size(); ++row) {
            const double own = (block.heights[row] >= 0 ? double(block.heights[row]) : unknown) + spacing;

            if (offset < own) {
                return start + row;
            }

            offset -= own;
        }

        // The rounding of the sums.
        return start + block.heights.size() - 1;
    }

    return m_count - 1;
}

} // namespace ikizama::gui
