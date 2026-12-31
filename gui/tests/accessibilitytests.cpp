// U28: the accessibility of the items (items/accessibility.h): the nodes of the tree, their names and states, the node of
// the focus, the textual tree, the roles and the names in the selectors, the checks of the layout for the screen readers
// and the eyes, the updates sent to the main thread and the words of the appearance. The controls and the actions of a
// screen reader are tested by apps/accessibility.iki (CTest gui_app_tests).
#include "items/accessibility.h"
#include "items/inputrouter.h"
#include "items/item.h"
#include "items/mousearea.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "testing/layoutcheck.h"
#include "testing/selector.h"
#include "testing/treechanges.h"
#include "text/fontcollection.h"
#include "window/appearance.h"
#include "window/frame.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

using apptest::SearchedWindow;

class AccessibilityTests : public ::testing::Test
{
protected:
    void SetUp() override
    {
        FontCollection::Options options;
        options.systemFonts = false;
        m_fonts = std::make_unique<FontCollection>(options);
        m_scene = std::make_unique<Scene>(m_fonts.get());
        m_scene->setSize({400, 300});
    }

    std::shared_ptr<Text> text(const std::string& value, float x = 0, float y = 0)
    {
        auto item = std::make_shared<Text>();
        item->setText(value);
        item->setX(x);
        item->setY(y);
        return item;
    }

    // A button made of items, as the controls are: a MouseArea with a rectangle and a text inside it.
    std::shared_ptr<MouseArea> button(const std::string& caption, float x = 0, float y = 0)
    {
        auto area = std::make_shared<MouseArea>();
        area->setAccessibleRole(AccessibleRole::Button);
        area->setFocusPolicy(FocusPolicy::Strong);
        area->setX(x);
        area->setY(y);
        area->setWidth(80);
        area->setHeight(30);
        auto background = std::make_shared<Rectangle>();
        background->setWidth(80);
        background->setHeight(30);
        background->setColor(Color::rgb(0xeeeeee));
        area->appendChild(background);

        if (!caption.empty()) {
            area->appendChild(text(caption, 8, 6));
        }

        return area;
    }

    std::string tree()
    {
        m_scene->updateLayout();
        return dumpAccessibilityTree(m_scene->root(), "Window", {.references = false});
    }

    std::vector<SearchedWindow> windows()
    {
        return {{1, "Window", m_scene.get()}};
    }

    std::string problems(const std::string& kind)
    {
        m_scene->updateLayout();
        std::string result;

        for (const auto& problem : apptest::checkLayout(windows())) {
            if (problem.kind == kind) {
                result += problem.message + "\n";
            }
        }

        return result;
    }

    std::unique_ptr<FontCollection> m_fonts;
    std::unique_ptr<Scene> m_scene;
};

} // namespace

TEST_F(AccessibilityTests, TheNodesAreWhatAPersonIsTold)
{
    auto panel = std::make_shared<Rectangle>();
    panel->setWidth(300);
    panel->setHeight(200);
    panel->appendChild(text("Settings"));
    panel->appendChild(button("Save", 0, 40));
    // An item that says nothing, and a text that is empty: decorations.
    panel->appendChild(std::make_shared<Item>());
    panel->appendChild(text(""));
    m_scene->root().appendChild(panel);

    // The rectangle is no node: its children belong to the window; the text of the button is its name, not a node.
    EXPECT_EQ(tree(),
              "window \"Window\" [0,0 400x300]\n"
              "  label \"Settings\" [0,0 53.94x16.94]\n"
              "  button \"Save\" [0,40 80x30]\n");
}

TEST_F(AccessibilityTests, WhatTheProgramSays)
{
    auto save = button("", 0, 0);
    // An icon alone: the program names it.
    save->setAccessibleName("Save the file");
    save->setAccessibleDescription("Ctrl+S saves it too");
    m_scene->root().appendChild(save);
    auto check = button("Wrap the lines", 0, 40);
    check->setAccessibleRole(AccessibleRole::CheckBox);
    check->setAccessibleState("checked busy open");
    m_scene->root().appendChild(check);
    auto volume = button("", 0, 80);
    volume->setAccessibleRole(AccessibleRole::Slider);
    volume->setAccessibleName("Volume");
    volume->setAccessibleValue("40");
    volume->setAccessibleMinimum(0);
    volume->setAccessibleMaximum(100);
    volume->setEnabled(false);
    m_scene->root().appendChild(volume);
    // A text that says nothing to a screen reader.
    auto decoration = text("•", 0, 120);
    decoration->setAccessibleRole(AccessibleRole::None);
    m_scene->root().appendChild(decoration);

    EXPECT_EQ(tree(),
              "window \"Window\" [0,0 400x300]\n"
              "  button \"Save the file\" [0,0 80x30] description=\"Ctrl+S saves it too\"\n"
              "  checkbox \"Wrap the lines\" [0,40 80x30] checked busy open\n"
              "  slider \"Volume\" [0,80 80x30] disabled value=40 range=0..100\n");

    const AccessibleInfo info = accessibleInfo(*volume);
    EXPECT_EQ(info.numericValue, 40);
    EXPECT_FALSE(info.takes(AccessibleAction::Increment)) << "disabled";
    EXPECT_TRUE(accessibleInfo(*check).takes(AccessibleAction::Click));
    EXPECT_TRUE(accessibleInfo(*check).takes(AccessibleAction::Focus));
}

TEST_F(AccessibilityTests, TheFocusIsOnTheNodeAroundTheItem)
{
    // A spin box made of a field: the field has the focus, the spin box is the node (its children are its parts).
    auto spin = std::make_shared<Item>();
    spin->setAccessibleRole(AccessibleRole::SpinButton);
    spin->setAccessibleName("Guests");
    spin->setWidth(100);
    spin->setHeight(30);
    auto field = std::make_shared<Item>();
    field->setAccessibleRole(AccessibleRole::TextInput);
    field->setFocusPolicy(FocusPolicy::Strong);
    field->setWidth(60);
    field->setHeight(30);
    spin->appendChild(field);
    m_scene->root().appendChild(spin);
    m_scene->updateLayout();
    field->forceActiveFocus();

    EXPECT_EQ(accessibleNodeOf(*field), spin.get());
    const AccessibleTree built = buildAccessibleTree(m_scene->root(), "Window");
    EXPECT_EQ(built.focus, spin->reference());
    EXPECT_EQ(tree(),
              "window \"Window\" [0,0 400x300]\n"
              "  spinbutton \"Guests\" [0,0 100x30] focused\n");
    // A node named from outside: the one inside it (a field made of items).
    auto wrapper = std::make_shared<Item>();
    wrapper->appendChild(button("Inside"));
    m_scene->root().appendChild(wrapper);
    EXPECT_EQ(accessibleNodeFor(*wrapper), wrapper->children().front().get());
}

TEST_F(AccessibilityTests, RolesAndNamesInTheSelectors)
{
    auto icon = button("", 0, 0);
    icon->setAccessibleName("Close");
    m_scene->root().appendChild(icon);
    m_scene->root().appendChild(button("Open", 100, 0));
    m_scene->updateLayout();
    std::string error;

    // `button` is the role of these MouseAreas; a name is a text too.
    const auto buttons = apptest::Selector::parse("button", error);
    ASSERT_TRUE(buttons) << error;
    EXPECT_EQ(buttons->find(windows()).size(), 2u);
    const auto closing = apptest::Selector::parse("button \"Close\"", error);
    ASSERT_TRUE(closing) << error;
    ASSERT_EQ(closing->find(windows()).size(), 1u);
    EXPECT_EQ(closing->find(windows()).front().item, icon);
}

TEST_F(AccessibilityTests, TheChecksForTheScreenReadersAndTheEyes)
{
    // A button without a name.
    m_scene->root().appendChild(button("", 0, 0));
    // A grey text on white, too light (WCAG 1.4.3), and one that is large enough at 3:1.
    auto light = text("Too light", 0, 40);
    light->setColor(Color::rgb(0xaaaaaa));
    m_scene->root().appendChild(light);
    auto large = text("Large", 0, 80);
    large->setColor(Color::rgb(0x8a8a8a));
    large->setFontSize(26);
    m_scene->root().appendChild(large);
    // A black text on a dark rectangle, drawn before it.
    auto dark = std::make_shared<Rectangle>();
    dark->setY(140);
    dark->setWidth(200);
    dark->setHeight(40);
    dark->setColor(Color::rgb(0x202020));
    dark->appendChild(text("On the dark", 4, 4));
    m_scene->root().appendChild(dark);

    EXPECT_EQ(problems("unnamed"),
              "a screen reader calls it only \"button\": give it a text, or an `accessibleName`\n");
    EXPECT_EQ(problems("contrast"),
              "the text #aaaaaa on #ffffff has a contrast of 2.32:1, less than 4.5:1: hard to read\n"
              "the text #000000 on #202020 has a contrast of 1.29:1, less than 4.5:1: hard to read\n");
}

TEST_F(AccessibilityTests, TheChainOfTabAgainstTheOrderOfReading)
{
    auto first = button("First", 0, 0);
    auto second = button("Second", 0, 100);
    auto third = button("Third", 200, 0);
    m_scene->root().appendChild(first);
    m_scene->root().appendChild(second);
    m_scene->root().appendChild(third);
    // Down the first column, then the second one: as a page is read.
    EXPECT_EQ(problems("taborder"), "");
    // Back up the same column.
    second->setTabNext(first);
    first->setTabNext(third);
    m_scene->root().removeChild(*second);
    m_scene->root().insertChild(0, second);
    EXPECT_NE(problems("taborder").find("below it"), std::string::npos) << problems("taborder");
}

TEST_F(AccessibilityTests, TheChangesAreThoseOfTheNodes)
{
    auto check = button("Wrap", 0, 0);
    check->setAccessibleRole(AccessibleRole::CheckBox);
    m_scene->root().appendChild(check);
    m_scene->updateLayout();
    const auto before = apptest::TreeState::capture(windows());
    check->setAccessibleState("checked");
    m_scene->root().appendChild(text("Done", 0, 50));
    m_scene->updateLayout();
    const auto changes = apptest::TreeState::capture(windows()).changesSince(before);
    ASSERT_EQ(changes.size(), 2u);
    EXPECT_EQ(changes[0].substr(changes[0].find(' ', 4)), " checkbox \"Wrap\" +checked");
    EXPECT_NE(changes[1].find("label \"Done\" [0,50"), std::string::npos) << changes[1];
}

TEST(AccessibilityUpdateTests, AnUpdateNotTakenGoesBeforeTheNext)
{
    AccessibilityUpdate older;
    older.changed = true;
    older.nodes.push_back({1, {}, {}, {}});
    older.nodes.push_back({2, {}, {}, {}});
    AccessibilityUpdate newer;
    newer.changed = true;
    newer.nodes.push_back({2, {}, {}, {3}});
    newer.focus = 2;
    newer.follow(older);
    ASSERT_EQ(newer.nodes.size(), 3u);
    // The newer node last: the screen reader takes it.
    EXPECT_EQ(newer.nodes.back().children, std::vector<std::uint64_t>{3});
    EXPECT_EQ(newer.focus, 2u);
    EXPECT_TRUE(older.empty());
    // A whole tree does not need what came before it.
    AccessibilityUpdate whole;
    whole.full = true;
    whole.changed = true;
    whole.nodes.push_back({5, {}, {}, {}});
    AccessibilityUpdate stale;
    stale.changed = true;
    stale.nodes.push_back({4, {}, {}, {}});
    whole.follow(stale);
    EXPECT_EQ(whole.nodes.size(), 1u);
}

TEST(AccessibilityAppearanceTests, ContrastAndTextScale)
{
    AppearanceOptions options;
    std::string error;
    ASSERT_TRUE(readAppearance("high-contrast text-scale=1.5", options, error)) << error;
    EXPECT_EQ(options.contrast, ContrastPreference::High);
    EXPECT_EQ(options.textScale, 1.5f);
    EXPECT_EQ(appearanceText(options), "system (light) normal high-contrast text-scale=1.5");
    EXPECT_FALSE(readAppearance("text-scale=9", options, error));
    EXPECT_NE(error.find("from 0.5 to 4"), std::string::npos) << error;

    // What the system asks, until the program chooses.
    AppearanceOptions system;
    system.systemHighContrast = true;
    system.systemTextScale = 1.25f;
    Appearance appearance(system);
    EXPECT_TRUE(appearance.highContrast());
    EXPECT_EQ(appearance.textScale(), 1.25f);
    EXPECT_EQ(appearanceText(system), "system (light) normal system-contrast (high) system-text-scale (1.25)");
    appearance.setHighContrast(false);
    appearance.setTextScale(2);
    EXPECT_FALSE(appearance.highContrast());
    EXPECT_EQ(appearance.textScale(), 2.0f);
    appearance.setContrast(ContrastPreference::System);
    appearance.setTextScale(0);
    EXPECT_TRUE(appearance.highContrast());
    EXPECT_EQ(appearance.textScale(), 1.25f);
}

TEST(AccessibilityRoleTests, NamesOfTheRolesAndOfTheActions)
{
    EXPECT_EQ(roleName(AccessibleRole::CheckBox), "checkbox");
    EXPECT_EQ(roleNamed("MenuItem"), AccessibleRole::MenuItem);
    EXPECT_FALSE(roleNamed("rectangle"));
    EXPECT_EQ(accessibleRoleNames().front(), "Automatic");
    EXPECT_EQ(accessibleRoleNames().size(), std::size_t(AccessibleRole::RadioGroup) + 1);
    EXPECT_EQ(actionName(AccessibleAction::SetValue), "set-value");
    EXPECT_EQ(actionNamed("scroll-into-view"), AccessibleAction::ScrollIntoView);
    EXPECT_EQ(stateOfWord("partial"), accessible::Mixed);
    EXPECT_EQ(stateOfWord("focused"), 0u) << "the focus is the router's";
}

} // namespace ikizama::gui::tests
