// U25: the actions, their shortcuts and the menus without scripts nor a GPU: the texts of the keys on each platform, the
// standard keys, the mnemonics, which action a key goes to, the context menus, the keys and the pointer in a menu, the bar
// of the menus and what the bar of the system is given.
#include "items/action.h"
#include "items/inputrouter.h"
#include "items/menu.h"
#include "items/positioners.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/scenehost.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui::tests {

namespace {

constexpr Modifiers Ctrl = modifiers::Control;
constexpr Modifiers Shift = modifiers::Shift;
constexpr Modifiers Alt = modifiers::Alt;
constexpr Modifiers Command = modifiers::Super;

Key letter(char c)
{
    return keys::character(char32_t(c));
}

void key(Scene& scene, Key code, Modifiers held = modifiers::None, std::uint32_t scancode = 0)
{
    KeyInput input;
    input.key = code;
    input.modifiers = held;
    input.scancode = scancode;
    scene.input().dispatch(input);
    input.pressed = false;
    scene.input().dispatch(input);
}

void pointer(Scene& scene, PointerInput::Kind kind, Point at, MouseButtons button = buttons::Left)
{
    PointerInput input;
    input.kind = kind;
    input.position = at;
    input.button = kind == PointerInput::Kind::Move ? buttons::None : button;
    input.buttons = kind == PointerInput::Kind::Press ? button : buttons::None;
    scene.input().dispatch(input);
}

void click(Scene& scene, Point at, MouseButtons button = buttons::Left)
{
    pointer(scene, PointerInput::Kind::Move, at);
    pointer(scene, PointerInput::Kind::Press, at, button);
    pointer(scene, PointerInput::Kind::Release, at, button);
}

// An item that takes the focus and some keys, and records the context menus asked of it.
class Field final : public Rectangle
{
public:
    Field()
    {
        setSize({80, 20});
        setFocusPolicy(FocusPolicy::Strong);
        setAcceptedButtons(buttons::Left);
    }

    Key takes = keys::Unknown;
    std::vector<ContextMenuEvent> menus;

protected:
    void keyPressed(KeyEvent& event) override
    {
        if (event.key != takes) {
            event.ignore();
        }
    }
    void contextMenu(ContextMenuEvent& event) override
    {
        menus.push_back(event);
    }
};

std::shared_ptr<Action> action(const std::string& text, const std::string& shortcut, int* runs)
{
    auto made = std::make_shared<Action>();
    made->setText(text);
    EXPECT_TRUE(made->setShortcut(shortcut));
    made->triggered.connect([runs] { ++*runs; });
    return made;
}

std::shared_ptr<MenuEntry> entry(const std::string& text, int* runs = nullptr)
{
    auto made = std::make_shared<MenuEntry>();
    made->setText(text);
    made->setSize({100, 20});

    if (runs != nullptr) {
        made->triggered.connect([runs] { ++*runs; });
    }

    return made;
}

// A menu with a column of entries.
struct Menu
{
    Menu()
    {
        menu->content().appendChild(column);
    }
    void add(const std::shared_ptr<Item>& item)
    {
        column->appendChild(item);
    }
    std::shared_ptr<MenuPopup> menu = std::make_shared<MenuPopup>();
    std::shared_ptr<Column> column = std::make_shared<Column>();
};

// A host that says it is macOS, with a bar of the system.
class MacHost final : public SceneHost
{
public:
    [[nodiscard]] EditingConventions conventions() const override
    {
        EditingConventions conventions;
        conventions.mac = true;
        return conventions;
    }
    bool showMenuBar(Scene&, const std::vector<SystemMenuEntry>& given) override
    {
        menus = given;
        ++told;
        return true;
    }

    std::vector<SystemMenuEntry> menus;
    int told = 0;
};

} // namespace

TEST(ShortcutTests, WrittenForEachPlatform)
{
    EXPECT_EQ(parseShortcut("Ctrl+Shift+S", false), (KeyChord{letter('s'), Ctrl | Shift}));
    // Ctrl is the key of the commands; Meta the Control key of macOS.
    EXPECT_EQ(parseShortcut("Ctrl+Shift+S", true), (KeyChord{letter('s'), Command | Shift}));
    EXPECT_EQ(parseShortcut("Meta+X", true), (KeyChord{letter('x'), Ctrl}));
    EXPECT_EQ(parseShortcut("Ctrl + Q", false), (KeyChord{letter('q'), Ctrl}));
    EXPECT_EQ(parseShortcut("F5", false), (KeyChord{keys::F1 + 4, modifiers::None}));
    EXPECT_EQ(parseShortcut("Ctrl++", false), (KeyChord{letter('+'), Ctrl}));
    EXPECT_EQ(parseShortcut("Alt+Del", false), (KeyChord{keys::Delete, Alt}));

    for (const char* text : {"", "Ctrl+", "Hyper+S", "Ctrl+Shift", "Ctrl+Sx"}) {
        EXPECT_FALSE(parseShortcut(text, false)) << text;
    }

    EXPECT_EQ(shortcutText({letter('s'), Ctrl | Shift}, false), "Ctrl+Shift+S");
    EXPECT_EQ(shortcutText({keys::Delete, Ctrl | Alt}, false), "Ctrl+Alt+Delete");
    EXPECT_EQ(shortcutText({letter('+'), Ctrl}, false), "Ctrl++");
    EXPECT_EQ(shortcutText({keys::F1 + 4, modifiers::None}, false), "F5");
    // macOS: its symbols, in its order.
    EXPECT_EQ(shortcutText({letter('s'), Command | Shift}, true), "⇧⌘S");
    EXPECT_EQ(shortcutText({letter('f'), Command | Ctrl}, true), "⌃⌘F");
    EXPECT_EQ(shortcutText({keys::Backspace, Command}, true), "⌘⌫");
}

TEST(ShortcutTests, StandardKeysOfEachPlatform)
{
    for (std::size_t index = 0; index < StandardKeyNames.size(); ++index) {
        for (const bool mac : {false, true}) {
            const auto keys = standardShortcuts(StandardKey(index), mac);
            ASSERT_FALSE(keys.empty()) << StandardKeyNames[index];
            EXPECT_NE(keys.front().key, keys::Unknown) << StandardKeyNames[index];
            EXPECT_FALSE(shortcutText(keys.front(), mac).empty()) << StandardKeyNames[index];
        }
    }

    EXPECT_EQ(standardShortcuts(StandardKey::Copy, false),
              (std::vector<KeyChord>{{letter('c'), Ctrl}, {keys::Insert, Ctrl}}));
    EXPECT_EQ(standardShortcuts(StandardKey::Copy, true), (std::vector<KeyChord>{{letter('c'), Command}}));
    EXPECT_EQ(shortcutText(standardShortcuts(StandardKey::Redo, false).front(), false), "Ctrl+Y");
    EXPECT_EQ(standardShortcuts(StandardKey::Redo, false).back(), (KeyChord{letter('z'), Ctrl | Shift}));
    EXPECT_EQ(shortcutText(standardShortcuts(StandardKey::Redo, true).front(), true), "⇧⌘Z");
    EXPECT_EQ(shortcutText(standardShortcuts(StandardKey::Preferences, true).front(), true), "⌘,");
}

TEST(ShortcutTests, KeysPressed)
{
    KeyEvent event;
    event.key = letter('s');
    event.modifiers = Ctrl;
    EXPECT_TRUE(matchesChord({letter('s'), Ctrl}, event));
    EXPECT_FALSE(matchesChord({letter('s'), Ctrl | Shift}, event));
    EXPECT_FALSE(matchesChord({letter('s'), Command}, event));
    // A Russian keyboard: the key where S is.
    event.key = Key(U'ы');
    event.scancode = 22;
    EXPECT_TRUE(matchesChord({letter('s'), Ctrl}, event));
    EXPECT_FALSE(matchesChord({letter('d'), Ctrl}, event));
}

TEST(ShortcutTests, Mnemonics)
{
    Mnemonic file = parseMnemonic("&File");
    EXPECT_EQ(file.text, "File");
    EXPECT_EQ(file.position, 0U);
    EXPECT_EQ(file.key, letter('f'));
    Mnemonic saveAs = parseMnemonic("Save &As...");
    EXPECT_EQ(saveAs.text, "Save As...");
    EXPECT_EQ(saveAs.position, 5U);
    EXPECT_EQ(saveAs.key, letter('a'));
    Mnemonic none = parseMnemonic("Copy && paste");
    EXPECT_EQ(none.text, "Copy & paste");
    EXPECT_FALSE(none.position);
    EXPECT_EQ(none.key, keys::Unknown);
    // The first mark only.
    EXPECT_EQ(parseMnemonic("&a&b").text, "ab");
    EXPECT_EQ(parseMnemonic("&a&b").key, letter('a'));
}

TEST(ActionTests, TriggeredByTheirShortcut)
{
    Scene scene;
    scene.setSize({200, 200});
    auto panel = std::make_shared<Rectangle>();
    auto field = std::make_shared<Field>();
    scene.root().appendChild(panel);
    scene.root().appendChild(field);
    int saves = 0;
    auto save = action("&Save", "Ctrl+S", &saves);
    panel->addAction(save);
    key(scene, letter('s'), Ctrl);
    EXPECT_EQ(saves, 1);
    // Another key, or other modifiers.
    key(scene, letter('s'), Ctrl | Shift);
    key(scene, letter('d'), Ctrl);
    EXPECT_EQ(saves, 1);
    // What has the focus takes the key first.
    field->forceActiveFocus();
    field->takes = letter('s');
    key(scene, letter('s'), Ctrl);
    EXPECT_EQ(saves, 1);
    field->takes = keys::Unknown;
    key(scene, letter('s'), Ctrl);
    EXPECT_EQ(saves, 2);
    // Disabled, or in an item hidden or disabled: nothing.
    save->setEnabled(false);
    key(scene, letter('s'), Ctrl);
    save->setEnabled(true);
    panel->setVisible(false);
    key(scene, letter('s'), Ctrl);
    panel->setVisible(true);
    panel->setEnabled(false);
    key(scene, letter('s'), Ctrl);
    panel->setEnabled(true);
    EXPECT_EQ(saves, 2);
    // A standard key: all of its keys.
    save->setStandardKey(StandardKey::Save);
    EXPECT_EQ(save->shortcut(), "");
    key(scene, letter('s'), Ctrl);
    EXPECT_EQ(saves, 3);
    // Not a shortcut: refused, nothing changed.
    EXPECT_FALSE(save->setShortcut("Ctrl+"));
    EXPECT_EQ(save->standardKey(), StandardKey::Save);
    EXPECT_EQ(save->shortcutText(false), "Ctrl+S");
    EXPECT_EQ(save->shortcutText(true), "⌘S");
}

TEST(ActionTests, CheckableOnesToggle)
{
    Action wrap;
    wrap.setCheckable(true);
    std::vector<bool> toggles;
    wrap.toggled.connect([&](bool on) { toggles.push_back(on); });
    EXPECT_TRUE(wrap.trigger());
    EXPECT_TRUE(wrap.trigger());
    EXPECT_EQ(toggles, (std::vector<bool>{true, false}));
    wrap.setEnabled(false);
    EXPECT_FALSE(wrap.trigger());
    EXPECT_FALSE(wrap.isChecked());
}

TEST(ActionTests, TwoForOneKeyRunNeither)
{
    Scene scene;
    scene.setSize({200, 200});
    std::vector<std::string> warnings;
    scene.setOnWarning([&](std::string_view warning) { warnings.emplace_back(warning); });
    int runs = 0;
    scene.root().addAction(action("&Save", "Ctrl+S", &runs));
    scene.root().addAction(action("Store", "Ctrl+S", &runs));
    key(scene, letter('s'), Ctrl);
    EXPECT_EQ(runs, 0);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_EQ(warnings.front(),
              "error[U0016]: the shortcut Ctrl+S is of 2 actions, \"Save\" and \"Store\": none of them runs");
    // One action in two places is one.
    auto shared = action("Open", "Ctrl+O", &runs);
    auto other = std::make_shared<Item>();
    scene.root().appendChild(other);
    scene.root().addAction(shared);
    other->addAction(shared);
    key(scene, letter('o'), Ctrl);
    EXPECT_EQ(runs, 1);
}

TEST(ActionTests, WhereTheyWork)
{
    Scene scene;
    scene.setSize({200, 200});
    auto list = std::make_shared<Field>();
    auto field = std::make_shared<Field>();
    scene.root().appendChild(list);
    scene.root().appendChild(field);
    field->setY(40);
    // Of an item: while the focus is in it; before those of the window.
    int deletes = 0;
    int clears = 0;
    auto remove = action("Delete", "Delete", &deletes);
    remove->setContext(ShortcutContext::Item);
    list->addAction(remove);
    auto clear = action("Clear", "Delete", &clears);
    scene.root().addAction(clear);
    field->forceActiveFocus();
    key(scene, keys::Delete);
    list->forceActiveFocus();
    key(scene, keys::Delete);
    EXPECT_EQ(deletes, 1);
    EXPECT_EQ(clears, 1);

    // In a popup closed: those of the item it is written in. Under an overlay that is open: none.
    int finds = 0;
    auto find = action("Find", "Ctrl+F", &finds);
    Menu menu;
    menu.add(entry("Find"));
    menu.column->children().front()->addAction(find);
    list->appendChild(menu.menu);
    key(scene, letter('f'), Ctrl);
    EXPECT_EQ(finds, 1);
    auto overlay = std::make_shared<OverlayItem>();
    scene.root().appendChild(overlay);
    overlay->setOpened(true);
    key(scene, letter('f'), Ctrl);
    EXPECT_EQ(finds, 1);
    overlay->setOpened(false);
    key(scene, letter('f'), Ctrl);
    EXPECT_EQ(finds, 2);
    EXPECT_EQ(activeActions(scene).size(), 3U);
}

TEST(ActionTests, ThoseOfTheApplicationInEveryWindow)
{
    class Host final : public SceneHost
    {
    public:
        [[nodiscard]] std::vector<Scene*> applicationScenes() const override
        {
            return scenes;
        }
        std::vector<Scene*> scenes;
    } host;
    Scene first;
    Scene second;
    first.setHost(&host);
    second.setHost(&host);
    host.scenes = {&first, &second};
    int quits = 0;
    int saves = 0;
    auto quit = action("Quit", "Ctrl+Q", &quits);
    quit->setContext(ShortcutContext::Application);
    first.root().addAction(quit);
    first.root().addAction(action("Save", "Ctrl+S", &saves));
    key(second, letter('q'), Ctrl);
    key(second, letter('s'), Ctrl);
    EXPECT_EQ(quits, 1);
    EXPECT_EQ(saves, 0);
}

TEST(ContextMenuTests, AskedByTheRightButtonAndTheKeys)
{
    Scene scene;
    scene.setSize({200, 200});
    auto field = std::make_shared<Field>();
    field->setPosition({20, 20});
    auto label = std::make_shared<Rectangle>();
    label->setSize({20, 10});
    field->appendChild(label);
    scene.root().appendChild(field);
    // The right button, which the field does not take: over its child, to the field.
    click(scene, {25, 25}, buttons::Right);
    ASSERT_EQ(field->menus.size(), 1U);
    EXPECT_EQ(field->menus[0].position, (Point{5, 5}));
    EXPECT_FALSE(field->menus[0].keyboard);
    // The left one: no.
    click(scene, {25, 25});
    EXPECT_EQ(field->menus.size(), 1U);
    // The key Menu and Shift+F10 at the item with the focus, in its middle.
    field->forceActiveFocus();
    key(scene, keys::Menu);
    key(scene, keys::F1 + 9, Shift);
    ASSERT_EQ(field->menus.size(), 3U);
    EXPECT_TRUE(field->menus[1].keyboard);
    EXPECT_EQ(field->menus[2].position, (Point{40, 10}));
    // Elsewhere: nobody.
    click(scene, {150, 150}, buttons::Right);
    EXPECT_EQ(field->menus.size(), 3U);
}

TEST(MenuTests, TheKeysGoThroughTheEntries)
{
    Scene scene;
    scene.setSize({400, 300});
    auto button = std::make_shared<Field>();
    scene.root().appendChild(button);
    button->forceActiveFocus();
    Menu menu;
    int opens = 0;
    int saves = 0;
    auto open = entry("&Open", &opens);
    auto save = entry("&Save", &saves);
    auto close = entry("Close");
    close->setEnabled(false);
    auto wrap = entry("&Wrap");
    wrap->setCheckable(true);
    menu.add(open);
    menu.add(std::make_shared<MenuSeparatorItem>());
    menu.add(save);
    menu.add(close);
    menu.add(wrap);
    button->appendChild(menu.menu);
    EXPECT_EQ(menu.menu->entries().size(), 5U);

    // Opened by the keys: the first entry is the current one.
    menu.menu->openFromKeyboard();
    EXPECT_TRUE(menu.menu->isOpened());
    EXPECT_TRUE(menu.menu->showsMnemonics());
    EXPECT_EQ(menu.menu->current(), open.get());
    EXPECT_TRUE(open->isHighlighted());
    // Over the separator and the disabled one; around.
    key(scene, keys::Down);
    EXPECT_EQ(menu.menu->current(), save.get());
    key(scene, keys::Down);
    EXPECT_EQ(menu.menu->current(), wrap.get());
    key(scene, keys::Down);
    EXPECT_EQ(menu.menu->current(), open.get());
    key(scene, keys::Up);
    EXPECT_EQ(menu.menu->current(), wrap.get());
    // Return runs it: the menu closes first, the focus is back.
    key(scene, keys::Return);
    EXPECT_FALSE(menu.menu->isOpened());
    EXPECT_TRUE(wrap->isChecked());
    EXPECT_EQ(scene.input().focusItem(), button.get());
    // A mnemonic runs its entry.
    menu.menu->openFromKeyboard();
    key(scene, letter('s'));
    EXPECT_EQ(saves, 1);
    EXPECT_FALSE(menu.menu->isOpened());
    // Opened by the pointer: none is current, until the pointer is over one.
    click(scene, {300, 250});
    menu.menu->setOpened(true);
    EXPECT_EQ(menu.menu->current(), nullptr);
    EXPECT_FALSE(menu.menu->showsMnemonics());
    const Point onOpen = open->mapToScene({50, 10});
    pointer(scene, PointerInput::Kind::Move, onOpen);
    EXPECT_EQ(menu.menu->current(), open.get());
    click(scene, onOpen);
    EXPECT_EQ(opens, 1);
    EXPECT_FALSE(menu.menu->isOpened());
}

TEST(MenuTests, Submenus)
{
    Scene scene;
    scene.setSize({400, 300});
    auto button = std::make_shared<Field>();
    scene.root().appendChild(button);
    button->forceActiveFocus();
    Menu menu;
    Menu recent;
    int reads = 0;
    auto file = entry("&Recent");
    file->appendChild(recent.menu);
    recent.menu->setSide(PopupSide::After);
    recent.add(entry("&Notes", &reads));
    menu.add(entry("&New"));
    menu.add(file);
    button->appendChild(menu.menu);
    EXPECT_EQ(file->submenu(), recent.menu.get());
    EXPECT_EQ(recent.menu->parentMenu(), menu.menu.get());
    EXPECT_EQ(&recent.menu->rootMenu(), menu.menu.get());

    menu.menu->openFromKeyboard();
    key(scene, keys::Down);
    key(scene, keys::Right);
    ASSERT_TRUE(recent.menu->isOpened());
    EXPECT_EQ(recent.menu->current()->text(), "&Notes");
    // Left back to the menu, the entry still current.
    key(scene, keys::Left);
    EXPECT_FALSE(recent.menu->isOpened());
    EXPECT_EQ(menu.menu->current(), file.get());
    // Return opens it too; the entry inside closes all of them, and the focus is back.
    key(scene, keys::Return);
    ASSERT_TRUE(recent.menu->isOpened());
    key(scene, keys::Return);
    EXPECT_EQ(reads, 1);
    EXPECT_FALSE(menu.menu->isOpened());
    EXPECT_FALSE(recent.menu->isOpened());
    EXPECT_EQ(scene.input().focusItem(), button.get());

    // The pointer over the entry opens it, over another one closes it.
    menu.menu->setOpened(true);
    pointer(scene, PointerInput::Kind::Move, file->mapToScene({50, 10}));
    EXPECT_TRUE(recent.menu->isOpened());
    pointer(scene, PointerInput::Kind::Move, menu.column->children().front()->mapToScene({50, 10}));
    EXPECT_FALSE(recent.menu->isOpened());
}

TEST(MenuTests, ContextMenuChosenWithOnePressAndRelease)
{
    Scene scene;
    scene.setSize({400, 300});
    auto field = std::make_shared<Field>();
    field->setSize({200, 100});
    scene.root().appendChild(field);
    Menu menu;
    int cuts = 0;
    int copies = 0;
    auto cut = entry("Cu&t", &cuts);
    auto copy = entry("&Copy", &copies);
    menu.add(cut);
    menu.add(copy);
    field->appendChild(menu.menu);
    // The menu of the field opens where it is asked (the handler of a script does this).
    PointerInput press;
    press.kind = PointerInput::Kind::Press;
    press.position = {50, 50};
    press.button = buttons::Right;
    press.buttons = buttons::Right;
    scene.input().dispatch(press);
    ASSERT_EQ(field->menus.size(), 1U);
    menu.menu->openAt(field->menus[0].position);
    scene.updateLayout();
    ASSERT_TRUE(menu.menu->isOpened());
    // Moved to the second entry and released there.
    const Point onCopy = copy->mapToScene({50, 10});
    pointer(scene, PointerInput::Kind::Move, onCopy);
    EXPECT_EQ(menu.menu->current(), copy.get());
    PointerInput release = press;
    release.kind = PointerInput::Kind::Release;
    release.position = onCopy;
    release.buttons = buttons::None;
    scene.input().dispatch(release);
    EXPECT_EQ(copies, 1);
    EXPECT_EQ(cuts, 0);
    EXPECT_FALSE(menu.menu->isOpened());
    // Released where it was pressed: it stays open.
    scene.input().dispatch(press);
    menu.menu->openAt({50, 50});
    scene.updateLayout();
    release.position = press.position;
    scene.input().dispatch(release);
    EXPECT_TRUE(menu.menu->isOpened());
}

TEST(MenuBarTests, TitlesOpenTheirMenus)
{
    Scene scene;
    scene.setSize({400, 300});
    auto field = std::make_shared<Field>();
    field->setY(100);
    auto bar = std::make_shared<MenuBar>();
    bar->setSize({400, 24});
    auto row = std::make_shared<Row>();
    bar->appendChild(row);
    scene.root().appendChild(bar);
    scene.root().appendChild(field);
    field->forceActiveFocus();
    Menu file;
    Menu edit;
    file.menu->setTitle("&File");
    edit.menu->setTitle("&Edit");
    int news = 0;
    int pastes = 0;
    auto newEntry = entry("&New", &news);
    file.add(newEntry);
    auto paste = entry("&Paste", &pastes);
    edit.add(paste);
    bar->appendChild(file.menu);
    bar->appendChild(edit.menu);
    std::vector<std::shared_ptr<MenuBarEntry>> titles;

    for (const auto& menu : bar->menus()) {
        auto title = std::make_shared<MenuBarEntry>();
        title->setSize({50, 24});
        title->setMenu(menu);
        row->appendChild(title);
        titles.push_back(title);
    }

    scene.updateLayout();
    ASSERT_EQ(bar->titles().size(), 2U);
    EXPECT_EQ(bar->titleOf(*edit.menu), titles[1].get());

    // A press opens it, under its title; the pointer over the other title opens that one.
    click(scene, {25, 12});
    ASSERT_TRUE(file.menu->isOpened());
    EXPECT_EQ(file.menu->anchorItem(), titles[0]);
    EXPECT_TRUE(titles[0]->isHighlighted());
    pointer(scene, PointerInput::Kind::Move, {75, 12});
    EXPECT_FALSE(file.menu->isOpened());
    EXPECT_TRUE(edit.menu->isOpened());
    // Another press on it closes it.
    click(scene, {75, 12});
    EXPECT_FALSE(edit.menu->isOpened());
    EXPECT_EQ(scene.input().focusItem(), field.get());

    // Pressed on a title, moved to an entry, released: it runs.
    pointer(scene, PointerInput::Kind::Press, {25, 12});
    ASSERT_TRUE(file.menu->isOpened());
    const Point onNew = newEntry->mapToScene({50, 10});
    pointer(scene, PointerInput::Kind::Move, {25, 30});
    pointer(scene, PointerInput::Kind::Move, onNew);
    EXPECT_EQ(file.menu->current(), newEntry.get());
    pointer(scene, PointerInput::Kind::Release, onNew);
    EXPECT_EQ(news, 1);
    EXPECT_FALSE(file.menu->isOpened());

    // The keys: Alt and a mnemonic; Right goes to the next menu.
    key(scene, letter('f'), Alt);
    ASSERT_TRUE(file.menu->isOpened());
    EXPECT_EQ(file.menu->current(), newEntry.get());
    key(scene, keys::Right);
    ASSERT_TRUE(edit.menu->isOpened());
    EXPECT_FALSE(file.menu->isOpened());
    key(scene, keys::Return);
    EXPECT_EQ(pastes, 1);
    EXPECT_EQ(scene.input().focusItem(), field.get());
    // F10, or Alt alone: the keys on the bar, its first title.
    key(scene, keys::F1 + 9);
    EXPECT_TRUE(bar->hasKeys());
    EXPECT_TRUE(bar->showsMnemonics());
    EXPECT_TRUE(titles[0]->isHighlighted());
    key(scene, keys::Right);
    EXPECT_TRUE(titles[1]->isHighlighted());
    key(scene, keys::Down);
    ASSERT_TRUE(edit.menu->isOpened());
    // Escape: back to the bar; again: out of it, the focus where it was.
    key(scene, keys::Escape);
    EXPECT_FALSE(edit.menu->isOpened());
    EXPECT_TRUE(bar->hasKeys());
    key(scene, keys::Escape);
    EXPECT_FALSE(bar->hasKeys());
    EXPECT_EQ(scene.input().focusItem(), field.get());
    key(scene, keys::LeftAlt, Alt);
    EXPECT_TRUE(bar->hasKeys());
    key(scene, keys::LeftAlt, Alt);
    EXPECT_FALSE(bar->hasKeys());
    EXPECT_FALSE(bar->showsMnemonics());
}

TEST(MenuBarTests, TheBarOfTheSystem)
{
    MacHost host;
    Scene scene;
    scene.setHost(&host);
    scene.setSize({400, 300});
    auto bar = std::make_shared<MenuBar>();
    Menu file;
    file.menu->setTitle("&File");
    int saves = 0;
    auto save = action("&Save", "Ctrl+S", &saves);
    auto saveEntry = entry("&Save");
    saveEntry->setAction(save);
    file.add(saveEntry);
    file.add(std::make_shared<MenuSeparatorItem>());
    auto wrap = entry("&Wrap");
    wrap->setCheckable(true);
    file.add(wrap);
    file.add(std::make_shared<MenuSeparatorItem>());
    bar->appendChild(file.menu);
    scene.root().appendChild(bar);
    EXPECT_TRUE(bar->isSystem());
    SceneDelta delta;
    scene.update(delta);
    ASSERT_EQ(host.menus.size(), 1U);
    const SystemMenuEntry& menu = host.menus.front();
    EXPECT_EQ(menu.text, "File");
    // The last separator is left out.
    ASSERT_EQ(menu.entries.size(), 3U);
    EXPECT_EQ(menu.entries[0].text, "Save");
    EXPECT_EQ(menu.entries[0].id, saveEntry->reference());
    EXPECT_EQ(menu.entries[0].shortcut, (KeyChord{letter('s'), Command}));
    EXPECT_EQ(menu.entries[1].kind, SystemMenuEntry::Kind::Separator);
    EXPECT_TRUE(menu.entries[2].checkable);
    // A change is told at the next frame; nothing when nothing changed.
    const int told = host.told;
    scene.update(delta);
    EXPECT_EQ(host.told, told);
    wrap->setChecked(true);
    saveEntry->setEnabled(false);
    scene.update(delta);
    EXPECT_EQ(host.told, told + 1);
    EXPECT_TRUE(host.menus.front().entries[2].checked);
    EXPECT_FALSE(host.menus.front().entries[0].enabled);
    // The keys come to the window: Command+S runs the action, the system never does; also while the bar of the window is
    // hidden (the controls hide it).
    saveEntry->setEnabled(true);
    key(scene, letter('s'), Command);
    bar->setVisible(false);
    key(scene, letter('s'), Command);
    EXPECT_EQ(saves, 2);
    // No mnemonics on macOS.
    key(scene, letter('f'), Alt);
    EXPECT_FALSE(file.menu->isOpened());
    // Gone: the system has none.
    bar->removeFromParent();
    EXPECT_TRUE(host.menus.empty());
}

} // namespace ikizama::gui::tests
