#pragma once

// U12b: the checks of the layout (DU14, docs/testing.md "Checking the layout"): what a person would see is wrong in a
// window without being told where to look. `check` of `ikizama-gui drive`, `ui::test::checkLayout()` of the tests. Each
// problem has a kind, the item with its reference and its rectangle in the window:
//
//     cut       a text larger than its box and not elided: it overflows it, or the clip of an ancestor cuts it
//     elided    a text that does not show all of itself (an ellipsis, lines beyond the maximum)
//     overlap   two items that take the mouse overlap, neither inside the other
//     covered   an item that takes the mouse cannot be clicked at its center: another one is over it
//     outside   an item that takes the mouse, or a text, goes out of the window (not scrolled away in a Flickable)
//     empty     an item without a size that shows something (its children, its text)
//     small     an item that takes the mouse smaller than 24×24 units (WCAG 2.5.8): hard to hit
//     tab       an item that takes the mouse but cannot be reached with Tab (DU10): nor its parent
//
// U28, what a person who does not see well, or not at all, would find wrong:
//
//     unnamed   a control without a name in the accessibility tree: a screen reader says only "button"
//     contrast  a text whose color is too close to what is under it (WCAG 1.4.3: 4.5:1, 3:1 for large text)
//     taborder  Tab goes back against the order of reading (up in the same column, or back along a line)
#include "render/geometry.h"
#include "testing/selector.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

class Item;

namespace apptest {

struct LayoutProblem
{
    std::string kind;
    std::shared_ptr<Item> item;
    WindowId window = 0;
    // Its rectangle in the window, as the textual tree writes it.
    Rect rect;
    // What is wrong, for a person: "the text needs 120x17, its box is 80x17".
    std::string message;
};

struct LayoutCheckOptions
{
    // The kinds left out.
    std::vector<std::string> ignore;
    // Only the items inside this one (and itself); nullptr: the windows.
    const Item* within = nullptr;
};

// The kinds of the problems, in the order of the checks.
[[nodiscard]] const std::vector<std::string_view>& layoutProblemKinds();

// The problems of the windows, in the order of their trees. The layout must be up to date.
[[nodiscard]] std::vector<LayoutProblem> checkLayout(const std::vector<SearchedWindow>& windows,
                                                     const LayoutCheckOptions& options = {});

// `small @12 MouseArea [10,10 16x16]: 16x16 is smaller than 24x24 ...`: one line (the item as the tree writes it, with its
// reference).
[[nodiscard]] std::string formatProblem(const LayoutProblem& problem);

// The kinds written in a text: separated by commas, spaces or `+`; error set for an unknown one.
[[nodiscard]] std::vector<std::string> parseProblemKinds(std::string_view text, std::string& error);

} // namespace apptest
} // namespace ikizama::gui
