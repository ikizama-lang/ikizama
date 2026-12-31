#pragma once

// U25: the menus (docs/menus.md). The items here are what a menu is and how it is used; how it looks is the library of the
// controls (gui/lib/menus.ikui), which extends them:
// - MenuEntry (ui::MenuItem), a line of a menu: a text with its mnemonic (`&Save`), a shortcut shown, checkable; it shows an
//   action (items/action.h) or is one itself; a menu written in it is its submenu;
// - MenuSeparatorItem (ui::MenuSeparator), a line between the groups;
// - MenuPopup (ui::Menu), a popup (items/popup.h) whose entries are the MenuEntry items in it: the keys (Up, Down, Home, End,
//   Right and Left for the submenus and the menus of the bar, Return, Space, the mnemonics), the pointer (an entry under it
//   is the current one and opens its submenu; a press, a move and a release over an entry runs it), a context menu
//   (openAt() from ui::Item.onContextMenu);
// - MenuBar (ui::MenuBar), the menus written in it, each with a title (MenuBarEntry, ui::MenuBarItem) that opens it: a press,
//   the pointer that goes over another title while one is open, F10, Alt alone, Alt and a mnemonic. On macOS the menus go
//   in the bar of the system (SceneHost::showMenuBar()), and the bar of the window is empty.
#include "items/action.h"
#include "items/mousearea.h"
#include "items/popup.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui {

class MenuBar;
class MenuPopup;

class MenuEntry : public MouseArea
{
public:
    MenuEntry();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "MenuItem";
    }

    // With the mark of its mnemonic (`&Save`); the text shown is mnemonic().text.
    [[nodiscard]] const std::string& text() const
    {
        return m_text;
    }
    void setText(std::string text);
    [[nodiscard]] Mnemonic mnemonic() const
    {
        return parseMnemonic(m_text);
    }
    [[nodiscard]] const std::string& icon() const
    {
        return m_icon;
    }
    void setIcon(std::string icon);
    // The shortcut shown (`Ctrl+S`): the controls give the one of the action.
    [[nodiscard]] const std::string& shortcut() const
    {
        return m_shortcut;
    }
    void setShortcut(std::string shortcut);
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
    // The action it shows and runs; nullptr: it is one itself (triggered).
    [[nodiscard]] const std::shared_ptr<Action>& action() const
    {
        return m_action;
    }
    void setAction(std::shared_ptr<Action> action);
    [[nodiscard]] Action* usedAction() const override
    {
        return m_action.get();
    }

    // The menu it is in, and the one written in it (its submenu); nullptr for none.
    [[nodiscard]] MenuPopup* menu() const;
    [[nodiscard]] MenuPopup* submenu() const;
    // The current one of its menu: under the pointer, or reached by the keys.
    [[nodiscard]] bool isHighlighted() const
    {
        return m_highlighted;
    }
    // Its menu shows the marks of the mnemonics.
    [[nodiscard]] bool showsMnemonics() const;

    // Runs it: opens its submenu; else closes the menus around it, then runs its action (or toggles it, when it is
    // checkable) and tells triggered. False when it is disabled.
    bool trigger(bool keyboard = false);

    // It ran.
    Signal<> triggered;
    // The user turned it on or off (without an action).
    Signal<bool> toggled;

    void describe(ItemDescription& description) const override;
    // U28: an item of a menu (with a check box when it is checkable), its shortcut, its submenu.
    void accessible(AccessibleInfo& info) const override;

protected:
    void hoverChanged() override;
    void childChanged(Item& child, ChildChange change) override;

private:
    friend class MenuPopup;
    void setHighlighted(bool highlighted);

    std::string m_text;
    std::string m_icon;
    std::string m_shortcut;
    std::shared_ptr<Action> m_action;
    bool m_checkable = false;
    bool m_checked = false;
    bool m_highlighted = false;
};

class MenuSeparatorItem final : public Item
{
public:
    [[nodiscard]] std::string_view typeName() const override
    {
        return "MenuSeparator";
    }
    void accessible(AccessibleInfo& info) const override
    {
        info.role = AccessibleRole::Separator;
    }
};

class MenuPopup : public PopupItem
{
public:
    MenuPopup();
    ~MenuPopup() override;

    [[nodiscard]] std::string_view typeName() const override
    {
        return "Menu";
    }
    // U28: a menu, named by its title.
    void accessible(AccessibleInfo& info) const override;

    // Its title in a bar (`&File`), with the mark of its mnemonic.
    [[nodiscard]] const std::string& title() const
    {
        return m_title;
    }
    void setTitle(std::string title);

    // The entries and the separators in it, in order (not those of its submenus).
    [[nodiscard]] std::vector<Item*> entries() const;
    [[nodiscard]] MenuEntry* current() const
    {
        return m_current.lock().get();
    }
    // The entry becomes the current one (nullptr: none); its submenu opens when the pointer chose it.
    void setCurrent(MenuEntry* entry, bool openSubmenu = false);
    // The menu of the entry it is the submenu of, and the bar it is a menu of; nullptr for none.
    [[nodiscard]] MenuPopup* parentMenu() const;
    [[nodiscard]] MenuBar* bar() const;
    // The menu it is a submenu of, and so on: the first.
    [[nodiscard]] MenuPopup& rootMenu();
    // It was opened by the keys: the marks of the mnemonics are shown, an entry is current.
    [[nodiscard]] bool showsMnemonics() const
    {
        return m_mnemonics;
    }
    // Opens it with the keys (its first entry is the current one).
    void openFromKeyboard();
    // Opened by the keys, the mouse has not moved since: what is under it is not chosen.
    [[nodiscard]] bool pointerStill() const;
    // Closes it and the menus it is a submenu of.
    void closeAll();

    // The pointer held since a press that opened it (a title of the bar, a context menu): it moved to the point (in the
    // scene of its item), and was released there. True when it was over one of its entries (or of its submenus).
    bool dragMoved(Point scenePosition);
    bool dragReleased(Point scenePosition);

    // Changed: the title, the entries, their states (the bar of the system follows them).
    void entryChanged();

protected:
    void show() override;
    void hide() override;
    bool contentKeyPressed(KeyEvent& event) override;
    void pointerMoved(PointerEvent& event) override;
    void pointerReleased(PointerEvent& event) override;
    void pointerCancelled() override;

private:
    // The entry of an open menu (this one or one of its submenus, the innermost first) under a point of the scene of its
    // item.
    [[nodiscard]] MenuEntry* entryAt(Point scenePosition);
    [[nodiscard]] std::vector<MenuEntry*> usable() const;
    void step(int distance);
    bool mnemonicKey(Key key);
    void setMnemonics(bool shown);

    std::string m_title;
    std::weak_ptr<MenuEntry> m_current;
    bool m_mnemonics = false;
    bool m_keyboard = false;
    bool m_openedByKeys = false;
    // While a press that opened it is held: where it was, and whether the pointer went away from there.
    Point m_pressAt;
    bool m_dragged = false;
};

// The title of a menu of a bar.
class MenuBarEntry : public MouseArea
{
public:
    MenuBarEntry();

    [[nodiscard]] std::string_view typeName() const override
    {
        return "MenuBarItem";
    }

    [[nodiscard]] MenuPopup* menu() const
    {
        return m_menu.lock().get();
    }
    void setMenu(const std::shared_ptr<MenuPopup>& menu);
    ~MenuBarEntry() override;
    [[nodiscard]] MenuBar* bar() const;
    // Its menu is open, or the keys of the bar are on it.
    [[nodiscard]] bool isHighlighted() const
    {
        return m_highlighted;
    }
    [[nodiscard]] bool showsMnemonics() const;

    void describe(ItemDescription& description) const override;
    // U28: an item of the bar, whose menu pops up.
    void accessible(AccessibleInfo& info) const override;

protected:
    void pointerPressed(PointerEvent& event) override;
    void pointerMoved(PointerEvent& event) override;
    void pointerReleased(PointerEvent& event) override;
    void hoverChanged() override;

private:
    friend class MenuBar;
    friend class MenuPopup;
    void updateHighlight();

    std::weak_ptr<MenuPopup> m_menu;
    Signal<>::Connection m_opened = 0;
    Signal<>::Connection m_closed = 0;
    bool m_highlighted = false;
};

// U25: a menu of the bar for the system (macOS): plain data, made again whenever something changes.
struct SystemMenuEntry
{
    enum class Kind : std::uint8_t {
        Entry,
        Separator,
        Menu,
    };
    Kind kind = Kind::Entry;
    // The reference of the item (Item::reference()), by which the system says which one was chosen.
    std::uint64_t id = 0;
    // Without the marks of the mnemonics.
    std::string text;
    // The first key of the shortcut of its action, shown by the system (it never runs it: the keys come to the window).
    KeyChord shortcut;
    bool enabled = true;
    bool checkable = false;
    bool checked = false;
    std::vector<SystemMenuEntry> entries;

    friend bool operator==(const SystemMenuEntry&, const SystemMenuEntry&) = default;
};

class MenuBar : public Item
{
public:
    MenuBar();
    ~MenuBar() override;

    [[nodiscard]] std::string_view typeName() const override
    {
        return "MenuBar";
    }
    void accessible(AccessibleInfo& info) const override
    {
        info.role = isSystem() ? AccessibleRole::None : AccessibleRole::MenuBar;
    }

    // The menus written in it, in order.
    [[nodiscard]] std::vector<std::shared_ptr<MenuPopup>> menus() const;
    // The menu open, nullptr for none.
    [[nodiscard]] MenuPopup* openMenu() const;
    // The menus are in the bar of the system (macOS): the controls show nothing.
    [[nodiscard]] bool isSystem() const
    {
        return m_system;
    }
    // The marks of the mnemonics are shown: Alt is held, or the keys are on the bar.
    [[nodiscard]] bool showsMnemonics() const
    {
        return m_mnemonics;
    }
    // The keys are on the bar (F10, Alt alone): Left and Right go from a title to the next, Down opens.
    [[nodiscard]] bool hasKeys() const
    {
        return m_keys;
    }

    // Opens the menu (and closes the one open); from the keys: its first entry is the current one.
    void open(MenuPopup& menu, bool keyboard);
    // The one before or after the menu, in the order of the titles; the keys stay on the bar.
    void openNext(const MenuPopup& menu, int distance);
    // The title of the menu, nullptr when it has none.
    [[nodiscard]] MenuBarEntry* titleOf(const MenuPopup& menu) const;
    // The keys go to the bar (F10, Alt alone), and away from it.
    void takeKeys();
    void leaveKeys();
    void setMnemonics(bool shown);
    // A key that nothing took (InputRouter): Alt and a mnemonic, F10; true when it was for the bar.
    bool windowKey(const KeyEvent& event, bool pressed, bool alone);
    // The titles of the menus, in the order of the menus; the one the keys are on.
    [[nodiscard]] std::vector<MenuBarEntry*> titles() const;
    [[nodiscard]] MenuBarEntry* keyTitle() const
    {
        return m_keyTitle.lock().get();
    }

    // The data of the bar of the system, and the entry of an id in it (nullptr when none is).
    [[nodiscard]] std::vector<SystemMenuEntry> systemMenus() const;
    [[nodiscard]] MenuEntry* entryOf(std::uint64_t id) const;

    // Called by the scene before each frame: the bar of the system shows the menus as they are.
    void refreshSystem();
    // Something in a menu changed: a frame, for the bar of the system.
    void menusChanged();

protected:
    void childChanged(Item& child, ChildChange change) override;
    void sceneChanged() override;
    void keyPressed(KeyEvent& event) override;
    void focusChanged(FocusReason reason) override;

private:
    void highlight(MenuBarEntry* title);
    void setSystem(bool system);

    std::weak_ptr<Item> m_focusBefore;
    std::weak_ptr<MenuBarEntry> m_keyTitle;
    // The scene whose window it told the system of.
    Scene* m_told = nullptr;
    bool m_system = false;
    bool m_mnemonics = false;
    bool m_keys = false;
    std::vector<SystemMenuEntry> m_shown;
};

// The keys of the bar of the menus of the window of the scene (InputRouter): true when one took the key.
bool menuBarKey(Scene& scene, const KeyEvent& event, bool pressed, bool alone);

// The properties for the reactive graph (U13): the module ui reads and writes them.
struct MenuProperties
{
    static constexpr PropertyKey text{"text"};
    static constexpr PropertyKey icon{"icon"};
    static constexpr PropertyKey shortcut{"shortcut"};
    static constexpr PropertyKey checkable{"checkable"};
    static constexpr PropertyKey checked{"checked"};
    static constexpr PropertyKey action{"action"};
    static constexpr PropertyKey highlighted{"highlighted"};
    static constexpr PropertyKey submenu{"submenu"};
    static constexpr PropertyKey title{"title"};
    static constexpr PropertyKey mnemonics{"showsMnemonics"};
    static constexpr PropertyKey menus{"menus"};
    static constexpr PropertyKey menu{"menu"};
    static constexpr PropertyKey system{"system"};
    static constexpr PropertyKey parentMenu{"parentMenu"};
};

} // namespace ikizama::gui
