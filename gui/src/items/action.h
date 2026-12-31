#pragma once

// U25: the actions (docs/menus.md): a command of the application declared once, with its text, its icon, its shortcut and
// its states, used by the menus, the buttons and the keys. Qt's QAction and the Action of Qt Quick Controls.
//
// The shortcut of an action works while the action is in a window: written in an item (Item::addAction()), or used by an
// item that shows it (a menu item, Item::usedAction()). A key that nothing with the focus takes goes to the actions
// (InputRouter, after the item with the focus and its parents): those of the item with the focus and its parents first
// (ShortcutContext::Item), then those of the window, then those of the application. Two actions that take the same key
// at the same level are the error U0016: neither runs.
#include "items/shortcut.h"
#include "items/signal.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui {

class Item;
class Scene;

// Where the shortcut of an action works.
enum class ShortcutContext : std::uint8_t {
    // While its window is the active one (the default).
    Window,
    // While any window of the application is.
    Application,
    // While the focus is in the item that has it (a list that deletes its rows).
    Item,
};

class Action : public std::enable_shared_from_this<Action>
{
public:
    // The text, with the mark of its mnemonic (`&Save`, items/shortcut.h: parseMnemonic()).
    [[nodiscard]] const std::string& text() const
    {
        return m_text;
    }
    void setText(std::string text);
    // The name of an icon (render/icons.h) or the file of an image.
    [[nodiscard]] const std::string& icon() const
    {
        return m_icon;
    }
    void setIcon(std::string icon);
    // The text of the shortcut, as the program wrote it (`Ctrl+S`; Ctrl is Command on macOS); empty: none, or a standard
    // one. False when it is not a shortcut (nothing changed).
    [[nodiscard]] const std::string& shortcut() const
    {
        return m_shortcut;
    }
    bool setShortcut(std::string shortcut);
    [[nodiscard]] std::optional<StandardKey> standardKey() const
    {
        return m_standard;
    }
    void setStandardKey(std::optional<StandardKey> key);
    // The keys of the shortcut on the platform: the one shown first.
    [[nodiscard]] std::vector<KeyChord> shortcuts(bool mac) const;
    // How a menu shows it: `Ctrl+S`, `⌘S`; empty for none.
    [[nodiscard]] std::string shortcutText(bool mac) const;

    [[nodiscard]] ShortcutContext context() const
    {
        return m_context;
    }
    void setContext(ShortcutContext context);
    [[nodiscard]] bool isEnabled() const
    {
        return m_enabled;
    }
    void setEnabled(bool enabled);
    // Each trigger turns it on and off.
    [[nodiscard]] bool isCheckable() const
    {
        return m_checkable;
    }
    void setCheckable(bool checkable);
    [[nodiscard]] bool isChecked() const
    {
        return m_checked;
    }
    void setChecked(bool checked);
    // What it does, for a tooltip; empty: its text.
    [[nodiscard]] const std::string& toolTip() const
    {
        return m_toolTip;
    }
    void setToolTip(std::string toolTip);

    // Runs it: a checkable one changes its state first (toggled), then triggered. False when it is disabled.
    bool trigger();

    // A property changed (the module tells the graph).
    Signal<> changed;
    Signal<bool> toggled;
    Signal<> triggered;

private:
    std::string m_text;
    std::string m_icon;
    std::string m_shortcut;
    std::optional<StandardKey> m_standard;
    std::string m_toolTip;
    ShortcutContext m_context = ShortcutContext::Window;
    bool m_enabled = true;
    bool m_checkable = false;
    bool m_checked = false;
};

// The actions that take a key pressed in the scene (its router: nothing with the focus took it): runs the one, or tells
// of the ambiguity (U0016, Scene::warn()). True when the key was for an action, run or not.
bool triggerShortcut(Scene& scene, const KeyEvent& event);

// The actions of a window whose shortcut works, each with the item it is in (for the tests and the tools): those of the
// items shown and enabled, of the popups closed too (theirs are those of the item they are written in).
struct ActiveAction
{
    Action* action = nullptr;
    Item* owner = nullptr;
};
[[nodiscard]] std::vector<ActiveAction> activeActions(Scene& scene);

} // namespace ikizama::gui
