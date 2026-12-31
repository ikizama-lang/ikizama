#pragma once

// U26: drag and drop (docs/dragdrop.md). A drag goes over the items of a window: one of the application (a ui::Drag of
// the program, items/drag.h; a row of a view) or of the system (files and texts dragged from another application, which
// SDL tells: SDL_EVENT_DROP_*). The router of the window (InputRouter::dragOver()) gives it to the topmost item under the
// pointer that accepts drops (Item::acceptsDrops(): a DropArea, a field of text, a view) and takes it; the item chooses
// the action (copy, move, link) among those the source allows, and at the release it receives the drop.
#include "items/input.h"
#include "items/mimedata.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui {

class Item;

namespace formats {
// U26: the rows of a view dragged by the user (ItemView::setReorderable()): the index of the row, as a text.
inline constexpr std::string_view Row = "application/x-ikizama-row";
} // namespace formats

enum class DropAction : std::uint8_t {
    None,
    Copy,
    Move,
    Link,
};

// The actions as bits.
using DropActions = std::uint8_t;
namespace dropActions {
inline constexpr DropActions None = 0;
inline constexpr DropActions Copy = 1;
inline constexpr DropActions Move = 2;
inline constexpr DropActions Link = 4;
inline constexpr DropActions All = 7;
} // namespace dropActions

[[nodiscard]] constexpr DropActions actionBit(DropAction action)
{
    return action == DropAction::None ? dropActions::None : DropActions(1u << (unsigned(action) - 1));
}
[[nodiscard]] const char* dropActionName(DropAction action);

// A drag in progress, as the items it goes over see it.
struct DragInfo
{
    // The data it carries: all of it for a drag of the application; from the system, only at the drop (SDL tells nothing
    // before), empty until then.
    std::shared_ptr<const MimeData> data;
    // The formats known: those of the data; from the system, none before the drop (formatsKnown false).
    std::vector<std::string> formats;
    bool formatsKnown = true;
    // From another application.
    bool external = false;
    // The item of the application it started from (nullptr: from the system, or gone).
    std::weak_ptr<Item> source;
    // What the source allows, and what the user asks (the modifiers: Ctrl copies, Shift moves, both link).
    DropActions actions = dropActions::Copy | dropActions::Move;
    DropAction proposed = DropAction::Move;
    Modifiers modifiers = modifiers::None;

    // The action that a target takes when it does not choose: the proposed one, else the first one allowed.
    [[nodiscard]] DropAction defaultAction() const;
    // The format is in the drag, or may be (from the system before the drop: only text and files can come).
    [[nodiscard]] bool mayHave(std::string_view format) const;
};

// What a target answers, shared with the events that the scripts receive (they may keep them: their writes then do
// nothing).
struct DragDecision
{
    bool accepted = true;
    DropAction action = DropAction::None;
};

// An event of a drag to an item (Item::dragEnter(), ...), in the units of the item. The item ignores it (refused) or
// accepts it with an action among drag->actions (the default one when it does not say).
struct DragEvent
{
    Point position;
    Point scenePosition;
    const DragInfo* drag = nullptr;
    std::shared_ptr<DragDecision> decision = std::make_shared<DragDecision>();

    [[nodiscard]] bool accepted() const
    {
        return decision->accepted;
    }
    [[nodiscard]] DropAction action() const
    {
        return decision->action;
    }
    void ignore()
    {
        decision->accepted = false;
    }
    // Accepts with the action: one the source does not allow refuses.
    void accept(DropAction action);
    void accept()
    {
        decision->accepted = true;
    }
};

} // namespace ikizama::gui
