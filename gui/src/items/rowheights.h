#pragma once

// U23: the heights of the rows of a list, each measured when it is seen and the others estimated (the average of the
// measured ones), so that a list of a million rows makes only those in sight. The rows are in blocks with their totals:
// the offset of a row, the row at an offset, a row measured, inserted or removed cost a walk of the blocks (a few
// hundred for a hundred thousand rows). The offsets are doubles: a float has no more fractions past some millions.
#include <cstddef>
#include <vector>

namespace ikizama::gui {

class RowHeights
{
public:
    // The rows, none measured.
    void reset(std::size_t count);
    [[nodiscard]] std::size_t count() const
    {
        return m_count;
    }
    void insert(std::size_t index, std::size_t count);
    void erase(std::size_t index, std::size_t count);
    // The rows keep their heights in their new place (ModelChange::Kind::Moved).
    void move(std::size_t index, std::size_t count, std::size_t to);

    // The rows are `count` others or in another order: where each of the old ones is now (NoIndex: gone).
    void remap(const std::vector<std::size_t>& order, std::size_t count);

    // The height of a row that was measured.
    void set(std::size_t index, float height);
    [[nodiscard]] bool measured(std::size_t index) const;
    // The heights have to be measured again (the width changed); the estimate stays what it was until one is.
    void forget();
    void forget(std::size_t index, std::size_t count);

    // The height of the rows never measured, before any is.
    void setDefaultEstimate(float height);
    [[nodiscard]] double estimate() const;
    // Between a row and the next one.
    void setSpacing(float spacing)
    {
        m_spacing = spacing;
    }
    [[nodiscard]] float spacing() const
    {
        return m_spacing;
    }

    [[nodiscard]] double height(std::size_t index) const;
    // Where the row starts (that of count(): where one after the last would, without its spacing).
    [[nodiscard]] double offset(std::size_t index) const;
    // All of them, with the spacing between them.
    [[nodiscard]] double total() const;
    // The row at the offset (the one before the spacing it is in; the first or the last outside). 0 without rows.
    [[nodiscard]] std::size_t at(double offset) const;

private:
    static constexpr std::size_t BlockSize = 256;

    struct Block
    {
        // Below 0: not measured.
        std::vector<float> heights;
        double measured = 0;
        std::size_t unmeasured = 0;
    };

    struct Place
    {
        std::size_t block = 0;
        std::size_t row = 0;
    };
    // The place of a row, or where a row at the index goes (the end of a block).
    [[nodiscard]] Place find(std::size_t index) const;
    void insertHeights(std::size_t index, const std::vector<float>& heights);
    void recount(Block& block);

    std::vector<Block> m_blocks;
    std::size_t m_count = 0;
    double m_measuredTotal = 0;
    std::size_t m_measuredCount = 0;
    // What a row not measured is, while none is.
    double m_default = 24;
    float m_spacing = 0;
};

} // namespace ikizama::gui
