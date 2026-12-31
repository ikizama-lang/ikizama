#pragma once

// U12b: what an action changed in the windows, in short (DU14): the answer of a command of `ikizama-gui drive` tells
// it, so that whoever drives the application sees the effect of a click without reading the whole tree again.
//
//     + window "Settings" 400x300
//     + @14 dialog #dialog "Settings" [20,20 200x120] modal (and 3 inside)
//     - @9 label "Loading…"
//     ~ @3 label "1" (was "0")
//     ~ @7 checkbox "Wrap" +checked +focused
//
// U28: the nodes are those of the accessibility tree (items/accessibility.h), told by their references (`@n`, never reused
// in a window): a page that goes is one line, not one per rectangle. The nodes that only moved or changed their size are
// left out: a text that grows moves those after it, which is not news.
#include "testing/selector.h"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::apptest {

// The items of the windows at a moment.
class TreeState
{
public:
    // The layout must be up to date.
    [[nodiscard]] static TreeState capture(const std::vector<SearchedWindow>& windows);

    // The changes from `before` to this state, in the order of the trees: windows opened and closed, items come and
    // gone (the topmost of a subtree, with the number of those inside it), texts and states changed.
    [[nodiscard]] std::vector<std::string> changesSince(const TreeState& before) const;

private:
    struct Entry
    {
        // `@3 checkbox #name`, and with its name: `@3 checkbox #name "Wrap"`.
        std::string shortLine;
        std::string namedLine;
        // The line of the tree, without the states.
        std::string line;
        std::string text;
        std::vector<std::string> states;
        // The reference of its parent (0: the root), and how many items are inside it.
        std::uint64_t parent = 0;
        std::size_t descendants = 0;
    };
    struct Window
    {
        WindowId id = 0;
        std::string title;
        std::string heading;
        bool popup = false;
        std::string size;
        // By reference, and in the order of the tree.
        std::map<std::uint64_t, Entry> items;
        std::vector<std::uint64_t> order;
    };

    std::vector<Window> m_windows;
};

} // namespace ikizama::gui::apptest
