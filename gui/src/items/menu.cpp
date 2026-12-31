#include "items/menu.h"

#include "items/scene.h"
#include "items/scenehost.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ikizama::gui {

namespace {

// The popup whose content the item is in (its own popup when it is the content), nullptr for none.
PopupBase* popupAround(const Item& item)
{
    for (const Item* at = &item; at != nullptr; at = at->parent()) {
        if (const auto* content = dynamic_cast<const PopupContent*>(at); content != nullptr) {
            return content->owner();
        }
    }

    return nullptr;
}

// The entries and the separators under the item, in the order of the tree; not inside the entries (their submenus).
void collectEntries(const Item& item, std::vector<Item*>& found)
{
    for (const auto& child : item.children()) {
        if (dynamic_cast<MenuEntry*>(child.get()) != nullptr ||
            dynamic_cast<MenuSeparatorItem*>(child.get()) != nullptr) {
            found.push_back(child.get());
        }
        else if (dynamic_cast<PopupBase*>(child.get()) == nullptr) {
            collectEntries(*child, found);
        }
    }
}

// Closes the menu and its submenus open, the innermost first: each gives the focus back to the one it came from.
void closeMenus(MenuPopup& root)
{
    std::vector<std::shared_ptr<Item>> open;

    for (MenuPopup* menu = &root; menu != nullptr && menu->isOpened();) {
        open.push_back(menu->shared_from_this());
        MenuEntry* entry = menu->current();
        menu = entry != nullptr ? entry->submenu() : nullptr;
    }

    for (auto menu = open.rbegin(); menu != open.rend(); ++menu) {
        static_cast<MenuPopup&>(**menu).setOpened(false);
    }
}

bool isMac(const Item& item)
{
    Scene* scene = item.scene();
    return scene != nullptr && scene->host().conventions().mac;
}

// What the bar of the system shows of a menu.
SystemMenuEntry systemMenu(const MenuPopup& menu, bool mac)
{
    SystemMenuEntry result;
    result.kind = SystemMenuEntry::Kind::Menu;
    result.id = menu.reference();
    result.text = parseMnemonic(menu.title()).text;
    result.enabled = menu.isEnabled();

    for (Item* item : menu.entries()) {
        if (!item->isVisible()) {
            continue;
        }

        if (dynamic_cast<MenuSeparatorItem*>(item) != nullptr) {
            // Never two in a row, nor first.
            if (!result.entries.empty() && result.entries.back().kind != SystemMenuEntry::Kind::Separator) {
                SystemMenuEntry separator;
                separator.kind = SystemMenuEntry::Kind::Separator;
                result.entries.push_back(separator);
            }

            continue;
        }

        auto& entry = static_cast<MenuEntry&>(*item);
        SystemMenuEntry line;

        if (MenuPopup* submenu = entry.submenu(); submenu != nullptr) {
            line = systemMenu(*submenu, mac);
        }

        line.id = entry.reference();
        line.text = entry.mnemonic().text;
        line.enabled = entry.isEnabled();
        line.checkable = entry.isCheckable();
        line.checked = entry.isChecked();

        if (const auto& action = entry.action(); action != nullptr) {
            if (const auto keys = action->shortcuts(mac); !keys.empty()) {
                line.shortcut = keys.front();
            }
        }

        result.entries.push_back(std::move(line));
    }

    if (!result.entries.empty() && result.entries.back().kind == SystemMenuEntry::Kind::Separator) {
        result.entries.pop_back();
    }

    return result;
}

} // namespace

// The entries.

MenuEntry::MenuEntry()
{
    setHoverEnabled(true);
    clicked.connect([this](const PointerEvent&) { (void)trigger(); });
}

void MenuEntry::setText(std::string text)
{
    if (assignProperty(MenuProperties::text, m_text, std::move(text))) {
        if (MenuPopup* around = menu(); around != nullptr) {
            around->entryChanged();
        }
    }
}

void MenuEntry::setIcon(std::string icon)
{
    assignProperty(MenuProperties::icon, m_icon, std::move(icon));
}

void MenuEntry::setShortcut(std::string shortcut)
{
    if (assignProperty(MenuProperties::shortcut, m_shortcut, std::move(shortcut))) {
        if (MenuPopup* around = menu(); around != nullptr) {
            around->entryChanged();
        }
    }
}

void MenuEntry::setCheckable(bool checkable)
{
    assignProperty(MenuProperties::checkable, m_checkable, checkable);
}

void MenuEntry::setChecked(bool checked)
{
    assignProperty(MenuProperties::checked, m_checked, checked);
}

void MenuEntry::setAction(std::shared_ptr<Action> action)
{
    assignProperty(MenuProperties::action, m_action, std::move(action));
}

MenuPopup* MenuEntry::menu() const
{
    return dynamic_cast<MenuPopup*>(popupAround(*this));
}

MenuPopup* MenuEntry::submenu() const
{
    for (const auto& child : children()) {
        if (auto* found = dynamic_cast<MenuPopup*>(child.get()); found != nullptr) {
            return found;
        }
    }

    return nullptr;
}

bool MenuEntry::showsMnemonics() const
{
    const MenuPopup* around = menu();
    return around != nullptr && around->showsMnemonics();
}

void MenuEntry::childChanged(Item& child, ChildChange change)
{
    MouseArea::childChanged(child, change);

    if ((change == ChildChange::Added || change == ChildChange::Removed) &&
        dynamic_cast<MenuPopup*>(&child) != nullptr) {
        propertyChanged(MenuProperties::submenu);
    }
}

void MenuEntry::setHighlighted(bool highlighted)
{
    if (m_highlighted != highlighted) {
        m_highlighted = highlighted;
        propertyChanged(MenuProperties::highlighted);
    }
}

bool MenuEntry::trigger(bool keyboard)
{
    if (!isEffectivelyEnabled()) {
        return false;
    }

    const auto keep = shared_from_this();
    MenuPopup* around = menu();

    if (MenuPopup* inside = submenu(); inside != nullptr) {
        if (around != nullptr) {
            around->setCurrent(this);
        }

        if (keyboard) {
            inside->openFromKeyboard();
        }
        else {
            inside->setOpened(true);
        }

        return true;
    }

    // The menus go first: the focus is back where it was when the action runs.
    if (around != nullptr) {
        around->closeAll();
    }

    const std::shared_ptr<Action> ran = m_action;

    if (ran != nullptr) {
        ran->trigger();
    }
    else if (m_checkable) {
        // The user's: a binding of the program stays.
        m_checked = !m_checked;
        propertyChanged(MenuProperties::checked);
        toggled.emit(m_checked);
    }

    triggered.emit();
    return true;
}

void MenuEntry::hoverChanged()
{
    MouseArea::hoverChanged();
    MenuPopup* around = menu();

    if (around == nullptr) {
        return;
    }

    if (around->rootMenu().pointerStill()) {
        // Under a mouse that did not move since the keys opened the menu.
        return;
    }

    if (isHovered()) {
        around->setCurrent(isEffectivelyEnabled() ? this : nullptr, true);
    }
    else if (around->current() == this && (submenu() == nullptr || !submenu()->isOpened())) {
        around->setCurrent(nullptr);
    }
}

void MenuEntry::accessible(AccessibleInfo& info) const
{
    MouseArea::accessible(info);
    info.role = m_checkable ? AccessibleRole::MenuItemCheckBox : AccessibleRole::MenuItem;
    info.name = mnemonic().text;

    if (m_checkable && m_checked) {
        info.states |= accessible::Checked;
    }

    if (const MenuPopup* inside = submenu(); inside != nullptr) {
        info.states |= accessible::HasPopup | (inside->isOpened() ? accessible::Expanded : accessible::Collapsed);
    }

    info.shortcut = m_shortcut;
}

void MenuEntry::describe(ItemDescription& description) const
{
    MouseArea::describe(description);
    description.text = mnemonic().text;

    if (m_checkable && m_checked) {
        description.states.emplace_back("checked");
    }

    if (const MenuPopup* inside = submenu(); inside != nullptr) {
        description.states.emplace_back(inside->isOpened() ? "expanded" : "collapsed");
    }

    if (m_highlighted) {
        description.states.emplace_back("current");
    }

    if (!m_shortcut.empty()) {
        description.properties.emplace_back("shortcut", m_shortcut);
    }
}

// The menus.

MenuPopup::MenuPopup()
{
    // The content has the keys while it is open (its entries never take the focus).
    content().setFocusPolicy(FocusPolicy::Tab);
}

MenuPopup::~MenuPopup() = default;

void MenuPopup::accessible(AccessibleInfo& info) const
{
    PopupItem::accessible(info);
    info.role = AccessibleRole::Menu;
    info.name = parseMnemonic(m_title).text;

    // A submenu is named by its entry.
    if (const auto* entry = dynamic_cast<const MenuEntry*>(parent()); info.name.empty() && entry != nullptr) {
        info.name = entry->mnemonic().text;
    }
}

void MenuPopup::setTitle(std::string title)
{
    if (assignProperty(MenuProperties::title, m_title, std::move(title))) {
        entryChanged();
    }
}

std::vector<Item*> MenuPopup::entries() const
{
    std::vector<Item*> found;
    collectEntries(content(), found);
    return found;
}

std::vector<MenuEntry*> MenuPopup::usable() const
{
    std::vector<MenuEntry*> result;

    for (Item* item : entries()) {
        if (auto* entry = dynamic_cast<MenuEntry*>(item);
            entry != nullptr && entry->isVisible() && entry->isEffectivelyEnabled()) {
            result.push_back(entry);
        }
    }

    return result;
}

void MenuPopup::setCurrent(MenuEntry* entry, bool openSubmenu)
{
    const auto keep = shared_from_this();
    MenuEntry* before = current();

    if (before != entry) {
        if (before != nullptr) {
            before->setHighlighted(false);
        }

        m_current = entry != nullptr ? std::static_pointer_cast<MenuEntry>(entry->shared_from_this())
                                     : std::weak_ptr<MenuEntry>();
        if (entry != nullptr) {
            entry->setHighlighted(true);
        }
    }

    // One submenu open at a time: the current entry's.
    for (Item* item : entries()) {
        auto* other = dynamic_cast<MenuEntry*>(item);

        if (other != nullptr && other != entry && other->submenu() != nullptr && other->submenu()->isOpened()) {
            other->submenu()->setOpened(false);
        }
    }

    if (openSubmenu && entry != nullptr && entry->submenu() != nullptr && !entry->submenu()->isOpened()) {
        entry->submenu()->setOpened(true);
    }
}

MenuPopup* MenuPopup::parentMenu() const
{
    const auto* entry = dynamic_cast<const MenuEntry*>(parent());
    return entry != nullptr ? entry->menu() : nullptr;
}

MenuBar* MenuPopup::bar() const
{
    for (Item* at = parent(); at != nullptr; at = at->parent()) {
        if (auto* found = dynamic_cast<MenuBar*>(at); found != nullptr) {
            return found;
        }
    }

    return nullptr;
}

MenuPopup& MenuPopup::rootMenu()
{
    MenuPopup* menu = this;

    while (MenuPopup* above = menu->parentMenu()) {
        menu = above;
    }

    return *menu;
}

void MenuPopup::openFromKeyboard()
{
    m_keyboard = true;

    if (isOpened()) {
        setMnemonics(!isMac(*this));

        if (current() == nullptr) {
            step(1);
        }

        m_keyboard = false;
        return;
    }

    setOpened(true);
    m_keyboard = false;
}

void MenuPopup::closeAll()
{
    const auto keep = shared_from_this();
    MenuPopup& root = rootMenu();
    const auto held = root.shared_from_this();
    closeMenus(root);

    if (MenuBar* around = root.bar(); around != nullptr) {
        around->leaveKeys();
    }
}

void MenuPopup::setMnemonics(bool shown)
{
    if (m_mnemonics != shown) {
        m_mnemonics = shown;
        propertyChanged(MenuProperties::mnemonics);

        for (Item* item : entries()) {
            item->propertyChanged(MenuProperties::mnemonics);
        }
    }
}

void MenuPopup::show()
{
    // A submenu opens beside its entry.
    if (parentMenu() != nullptr && side() != PopupSide::After && side() != PopupSide::Before) {
        setSide(PopupSide::After);
    }

    PopupItem::show();
    Scene* around = scene();
    const bool keyboard = m_keyboard || (around != nullptr && around->input().lastInputFromKeyboard());
    const MenuBar* inBar = bar();
    setMnemonics(!isMac(*this) && (keyboard || (inBar != nullptr && inBar->showsMnemonics())));
    setCurrent(nullptr);
    m_openedByKeys = keyboard;

    if (keyboard) {
        step(1);
    }

    // A press opened it: the pointer held goes to it, a release over an entry runs it.
    m_dragged = false;

    if (around != nullptr) {
        m_pressAt = around->input().mousePosition();
        (void)around->input().takeMouseGrab(*this);
    }

    if (MenuBar* titled = bar(); titled != nullptr) {
        if (MenuBarEntry* title = titled->titleOf(*this); title != nullptr) {
            title->updateHighlight();
        }
    }
}

bool MenuPopup::pointerStill() const
{
    const Scene* around = scene();

    if (!m_openedByKeys || around == nullptr) {
        return false;
    }

    const Point now = around->input().mousePosition();
    return now.x == m_pressAt.x && now.y == m_pressAt.y;
}

void MenuPopup::hide()
{
    setCurrent(nullptr);
    setMnemonics(false);
    PopupItem::hide();

    if (MenuBar* titled = bar(); titled != nullptr) {
        if (MenuBarEntry* title = titled->titleOf(*this); title != nullptr) {
            title->updateHighlight();
        }
    }
}

void MenuPopup::step(int distance)
{
    const std::vector<MenuEntry*> entries = usable();

    if (entries.empty()) {
        return;
    }

    const auto count = int(entries.size());
    const auto found = std::find(entries.begin(), entries.end(), current());
    int index = 0;

    if (found == entries.end()) {
        index = distance > 0 ? 0 : count - 1;
    }
    else {
        index = ((int(found - entries.begin()) + distance) % count + count) % count;
    }

    setCurrent(entries[std::size_t(index)]);
}

bool MenuPopup::mnemonicKey(Key key)
{
    const std::vector<MenuEntry*> entries = usable();
    std::vector<MenuEntry*> marked;

    for (MenuEntry* entry : entries) {
        if (entry->mnemonic().key == key) {
            marked.push_back(entry);
        }
    }

    if (marked.empty()) {
        // Without marks: the first letter.
        for (MenuEntry* entry : entries) {
            const Mnemonic text = entry->mnemonic();

            if (!text.text.empty() && parseMnemonic("&" + text.text).key == key) {
                marked.push_back(entry);
            }
        }
    }

    if (marked.empty()) {
        return false;
    }

    if (marked.size() == 1) {
        (void)marked.front()->trigger(true);
        return true;
    }

    // Several: the next one of them.
    const auto at = std::find(marked.begin(), marked.end(), current());
    setCurrent(at == marked.end() || at + 1 == marked.end() ? marked.front() : *(at + 1));
    return true;
}

bool MenuPopup::contentKeyPressed(KeyEvent& event)
{
    const Modifiers held = event.modifiers;

    if ((held & (modifiers::Control | modifiers::Super)) != 0) {
        return false;
    }

    const auto keep = shared_from_this();
    const bool forward = !isMirrored();

    if ((held & modifiers::Alt) == 0) {
        switch (event.key) {
            case keys::Down:
                step(1);
                return true;
            case keys::Up:
                step(-1);
                return true;
            case keys::Home:
                setCurrent(nullptr);
                step(1);
                return true;
            case keys::End:
                setCurrent(nullptr);
                step(-1);
                return true;
            case keys::Right:
            case keys::Left: {
                const bool ahead = (event.key == keys::Right) == forward;
                MenuEntry* entry = current();

                if (ahead && entry != nullptr && entry->submenu() != nullptr) {
                    (void)entry->trigger(true);
                    return true;
                }

                if (!ahead && parentMenu() != nullptr) {
                    setOpened(false);
                    return true;
                }

                if (MenuBar* around = bar(); around != nullptr) {
                    around->openNext(*this, ahead ? 1 : -1);
                }

                return true;
            }
            case keys::Return:
            case keys::KeypadEnter:
            case keys::Space:
                if (MenuEntry* entry = current(); entry != nullptr && !event.repeat) {
                    (void)entry->trigger(true);
                }

                return true;
            case keys::Tab:
                return true;
            default:
                break;
        }
    }

    // A character: a mnemonic (with Alt too), else nothing else has a use for it here.
    const bool printable = event.key > keys::Space && event.key < 0x40000000 && event.key != keys::Delete;

    if (!printable) {
        return false;
    }

    const bool taken = mnemonicKey(latinKey(event.key, event.scancode));
    return taken || (held & modifiers::Alt) == 0;
}

void MenuPopup::entryChanged()
{
    if (MenuBar* around = bar(); around != nullptr) {
        around->menusChanged();
    }

    if (MenuPopup* above = parentMenu(); above != nullptr) {
        above->entryChanged();
    }
}

MenuEntry* MenuPopup::entryAt(Point scenePosition)
{
    // The menus open, from this one down its submenus, each with the point in the units of its content.
    std::vector<std::pair<MenuPopup*, Point>> open;
    Point around = scenePosition;

    for (MenuPopup* menu = this; menu != nullptr && menu->isOpened();) {
        Point inScene = around;

        if (menu->ownWindow() != nullptr) {
            const Rect& area = menu->ownWindowArea();
            inScene = {around.x - area.x, around.y - area.y};
        }

        open.emplace_back(menu, menu->content().mapFromScene(inScene));
        around = inScene;
        MenuEntry* entry = menu->current();
        menu = entry != nullptr ? entry->submenu() : nullptr;
    }

    for (auto at = open.rbegin(); at != open.rend(); ++at) {
        const auto& [menu, point] = *at;

        if (!menu->content().contains(point)) {
            continue;
        }

        for (MenuEntry* entry : menu->usable()) {
            if (entry->contains(entry->mapFromItem(&menu->content(), point))) {
                return entry;
            }
        }

        return nullptr;
    }

    return nullptr;
}

bool MenuPopup::dragMoved(Point scenePosition)
{
    const float dx = scenePosition.x - m_pressAt.x;
    const float dy = scenePosition.y - m_pressAt.y;

    if (dx * dx + dy * dy >= DragThreshold * DragThreshold) {
        m_dragged = true;
    }

    MenuEntry* entry = entryAt(scenePosition);

    if (entry != nullptr) {
        if (MenuPopup* around = entry->menu(); around != nullptr) {
            around->setCurrent(entry, true);
        }
    }

    return entry != nullptr;
}

bool MenuPopup::dragReleased(Point scenePosition)
{
    MenuEntry* entry = entryAt(scenePosition);

    if (entry != nullptr && m_dragged) {
        const auto keep = entry->shared_from_this();
        (void)entry->trigger();
    }

    return entry != nullptr;
}

void MenuPopup::pointerMoved(PointerEvent& event)
{
    if (isOpened()) {
        (void)dragMoved(event.scenePosition);
    }
}

void MenuPopup::pointerReleased(PointerEvent& event)
{
    if (isOpened()) {
        (void)dragReleased(event.scenePosition);
    }
}

void MenuPopup::pointerCancelled()
{
    m_dragged = false;
}

// The titles of a bar.

MenuBarEntry::MenuBarEntry()
{
    setHoverEnabled(true);
    // A press that is dragged to the menu is for it, never for a Flickable around the bar.
    setPreventStealing(true);
}

MenuBarEntry::~MenuBarEntry()
{
    if (const auto menu = m_menu.lock(); menu != nullptr) {
        menu->opened.disconnect(m_opened);
        menu->closed.disconnect(m_closed);
    }
}

void MenuBarEntry::setMenu(const std::shared_ptr<MenuPopup>& menu)
{
    propertyWritten(MenuProperties::menu);

    if (m_menu.lock() == menu) {
        return;
    }

    if (const auto before = m_menu.lock(); before != nullptr) {
        before->opened.disconnect(m_opened);
        before->closed.disconnect(m_closed);
    }

    m_menu = menu;

    if (menu != nullptr) {
        const std::weak_ptr<Item> self = weak_from_this();
        const auto update = [self] {
            if (const auto held = self.lock(); held != nullptr) {
                static_cast<MenuBarEntry&>(*held).updateHighlight();
            }
        };
        m_opened = menu->opened.connect(update);
        m_closed = menu->closed.connect(update);
    }

    propertyChanged(MenuProperties::menu);
    updateHighlight();
}

MenuBar* MenuBarEntry::bar() const
{
    for (Item* at = parent(); at != nullptr; at = at->parent()) {
        if (auto* found = dynamic_cast<MenuBar*>(at); found != nullptr) {
            return found;
        }
    }

    return nullptr;
}

void MenuBarEntry::updateHighlight()
{
    const MenuPopup* shown = menu();
    const MenuBar* around = bar();
    const bool highlighted =
        shown != nullptr && (shown->isOpened() || (around != nullptr && around->hasKeys() &&
                                                   around->openMenu() == nullptr && around->keyTitle() == this));
    if (m_highlighted != highlighted) {
        m_highlighted = highlighted;
        propertyChanged(MenuProperties::highlighted);
    }
}

void MenuBarEntry::pointerPressed(PointerEvent& event)
{
    MouseArea::pointerPressed(event);
    MenuPopup* shown = menu();
    MenuBar* around = bar();

    if (!event.accepted || event.button != buttons::Left || shown == nullptr || around == nullptr) {
        return;
    }

    const auto keep = shared_from_this();

    if (shown->isOpened()) {
        closeMenus(*shown);
        around->leaveKeys();
    }
    else {
        around->open(*shown, false);
    }
}

void MenuBarEntry::pointerMoved(PointerEvent& event)
{
    MouseArea::pointerMoved(event);
    MenuBar* around = bar();

    if (!isPressed() || around == nullptr) {
        return;
    }

    // Over another title, its menu; over the menu open, its entries.
    for (MenuBarEntry* title : around->titles()) {
        if (title != this && title->menu() != nullptr && title->isEffectivelyEnabled() &&
            title->contains(title->mapFromScene(event.scenePosition))) {
            if (!title->menu()->isOpened()) {
                around->open(*title->menu(), false);
            }

            return;
        }
    }

    if (MenuPopup* shown = around->openMenu(); shown != nullptr) {
        (void)shown->dragMoved(event.scenePosition);
    }
}

void MenuBarEntry::pointerReleased(PointerEvent& event)
{
    const auto keep = shared_from_this();
    MouseArea::pointerReleased(event);

    if (MenuBar* around = bar(); around != nullptr) {
        if (MenuPopup* shown = around->openMenu(); shown != nullptr) {
            (void)shown->dragReleased(event.scenePosition);
        }
    }
}

void MenuBarEntry::hoverChanged()
{
    MouseArea::hoverChanged();
    MenuBar* around = bar();
    MenuPopup* shown = menu();

    if (!isHovered() || around == nullptr || shown == nullptr || !isEffectivelyEnabled()) {
        return;
    }

    // While a menu of the bar is open, the pointer goes from one to the other.
    if (MenuPopup* open = around->openMenu(); open != nullptr && open != shown) {
        around->open(*shown, false);
    }
}

void MenuBarEntry::accessible(AccessibleInfo& info) const
{
    MouseArea::accessible(info);
    info.role = AccessibleRole::MenuItem;

    if (const MenuPopup* opened = menu(); opened != nullptr) {
        info.name = parseMnemonic(opened->title()).text;
        info.states |= accessible::HasPopup | (opened->isOpened() ? accessible::Expanded : accessible::Collapsed);
    }
}

void MenuBarEntry::describe(ItemDescription& description) const
{
    MouseArea::describe(description);

    if (const MenuPopup* shown = menu(); shown != nullptr) {
        description.text = parseMnemonic(shown->title()).text;
        description.states.emplace_back(shown->isOpened() ? "expanded" : "collapsed");
    }

    if (m_highlighted) {
        description.states.emplace_back("current");
    }
}

// The bar.

MenuBar::MenuBar() = default;

MenuBar::~MenuBar() = default;

std::vector<std::shared_ptr<MenuPopup>> MenuBar::menus() const
{
    std::vector<std::shared_ptr<MenuPopup>> found;

    for (const auto& child : children()) {
        if (auto menu = std::dynamic_pointer_cast<MenuPopup>(child); menu != nullptr) {
            found.push_back(std::move(menu));
        }
    }

    return found;
}

MenuPopup* MenuBar::openMenu() const
{
    for (const auto& child : children()) {
        if (auto* menu = dynamic_cast<MenuPopup*>(child.get()); menu != nullptr && menu->isOpened()) {
            return menu;
        }
    }

    return nullptr;
}

std::vector<MenuBarEntry*> MenuBar::titles() const
{
    std::vector<MenuBarEntry*> found;
    const auto walk = [&found](const Item& item, const auto& recurse) -> void {
        for (const auto& child : item.children()) {
            if (auto* title = dynamic_cast<MenuBarEntry*>(child.get()); title != nullptr) {
                found.push_back(title);
            }
            else if (dynamic_cast<PopupBase*>(child.get()) == nullptr) {
                recurse(*child, recurse);
            }
        }
    };
    walk(*this, walk);
    // In the order of the menus.
    const auto menus = this->menus();
    const auto order = [&menus](const MenuBarEntry* title) {
        const auto at =
            std::find_if(menus.begin(), menus.end(), [&](const auto& menu) { return menu.get() == title->menu(); });
        return std::size_t(at - menus.begin());
    };
    std::stable_sort(found.begin(), found.end(), [&](auto* a, auto* b) { return order(a) < order(b); });
    return found;
}

MenuBarEntry* MenuBar::titleOf(const MenuPopup& menu) const
{
    for (MenuBarEntry* title : titles()) {
        if (title->menu() == &menu) {
            return title;
        }
    }

    return nullptr;
}

void MenuBar::open(MenuPopup& menu, bool keyboard)
{
    const auto keep = shared_from_this();
    const auto held = menu.shared_from_this();
    MenuBarEntry* title = titleOf(menu);

    if (MenuPopup* before = openMenu(); before != nullptr && before != &menu) {
        closeMenus(*before);
    }

    if (title != nullptr) {
        menu.setAnchorItem(title->shared_from_this());
        m_keyTitle = std::static_pointer_cast<MenuBarEntry>(title->shared_from_this());
    }

    if (keyboard) {
        menu.openFromKeyboard();
    }
    else {
        menu.setOpened(true);
    }

    for (MenuBarEntry* each : titles()) {
        each->updateHighlight();
    }
}

void MenuBar::openNext(const MenuPopup& menu, int distance)
{
    std::vector<MenuBarEntry*> usable;

    for (MenuBarEntry* title : titles()) {
        if (title->menu() != nullptr && title->isVisible() && title->isEffectivelyEnabled()) {
            usable.push_back(title);
        }
    }

    const auto at = std::find_if(usable.begin(), usable.end(), [&](auto* title) { return title->menu() == &menu; });

    if (usable.empty() || at == usable.end()) {
        return;
    }

    const auto count = int(usable.size());
    const int index = ((int(at - usable.begin()) + distance) % count + count) % count;
    open(*usable[std::size_t(index)]->menu(), true);
}

void MenuBar::highlight(MenuBarEntry* title)
{
    m_keyTitle = title != nullptr ? std::static_pointer_cast<MenuBarEntry>(title->shared_from_this())
                                  : std::weak_ptr<MenuBarEntry>();
    for (MenuBarEntry* each : titles()) {
        each->updateHighlight();
    }
}

void MenuBar::setMnemonics(bool shown)
{
    shown = shown && !isMac(*this);

    if (m_mnemonics != shown) {
        m_mnemonics = shown;
        propertyChanged(MenuProperties::mnemonics);

        for (MenuBarEntry* title : titles()) {
            title->propertyChanged(MenuProperties::mnemonics);
        }
    }
}

bool MenuBarEntry::showsMnemonics() const
{
    const MenuBar* around = bar();
    return around != nullptr && around->showsMnemonics();
}

void MenuBar::takeKeys()
{
    Scene* shown = scene();

    if (shown == nullptr || m_system) {
        return;
    }

    std::vector<MenuBarEntry*> usable;

    for (MenuBarEntry* title : titles()) {
        if (title->menu() != nullptr && title->isVisible() && title->isEffectivelyEnabled()) {
            usable.push_back(title);
        }
    }

    if (usable.empty()) {
        return;
    }

    if (!m_keys) {
        Item* focus = shown->input().focusItem();
        m_focusBefore = focus != nullptr && focus != this ? focus->weak_from_this() : std::weak_ptr<Item>();
        m_keys = true;
        forceActiveFocus();
    }

    setMnemonics(true);
    highlight(usable.front());
}

void MenuBar::leaveKeys()
{
    setMnemonics(false);

    if (!m_keys) {
        return;
    }

    m_keys = false;
    m_keyTitle.reset();

    for (MenuBarEntry* each : titles()) {
        each->updateHighlight();
    }

    if (Scene* shown = scene(); shown != nullptr && shown->input().focusItem() == this) {
        const auto before = m_focusBefore.lock();

        if (before == nullptr || !shown->input().setFocus(before.get(), FocusReason::Program)) {
            shown->input().setFocus(nullptr, FocusReason::Program);
        }
    }

    m_focusBefore.reset();
}

void MenuBar::keyPressed(KeyEvent& event)
{
    if (!m_keys) {
        Item::keyPressed(event);
        return;
    }

    const auto keep = shared_from_this();
    std::vector<MenuBarEntry*> usable;

    for (MenuBarEntry* title : titles()) {
        if (title->menu() != nullptr && title->isVisible() && title->isEffectivelyEnabled()) {
            usable.push_back(title);
        }
    }

    const auto at = std::find(usable.begin(), usable.end(), m_keyTitle.lock().get());

    if (usable.empty() || at == usable.end()) {
        leaveKeys();
        event.ignore();
        return;
    }

    const auto count = int(usable.size());
    const int index = int(at - usable.begin());
    const bool forward = !isMirrored();

    switch (event.key) {
        case keys::LeftAlt:
        case keys::RightAlt:
            // Alt alone leaves the bar when it is released.
            event.ignore();
            return;
        case keys::Left:
        case keys::Right: {
            const int distance = (event.key == keys::Right) == forward ? 1 : -1;
            highlight(usable[std::size_t(((index + distance) % count + count) % count)]);
            return;
        }
        case keys::Down:
        case keys::Up:
        case keys::Return:
        case keys::KeypadEnter:
        case keys::Space:
            open(*(*at)->menu(), true);
            return;
        case keys::Escape:
            leaveKeys();
            return;
        case keys::Tab:
            return;
        default:
            break;
    }

    // A mnemonic, with Alt or without.
    if ((event.modifiers & ~(modifiers::Alt | modifiers::Shift)) == 0) {
        const Key key = latinKey(event.key, event.scancode);

        for (MenuBarEntry* title : usable) {
            if (parseMnemonic(title->menu()->title()).key == key) {
                open(*title->menu(), true);
                return;
            }
        }
    }

    // Any other key: the keys leave the bar, and go where they were.
    leaveKeys();
    event.ignore();
}

bool MenuBar::windowKey(const KeyEvent& event, bool pressed, bool alone)
{
    if (m_system || isMac(*this)) {
        return false;
    }

    const bool alt = event.key == keys::LeftAlt || event.key == keys::RightAlt;

    if (!pressed) {
        if (alt && alone) {
            if (MenuPopup* shown = openMenu(); shown != nullptr) {
                closeMenus(*shown);
                leaveKeys();
            }
            else if (m_keys) {
                leaveKeys();
            }
            else {
                takeKeys();
            }

            return true;
        }

        if (alt && !m_keys) {
            setMnemonics(false);
        }

        return false;
    }

    if (alt) {
        setMnemonics(true);
        return false;
    }

    if (event.key == keys::F1 + 9 && event.modifiers == modifiers::None) {
        if (openMenu() == nullptr) {
            takeKeys();
        }

        return true;
    }

    if (event.modifiers == modifiers::Alt) {
        const Key key = latinKey(event.key, event.scancode);

        for (MenuBarEntry* title : titles()) {
            MenuPopup* menu = title->menu();

            if (menu != nullptr && title->isVisible() && title->isEffectivelyEnabled() &&
                parseMnemonic(menu->title()).key == key) {
                open(*menu, true);
                return true;
            }
        }
    }

    return false;
}

void MenuBar::childChanged(Item& child, ChildChange change)
{
    Item::childChanged(child, change);

    if ((change == ChildChange::Added || change == ChildChange::Removed || change == ChildChange::Moved) &&
        dynamic_cast<MenuPopup*>(&child) != nullptr) {
        propertyChanged(MenuProperties::menus);
    }
}

void MenuBar::sceneChanged()
{
    Item::sceneChanged();

    if (m_told != nullptr && m_told != scene()) {
        Scene* before = std::exchange(m_told, nullptr);
        before->removeMenuBar(*this);

        if (!before->destroying()) {
            (void)before->host().showMenuBar(*before, {});
        }

        m_shown.clear();
        setSystem(false);
    }

    if (Scene* shown = scene(); shown != nullptr && m_told == nullptr) {
        m_told = shown;
        shown->addMenuBar(*this);
        m_shown.clear();
        // The first time, even with nothing: the system says whether it has a bar.
        setSystem(shown->host().showMenuBar(*shown, m_shown));
    }

    if (scene() == nullptr) {
        m_keys = false;
        m_keyTitle.reset();
        setMnemonics(false);
    }
}

void MenuBar::setSystem(bool system)
{
    if (m_system != system) {
        m_system = system;
        propertyChanged(MenuProperties::system);
    }
}

std::vector<SystemMenuEntry> MenuBar::systemMenus() const
{
    std::vector<SystemMenuEntry> result;
    const bool mac = isMac(*this);

    for (const auto& menu : menus()) {
        result.push_back(systemMenu(*menu, mac));
    }

    return result;
}

MenuEntry* MenuBar::entryOf(std::uint64_t id) const
{
    const auto search = [id](const MenuPopup& menu, const auto& recurse) -> MenuEntry* {
        for (Item* item : menu.entries()) {
            auto* entry = dynamic_cast<MenuEntry*>(item);

            if (entry == nullptr) {
                continue;
            }

            if (entry->reference() == id) {
                return entry;
            }

            if (const MenuPopup* inside = entry->submenu(); inside != nullptr) {
                if (MenuEntry* found = recurse(*inside, recurse); found != nullptr) {
                    return found;
                }
            }
        }

        return nullptr;
    };

    for (const auto& menu : menus()) {
        if (MenuEntry* found = search(*menu, search); found != nullptr) {
            return found;
        }
    }

    return nullptr;
}

void MenuBar::menusChanged()
{
    if (m_system) {
        requestPolish();
    }
}

void MenuBar::refreshSystem()
{
    Scene* shown = scene();

    if (!m_system || shown == nullptr) {
        return;
    }

    std::vector<SystemMenuEntry> menus = systemMenus();

    if (menus != m_shown) {
        m_shown = std::move(menus);
        setSystem(shown->host().showMenuBar(*shown, m_shown));
    }
}

void MenuBar::focusChanged(FocusReason reason)
{
    Item::focusChanged(reason);

    // The keys went elsewhere (a click): not to a menu of the bar.
    if (m_keys && !hasActiveFocus() && openMenu() == nullptr) {
        m_focusBefore.reset();
        leaveKeys();
    }
}

bool menuBarKey(Scene& scene, const KeyEvent& event, bool pressed, bool alone)
{
    // The bar of the window: of the scene of the item of a popup in a window of its own.
    Scene* window = scene.owner() != nullptr && scene.owner()->scene() != nullptr ? scene.owner()->scene() : &scene;
    const auto bars = window->menuBars();

    for (MenuBar* bar : bars) {
        if (bar->isEffectivelyVisible() && bar->isEffectivelyEnabled() && !window->isBlocked(*bar)) {
            const auto keep = bar->shared_from_this();
            return bar->windowKey(event, pressed, alone);
        }
    }

    return false;
}

} // namespace ikizama::gui
