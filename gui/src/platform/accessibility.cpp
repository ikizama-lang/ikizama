#include "platform/accessibility.h"

#include "window/frame.h"

#if defined(IKIZAMA_GUI_ACCESSKIT)
#include <accesskit.h>

#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#endif

namespace ikizama::gui::platform {

#if !defined(IKIZAMA_GUI_ACCESSKIT)

std::unique_ptr<AccessibilityBridge> AccessibilityBridge::create(SDL_Window* /*window*/, Handlers /*handlers*/)
{
    return nullptr;
}

bool AccessibilityBridge::available()
{
    return false;
}

#else

namespace {

accesskit_role roleOf(const AccessibleInfo& info)
{
    switch (info.role) {
        case AccessibleRole::Automatic:
        case AccessibleRole::None:
            return ACCESSKIT_ROLE_GENERIC_CONTAINER;
        case AccessibleRole::Window:
            return ACCESSKIT_ROLE_WINDOW;
        case AccessibleRole::Group:
            return ACCESSKIT_ROLE_GROUP;
        case AccessibleRole::Pane:
            return ACCESSKIT_ROLE_PANE;
        case AccessibleRole::Button:
            return ACCESSKIT_ROLE_BUTTON;
        case AccessibleRole::CheckBox:
            return ACCESSKIT_ROLE_CHECK_BOX;
        case AccessibleRole::RadioButton:
            return ACCESSKIT_ROLE_RADIO_BUTTON;
        case AccessibleRole::Switch:
            return ACCESSKIT_ROLE_SWITCH;
        case AccessibleRole::Slider:
            return ACCESSKIT_ROLE_SLIDER;
        case AccessibleRole::SpinButton:
            return ACCESSKIT_ROLE_SPIN_BUTTON;
        case AccessibleRole::ProgressBar:
            return ACCESSKIT_ROLE_PROGRESS_INDICATOR;
        case AccessibleRole::ComboBox:
            return ACCESSKIT_ROLE_COMBO_BOX;
        case AccessibleRole::TextInput:
            return info.has(accessible::Password)    ? ACCESSKIT_ROLE_PASSWORD_INPUT
                   : info.has(accessible::Multiline) ? ACCESSKIT_ROLE_MULTILINE_TEXT_INPUT
                                                     : ACCESSKIT_ROLE_TEXT_INPUT;
        case AccessibleRole::Label:
            return ACCESSKIT_ROLE_LABEL;
        case AccessibleRole::Heading:
            return ACCESSKIT_ROLE_HEADING;
        case AccessibleRole::Image:
            return ACCESSKIT_ROLE_IMAGE;
        case AccessibleRole::Link:
            return ACCESSKIT_ROLE_LINK;
        case AccessibleRole::List:
            return ACCESSKIT_ROLE_LIST;
        case AccessibleRole::ListItem:
            return ACCESSKIT_ROLE_LIST_ITEM;
        case AccessibleRole::Tree:
            return ACCESSKIT_ROLE_TREE;
        case AccessibleRole::TreeItem:
            return ACCESSKIT_ROLE_TREE_ITEM;
        case AccessibleRole::Table:
            return ACCESSKIT_ROLE_TABLE;
        case AccessibleRole::Row:
            return ACCESSKIT_ROLE_ROW;
        case AccessibleRole::Cell:
            return ACCESSKIT_ROLE_CELL;
        case AccessibleRole::ColumnHeader:
            return ACCESSKIT_ROLE_COLUMN_HEADER;
        case AccessibleRole::TabList:
            return ACCESSKIT_ROLE_TAB_LIST;
        case AccessibleRole::Tab:
            return ACCESSKIT_ROLE_TAB;
        case AccessibleRole::TabPanel:
            return ACCESSKIT_ROLE_TAB_PANEL;
        case AccessibleRole::Menu:
            return ACCESSKIT_ROLE_MENU;
        case AccessibleRole::MenuBar:
            return ACCESSKIT_ROLE_MENU_BAR;
        case AccessibleRole::MenuItem:
            return ACCESSKIT_ROLE_MENU_ITEM;
        case AccessibleRole::MenuItemCheckBox:
            return ACCESSKIT_ROLE_MENU_ITEM_CHECK_BOX;
        case AccessibleRole::MenuItemRadio:
            return ACCESSKIT_ROLE_MENU_ITEM_RADIO;
        case AccessibleRole::Separator:
        case AccessibleRole::Splitter:
            // The separator of ARIA (AccessKit has no other).
            return ACCESSKIT_ROLE_SPLITTER;
        case AccessibleRole::ToolBar:
            return ACCESSKIT_ROLE_TOOLBAR;
        case AccessibleRole::Dialog:
            return ACCESSKIT_ROLE_DIALOG;
        case AccessibleRole::AlertDialog:
            return ACCESSKIT_ROLE_ALERT_DIALOG;
        case AccessibleRole::ToolTip:
            return ACCESSKIT_ROLE_TOOLTIP;
        case AccessibleRole::ScrollBar:
            return ACCESSKIT_ROLE_SCROLL_BAR;
        case AccessibleRole::Status:
            return ACCESSKIT_ROLE_STATUS;
        case AccessibleRole::Alert:
            return ACCESSKIT_ROLE_ALERT;
        case AccessibleRole::RadioGroup:
            return ACCESSKIT_ROLE_RADIO_GROUP;
    }

    return ACCESSKIT_ROLE_GENERIC_CONTAINER;
}

constexpr std::pair<AccessibleAction, accesskit_action> ActionPairs[] = {
    {AccessibleAction::Click, ACCESSKIT_ACTION_CLICK},
    {AccessibleAction::Focus, ACCESSKIT_ACTION_FOCUS},
    {AccessibleAction::Increment, ACCESSKIT_ACTION_INCREMENT},
    {AccessibleAction::Decrement, ACCESSKIT_ACTION_DECREMENT},
    {AccessibleAction::Expand, ACCESSKIT_ACTION_EXPAND},
    {AccessibleAction::Collapse, ACCESSKIT_ACTION_COLLAPSE},
    {AccessibleAction::SetValue, ACCESSKIT_ACTION_SET_VALUE},
    {AccessibleAction::ReplaceSelection, ACCESSKIT_ACTION_REPLACE_SELECTED_TEXT},
    {AccessibleAction::ScrollIntoView, ACCESSKIT_ACTION_SCROLL_INTO_VIEW},
    {AccessibleAction::ScrollUp, ACCESSKIT_ACTION_SCROLL_UP},
    {AccessibleAction::ScrollDown, ACCESSKIT_ACTION_SCROLL_DOWN},
    {AccessibleAction::ScrollLeft, ACCESSKIT_ACTION_SCROLL_LEFT},
    {AccessibleAction::ScrollRight, ACCESSKIT_ACTION_SCROLL_RIGHT},
    {AccessibleAction::ShowContextMenu, ACCESSKIT_ACTION_SHOW_CONTEXT_MENU},
};

// Those that have a state of being checked: unchecked is said too.
bool isCheckable(AccessibleRole role)
{
    return role == AccessibleRole::CheckBox || role == AccessibleRole::RadioButton || role == AccessibleRole::Switch ||
           role == AccessibleRole::MenuItemCheckBox || role == AccessibleRole::MenuItemRadio;
}

// Those that are chosen among others: not chosen is said too.
bool isSelectable(AccessibleRole role)
{
    return role == AccessibleRole::Tab || role == AccessibleRole::ListItem || role == AccessibleRole::TreeItem ||
           role == AccessibleRole::Row || role == AccessibleRole::Cell;
}

void setText(accesskit_node* node, void (*set)(accesskit_node*, const char*, size_t), const std::string& text)
{
    if (!text.empty()) {
        set(node, text.data(), text.size());
    }
}

accesskit_node* makeNode(const AccessibleNode& source, bool root, float scale)
{
    const AccessibleInfo& info = source.info;
    accesskit_node* node = accesskit_node_new(roleOf(info));

    // A text: its words are its value.
    if (info.role == AccessibleRole::Label) {
        setText(node, accesskit_node_set_value_with_length, info.name);
    }
    else {
        setText(node, accesskit_node_set_label_with_length, info.name);
        setText(node, accesskit_node_set_value_with_length, info.value);
    }

    setText(node, accesskit_node_set_description_with_length, info.description);
    setText(node, accesskit_node_set_placeholder_with_length, info.placeholder);
    setText(node, accesskit_node_set_keyboard_shortcut_with_length, info.shortcut);
    const Rect& bounds = source.bounds;
    accesskit_node_set_bounds(
        node, accesskit_rect{bounds.x, bounds.y, double(bounds.x + bounds.width), double(bounds.y + bounds.height)});

    // The units of the window to its pixels: the bounds of every node are in the units of the window.
    if (root) {
        accesskit_node_set_transform(node, accesskit_affine_scale(scale));
    }

    if (!source.children.empty()) {
        accesskit_node_set_children(node, source.children.size(), source.children.data());
    }

    if (info.has(accessible::Disabled)) {
        accesskit_node_set_disabled(node);
    }

    if (info.has(accessible::Mixed)) {
        accesskit_node_set_toggled(node, ACCESSKIT_TOGGLED_MIXED);
    }
    else if (info.has(accessible::Checked) || info.has(accessible::Pressed)) {
        accesskit_node_set_toggled(node, ACCESSKIT_TOGGLED_TRUE);
    }
    else if (isCheckable(info.role)) {
        accesskit_node_set_toggled(node, ACCESSKIT_TOGGLED_FALSE);
    }

    if (info.has(accessible::Selected) || isSelectable(info.role)) {
        accesskit_node_set_selected(node, info.has(accessible::Selected));
    }

    if (info.has(accessible::Expanded) || info.has(accessible::Collapsed)) {
        accesskit_node_set_expanded(node, info.has(accessible::Expanded));
    }

    if (info.has(accessible::HasPopup)) {
        accesskit_node_set_has_popup(
            node, info.role == AccessibleRole::ComboBox ? ACCESSKIT_HAS_POPUP_LISTBOX : ACCESSKIT_HAS_POPUP_MENU);
    }

    if (info.has(accessible::Busy)) {
        accesskit_node_set_busy(node);
    }

    if (info.has(accessible::Invalid)) {
        accesskit_node_set_invalid(node, ACCESSKIT_INVALID_TRUE);
    }

    if (info.has(accessible::Required)) {
        accesskit_node_set_required(node);
    }

    if (info.has(accessible::ReadOnly)) {
        accesskit_node_set_read_only(node);
    }

    if (info.has(accessible::Modal)) {
        accesskit_node_set_modal(node);
    }

    if (info.has(accessible::Multiselectable)) {
        accesskit_node_set_multiselectable(node);
    }

    if (info.has(accessible::Ascending)) {
        accesskit_node_set_sort_direction(node, ACCESSKIT_SORT_DIRECTION_ASCENDING);
    }
    else if (info.has(accessible::Descending)) {
        accesskit_node_set_sort_direction(node, ACCESSKIT_SORT_DIRECTION_DESCENDING);
    }

    if (info.orientation != AccessibleOrientation::Unknown) {
        accesskit_node_set_orientation(node,
                                       info.orientation == AccessibleOrientation::Horizontal
                                           ? ACCESSKIT_ORIENTATION_HORIZONTAL
                                           : ACCESSKIT_ORIENTATION_VERTICAL);
    }

    if (info.numericValue) {
        accesskit_node_set_numeric_value(node, *info.numericValue);
    }

    if (info.minimum) {
        accesskit_node_set_min_numeric_value(node, *info.minimum);
    }

    if (info.maximum) {
        accesskit_node_set_max_numeric_value(node, *info.maximum);
    }

    if (info.level > 0) {
        accesskit_node_set_level(node, std::size_t(info.level));
    }

    if (info.position > 0) {
        accesskit_node_set_position_in_set(node, std::size_t(info.position));
    }

    if (info.setSize > 0) {
        accesskit_node_set_size_of_set(node, std::size_t(info.setSize));
    }

    if (info.rowCount > 0) {
        accesskit_node_set_row_count(node, std::size_t(info.rowCount));
    }

    if (info.columnCount > 0) {
        accesskit_node_set_column_count(node, std::size_t(info.columnCount));
    }

    for (const auto& [action, theirs] : ActionPairs) {
        if (info.takes(action)) {
            accesskit_node_add_action(node, theirs);
        }
    }

    return node;
}

class AccessKitBridge final : public AccessibilityBridge
{
public:
    AccessKitBridge(SDL_Window* window, Handlers handlers) : m_window(window), m_handlers(std::move(handlers))
    {
#if defined(_WIN32)
        auto* hwnd = static_cast<HWND>(
            SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));

        if (hwnd != nullptr) {
            m_adapter = accesskit_windows_subclassing_adapter_new(hwnd, activate, this, act, this);
        }
#elif defined(ACCESSKIT_MACOS)
        // SDL gives the focus of the keyboard to the window, not to its view, where AccessKit is: once for the class of its
        // windows (never undone, the library is linked statically).
        static const bool forwarded = [] {
            accesskit_macos_add_focus_forwarder_to_window_class("SDL3Window");
            return true;
        }();
        (void)forwarded;
        void* nswindow =
            SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);

        if (nswindow != nullptr) {
            m_adapter = accesskit_macos_subclassing_adapter_for_window(nswindow, activate, this, act, this);
        }
#else
        m_adapter = accesskit_unix_adapter_new(activate, this, act, this, deactivate, this);
#endif
    }

    ~AccessKitBridge() override
    {
        if (m_adapter == nullptr) {
            return;
        }

#if defined(_WIN32)
        accesskit_windows_subclassing_adapter_free(m_adapter);
#elif defined(ACCESSKIT_MACOS)
        accesskit_macos_subclassing_adapter_free(m_adapter);
#else
        accesskit_unix_adapter_free(m_adapter);
#endif
    }

    [[nodiscard]] bool valid() const
    {
        return m_adapter != nullptr;
    }

    void update(const AccessibilityUpdate& update, float scale) override
    {
        accesskit_tree_update* built = nullptr;
        {
            std::lock_guard lock(m_mutex);
            const bool rescaled = scale != m_scale;
            m_scale = scale;

            if (update.full) {
                m_nodes.clear();
            }

            for (const AccessibleNode& node : update.nodes) {
                m_nodes[node.id] = node;
            }

            m_root = update.root;
            m_focus = update.focus;

            if (m_root == 0 || !m_nodes.contains(m_root) || !m_nodes.contains(m_focus)) {
                return;
            }

            if (update.full || !m_told) {
                built = wholeTree();
            }
            else {
                built = accesskit_tree_update_with_capacity_and_focus(update.nodes.size() + 1, m_focus);
                bool rootSent = false;

                for (const AccessibleNode& node : update.nodes) {
                    accesskit_tree_update_push_node(built, node.id, makeNode(node, node.id == m_root, m_scale));
                    rootSent = rootSent || node.id == m_root;
                }

                // The scale is in the root.
                if (rescaled && !rootSent) {
                    accesskit_tree_update_push_node(built, m_root, makeNode(m_nodes.at(m_root), true, m_scale));
                }
            }
        }
        deliver(built);
    }

    void focusChanged(bool focused) override
    {
#if defined(ACCESSKIT_MACOS)
        if (accesskit_macos_queued_events* events =
                accesskit_macos_subclassing_adapter_update_view_focus_state(m_adapter, focused);
            events != nullptr) {
            accesskit_macos_queued_events_raise(events);
        }
#elif defined(_WIN32)
        // The adapter of Windows follows the window itself.
        (void)focused;
#else
        accesskit_unix_adapter_update_window_focus_state(m_adapter, focused);
#endif
    }

    void placed() override
    {
#if !defined(_WIN32) && !defined(ACCESSKIT_MACOS)
        // Under X11 the screen readers place the window themselves; Wayland never tells where the windows are.
        const char* driver = SDL_GetCurrentVideoDriver();

        if (driver == nullptr || std::string_view(driver) != "x11") {
            return;
        }

        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        int top = 0;
        int left = 0;
        int bottom = 0;
        int right = 0;
        SDL_GetWindowPosition(m_window, &x, &y);
        SDL_GetWindowSize(m_window, &width, &height);
        SDL_GetWindowBordersSize(m_window, &top, &left, &bottom, &right);
        const accesskit_rect inner{double(x), double(y), double(x + width), double(y + height)};
        const accesskit_rect outer{
            double(x - left), double(y - top), double(x + width + right), double(y + height + bottom)};
        accesskit_unix_adapter_set_root_window_bounds(m_adapter, outer, inner);
#endif
    }

private:
    // The whole tree from the copy: the nodes reached from the root (those of the copy that are gone are not). Under the
    // mutex.
    accesskit_tree_update* wholeTree()
    {
        accesskit_tree_update* update = accesskit_tree_update_with_capacity_and_focus(m_nodes.size(), m_focus);
        accesskit_tree_info* info = accesskit_tree_info_new(m_root);
        accesskit_tree_info_set_toolkit_name(info, "Ikizama GUI");
        accesskit_tree_update_set_tree_info(update, info);
        std::vector<std::uint64_t> pending{m_root};

        while (!pending.empty()) {
            const std::uint64_t id = pending.back();
            pending.pop_back();
            const auto found = m_nodes.find(id);

            if (found == m_nodes.end()) {
                continue;
            }

            accesskit_tree_update_push_node(update, id, makeNode(found->second, id == m_root, m_scale));
            pending.insert(pending.end(), found->second.children.begin(), found->second.children.end());
        }

        m_told = true;
        return update;
    }

    // Gives the update to the adapter, if a screen reader is there (else it is freed).
    void deliver(accesskit_tree_update* built)
    {
        if (built == nullptr) {
            return;
        }

        m_pending = built;
#if defined(_WIN32)
        if (accesskit_windows_queued_events* events =
                accesskit_windows_subclassing_adapter_update_if_active(m_adapter, take, this);
            events != nullptr) {
            accesskit_windows_queued_events_raise(events);
        }
#elif defined(ACCESSKIT_MACOS)
        if (accesskit_macos_queued_events* events =
                accesskit_macos_subclassing_adapter_update_if_active(m_adapter, take, this);
            events != nullptr) {
            accesskit_macos_queued_events_raise(events);
        }
#else
        accesskit_unix_adapter_update_if_active(m_adapter, take, this);
#endif
        if (m_pending != nullptr) {
            accesskit_tree_update_free(m_pending);
            m_pending = nullptr;
        }
    }

    static accesskit_tree_update* take(void* data)
    {
        auto* bridge = static_cast<AccessKitBridge*>(data);
        accesskit_tree_update* update = bridge->m_pending;
        bridge->m_pending = nullptr;
        return update;
    }

    // A screen reader came: the tree known, if any (else the one the VM thread sends next, through update()).
    static accesskit_tree_update* activate(void* data)
    {
        auto* bridge = static_cast<AccessKitBridge*>(data);
        accesskit_tree_update* update = nullptr;
        {
            std::lock_guard lock(bridge->m_mutex);

            if (bridge->m_root != 0 && bridge->m_nodes.contains(bridge->m_root) &&
                bridge->m_nodes.contains(bridge->m_focus)) {
                update = bridge->wholeTree();
            }
        }

        if (bridge->m_handlers.activation) {
            bridge->m_handlers.activation(true);
        }

        return update;
    }

    static void deactivate(void* data)
    {
        auto* bridge = static_cast<AccessKitBridge*>(data);

        if (bridge->m_handlers.activation) {
            bridge->m_handlers.activation(false);
        }
    }

    static void act(accesskit_action_request* request, void* data)
    {
        auto* bridge = static_cast<AccessKitBridge*>(data);
        std::optional<AccessibleActionRequest> ours;

        for (const auto& [action, theirs] : ActionPairs) {
            if (theirs == request->action) {
                ours = AccessibleActionRequest{action, request->target_node, {}, std::nullopt};
            }
        }

        if (ours && request->data.has_value) {
            const accesskit_action_data& given = request->data.value;

            if (given.tag == ACCESSKIT_ACTION_DATA_VALUE && given.value != nullptr) {
                ours->value = given.value;
            }
            else if (given.tag == ACCESSKIT_ACTION_DATA_NUMERIC_VALUE) {
                ours->numericValue = given.numeric_value;
            }
        }

        accesskit_action_request_free(request);

        if (ours && bridge->m_handlers.action) {
            bridge->m_handlers.action(*ours);
        }
    }

    // (Only Linux places the window itself.)
    [[maybe_unused]] SDL_Window* m_window;
    Handlers m_handlers;
#if defined(_WIN32)
    accesskit_windows_subclassing_adapter* m_adapter = nullptr;
#elif defined(ACCESSKIT_MACOS)
    accesskit_macos_subclassing_adapter* m_adapter = nullptr;
#else
    accesskit_unix_adapter* m_adapter = nullptr;
#endif
    // The copy of the tree, read by the activation (another thread on Linux).
    std::mutex m_mutex;
    std::unordered_map<std::uint64_t, AccessibleNode> m_nodes;
    std::uint64_t m_root = 0;
    std::uint64_t m_focus = 0;
    float m_scale = 1;
    // The whole tree was given once: the changes follow it.
    bool m_told = false;
    accesskit_tree_update* m_pending = nullptr;
};

} // namespace

std::unique_ptr<AccessibilityBridge> AccessibilityBridge::create(SDL_Window* window, Handlers handlers)
{
    if (window == nullptr) {
        return nullptr;
    }

    auto bridge = std::make_unique<AccessKitBridge>(window, std::move(handlers));
    return bridge->valid() ? std::move(bridge) : nullptr;
}

bool AccessibilityBridge::available()
{
    return true;
}

#endif

} // namespace ikizama::gui::platform
