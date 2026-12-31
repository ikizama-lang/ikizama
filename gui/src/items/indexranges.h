#pragma once

// U23: a set of indexes kept as ranges, the selection of a view of rows: all of a million rows is one range. The ranges
// are sorted, not empty and never touch.
#include "items/itemmodel.h"

#include <cstddef>
#include <vector>

namespace ikizama::gui {

struct IndexRange
{
    std::size_t begin = 0;
    // One past the last.
    std::size_t end = 0;

    friend bool operator==(const IndexRange&, const IndexRange&) = default;
};

class IndexRanges
{
public:
    [[nodiscard]] bool contains(std::size_t index) const;
    [[nodiscard]] bool empty() const
    {
        return m_ranges.empty();
    }
    // How many indexes there are.
    [[nodiscard]] std::size_t size() const;
    [[nodiscard]] const std::vector<IndexRange>& ranges() const
    {
        return m_ranges;
    }

    void clear()
    {
        m_ranges.clear();
    }
    void add(std::size_t begin, std::size_t end);
    void remove(std::size_t begin, std::size_t end);
    // The indexes follow their elements through the change of the model (those that went are out). True when an index of the
    // set is another one, or went.
    bool apply(const ModelChange& change);

    friend bool operator==(const IndexRanges&, const IndexRanges&) = default;

private:
    // Room for new indexes, out of the set; the indexes of a range go, those after it come back.
    void insertGap(std::size_t index, std::size_t count);
    void removeGap(std::size_t index, std::size_t count);

    std::vector<IndexRange> m_ranges;
};

} // namespace ikizama::gui
