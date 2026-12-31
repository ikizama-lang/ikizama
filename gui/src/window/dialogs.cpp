#include "window/dialogs.h"

namespace ikizama::gui {

std::string describeDialog(const DialogRequest& request)
{
    static constexpr const char* Kinds[] = {"open file", "open files", "save file", "choose folder", "message"};
    std::string text = Kinds[std::size_t(request.kind)];
    text += " \"" + request.title + "\"";

    if (request.isMessage()) {
        text += " \"" + request.text + "\" [";

        for (std::size_t index = 0; index < request.buttons.size(); ++index) {
            text += (index > 0 ? ", " : "") + request.buttons[index];
        }

        return text + "]";
    }

    if (!request.location.empty()) {
        text += " at " + request.location;
    }

    if (!request.filters.empty()) {
        text += " (";

        for (std::size_t index = 0; index < request.filters.size(); ++index) {
            text += (index > 0 ? "; " : "") + request.filters[index].first + ":";

            for (const std::string& extension : request.filters[index].second) {
                text += " " + extension;
            }
        }

        text += ")";
    }

    return text;
}

} // namespace ikizama::gui
