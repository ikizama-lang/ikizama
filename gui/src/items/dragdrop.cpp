#include "items/dragdrop.h"

#include <algorithm>

namespace ikizama::gui {

const char* dropActionName(DropAction action)
{
    switch (action) {
        case DropAction::Copy:
            return "copy";
        case DropAction::Move:
            return "move";
        case DropAction::Link:
            return "link";
        case DropAction::None:
            break;
    }

    return "none";
}

DropAction DragInfo::defaultAction() const
{
    if ((actions & actionBit(proposed)) != 0) {
        return proposed;
    }

    for (const DropAction action : {DropAction::Move, DropAction::Copy, DropAction::Link}) {
        if ((actions & actionBit(action)) != 0) {
            return action;
        }
    }

    return DropAction::None;
}

bool DragInfo::mayHave(std::string_view format) const
{
    if (!formatsKnown) {
        return MimeData::isText(format) || format == formats::UriList;
    }

    if (MimeData::isText(format)) {
        return std::any_of(formats.begin(), formats.end(), [](const std::string& f) { return MimeData::isText(f); });
    }

    return std::find(formats.begin(), formats.end(), format) != formats.end();
}

void DragEvent::accept(DropAction action)
{
    if (drag != nullptr && (drag->actions & actionBit(action)) == 0) {
        decision->accepted = false;
        return;
    }

    decision->accepted = action != DropAction::None;
    decision->action = action;
}

} // namespace ikizama::gui
