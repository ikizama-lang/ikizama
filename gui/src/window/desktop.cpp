#include "window/desktop.h"

namespace ikizama::gui {

namespace {

void describeEntries(const std::vector<SystemMenuEntry>& entries, int depth, std::vector<std::string>& lines)
{
    const std::string indent(std::size_t(depth) * 2, ' ');

    for (const SystemMenuEntry& entry : entries) {
        if (entry.kind == SystemMenuEntry::Kind::Separator) {
            lines.push_back(indent + "---");
            continue;
        }

        std::string line = indent;

        if (!entry.enabled) {
            line += "(disabled) ";
        }

        if (entry.checkable) {
            line += entry.checked ? "[x] " : "[ ] ";
        }

        line += entry.text;

        if (entry.kind == SystemMenuEntry::Kind::Menu) {
            line += " >";
        }

        lines.push_back(std::move(line));

        if (entry.kind == SystemMenuEntry::Kind::Menu) {
            describeEntries(entry.entries, depth + 1, lines);
        }
    }
}

void findEntries(const std::vector<SystemMenuEntry>& entries,
                 const std::string& prefix,
                 const std::string& path,
                 std::vector<const SystemMenuEntry*>& found)
{
    for (const SystemMenuEntry& entry : entries) {
        if (entry.kind == SystemMenuEntry::Kind::Separator) {
            continue;
        }

        const std::string full = prefix.empty() ? entry.text : prefix + " > " + entry.text;

        if (entry.text == path || full == path) {
            found.push_back(&entry);
        }

        if (entry.kind == SystemMenuEntry::Kind::Menu) {
            findEntries(entry.entries, full, path, found);
        }
    }
}

} // namespace

std::string describeNotification(const NotificationRequest& request)
{
    std::string text = "\"" + request.title + "\"";

    if (!request.body.empty()) {
        text += " \"" + request.body + "\"";
    }

    if (!request.actions.empty()) {
        text += " [";

        for (std::size_t index = 0; index < request.actions.size(); ++index) {
            text += (index > 0 ? ", " : "") + request.actions[index];
        }

        text += "]";
    }

    return text;
}

std::vector<std::string> describeTray(const TrayData& tray)
{
    std::vector<std::string> lines;
    std::string head = "tray \"" + tray.toolTip + "\"";

    if (!tray.iconSource.empty()) {
        head += " (" + tray.iconSource + ")";
    }

    lines.push_back(std::move(head));
    describeEntries(tray.menu, 1, lines);
    return lines;
}

const SystemMenuEntry* findTrayEntry(const TrayData& tray, const std::string& path, bool& ambiguous)
{
    std::vector<const SystemMenuEntry*> found;
    findEntries(tray.menu, {}, path, found);
    ambiguous = found.size() > 1;
    return found.size() == 1 ? found.front() : nullptr;
}

} // namespace ikizama::gui
