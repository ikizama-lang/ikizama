#include "items/accessibility.h"

#include "items/inputrouter.h"
#include "items/item.h"
#include "items/itemview.h"
#include "items/mousearea.h"
#include "items/scene.h"
#include "items/treedump.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <unordered_map>

namespace ikizama::gui {

namespace {

// In the order of the enum: the names of `ui::Role`, and those of the textual tree.
constexpr std::array<std::pair<std::string_view, std::string_view>, 45> Roles{{
    {"Automatic", "automatic"},
    {"None", "none"},
    {"Window", "window"},
    {"Group", "group"},
    {"Pane", "pane"},
    {"Button", "button"},
    {"CheckBox", "checkbox"},
    {"RadioButton", "radio"},
    {"Switch", "switch"},
    {"Slider", "slider"},
    {"SpinButton", "spinbutton"},
    {"ProgressBar", "progressbar"},
    {"ComboBox", "combobox"},
    {"TextInput", "textbox"},
    {"Label", "label"},
    {"Heading", "heading"},
    {"Image", "image"},
    {"Link", "link"},
    {"List", "list"},
    {"ListItem", "listitem"},
    {"Tree", "tree"},
    {"TreeItem", "treeitem"},
    {"Table", "table"},
    {"Row", "row"},
    {"Cell", "cell"},
    {"ColumnHeader", "columnheader"},
    {"TabList", "tablist"},
    {"Tab", "tab"},
    {"TabPanel", "tabpanel"},
    {"Menu", "menu"},
    {"MenuBar", "menubar"},
    {"MenuItem", "menuitem"},
    {"MenuItemCheckBox", "menuitemcheckbox"},
    {"MenuItemRadio", "menuitemradio"},
    {"Separator", "separator"},
    {"ToolBar", "toolbar"},
    {"Dialog", "dialog"},
    {"AlertDialog", "alertdialog"},
    {"ToolTip", "tooltip"},
    {"ScrollBar", "scrollbar"},
    {"Splitter", "splitter"},
    {"Status", "status"},
    {"Alert", "alert"},
    {"RadioGroup", "radiogroup"},
    {"", ""},
}};
static_assert(std::size_t(AccessibleRole::RadioGroup) + 2 == Roles.size());

// The states in the order the textual tree writes them, with their words.
constexpr std::array<std::pair<accessible::States, std::string_view>, 21> States{{
    {accessible::Focused, "focused"},
    {accessible::Disabled, "disabled"},
    {accessible::Checked, "checked"},
    {accessible::Mixed, "partial"},
    {accessible::Pressed, "pressed"},
    {accessible::Selected, "selected"},
    {accessible::Expanded, "expanded"},
    {accessible::Collapsed, "collapsed"},
    {accessible::HasPopup, "haspopup"},
    {accessible::Busy, "busy"},
    {accessible::Invalid, "invalid"},
    {accessible::Required, "required"},
    {accessible::ReadOnly, "readonly"},
    {accessible::Modal, "modal"},
    {accessible::Multiline, "multiline"},
    {accessible::Password, "password"},
    {accessible::Multiselectable, "multiselectable"},
    {accessible::Ascending, "ascending"},
    {accessible::Descending, "descending"},
    {accessible::Offscreen, "offscreen"},
    // Not written: every node that takes the focus would say it.
    {accessible::Focusable, ""},
}};

constexpr std::array<std::string_view, 14> Actions{"click",
                                                   "focus",
                                                   "increment",
                                                   "decrement",
                                                   "expand",
                                                   "collapse",
                                                   "set-value",
                                                   "replace-selection",
                                                   "scroll-into-view",
                                                   "scroll-up",
                                                   "scroll-down",
                                                   "scroll-left",
                                                   "scroll-right",
                                                   "show-context-menu"};
static_assert(std::size_t(AccessibleAction::ShowContextMenu) + 1 == Actions.size());

std::string lower(std::string_view text)
{
    std::string result(text);

    for (char& c : result) {
        c = char(std::tolower(static_cast<unsigned char>(c)));
    }

    return result;
}

bool isClickable(AccessibleRole role)
{
    switch (role) {
        case AccessibleRole::Button:
        case AccessibleRole::CheckBox:
        case AccessibleRole::RadioButton:
        case AccessibleRole::Switch:
        case AccessibleRole::ComboBox:
        case AccessibleRole::Link:
        case AccessibleRole::Tab:
        case AccessibleRole::MenuItem:
        case AccessibleRole::MenuItemCheckBox:
        case AccessibleRole::MenuItemRadio:
        case AccessibleRole::ColumnHeader:
            return true;
        default:
            return false;
    }
}

// The number a value starts with ("40", "70%", "-1.5 m"), whatever the locale (std::from_chars of the reals is missing in
// Apple libc++).
std::optional<double> leadingNumber(const std::string& text)
{
    std::size_t at = 0;
    const bool negative = at < text.size() && (text[at] == '-' || text[at] == '+') && text[at++] == '-';
    double number = 0;
    bool digits = false;

    for (; at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])) != 0; ++at) {
        number = number * 10 + (text[at] - '0');
        digits = true;
    }

    if (at < text.size() && text[at] == '.') {
        double unit = 0.1;

        for (++at; at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])) != 0; ++at) {
            number += (text[at] - '0') * unit;
            unit /= 10;
            digits = true;
        }
    }

    if (!digits) {
        return std::nullopt;
    }

    return negative ? -number : number;
}

void collectReadable(const Item& item, std::string& text)
{
    if (!item.isVisible() || item.isSilent()) {
        return;
    }

    // A child that the program names says its name, not its texts (an icon named "Delete").
    if (!item.accessibleName().empty()) {
        text += (text.empty() ? "" : " ") + item.accessibleName();
        return;
    }

    if (item.accessibleRole() == AccessibleRole::None) {
        return;
    }

    ItemDescription description;
    item.describe(description);

    if (!description.readable) {
        return;
    }

    if (!description.text.empty()) {
        text += (text.empty() ? "" : " ") + description.text;
        return;
    }

    for (const auto& child : item.children()) {
        collectReadable(*child, text);
    }
}

// The text of a value as the tree writes it: as it is when it is a word, else quoted.
std::string shownValue(const std::string& text, std::size_t maximum)
{
    const bool plain = !text.empty() && std::none_of(text.begin(), text.end(), [](char c) {
        return c == ' ' || c == '"' || c == '\\' || static_cast<unsigned char>(c) < 0x20;
    });

    if (plain && text.size() <= maximum) {
        return text;
    }

    std::string result = "\"";
    std::size_t characters = 0;

    for (const char c : text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80 && characters++ == maximum) {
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
            case '\t':
                result += "\\t";
                break;
            default:
                result += c;
        }
    }

    return result + "\"";
}

class Builder
{
public:
    explicit Builder(AccessibleTree& tree) : m_tree(tree)
    {
    }

    void visit(const Item& item, std::size_t parent)
    {
        for (const auto& child : item.children()) {
            if (child->isSilent() || !child->isVisible()) {
                continue;
            }

            const AccessibleInfo info = accessibleInfo(*child);

            if (!isAccessibleNode(*child, info)) {
                visit(*child, parent);
                continue;
            }

            // Its text is already the name of the node around it.
            if (info.role == AccessibleRole::Label && m_tree.nodes[parent].info.nameFromContent) {
                continue;
            }

            const std::size_t index = add(*child, info);
            m_tree.nodes[parent].children.push_back(m_tree.nodes[index].id);

            if (!hasPresentationalChildren(info.role)) {
                visit(*child, index);
                arrange(index);
            }
        }
    }

    // The children of a view in the order they are read, top to bottom then along the line: the items of a view are in the
    // order it made them (the titles of the sections after the rows).
    void arrange(std::size_t index)
    {
        const AccessibleRole role = m_tree.nodes[index].info.role;

        if (role != AccessibleRole::List && role != AccessibleRole::Tree && role != AccessibleRole::Table) {
            return;
        }

        std::unordered_map<std::uint64_t, Rect> places;

        for (std::size_t at = index + 1; at < m_tree.nodes.size(); ++at) {
            places.emplace(m_tree.nodes[at].id, m_tree.nodes[at].bounds);
        }

        std::vector<std::uint64_t>& children = m_tree.nodes[index].children;
        std::stable_sort(children.begin(), children.end(), [&](std::uint64_t a, std::uint64_t b) {
            const Rect& first = places[a];
            const Rect& second = places[b];
            return first.y != second.y ? first.y < second.y : first.x < second.x;
        });
    }

    std::size_t add(const Item& item, AccessibleInfo info)
    {
        AccessibleNode node;
        node.id = item.reference();
        const Rect rect = item.mapRectToScene(item.boundingRect());
        node.bounds = rect;

        if (!rect.empty() && visibleRect(item).empty()) {
            info.states |= accessible::Offscreen;
        }

        node.info = std::move(info);
        m_tree.nodes.push_back(std::move(node));
        return m_tree.nodes.size() - 1;
    }

private:
    AccessibleTree& m_tree;
};

// The node that a screen reader puts the focus on when a container of choices has the focus of the keys: the tab chosen
// of a bar, the current row of a view (their containers move the choice with the arrows).
std::uint64_t activeDescendant(const AccessibleTree& tree, const Scene& scene, const AccessibleNode& focus)
{
    const AccessibleRole role = focus.info.role;

    if (role != AccessibleRole::TabList && role != AccessibleRole::List && role != AccessibleRole::Tree &&
        role != AccessibleRole::Table) {
        return focus.id;
    }

    for (const std::uint64_t child : focus.children) {
        const auto node = std::find_if(
            tree.nodes.begin(), tree.nodes.end(), [child](const AccessibleNode& entry) { return entry.id == child; });

        if (node == tree.nodes.end()) {
            continue;
        }

        if (role == AccessibleRole::TabList && node->info.has(accessible::Selected)) {
            return child;
        }

        if (const auto* row = dynamic_cast<const ViewRow*>(scene.findReference(child));
            row != nullptr && row->isCurrent()) {
            return child;
        }
    }

    return focus.id;
}

} // namespace

const std::vector<std::string_view>& accessibleRoleNames()
{
    static const std::vector<std::string_view> names = [] {
        std::vector<std::string_view> result;

        for (const auto& [name, written] : Roles) {
            if (!name.empty()) {
                result.push_back(name);
            }
        }

        return result;
    }();
    return names;
}

std::string_view roleName(AccessibleRole role)
{
    return Roles[std::size_t(role)].second;
}

std::optional<AccessibleRole> roleNamed(std::string_view name)
{
    const std::string wanted = lower(name);

    for (std::size_t index = 0; index + 1 < Roles.size(); ++index) {
        if (Roles[index].second == wanted) {
            return AccessibleRole(index);
        }
    }

    return std::nullopt;
}

std::string_view actionName(AccessibleAction action)
{
    return Actions[std::size_t(action)];
}

std::optional<AccessibleAction> actionNamed(std::string_view name)
{
    for (std::size_t index = 0; index < Actions.size(); ++index) {
        if (Actions[index] == name) {
            return AccessibleAction(index);
        }
    }

    return std::nullopt;
}

std::vector<std::string_view> stateWords(accessible::States states)
{
    std::vector<std::string_view> words;

    for (const auto& [state, word] : States) {
        if ((states & state) != 0 && !word.empty()) {
            words.push_back(word);
        }
    }

    return words;
}

accessible::States stateOfWord(std::string_view word)
{
    if (word == "mixed") {
        return accessible::Mixed;
    }

    if (word == "read-only") {
        return accessible::ReadOnly;
    }

    // The focus is the router's: a control that says it is focused (the field inside it is) is not the node of the focus.
    if (word == "focused" || word == "offscreen" || word == "disabled" || word.empty()) {
        return 0;
    }

    for (const auto& [state, name] : States) {
        if (name == word) {
            return state;
        }
    }

    return 0;
}

bool hasPresentationalChildren(AccessibleRole role)
{
    switch (role) {
        case AccessibleRole::Button:
        case AccessibleRole::CheckBox:
        case AccessibleRole::RadioButton:
        case AccessibleRole::Switch:
        case AccessibleRole::Slider:
        case AccessibleRole::SpinButton:
        case AccessibleRole::ProgressBar:
        case AccessibleRole::ComboBox:
        case AccessibleRole::TextInput:
        case AccessibleRole::Label:
        case AccessibleRole::Heading:
        case AccessibleRole::Image:
        case AccessibleRole::Link:
        case AccessibleRole::Tab:
        case AccessibleRole::MenuItem:
        case AccessibleRole::MenuItemCheckBox:
        case AccessibleRole::MenuItemRadio:
        case AccessibleRole::Separator:
        case AccessibleRole::ToolTip:
        case AccessibleRole::ScrollBar:
        case AccessibleRole::Splitter:
        case AccessibleRole::ColumnHeader:
            return true;
        default:
            return false;
    }
}

bool takesNameFromContent(AccessibleRole role)
{
    switch (role) {
        case AccessibleRole::Button:
        case AccessibleRole::CheckBox:
        case AccessibleRole::RadioButton:
        case AccessibleRole::Switch:
        case AccessibleRole::Link:
        case AccessibleRole::Heading:
        case AccessibleRole::ListItem:
        case AccessibleRole::TreeItem:
        case AccessibleRole::Row:
        case AccessibleRole::Cell:
        case AccessibleRole::ColumnHeader:
        case AccessibleRole::Tab:
        case AccessibleRole::MenuItem:
        case AccessibleRole::MenuItemCheckBox:
        case AccessibleRole::MenuItemRadio:
        case AccessibleRole::ToolTip:
        case AccessibleRole::Status:
        case AccessibleRole::Alert:
            return true;
        default:
            return false;
    }
}

bool isInteractiveRole(AccessibleRole role)
{
    switch (role) {
        case AccessibleRole::Button:
        case AccessibleRole::CheckBox:
        case AccessibleRole::RadioButton:
        case AccessibleRole::Switch:
        case AccessibleRole::Slider:
        case AccessibleRole::SpinButton:
        case AccessibleRole::ComboBox:
        case AccessibleRole::TextInput:
        case AccessibleRole::Link:
        case AccessibleRole::Tab:
        case AccessibleRole::MenuItem:
        case AccessibleRole::MenuItemCheckBox:
        case AccessibleRole::MenuItemRadio:
            return true;
        default:
            return false;
    }
}

AccessibleInfo accessibleInfo(const Item& item)
{
    AccessibleInfo info;
    item.accessible(info);

    // What the program wrote wins over the kind of the item.
    if (const AccessibleRole role = item.accessibleRole(); role != AccessibleRole::Automatic) {
        info.role = role;
    }

    if (!item.accessibleName().empty()) {
        info.name = item.accessibleName();
    }

    if (!item.accessibleDescription().empty()) {
        info.description = item.accessibleDescription();
    }

    if (!item.accessibleValue().empty()) {
        info.value = item.accessibleValue();
    }

    const std::string& words = item.accessibleState();

    for (std::size_t start = 0; start < words.size();) {
        const std::size_t end = std::min(words.find(' ', start), words.size());
        const std::string_view word = std::string_view(words).substr(start, end - start);

        if (const accessible::States state = stateOfWord(word); state != 0) {
            info.states |= state;
        }
        else if (!word.empty() && word != "focused") {
            info.otherStates.emplace_back(word);
        }

        start = end + 1;
    }

    if (item.accessibleMaximum() > item.accessibleMinimum()) {
        info.minimum = item.accessibleMinimum();
        info.maximum = item.accessibleMaximum();
    }

    if (info.role == AccessibleRole::None || info.role == AccessibleRole::Automatic) {
        info.role = AccessibleRole::None;
        return info;
    }

    // The name of a button is its caption.
    if (info.name.empty() && takesNameFromContent(info.role)) {
        for (const auto& child : item.children()) {
            collectReadable(*child, info.name);
        }

        info.nameFromContent = !info.name.empty();
    }

    // A label made of another item (a text that can be selected): its text is its name, and it is no field.
    if (info.role == AccessibleRole::Label) {
        if (info.name.empty()) {
            info.name = std::move(info.value);
        }

        info.value.clear();
        info.placeholder.clear();
        info.states &= ~(accessible::ReadOnly | accessible::Multiline | accessible::Password);
        info.actions &= ~(actionBit(AccessibleAction::SetValue) | actionBit(AccessibleAction::ReplaceSelection));
    }

    if (!item.isEffectivelyEnabled()) {
        info.states |= accessible::Disabled;
    }
    else if (item.focusPolicy() != FocusPolicy::None) {
        info.states |= accessible::Focusable;
        info.add(AccessibleAction::Focus);
    }

    const bool numeric = info.role == AccessibleRole::Slider || info.role == AccessibleRole::SpinButton ||
                         info.role == AccessibleRole::ProgressBar || info.role == AccessibleRole::ScrollBar;

    if (numeric && !info.numericValue && !info.value.empty()) {
        info.numericValue = leadingNumber(info.value);

        // A percentage without a range.
        if (info.numericValue && info.value.ends_with('%') && !info.minimum && !info.maximum) {
            info.minimum = 0;
            info.maximum = 100;
        }
    }

    if (!info.has(accessible::Disabled)) {
        if (isClickable(info.role) && dynamic_cast<const MouseArea*>(&item) != nullptr) {
            info.add(AccessibleAction::Click);
        }

        if ((info.role == AccessibleRole::Slider || info.role == AccessibleRole::SpinButton) &&
            info.has(accessible::Focusable)) {
            info.add(AccessibleAction::Increment);
            info.add(AccessibleAction::Decrement);
        }

        if (info.has(accessible::Expanded)) {
            info.add(AccessibleAction::Collapse);
        }

        if (info.has(accessible::Collapsed)) {
            info.add(AccessibleAction::Expand);
        }
    }

    info.add(AccessibleAction::ScrollIntoView);
    return info;
}

bool isAccessibleNode(const Item& item, const AccessibleInfo& info)
{
    if (!item.isVisible() || info.role == AccessibleRole::None || info.role == AccessibleRole::Automatic) {
        return false;
    }

    // An empty text, an image that says nothing: decorations.
    if ((info.role == AccessibleRole::Label || info.role == AccessibleRole::Image) && info.name.empty()) {
        return false;
    }

    return true;
}

std::string readableText(const Item& item)
{
    std::string text;
    ItemDescription description;
    item.describe(description);

    if (description.readable && !description.text.empty()) {
        return description.text;
    }

    for (const auto& child : item.children()) {
        collectReadable(*child, text);
    }

    return text;
}

const Item* accessibleNodeOf(const Item& item)
{
    const Item* node = nullptr;

    for (const Item* current = &item; current != nullptr; current = current->parent()) {
        if (current->parent() == nullptr) {
            // The root: the node of the window.
            return node != nullptr ? node : current;
        }

        if (current->isSilent()) {
            continue;
        }

        const AccessibleInfo info = accessibleInfo(*current);

        if (!isAccessibleNode(*current, info)) {
            continue;
        }

        // The first node, unless a node around it takes it as a part of itself (the field inside a spin box).
        if (node == nullptr || hasPresentationalChildren(info.role)) {
            node = current;
        }
    }

    return node;
}

namespace {

const Item* firstNodeInside(const Item& item)
{
    for (const auto& child : item.children()) {
        if (child->isSilent() || !child->isVisible()) {
            continue;
        }

        if (isAccessibleNode(*child, accessibleInfo(*child))) {
            return child.get();
        }

        if (const Item* inside = firstNodeInside(*child); inside != nullptr) {
            return inside;
        }
    }

    return nullptr;
}

} // namespace

const Item* accessibleNodeFor(const Item& item)
{
    if (!isAccessibleNode(item, accessibleInfo(item))) {
        if (const Item* inside = firstNodeInside(item); inside != nullptr) {
            return accessibleNodeOf(*inside);
        }
    }

    return accessibleNodeOf(item);
}

AccessibleTree buildAccessibleTree(const Item& root, std::string_view title)
{
    AccessibleTree tree;
    // The root of a window, unless it says what it is (a popup in a window of its own); an item inside one is itself.
    AccessibleInfo window = accessibleInfo(root);

    if (root.parent() == nullptr && window.role == AccessibleRole::None) {
        window.role = AccessibleRole::Window;
        window.name = std::string(title);
    }

    Builder builder(tree);
    builder.add(root, std::move(window));
    builder.visit(root, 0);
    tree.focus = root.reference();

    if (const Scene* scene = root.scene(); scene != nullptr) {
        if (const Item* focus = scene->input().focusItem(); focus != nullptr && focus->hasActiveFocus()) {
            if (const Item* node = accessibleNodeOf(*focus); node != nullptr) {
                const std::uint64_t id = node->reference();
                const auto found = std::find_if(
                    tree.nodes.begin(), tree.nodes.end(), [id](const AccessibleNode& entry) { return entry.id == id; });

                // (The node of the window says nothing more: an item inside one is itself.)
                if (found != tree.nodes.end() && (found != tree.nodes.begin() || root.parent() != nullptr)) {
                    tree.focus = activeDescendant(tree, *scene, *found);
                    const auto focused =
                        std::find_if(tree.nodes.begin(), tree.nodes.end(), [&tree](const AccessibleNode& entry) {
                            return entry.id == tree.focus;
                        });
                    focused->info.states |= accessible::Focused;
                }
            }
        }
    }

    return tree;
}

std::string describeAccessibleNode(const AccessibleNode& node, const Item* item, const AccessibleTreeOptions& options)
{
    std::string line;
    const AccessibleInfo& info = node.info;

    if (options.references && node.id != 0) {
        line += '@';
        line += std::to_string(node.id);
        line += ' ';
    }

    line += roleName(info.role);

    if (item != nullptr && !item->name().empty()) {
        line += " #";
        line += item->name();
    }

    if (!info.name.empty()) {
        line += ' ';
        std::string name = shownValue(info.name, options.maximumText);

        if (name.front() != '"') {
            name = "\"" + name + "\"";
        }

        line += name;
    }

    const Rect& rect = node.bounds;
    line += " [" + formatNumber(rect.x) + ',' + formatNumber(rect.y) + ' ' + formatNumber(rect.width) + 'x' +
            formatNumber(rect.height) + ']';

    for (const std::string_view word : stateWords(info.states)) {
        line += ' ';
        line += word;
    }

    for (const std::string& word : info.otherStates) {
        line += ' ';
        line += word;
    }

    if (!info.value.empty() && info.value != info.name) {
        line += " value=" + shownValue(info.value, options.maximumText);
    }

    if (info.minimum || info.maximum) {
        line += " range=" + (info.minimum ? formatNumber(float(*info.minimum)) : std::string()) + ".." +
                (info.maximum ? formatNumber(float(*info.maximum)) : std::string());
    }

    if (info.level > 0) {
        line += " level=" + std::to_string(info.level);
    }

    if (info.position > 0) {
        line += " " + std::to_string(info.position) + "/" + (info.setSize > 0 ? std::to_string(info.setSize) : "?");
    }

    if (info.rowCount > 0) {
        line += " rows=" + std::to_string(info.rowCount);
    }

    if (info.columnCount > 0) {
        line += " columns=" + std::to_string(info.columnCount);
    }

    if (!info.shortcut.empty()) {
        line += " shortcut=" + shownValue(info.shortcut, options.maximumText);
    }

    if (!info.placeholder.empty() && info.value.empty() && info.placeholder != info.name) {
        line += " placeholder=" + shownValue(info.placeholder, options.maximumText);
    }

    if (!info.description.empty() && info.description != info.name) {
        line += " description=" + shownValue(info.description, options.maximumText);
    }

    if (options.actions && info.actions != 0) {
        std::string names;

        for (std::size_t index = 0; index < Actions.size(); ++index) {
            if (info.takes(AccessibleAction(index)) && AccessibleAction(index) != AccessibleAction::ScrollIntoView) {
                names += (names.empty() ? "" : ",") + std::string(Actions[index]);
            }
        }

        if (!names.empty()) {
            line += " actions=" + names;
        }
    }

    return line;
}

std::vector<std::pair<const AccessibleNode*, std::size_t>> AccessibleTree::inOrder() const
{
    std::vector<std::pair<const AccessibleNode*, std::size_t>> order;

    if (nodes.empty()) {
        return order;
    }

    std::unordered_map<std::uint64_t, const AccessibleNode*> byId;

    for (const AccessibleNode& node : nodes) {
        byId.emplace(node.id, &node);
    }

    order.reserve(nodes.size());
    // The next ones to read, the last first.
    std::vector<std::pair<const AccessibleNode*, std::size_t>> pending{{&nodes.front(), 0}};

    while (!pending.empty()) {
        const auto [node, depth] = pending.back();
        pending.pop_back();
        order.emplace_back(node, depth);

        for (auto child = node->children.rbegin(); child != node->children.rend(); ++child) {
            if (const auto found = byId.find(*child); found != byId.end()) {
                pending.emplace_back(found->second, depth + 1);
            }
        }
    }

    return order;
}

std::string dumpAccessibilityTree(const Item& root, std::string_view title, const AccessibleTreeOptions& options)
{
    const AccessibleTree tree = buildAccessibleTree(root, title);
    const Scene* scene = root.scene();
    std::string text;
    // The depth of a node left out (out of sight): those inside it are left out too.
    std::size_t leftOutAt = std::size_t(-1);

    for (const auto& [node, depth] : tree.inOrder()) {
        if (depth <= leftOutAt) {
            leftOutAt = std::size_t(-1);
        }

        if (leftOutAt != std::size_t(-1)) {
            continue;
        }

        if (options.onlyVisible && node->info.has(accessible::Offscreen)) {
            leftOutAt = depth;
            continue;
        }

        const Item* item = scene != nullptr ? scene->findReference(node->id) : nullptr;

        if (item == nullptr && node->id == root.reference()) {
            item = &root;
        }

        if (options.interactive) {
            if (isInteractiveRole(node->info.role) || node->info.takes(AccessibleAction::Click)) {
                text += describeAccessibleNode(*node, item, options) + '\n';
            }

            continue;
        }

        text += std::string(depth * 2, ' ') + describeAccessibleNode(*node, item, options) + '\n';
    }

    return text;
}

} // namespace ikizama::gui
