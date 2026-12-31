// U25: ui::Menu, ui::MenuItem, ui::MenuSeparator, ui::MenuBar and ui::MenuBarItem (docs/menus.md), the items of
// items/menu.h; how they look is the library of the controls (gui/lib/menus.ikui).
#include "items/menu.h"

#include "module/itemclass.h"

namespace ikizama::gui::module {

void addMenus(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& base)
{
    const ItemClass& area = *classes.mouseAreaClass;
    const ItemClass& popup = *classes.popupClass;
    const auto noArguments = [](UiModule&) {
        return std::vector<embed::Value>{};
    };

    // ui::Menu.
    auto& menuClass = ui.addClass("Menu");
    classes.menu = &menuClass;
    classes.itemClasses["Menu"] = &menuClass;
    menuClass.base(*classes.popup);
    ItemClass menu(ui, module, classes, menuClass, &popup);
    menu.text<MenuPopup>(
            "title",
            &MenuProperties::title,
            [](const MenuPopup& m) { return m.title(); },
            [](MenuPopup& m, std::string v) { m.setTitle(std::move(v)); },
            {"Text", Variant(RawString())},
            "Its title in a `ui::MenuBar`, with the mark of its mnemonic (`\"&File\"`: Alt+F).")
        .flag<MenuPopup>(
            "showsMnemonics",
            &MenuProperties::mnemonics,
            [](const MenuPopup& m) { return m.showsMnemonics(); },
            nullptr,
            {},
            "It was opened by the keys: its items underline their mnemonics (never on macOS).");
    menuClass.method("openFromKeyboard", fn({}, NONE), [](NativeContext&, Args args) {
        auto& m = itemData<MenuPopup>(args[0]);
        m.propertyWritten(PopupProperties::opened);
        m.openFromKeyboard();
        return none();
    });
    menuClass.document("openFromKeyboard", "Opens it as the keys do: its first item is the current one.");
    menuClass.document(
        {},
        "A popup of `ui::MenuItem`s (and `ui::MenuSeparator`s), driven by the keys (Up, Down, Home, End, Right and "
        "Left for the submenus, Return, the mnemonics) and the pointer (a press, a move and a release over an item "
        "runs it). A menu written in a `ui::MenuItem` is its submenu; one written in a `ui::MenuBar` is a menu of the "
        "bar; one written in another item opens with `openAt()`, a context menu (`onContextMenu`). `controls::Menu` "
        "draws one.");
    addConstructor<MenuPopup>(module, classes, menu, "A menu, closed.");

    // ui::MenuItem.
    auto& itemClass = ui.addClass("MenuItem");
    classes.menuItem = &itemClass;
    classes.itemClasses["MenuItem"] = &itemClass;
    itemClass.base(*classes.mouseArea);
    ItemClass item(ui, module, classes, itemClass, &area);
    item.text<MenuEntry>(
            "text",
            &MenuProperties::text,
            [](const MenuEntry& e) { return e.text(); },
            [](MenuEntry& e, std::string v) { e.setText(std::move(v)); },
            {"Text", Variant(RawString())},
            "What it says, with the mark of its mnemonic (`\"&Save\"`); `controls::MenuItem` gives the one of its "
            "action.")
        .text<MenuEntry>(
            "icon",
            &MenuProperties::icon,
            [](const MenuEntry& e) { return e.icon(); },
            [](MenuEntry& e, std::string v) { e.setIcon(std::move(v)); },
            {"Text", Variant(RawString())},
            "An icon before the text (a built-in one or the file of an SVG); empty: none.")
        .text<MenuEntry>(
            "shortcut",
            &MenuProperties::shortcut,
            [](const MenuEntry& e) { return e.shortcut(); },
            [](MenuEntry& e, std::string v) { e.setShortcut(std::move(v)); },
            {"Text", Variant(RawString())},
            "The shortcut shown at its end (`\"Ctrl+S\"`): the one of its action in `controls::MenuItem`. Shown only: "
            "the keys are those of the action.")
        .flag<MenuEntry>(
            "checkable",
            &MenuProperties::checkable,
            [](const MenuEntry& e) { return e.isCheckable(); },
            [](MenuEntry& e, bool v) { e.setCheckable(v); },
            {"State", Variant(ikibool_t{false})},
            "Each time it runs it is turned on or off.")
        .flag<MenuEntry>(
            "checked",
            &MenuProperties::checked,
            [](const MenuEntry& e) { return e.isChecked(); },
            [](MenuEntry& e, bool v) { e.setChecked(v); },
            {"State", Variant(ikibool_t{false})},
            "It is on. The user turns it on and off: a binding given to it stays.")
        .property<MenuEntry>(
            "action",
            &MenuProperties::action,
            optional(classes.action->type()),
            [](NativeContext&, MenuEntry& e) {
                const ScriptItem* script = scriptOf(e);
                return e.action() == nullptr || script == nullptr || script->action.empty() ? none()
                                                                                            : script->action.get();
            },
            [&module](NativeContext& context, MenuEntry& e, const Constant& value) {
                ScriptItem& script = scriptOf(module, e);

                if (isNone(value)) {
                    script.action.set(context, none());
                    e.setAction(nullptr);
                    return;
                }

                script.action.set(context, value);
                e.setAction(actionOf(module.classes(), value));
            },
            {"Action"},
            "What it runs, and whose shortcut it shows (its shortcut works while the item is in a window, also in a "
            "menu closed); none: it is one itself (`onTriggered`).")
        .flag<MenuEntry>(
            "highlighted",
            &MenuProperties::highlighted,
            [](const MenuEntry& e) { return e.isHighlighted(); },
            nullptr,
            {},
            "It is the current item of its menu: under the pointer, or reached by the keys.")
        .flag<MenuEntry>(
            "showsMnemonics",
            &MenuProperties::mnemonics,
            [](const MenuEntry& e) { return e.showsMnemonics(); },
            nullptr,
            {},
            "Its menu was opened by the keys: the mnemonic is underlined.")
        .property<MenuEntry>(
            "submenu",
            &MenuProperties::submenu,
            optional(menuClass.type()),
            [&module](NativeContext& context, MenuEntry& e) {
                MenuPopup* inside = e.submenu();
                return inside != nullptr ? module.instanceOf(context, inside->shared_from_this()) : none();
            },
            nullptr,
            {},
            "The `ui::Menu` written in it, which it opens; none.");
    itemClass.method("trigger", fn({}, BOOL), [](NativeContext&, Args args) {
        return boolean(itemData<MenuEntry>(args[0]).trigger());
    });
    itemClass.document("trigger",
                       "Runs it as a click does: opens its submenu, or closes the menus and runs its action (or is "
                       "turned on or off); false when it is disabled.");
    addHandler(itemClass,
               module,
               "onTriggered",
               &MenuEntry::triggered,
               fn({}, NONE),
               noArguments,
               "It ran (after its action).");
    addHandler(
        itemClass,
        module,
        "onToggled",
        &MenuEntry::toggled,
        fn({BOOL}, NONE),
        [](UiModule&, bool on) { return std::vector<embed::Value>{embed::Value(on)}; },
        "The user turned it on or off (one without an action).");
    itemClass.document({},
                       "An item of a `ui::Menu`: a text with its mnemonic, a shortcut shown, an action that it runs. A "
                       "click, Return or its mnemonic runs it; a `ui::Menu` written in it is its submenu.");
    addConstructor<MenuEntry>(module, classes, item, "An item of a menu.");

    // ui::MenuSeparator.
    auto& separatorClass = ui.addClass("MenuSeparator");
    classes.itemClasses["MenuSeparator"] = &separatorClass;
    separatorClass.base(*classes.item);
    ItemClass separator(ui, module, classes, separatorClass, &base);
    separatorClass.document({}, "A line between the groups of items of a menu: the keys go over it.");
    addConstructor<MenuSeparatorItem>(module, classes, separator, "A separator.");

    // ui::MenuBar.
    auto& barClass = ui.addClass("MenuBar");
    classes.menuBar = &barClass;
    classes.itemClasses["MenuBar"] = &barClass;
    barClass.base(*classes.item);
    ItemClass bar(ui, module, classes, barClass, &base);
    bar.property<MenuBar>(
           "menus",
           &MenuProperties::menus,
           Type::list(menuClass.type()),
           [&module](NativeContext& context, MenuBar& b) {
               std::vector<Constant> menus;

               for (const auto& shown : b.menus()) {
                   menus.push_back(module.instanceOf(context, shown));
               }

               return context.makeList(std::move(menus));
           },
           nullptr,
           {},
           "The `ui::Menu`s written in it, in order: `controls::MenuBar` gives each a `ui::MenuBarItem`.")
        .flag<MenuBar>(
            "system",
            &MenuProperties::system,
            [](const MenuBar& b) { return b.isSystem(); },
            nullptr,
            {},
            "Its menus are in the bar of the system (macOS, out of the tests): the bar of the window shows nothing.")
        .flag<MenuBar>(
            "showsMnemonics",
            &MenuProperties::mnemonics,
            [](const MenuBar& b) { return b.showsMnemonics(); },
            nullptr,
            {},
            "The titles underline their mnemonics: Alt is held, or the keys are on the bar (F10, Alt alone).");
    barClass.document(
        {},
        "The menus of a window: each `ui::Menu` written in it opens from its title (a `ui::MenuBarItem`): a press, the "
        "pointer over another title while one is open, Alt and a mnemonic, F10 or Alt alone and the arrows. On macOS "
        "its menus go in the bar of the system, which shows their items and their shortcuts (the keys still come to "
        "the window).");
    addConstructor<MenuBar>(module, classes, bar, "A bar of menus.");

    // ui::MenuBarItem.
    auto& titleClass = ui.addClass("MenuBarItem");
    classes.itemClasses["MenuBarItem"] = &titleClass;
    titleClass.base(*classes.mouseArea);
    ItemClass title(ui, module, classes, titleClass, &area);
    title
        .property<MenuBarEntry>(
            "menu",
            &MenuProperties::menu,
            optional(menuClass.type()),
            [&module](NativeContext& context, MenuBarEntry& t) {
                MenuPopup* shown = t.menu();
                return shown != nullptr ? module.instanceOf(context, shown->shared_from_this()) : none();
            },
            [](NativeContext&, MenuBarEntry& t, const Constant& value) {
                Item* given = isNone(value) ? nullptr : UiModule::itemOf(value);
                t.setMenu(given != nullptr ? std::static_pointer_cast<MenuPopup>(given->shared_from_this()) : nullptr);
            },
            {"Menu"},
            "The menu it opens, one of its `ui::MenuBar`.")
        .flag<MenuBarEntry>(
            "highlighted",
            &MenuProperties::highlighted,
            [](const MenuBarEntry& t) { return t.isHighlighted(); },
            nullptr,
            {},
            "Its menu is open, or the keys are on it.")
        .flag<MenuBarEntry>(
            "showsMnemonics",
            &MenuProperties::mnemonics,
            [](const MenuBarEntry& t) { return t.showsMnemonics(); },
            nullptr,
            {},
            "Its bar underlines the mnemonics.");
    titleClass.document({}, "The title of a menu of a `ui::MenuBar`, which opens it.");
    addConstructor<MenuBarEntry>(module, classes, title, "A title of a menu.");
}

} // namespace ikizama::gui::module
