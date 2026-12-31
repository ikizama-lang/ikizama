#include "items/action.h"

#include "items/item.h"
#include "items/menu.h"
#include "items/popup.h"
#include "items/scene.h"
#include "items/scenehost.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <utility>

namespace ikizama::gui {

namespace {

template <typename T>
bool change(T& field, T value)
{
    if (field == value) {
        return false;
    }

    field = std::move(value);
    return true;
}

// An action that works in a part of a window: the item it is in.
struct Candidate
{
    Action* action = nullptr;
    Item* owner = nullptr;
};

// The actions of the item and of what is shown inside it (the item is shown and enabled). The content of a popup is
// inside its item: closed, or open in a window of its own; open in the window, it is among the children of the root.
void collect(Item& item, std::vector<Candidate>& found)
{
    for (const auto& action : item.actions()) {
        found.push_back({action.get(), &item});
    }

    if (Action* used = item.usedAction(); used != nullptr) {
        found.push_back({used, &item});
    }

    for (const auto& child : item.children()) {
        // A popup is never shown itself; the bar of the menus of a window whose menus are in the bar of the system is not.
        const auto* bar = dynamic_cast<const MenuBar*>(child.get());
        const bool shown = child->isVisible() || dynamic_cast<const PopupBase*>(child.get()) != nullptr ||
                           (bar != nullptr && bar->isSystem());
        if (shown && child->isEnabled()) {
            collect(*child, found);
        }
    }

    if (auto* popup = dynamic_cast<PopupBase*>(&item); popup != nullptr) {
        Item& content = popup->content();

        if ((!popup->isOpened() || popup->ownWindow() != nullptr) && content.isVisible() && content.isEnabled()) {
            collect(content, found);
        }
    }
}

// The parent of an item, the item of a popup for its content.
Item* above(const Item& item)
{
    if (item.parent() != nullptr) {
        return item.parent();
    }

    if (const auto* content = dynamic_cast<const PopupContent*>(&item); content != nullptr) {
        return content->owner();
    }

    return nullptr;
}

bool takes(const Action& action, const KeyEvent& event, bool mac)
{
    if (!action.isEnabled()) {
        return false;
    }

    const auto chords = action.shortcuts(mac);
    return std::any_of(chords.begin(), chords.end(), [&](const KeyChord& chord) { return matchesChord(chord, event); });
}

// The distinct actions among the candidates.
std::vector<Action*> distinct(const std::vector<Candidate>& candidates)
{
    std::vector<Action*> actions;

    for (const Candidate& candidate : candidates) {
        if (std::find(actions.begin(), actions.end(), candidate.action) == actions.end()) {
            actions.push_back(candidate.action);
        }
    }

    return actions;
}

std::string named(const Action& action)
{
    const std::string text = parseMnemonic(action.text()).text;
    return text.empty() ? "(an action without a text)" : "\"" + text + "\"";
}

// Runs the one action, or tells that there are several. True when there was one at least.
bool run(Scene& scene, const std::vector<Action*>& actions, const KeyEvent& event, bool mac)
{
    if (actions.empty()) {
        return false;
    }

    if (actions.size() > 1) {
        std::string names;

        for (std::size_t index = 0; index < actions.size(); ++index) {
            names += (index == 0 ? "" : index + 1 == actions.size() ? " and " : ", ") + named(*actions[index]);
        }

        scene.warn("error[U0016]: the shortcut " + shortcutText({event.key, event.modifiers}, mac) + " is of " +
                   std::to_string(actions.size()) + " actions, " + names + ": none of them runs");
        return true;
    }

    // The action may be dropped by what it runs.
    const auto held = actions.front()->weak_from_this().lock();
    actions.front()->trigger();
    return true;
}

// The window whose actions a key of the scene goes to (the one of a popup in a window of its own is its item's), and
// where they are in it: the content of the popup that has the keys, else everything.
std::pair<Scene*, Item*> windowOf(Scene& scene)
{
    if (PopupBase* owner = scene.owner(); owner != nullptr) {
        return {owner->scene(), &owner->content()};
    }

    if (Item* bounds = scene.focusBounds(); bounds != nullptr) {
        return {&scene, bounds};
    }

    return {&scene, &scene.root()};
}

std::vector<Candidate> candidatesIn(Scene& scene, Item& root)
{
    std::vector<Candidate> found;

    if (root.isVisible() && root.isEnabled()) {
        collect(root, found);
    }

    // Under an overlay that does not take the keys nothing works.
    std::erase_if(found, [&](const Candidate& candidate) {
        return candidate.owner->scene() == &scene && scene.isBlocked(*candidate.owner);
    });
    return found;
}

} // namespace

void Action::setText(std::string text)
{
    if (change(m_text, std::move(text))) {
        changed.emit();
    }
}

void Action::setIcon(std::string icon)
{
    if (change(m_icon, std::move(icon))) {
        changed.emit();
    }
}

bool Action::setShortcut(std::string shortcut)
{
    if (!shortcut.empty() && !parseShortcut(shortcut, false)) {
        return false;
    }

    const bool standard = m_standard.has_value();
    m_standard.reset();

    if (change(m_shortcut, std::move(shortcut)) || standard) {
        changed.emit();
    }

    return true;
}

void Action::setStandardKey(std::optional<StandardKey> key)
{
    const bool written = !m_shortcut.empty();
    m_shortcut.clear();

    if (change(m_standard, key) || written) {
        changed.emit();
    }
}

std::vector<KeyChord> Action::shortcuts(bool mac) const
{
    if (m_standard) {
        return standardShortcuts(*m_standard, mac);
    }

    if (const auto chord = parseShortcut(m_shortcut, mac); chord && !m_shortcut.empty()) {
        return {*chord};
    }

    return {};
}

std::string Action::shortcutText(bool mac) const
{
    const auto chords = shortcuts(mac);
    return chords.empty() ? std::string() : gui::shortcutText(chords.front(), mac);
}

void Action::setContext(ShortcutContext context)
{
    if (change(m_context, context)) {
        changed.emit();
    }
}

void Action::setEnabled(bool enabled)
{
    if (change(m_enabled, enabled)) {
        changed.emit();
    }
}

void Action::setCheckable(bool checkable)
{
    if (change(m_checkable, checkable)) {
        changed.emit();
    }
}

void Action::setChecked(bool checked)
{
    if (change(m_checked, checked)) {
        changed.emit();
    }
}

void Action::setToolTip(std::string toolTip)
{
    if (change(m_toolTip, std::move(toolTip))) {
        changed.emit();
    }
}

bool Action::trigger()
{
    if (!m_enabled) {
        return false;
    }

    if (m_checkable) {
        setChecked(!m_checked);
        toggled.emit(m_checked);
    }

    triggered.emit();
    return true;
}

bool triggerShortcut(Scene& scene, const KeyEvent& event)
{
    const bool mac = scene.host().conventions().mac;
    const auto [window, root] = windowOf(scene);

    if (window == nullptr) {
        return false;
    }

    const std::vector<Candidate> inWindow = candidatesIn(*window, *root);
    const auto matching = [&](const std::vector<Candidate>& candidates, auto&& keep) {
        std::vector<Candidate> kept;

        for (const Candidate& candidate : candidates) {
            if (keep(candidate) && takes(*candidate.action, event, mac)) {
                kept.push_back(candidate);
            }
        }

        return kept;
    };
    // Those of the item with the focus and of its parents, the nearest first.
    const std::vector<Candidate> ofItems = matching(
        inWindow, [](const Candidate& candidate) { return candidate.action->context() == ShortcutContext::Item; });
    for (Item* item = scene.input().focusItem(); item != nullptr && !ofItems.empty(); item = above(*item)) {
        std::vector<Candidate> here;
        std::copy_if(ofItems.begin(), ofItems.end(), std::back_inserter(here), [&](const Candidate& candidate) {
            return candidate.owner == item;
        });

        if (run(scene, distinct(here), event, mac)) {
            return true;
        }
    }

    // Those of the window.
    if (run(scene,
            distinct(matching(
                inWindow,
                [](const Candidate& candidate) { return candidate.action->context() != ShortcutContext::Item; })),
            event,
            mac)) {
        return true;
    }

    // Those of the application, in its other windows.
    std::vector<Candidate> elsewhere;

    for (Scene* other : scene.host().applicationScenes()) {
        if (other == window || other == &scene || other->owner() != nullptr) {
            continue;
        }

        for (const Candidate& candidate : candidatesIn(*other, other->root())) {
            if (candidate.action->context() == ShortcutContext::Application && takes(*candidate.action, event, mac)) {
                elsewhere.push_back(candidate);
            }
        }
    }

    return run(scene, distinct(elsewhere), event, mac);
}

std::vector<ActiveAction> activeActions(Scene& scene)
{
    std::vector<ActiveAction> result;

    for (const Candidate& candidate : candidatesIn(scene, scene.root())) {
        result.push_back({candidate.action, candidate.owner});
    }

    return result;
}

} // namespace ikizama::gui
