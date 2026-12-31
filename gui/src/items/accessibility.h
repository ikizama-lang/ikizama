#pragma once

// U28: the accessibility of the items (DU10, docs/accessibility.md). Every item says what it is to a person who does not
// see it: a role (button, check box, list), a name ("Save"), a description, a value, its states (checked, expanded,
// disabled) and the actions it takes (click, increment, expand). The C++ items say it for their kind (a Text is a label,
// a TextEdit a text box, a row of a view a list item), the controls of the library and the programs with the properties
// `accessibleRole`, `accessibleName`, `accessibleDescription`, `accessibleState`, `accessibleValue`; a name not given is
// deduced from the texts inside the item (the caption of a button).
//
// The **accessibility tree** of a window is made of the items that are something (a role other than None), each with the
// nearest such ones inside it as its children: the rectangles, the layouts and the texts of a button are left out. It is one
// source for three readers (DU14): the screen readers through AccessKit (platform/accessibility.h, the nodes as plain data
// sent to the main thread), the textual tree of `ikizama-gui drive` and of the tests (dumpAccessibilityTree()), and the
// selectors (`button "Save"` finds the items whose role is button).
//
//     @1 window "Settings" [0,0 400x300]
//       @4 group "Account" [16,16 368x120]
//         @7 textbox #email "Email" [32,40 336x32] focused value="ada@example.com"
//         @12 checkbox "Remember me" [32,84 140x24] checked
//       @20 button #save "Save" [304,256 80x32]
#include "render/geometry.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

class Item;

// What an item is, as the screen readers name it (the roles of ARIA and of AccessKit). The textual tree writes them in lower
// case, as ARIA does (`checkbox`, `menuitem`).
enum class AccessibleRole : std::uint8_t {
    // The role of the kind of the item (a Text is a Label, a TextEdit a TextInput, an Item None); a program that writes it
    // gets that one back.
    Automatic,
    // Nothing for a person: what is inside it belongs to the node around it (a rectangle, a layout, a decoration).
    None,
    Window,
    Group,
    Pane,
    Button,
    CheckBox,
    RadioButton,
    Switch,
    Slider,
    SpinButton,
    ProgressBar,
    ComboBox,
    TextInput,
    Label,
    Heading,
    Image,
    Link,
    List,
    ListItem,
    Tree,
    TreeItem,
    Table,
    Row,
    Cell,
    ColumnHeader,
    TabList,
    Tab,
    TabPanel,
    Menu,
    MenuBar,
    MenuItem,
    MenuItemCheckBox,
    MenuItemRadio,
    Separator,
    ToolBar,
    Dialog,
    AlertDialog,
    ToolTip,
    ScrollBar,
    Splitter,
    Status,
    Alert,
    RadioGroup,
};

// The roles in the order of the enum, as the module `ui` declares them (`ui::Role::CheckBox`).
[[nodiscard]] const std::vector<std::string_view>& accessibleRoleNames();
// `checkbox`: the name of the textual tree and of the selectors.
[[nodiscard]] std::string_view roleName(AccessibleRole role);
// The role of a name of the textual tree (any case), nullopt for none.
[[nodiscard]] std::optional<AccessibleRole> roleNamed(std::string_view name);

// The states of a node, as bits.
namespace accessible {

using States = std::uint32_t;
inline constexpr States Focusable = 1u << 0;
inline constexpr States Focused = 1u << 1;
inline constexpr States Disabled = 1u << 2;
inline constexpr States Checked = 1u << 3;
// The third state of a check box (`partial`).
inline constexpr States Mixed = 1u << 4;
inline constexpr States Selected = 1u << 5;
inline constexpr States Expanded = 1u << 6;
inline constexpr States Collapsed = 1u << 7;
// A button that stays down (a tool button that is on).
inline constexpr States Pressed = 1u << 8;
inline constexpr States Busy = 1u << 9;
inline constexpr States Invalid = 1u << 10;
inline constexpr States Required = 1u << 11;
inline constexpr States ReadOnly = 1u << 12;
inline constexpr States Modal = 1u << 13;
inline constexpr States Multiline = 1u << 14;
inline constexpr States Password = 1u << 15;
inline constexpr States Multiselectable = 1u << 16;
// Scrolled away or out of the window: in the tree, not seen.
inline constexpr States Offscreen = 1u << 17;
// A column sorted.
inline constexpr States Ascending = 1u << 18;
inline constexpr States Descending = 1u << 19;
// A choice opens a popup (a combo box, a menu item with a submenu).
inline constexpr States HasPopup = 1u << 20;

// The actions a node takes, as bits.
using Actions = std::uint32_t;

} // namespace accessible

// What a screen reader (or a test) asks a node to do. Each one is done as a user would (items/accessibility.cpp,
// performAccessibleAction()): a click is a click, an increment the key that increments.
enum class AccessibleAction : std::uint8_t {
    Click,
    Focus,
    Increment,
    Decrement,
    Expand,
    Collapse,
    // Its value (a text box): AccessibleActionRequest::value.
    SetValue,
    // The text selected in a text box (or at its caret) becomes AccessibleActionRequest::value, as when it is typed.
    ReplaceSelection,
    ScrollIntoView,
    ScrollUp,
    ScrollDown,
    ScrollLeft,
    ScrollRight,
    ShowContextMenu,
};

// `click`, `set-value`: the names of the textual tree and of `ikizama-gui drive` (`act`).
[[nodiscard]] std::string_view actionName(AccessibleAction action);
[[nodiscard]] std::optional<AccessibleAction> actionNamed(std::string_view name);

[[nodiscard]] constexpr accessible::Actions actionBit(AccessibleAction action)
{
    return accessible::Actions(1) << unsigned(action);
}

enum class AccessibleOrientation : std::uint8_t {
    Unknown,
    Horizontal,
    Vertical,
};

// What an item says of itself, before it is a node: Item::accessible() fills it for its kind, accessibleInfo() adds what
// the program wrote and what is deduced.
struct AccessibleInfo
{
    AccessibleRole role = AccessibleRole::None;
    std::string name;
    std::string description;
    // The value as a text ("40", "70%", the text of a field).
    std::string value;
    // What a field of text shows while it is empty.
    std::string placeholder;
    // The keys that run it, as the platform writes them (`Ctrl+S`, `⌘S`).
    std::string shortcut;
    accessible::States states = 0;
    // The words of `accessibleState` that are no state of the screen readers: kept for the textual tree (`state=open`).
    std::vector<std::string> otherStates;
    accessible::Actions actions = 0;
    // A number, for a slider, a spin box, a progress bar (read from the value when it starts with a number).
    std::optional<double> numericValue;
    std::optional<double> minimum;
    std::optional<double> maximum;
    // The level in a tree (1 for the first), the place in its set (1 for the first) and the size of the set; 0: unknown.
    int level = 0;
    int position = 0;
    int setSize = 0;
    // A table: its rows and columns; a cell: its row and column (1 for the first).
    int rowCount = 0;
    int columnCount = 0;
    AccessibleOrientation orientation = AccessibleOrientation::Unknown;
    // The name is the texts inside it: they are not nodes of their own (the labels of an item of a list).
    bool nameFromContent = false;

    [[nodiscard]] bool has(accessible::States state) const
    {
        return (states & state) != 0;
    }
    [[nodiscard]] bool takes(AccessibleAction action) const
    {
        return (actions & actionBit(action)) != 0;
    }
    void add(AccessibleAction action)
    {
        actions |= actionBit(action);
    }

    friend bool operator==(const AccessibleInfo&, const AccessibleInfo&) = default;
};

// The words of the states in the textual tree, in a fixed order (`checked`, `expanded`, `disabled`).
[[nodiscard]] std::vector<std::string_view> stateWords(accessible::States states);
// The state of a word of `accessibleState` (`checked`, `partial`, `expanded`, ...), 0 when it is none.
[[nodiscard]] accessible::States stateOfWord(std::string_view word);

// The children of a node of this role are part of it (a button, a check box, a tab, a slider: what is inside them is
// their look and their name, never nodes of their own), as in ARIA.
[[nodiscard]] bool hasPresentationalChildren(AccessibleRole role);
// A node of this role without a name of its own takes the texts inside it as its name.
[[nodiscard]] bool takesNameFromContent(AccessibleRole role);
// A node of this role is used (clicked, typed into, moved): a person needs its name (the check `unnamed`).
[[nodiscard]] bool isInteractiveRole(AccessibleRole role);

// The item as the accessibility tree sees it: what it says (Item::accessible()), then what the program wrote
// (`accessibleRole`, `accessibleName`, ...), then the name deduced from its texts, and the states of every item (disabled,
// focusable). Its focus (the node of the focus is found by the tree) and whether it is shown are not in it.
[[nodiscard]] AccessibleInfo accessibleInfo(const Item& item);
// The item is a node of the accessibility tree: shown, with a role, and a label or an image that says something.
[[nodiscard]] bool isAccessibleNode(const Item& item, const AccessibleInfo& info);
// The texts read inside the item (its own, else those of its visible descendants, separated by spaces): the name of a
// node that takes it from its content, and the text of the selectors.
[[nodiscard]] std::string readableText(const Item& item);

// A node of the accessibility tree, plain data: what the VM thread sends to the main thread for the screen readers
// (window/frame.h, AccessibilityUpdate).
struct AccessibleNode
{
    // The reference of the item (Item::reference()): never reused in an application.
    std::uint64_t id = 0;
    AccessibleInfo info;
    // In the units of the window, from its top left corner.
    Rect bounds;
    std::vector<std::uint64_t> children;

    friend bool operator==(const AccessibleNode&, const AccessibleNode&) = default;
};

struct AccessibleTree
{
    // The node of the window first, then the others depth first (in the order the items are, which is not always the
    // order of reading: the children of a view are in the order they are read).
    std::vector<AccessibleNode> nodes;
    // The node of the keyboard focus (the window's when nothing has it).
    std::uint64_t focus = 0;

    // The nodes as they are read: depth first, each one's children in their order; with the depth of each one.
    [[nodiscard]] std::vector<std::pair<const AccessibleNode*, std::size_t>> inOrder() const;
};

// The accessibility tree of the items of a window: its root item is the node of the window (role Window, named by the
// title; the role of a popup in a window of its own), or of an item and what is inside it (its node first, even when it
// is none). The layout must be up to date.
[[nodiscard]] AccessibleTree buildAccessibleTree(const Item& root, std::string_view title);
// The node of an item: the item itself when it is a node, else the nearest ancestor that is one (the node of the focus of
// a field inside a control).
[[nodiscard]] const Item* accessibleNodeOf(const Item& item);
// The node that stands for an item a person names (a selector): the item's own node, else the first node inside it (the
// text box of a field made of items), else the node around it.
[[nodiscard]] const Item* accessibleNodeFor(const Item& item);

struct AccessibleTreeOptions
{
    std::size_t maximumText = 60;
    bool references = true;
    // The actions of each node (`actions=click,focus`).
    bool actions = false;
    // Leave out the nodes out of sight (scrolled away, out of the window) with those inside them.
    bool onlyVisible = false;
    // Only the nodes that are used (isInteractiveRole(), or that take a click), as a list without indentation.
    bool interactive = false;
};

// The textual tree of the accessibility (the default view of `ikizama-gui drive`, `ui::test::accessibilityTree()`): one
// line per node, `@ref role #name "name" [x,y wxh] states value="..."`, indented by depth.
[[nodiscard]] std::string dumpAccessibilityTree(const Item& root,
                                                std::string_view title,
                                                const AccessibleTreeOptions& options = {});
// The line of a node alone (without the line break).
[[nodiscard]] std::string describeAccessibleNode(const AccessibleNode& node,
                                                 const Item* item,
                                                 const AccessibleTreeOptions& options = {});

// What a screen reader asks of a node.
struct AccessibleActionRequest
{
    AccessibleAction action = AccessibleAction::Click;
    std::uint64_t target = 0;
    std::string value;
    std::optional<double> numericValue;
};

} // namespace ikizama::gui
