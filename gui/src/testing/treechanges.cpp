#include "testing/treechanges.h"

#include "items/accessibility.h"
#include "items/item.h"
#include "items/scene.h"
#include "items/treedump.h"

#include <algorithm>
#include <unordered_map>

namespace ikizama::gui::apptest {

namespace {

std::string quotedText(const std::string& text)
{
    // As the tree writes it: the line of an item with only its text.
    std::string result = "\"";
    std::size_t characters = 0;

    for (const char c : text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80 && characters++ == 60) {
            result += "…";
            break;
        }

        switch (c) {
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            case '\n':
                result += "\\n";
                break;
            default:
                result += c;
        }
    }

    return result + "\"";
}

} // namespace

TreeState TreeState::capture(const std::vector<SearchedWindow>& windows)
{
    TreeState state;

    for (const SearchedWindow& searched : windows) {
        Window window;
        window.id = searched.id;
        window.title = searched.title;
        window.heading = windowHeading(searched);
        window.popup = searched.popup;

        if (searched.scene == nullptr) {
            state.m_windows.push_back(std::move(window));
            continue;
        }

        const Size size = searched.scene->size();
        window.size = formatNumber(size.width) + "x" + formatNumber(size.height);
        // U28: the nodes of the accessibility tree, depth first (each after its parent), with the chain of the ancestors
        // to count the descendants.
        const AccessibleTree tree = buildAccessibleTree(searched.scene->root(), searched.title);
        std::unordered_map<std::uint64_t, std::uint64_t> parents;

        for (const auto& place : tree.inOrder()) {
            const AccessibleNode& node = *place.first;
            const Item* item = searched.scene->findReference(node.id);
            Entry entry;
            entry.shortLine = "@" + std::to_string(node.id) + " " + std::string(roleName(node.info.role));

            if (item != nullptr && !item->name().empty()) {
                entry.shortLine += " #" + item->name();
            }

            entry.namedLine = entry.shortLine + (node.info.name.empty() ? "" : " " + quotedText(node.info.name));

            entry.line = describeAccessibleNode(node, item);
            entry.text = node.info.name;

            // Scrolled away and back is no news, as a move is not.
            for (const std::string_view word : stateWords(node.info.states & ~accessible::Offscreen)) {
                entry.states.emplace_back(word);
            }

            entry.states.insert(entry.states.end(), node.info.otherStates.begin(), node.info.otherStates.end());

            if (!node.info.value.empty() && node.info.value != node.info.name) {
                entry.states.push_back("value=" + node.info.value);
            }

            const auto parent = parents.find(node.id);
            entry.parent = parent != parents.end() ? parent->second : 0;

            for (std::uint64_t ancestor = entry.parent; ancestor != 0;) {
                ++window.items[ancestor].descendants;
                const auto above = parents.find(ancestor);
                ancestor = above != parents.end() ? above->second : 0;
            }

            for (const std::uint64_t child : node.children) {
                parents.emplace(child, node.id);
            }

            window.items[node.id] = std::move(entry);
            window.order.push_back(node.id);
        }

        state.m_windows.push_back(std::move(window));
    }

    return state;
}

std::vector<std::string> TreeState::changesSince(const TreeState& before) const
{
    std::vector<std::string> changes;
    const auto findWindow = [](const TreeState& state, WindowId id) -> const Window* {
        for (const Window& window : state.m_windows) {
            if (window.id == id) {
                return &window;
            }
        }

        return nullptr;
    };
    const auto inside = [](std::size_t count) {
        return count == 0 ? std::string() : " (and " + std::to_string(count) + " inside)";
    };

    for (const Window& old : before.m_windows) {
        if (findWindow(*this, old.id) == nullptr) {
            changes.push_back("- " + old.heading);
        }
    }

    const bool several =
        std::count_if(m_windows.begin(), m_windows.end(), [](const Window& window) { return !window.popup; }) > 1;
    for (const Window& window : m_windows) {
        const Window* old = findWindow(before, window.id);

        if (old == nullptr) {
            changes.push_back("+ " + window.heading + " " + window.size);
            continue;
        }

        const std::string prefix = window.popup ? "popup " : several ? "window \"" + window.title + "\" " : "";

        if (old->title != window.title) {
            changes.push_back("~ " + prefix + "title \"" + window.title + "\" (was \"" + old->title + "\")");
        }

        if (old->size != window.size) {
            changes.push_back("~ " + prefix + "size " + window.size + " (was " + old->size + ")");
        }

        // The items gone: the topmost of each subtree.
        for (const std::uint64_t reference : old->order) {
            const Entry& entry = old->items.at(reference);

            if (!window.items.contains(reference) && (entry.parent == 0 || window.items.contains(entry.parent))) {
                changes.push_back("- " + prefix + entry.namedLine + inside(entry.descendants));
            }
        }

        for (const std::uint64_t reference : window.order) {
            const Entry& entry = window.items.at(reference);
            const auto found = old->items.find(reference);

            if (found == old->items.end()) {
                if (entry.parent == 0 || old->items.contains(entry.parent)) {
                    changes.push_back("+ " + prefix + entry.line + inside(entry.descendants));
                }

                continue;
            }

            const Entry& was = found->second;
            std::string change;

            if (entry.text != was.text) {
                change += " " + quotedText(entry.text) + " (was " + quotedText(was.text) + ")";
            }

            for (const std::string& state : entry.states) {
                if (std::find(was.states.begin(), was.states.end(), state) == was.states.end()) {
                    change += " +" + state;
                }
            }

            for (const std::string& state : was.states) {
                if (std::find(entry.states.begin(), entry.states.end(), state) == entry.states.end()) {
                    change += " -" + state;
                }
            }

            if (!change.empty()) {
                // Its name, unless the change is of its name.
                changes.push_back("~ " + prefix + (entry.text != was.text ? entry.shortLine : entry.namedLine) +
                                  change);
            }
        }
    }

    return changes;
}

} // namespace ikizama::gui::apptest
