#include "items/itemmodel.h"

#include <algorithm>

namespace ikizama::gui {

std::size_t indexAfter(const ModelChange& change, std::size_t index)
{
    if (index == NoIndex) {
        return NoIndex;
    }

    switch (change.kind) {
        case ModelChange::Kind::Inserted:
            return index >= change.index ? index + change.count : index;
        case ModelChange::Kind::Removed:
            if (index < change.index) {
                return index;
            }

            return index < change.index + change.count ? NoIndex : index - change.count;
        case ModelChange::Kind::Moved: {
            if (index >= change.index && index < change.index + change.count) {
                return change.to + (index - change.index);
            }

            // Out of the others, then in among them again.
            const std::size_t without = index >= change.index + change.count ? index - change.count : index;
            return without >= change.to ? without + change.count : without;
        }
        case ModelChange::Kind::Updated:
            return index;
        case ModelChange::Kind::Remapped:
            return change.order != nullptr && index < change.order->size() ? (*change.order)[index] : NoIndex;
        case ModelChange::Kind::Reset:
            break;
    }

    return NoIndex;
}

std::optional<ModelChange> changeOfOrder(const std::vector<std::size_t>& order, std::size_t count)
{
    std::size_t kept = 0;
    bool increasing = true;
    std::size_t last = NoIndex;

    for (const std::size_t place : order) {
        if (place == NoIndex) {
            continue;
        }

        increasing = increasing && (last == NoIndex || place > last);
        last = place;
        ++kept;
    }

    if (increasing && kept == order.size()) {
        if (kept == count) {
            return std::nullopt;
        }

        // Where the new ones start, if they are together.
        std::size_t first = 0;

        while (first < order.size() && order[first] == first) {
            ++first;
        }

        const std::size_t added = count - order.size();

        if (first == order.size() ||
            (order[first] == first + added && order.back() - order[first] + 1 == order.size() - first)) {
            return ModelChange{ModelChange::Kind::Inserted, first, added};
        }
    }

    if (increasing && kept == count) {
        const auto from = std::size_t(std::find(order.begin(), order.end(), NoIndex) - order.begin());
        const std::size_t gone = order.size() - kept;

        if (std::all_of(order.begin() + std::ptrdiff_t(from),
                        order.begin() + std::ptrdiff_t(from + gone),
                        [](std::size_t place) { return place == NoIndex; })) {
            return ModelChange{ModelChange::Kind::Removed, from, gone};
        }
    }

    return ModelChange{ModelChange::Kind::Remapped, 0, count, 0, &order};
}

} // namespace ikizama::gui
