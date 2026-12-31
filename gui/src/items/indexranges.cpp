#include "items/indexranges.h"

#include <algorithm>
#include <iterator>

namespace ikizama::gui {

bool IndexRanges::contains(std::size_t index) const
{
    const auto after =
        std::upper_bound(m_ranges.begin(), m_ranges.end(), index, [](std::size_t value, const IndexRange& range) {
            return value < range.begin;
        });
    return after != m_ranges.begin() && index < std::prev(after)->end;
}

std::size_t IndexRanges::size() const
{
    std::size_t count = 0;

    for (const IndexRange& range : m_ranges) {
        count += range.end - range.begin;
    }

    return count;
}

void IndexRanges::add(std::size_t begin, std::size_t end)
{
    if (begin >= end) {
        return;
    }

    // The ranges that it touches become one with it.
    const auto first =
        std::lower_bound(m_ranges.begin(), m_ranges.end(), begin, [](const IndexRange& range, std::size_t value) {
            return range.end < value;
        });
    auto last = first;

    while (last != m_ranges.end() && last->begin <= end) {
        begin = std::min(begin, last->begin);
        end = std::max(end, last->end);
        ++last;
    }

    if (first == last) {
        m_ranges.insert(first, {begin, end});
        return;
    }

    *first = {begin, end};
    m_ranges.erase(std::next(first), last);
}

void IndexRanges::remove(std::size_t begin, std::size_t end)
{
    if (begin >= end) {
        return;
    }

    std::vector<IndexRange> kept;
    kept.reserve(m_ranges.size() + 1);

    for (const IndexRange& range : m_ranges) {
        if (range.end <= begin || range.begin >= end) {
            kept.push_back(range);
            continue;
        }

        if (range.begin < begin) {
            kept.push_back({range.begin, begin});
        }

        if (range.end > end) {
            kept.push_back({end, range.end});
        }
    }

    m_ranges = std::move(kept);
}

void IndexRanges::insertGap(std::size_t index, std::size_t count)
{
    for (std::size_t position = 0; position < m_ranges.size(); ++position) {
        IndexRange& range = m_ranges[position];

        if (range.begin >= index) {
            range.begin += count;
            range.end += count;
        }
        else if (range.end > index) {
            // Split: what comes between is not in the set.
            const IndexRange after{index + count, range.end + count};
            range.end = index;
            m_ranges.insert(m_ranges.begin() + std::ptrdiff_t(position) + 1, after);
            ++position;
        }
    }
}

void IndexRanges::removeGap(std::size_t index, std::size_t count)
{
    remove(index, index + count);
    std::vector<IndexRange> closed;
    closed.reserve(m_ranges.size());

    for (IndexRange range : m_ranges) {
        if (range.begin >= index + count) {
            range.begin -= count;
            range.end -= count;
        }

        if (!closed.empty() && closed.back().end == range.begin) {
            closed.back().end = range.end;
        }
        else {
            closed.push_back(range);
        }
    }

    m_ranges = std::move(closed);
}

bool IndexRanges::apply(const ModelChange& change)
{
    if (m_ranges.empty()) {
        return false;
    }

    const std::vector<IndexRange> before = m_ranges;

    switch (change.kind) {
        case ModelChange::Kind::Inserted:
            insertGap(change.index, change.count);
            break;
        case ModelChange::Kind::Removed:
            removeGap(change.index, change.count);
            break;
        case ModelChange::Kind::Moved: {
            // Those that move, from the start of the moved ones.
            std::vector<IndexRange> moved;

            for (const IndexRange& range : m_ranges) {
                const std::size_t begin = std::max(range.begin, change.index);
                const std::size_t end = std::min(range.end, change.index + change.count);

                if (begin < end) {
                    moved.push_back({begin - change.index, end - change.index});
                }
            }

            removeGap(change.index, change.count);
            insertGap(change.to, change.count);

            for (const IndexRange& range : moved) {
                add(change.to + range.begin, change.to + range.end);
            }

            break;
        }
        case ModelChange::Kind::Updated:
            break;
        case ModelChange::Kind::Remapped: {
            std::vector<std::size_t> indexes;

            for (const IndexRange& range : m_ranges) {
                for (std::size_t index = range.begin; index < range.end; ++index) {
                    if (const std::size_t now = indexAfter(change, index); now != NoIndex) {
                        indexes.push_back(now);
                    }
                }
            }

            std::sort(indexes.begin(), indexes.end());
            m_ranges.clear();

            for (const std::size_t index : indexes) {
                if (!m_ranges.empty() && m_ranges.back().end == index) {
                    ++m_ranges.back().end;
                }
                else {
                    m_ranges.push_back({index, index + 1});
                }
            }

            break;
        }
        case ModelChange::Kind::Reset:
            m_ranges.clear();
            break;
    }

    return m_ranges != before;
}

} // namespace ikizama::gui
