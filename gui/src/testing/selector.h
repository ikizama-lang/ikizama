#pragma once

// U12: the selectors of the items (DU14, docs/testing.md): how a test, or whoever drives an application, names the
// item it means as a person would, by what it is and what it says, not by its position.
//
//     button "Save"              a type (the class of the script or of the library, any case) and a text
//     #total                     a name
//     "Save"                     the item that has this text itself
//     ~"items left"              ... that contains it, any case
//     #card >> button "Save"     a button anywhere inside the item #card (`>`: a child of it)
//     row:nth(2) >> #price       the second of those found, in the order of the tree
//     MouseArea:hovered          in a state of the textual tree; `:visible` and `:enabled` too
//     window "Settings" >> #ok   in the window with this title
//     @12                        the reference of the textual tree
//
// A step is written without spaces but before its text. The hidden items are left out, unless a step asks for `:hidden`.
#include "render/color.h"
#include "render/geometry.h"
#include "window/events.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

class Item;
class Scene;

namespace apptest {

// A window where the selectors look.
struct SearchedWindow
{
    WindowId id = 0;
    std::string title;
    Scene* scene = nullptr;
    // U24: the window of a popup (its title is the one of the window it belongs to), and where it is in that one.
    bool popup = false;
    Rect area;
    bool modal = false;
    // U28: the color of the window under its items (the check of the contrast).
    Color background{1, 1, 1, 1};
};
// `window "Settings"`, `popup of window "Settings" at 12,40`: before its tree when there are several.
[[nodiscard]] std::string windowHeading(const SearchedWindow& window);

struct Found
{
    std::shared_ptr<Item> item;
    WindowId window = 0;
};

class Selector
{
public:
    // A selector that is not well written: error set, with where.
    [[nodiscard]] static std::optional<Selector> parse(std::string_view text, std::string& error);

    // The items that match, in the order of the windows and of their trees. The layout must be up to date
    // (Scene::updateLayout()) for the states that depend on it.
    [[nodiscard]] std::vector<Found> find(const std::vector<SearchedWindow>& windows) const;
    // Why it matches nothing, for a message: hidden items that match, or the closest candidates.
    [[nodiscard]] std::string explainNothing(const std::vector<SearchedWindow>& windows) const;
    // The selector as it was written.
    [[nodiscard]] const std::string& text() const
    {
        return m_text;
    }

private:
    struct Step
    {
        // Inside the items of the step before: anywhere, or a child of them.
        bool child = false;
        bool window = false;
        // Lower case; empty: any type.
        std::string type;
        std::optional<std::string> name;
        std::optional<std::string> itemText;
        bool contains = false;
        std::uint64_t reference = 0;
        std::vector<std::string> states;
        // 1-based; 0 all, -1 the last.
        int position = 0;

        [[nodiscard]] bool asksFor(std::string_view state) const;
    };

    [[nodiscard]] static bool matches(const Step& step, const Item& item, bool hidden);
    // The items found by the steps before `count`; hidden: the hidden items too.
    [[nodiscard]] std::vector<Found> find(const std::vector<SearchedWindow>& windows,
                                          std::size_t count,
                                          bool hidden) const;

    std::string m_text;
    std::vector<Step> m_steps;
};

// The text of an item for the selectors: its own, or else the texts of the visible items inside it, separated by spaces
// (the caption of a button made of a rectangle and a text).
[[nodiscard]] std::string textOf(const Item& item);
// The states of the item as the textual tree writes them, with `visible` and `enabled` when it is.
[[nodiscard]] std::vector<std::string> statesOf(const Item& item);

// U12b: a selector that finds exactly the item in the windows, as a person would write it (the recordings of
// `ikizama-gui --record`): its name, else its text, else its type with its text, else inside the nearest ancestor with
// a name, else its position among those of its type (`Rectangle:nth(3)`); `window "Title" >> ` first when several
// windows are open. Empty when the item is in none of them.
[[nodiscard]] std::string selectorFor(const Item& item, const std::vector<SearchedWindow>& windows);

} // namespace apptest
} // namespace ikizama::gui
