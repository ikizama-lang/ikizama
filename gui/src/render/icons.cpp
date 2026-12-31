#include "render/icons.h"

#include <algorithm>

namespace ikizama::gui {

std::optional<std::string_view> iconSvg(std::string_view name)
{
    const auto icons = embeddedIcons();
    const auto found =
        std::lower_bound(icons.begin(), icons.end(), name, [](const EmbeddedIcon& icon, std::string_view key) {
            return icon.name < key;
        });
    if (found == icons.end() || found->name != name) {
        return std::nullopt;
    }

    return found->svg;
}

} // namespace ikizama::gui
