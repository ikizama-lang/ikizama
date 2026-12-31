#pragma once

// U23: what a view of rows (items/itemview.h) shows (docs/lists.md): how many elements there are, and which change. What the
// elements are is known by who makes the rows (RowFactory): the module ui has its models of the values of the scripts
// (module/models.h), an application in C++ its own.
#include "items/signal.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace ikizama::gui {

// No element.
inline constexpr std::size_t NoIndex = static_cast<std::size_t>(-1);

// A change of a model, told after it was made.
struct ModelChange
{
    enum class Kind : std::uint8_t {
        // `count` elements are new, the first one at `index`.
        Inserted,
        // `count` elements went, the first one was at `index`.
        Removed,
        // `count` elements that began at `index` begin at `to` (the index once they are out of the others).
        Moved,
        // `count` elements from `index` have another value.
        Updated,
        // The elements are others or in another order (a filter, a sort): `order` says where each one is now.
        Remapped,
        // Everything may be different.
        Reset,
    };
    Kind kind = Kind::Reset;
    std::size_t index = 0;
    std::size_t count = 0;
    std::size_t to = 0;
    // Remapped: the new index of each of the old elements, NoIndex for the ones that went (alive while the change is told).
    const std::vector<std::size_t>* order = nullptr;
    // Removed, Remapped (U23b): the elements that went are inside the one before them, which was closed: the current row
    // becomes that one, not the one after.
    bool folded = false;

    friend bool operator==(const ModelChange&, const ModelChange&) = default;
};

// Where an element is after a change, NoIndex when it went.
[[nodiscard]] std::size_t indexAfter(const ModelChange& change, std::size_t index);

// How the elements of a change of any kind are where `order` says (as for Remapped; `count`: how many there are now), told
// as one range that came or went when it is one. nullopt: nothing changed. The change refers to `order`.
[[nodiscard]] std::optional<ModelChange> changeOfOrder(const std::vector<std::size_t>& order, std::size_t count);

// U23b: the elements of a model that is a tree: those shown, a row each, the ones inside an open one after it (docs/lists.md,
// "Trees"). By their index in the model.
class TreeLevels
{
public:
    virtual ~TreeLevels() = default;

    // 0 for the ones at the top.
    [[nodiscard]] virtual std::size_t depth(std::size_t index) const = 0;
    // Open, with elements inside it.
    [[nodiscard]] virtual bool isExpanded(std::size_t index) const = 0;
    // There are elements inside it. It may run code of the program: only between two rounds of the layout, or for the user.
    [[nodiscard]] virtual bool hasChildren(std::size_t index) = 0;
    // NoIndex at the top.
    [[nodiscard]] virtual std::size_t parentOf(std::size_t index) const = 0;
    virtual void setExpanded(std::size_t index, bool expanded) = 0;
};

class ItemModel
{
public:
    ItemModel() = default;
    virtual ~ItemModel() = default;
    ItemModel(const ItemModel&) = delete;
    ItemModel& operator=(const ItemModel&) = delete;

    [[nodiscard]] virtual std::size_t count() const = 0;
    // The levels of its elements, nullptr when it is not a tree.
    [[nodiscard]] virtual TreeLevels* levels()
    {
        return nullptr;
    }

    // U26: moves the element to another index (the one it has once moved), as a view whose rows the user reorders asks;
    // false when the model does not move its elements itself (the program does it).
    virtual bool moveElement(std::size_t /*from*/, std::size_t /*to*/)
    {
        return false;
    }

    Signal<const ModelChange&> elementsChanged;
};

} // namespace ikizama::gui
