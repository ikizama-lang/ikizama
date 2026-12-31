// U18: the components (the `.ikui` files, docs/ikui.md) with the items of the library: the dependencies that the
// compiler gives to the bindings (nothing is recorded when they run), the repeaters and the conditions that keep, make
// and remove their objects with what was bound in them, `onCompleted`, the window of a component, the places in the
// source. What the compiler makes of a component is tested without the library too (ikizama/tests/programs/components).
#include "scriptrun.h"

#include "reactive/graph.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <utility>

namespace ikizama::gui::tests {

namespace {

ScriptOptions component(std::string text)
{
    ScriptOptions options;
    options.source = std::move(text);
    options.name = "test.ikui";
    return options;
}

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

void expectNoErrors(ScriptRun& run)
{
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

// What the VM thread knew at the end of the last frame.
struct Seen
{
    std::string title;
    Color background;
    float width = 0;
    ReactiveGraph::Statistics statistics;
    // Of the first item of the window and of its first child.
    std::string sources;
};

class ComponentRun : public ScriptRun
{
public:
    explicit ComponentRun(std::string text) : ScriptRun(component(std::move(text)))
    {
        logic().onFrame = [this](VmThread& thread) {
            const WindowState& window = thread.windows().front();
            Seen seen{window.title, window.content.background, window.geometry.logicalWidth, {}, {}};
            seen.statistics = thread.graph().statistics();

            if (const auto children = window.scene->root().children(); !children.empty()) {
                for (const Item* item :
                     {children.front().get(),
                      children.front()->children().empty() ? nullptr : children.front()->children()[0].get()}) {
                    if (item != nullptr && item->attachment() != nullptr) {
                        seen.sources += joined(item->attachment()->sources());
                    }
                }
            }

            const std::lock_guard lock(m_mutex);
            m_seen = std::move(seen);
        };
    }
    ~ComponentRun()
    {
        application().shutdown();
    }

    [[nodiscard]] Seen seen()
    {
        const std::lock_guard lock(m_mutex);
        return m_seen;
    }

private:
    std::mutex m_mutex;
    Seen m_seen;
};

} // namespace

TEST(ComponentTests, WindowOfAComponent)
{
    ComponentRun run((R"ikizama(
import ui;
component Main : ui::Window {
    property clicks : int = 0;
    title: $"Clicks {clicks}";
    width: 200.0;
    height: 100.0;
    color: if (clicks > 0) ui::color("red") else ui::color("blue");
    ui::MouseArea { anchors.fill: parent; onClicked { clicks += 1; } }
    ui::Text { text: $"{this.title} {parent.width}"; }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_EQ(run.seen().title, "Clicks 0");
    EXPECT_TRUE(contains(run.tree(), "Text \"Clicks 0 200\"")) << run.tree();
    run.click(50, 50);
    EXPECT_TRUE(contains(run.tree(), "Text \"Clicks 1 200\"")) << run.tree();
    EXPECT_EQ(run.seen().title, "Clicks 1");
    EXPECT_EQ(run.seen().background, Color::rgb(0xff0000));
    expectNoErrors(run);
}

TEST(ComponentTests, AnItemGetsAWindowOfItsSize)
{
    ComponentRun run((R"ikizama(
import ui;
component Card : ui::Rectangle { width: 120.0; height: 60.0; ui::Text { text: "hi"; } }
export component Shown : ui::Rectangle { width: 320.0; height: 80.0; Card { } }
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_EQ(run.seen().title, "Shown");
    EXPECT_EQ(run.seen().width, 320);
    // It fills the window.
    EXPECT_TRUE(contains(run.tree(), "@2 Shown [0,0 320x80]")) << run.tree();
    expectNoErrors(run);
}

// The dependencies the compiler knows are given to the graph; the others are found when the binding runs.
TEST(ComponentTests, StaticDependencies)
{
    ComponentRun run((R"ikizama(
import ui;
fun twice(n : int) : int { return n * 2; }
component Main : ui::Window {
    property count : int = 1;
    property other : int = 5;
    property flag : bool = true;
    ui::Column {
        // Given: the count; the width of the text; the state of the area.
        ui::Text { id: first; text: $"{count}"; }
        ui::Rectangle { width: first.width * 2.0; height: 4.0; opacity: if (area.containsMouse) 0.5 else 1.0; }
        ui::Rectangle { anchors.margins: count.toReal(); radius: self.height / 2.0; }
        // Found: what only a branch reads, what a function reads.
        ui::Text { text: if (flag) $"{count}" else $"{other}"; }
        ui::Text { text: $"{twice(count)}"; }
        ui::MouseArea { id: area; width: 50.0; height: 20.0; onClicked { count += 1; } }
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    const auto statistics = run.seen().statistics;
    EXPECT_EQ(statistics.bindings, 7u);
    EXPECT_EQ(statistics.givenDependencies, 5u);
    // Seven links, none made when a binding runs: one each for the five, flag and count, count.
    EXPECT_EQ(statistics.links, 8u);
    expectNoErrors(run);
}

// The objects of a repeater follow its list when something reads them, or before the next frame.
TEST(ComponentTests, RepeaterKeepsWhatStays)
{
    ComponentRun run((R"ikizama(
import io;
import ui;
component Row : ui::Item {
    property label : string;
    property hits : int = 0;
    ui::Text { text: $"{label}{hits}"; }
    onCompleted { io::println($"made {label}"); hits = 1; }
}
component Main : ui::Window {
    property names : list<string> = ["a", "b", "c"];
    ui::Column {
        id: list;
        ui::Text { text: "first"; }
        for (name in names) Row { label: name; }
        ui::Text { text: "last"; }
    }
    fun show(what : string) {
        io::println($"{what}:");
        for (child in list.children) {
            if (child is ui::Text) { io::println($"  {child.text}"); }
            else if (child is Row) { io::println($"  {child.label}{child.hits}"); }
        }
    }
    onCompleted {
        show("start");
        names.push("d");
        show("pushed");
        names.removeAt(1);
        show("removed");
        names.insert(0, "z");
        show("inserted");
        names = ["c", "x"];
        show("another");
        names = ["x", "c"];
        show("swapped");
        names = ["a", "x", "b", "c", "d"];
        show("filled");
        names = names.filter((n) => n != "x" && n != "c");
        show("filtered");
        names.clear();
        show("none");
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_EQ(run.output(),
              "made a\nmade b\nmade c\n"
              "start:\n  first\n  a1\n  b1\n  c1\n  last\n"
              "pushed:\nmade d\n  first\n  a1\n  b1\n  c1\n  d1\n  last\n"
              "removed:\n  first\n  a1\n  c1\n  d1\n  last\n"
              "inserted:\nmade z\n  first\n  z1\n  a1\n  c1\n  d1\n  last\n"
              // The elements still there keep their objects, but for the ones that move (made again).
              "another:\nmade x\n  first\n  c1\n  x1\n  last\n"
              "swapped:\nmade x\n  first\n  x1\n  c1\n  last\n"
              "filled:\nmade a\nmade b\nmade d\n  first\n  a1\n  x1\n  b1\n  c1\n  d1\n  last\n"
              "filtered:\n  first\n  a1\n  b1\n  d1\n  last\n"
              "none:\n  first\n  last\n");
    expectNoErrors(run);
}

// The bindings and the handlers of the objects that go stop at once, before they read what is no longer there.
TEST(ComponentTests, RemovedObjectsAreUnbound)
{
    ComponentRun run((R"ikizama(
import io;
import ui;
component Main : ui::Window {
    property names : list<string> = ["a", "b"];
    property shown : bool = true;
    property level : int = 0;
    ui::Column {
        for (i in range(0, names.length())) ui::Text {
            // Out of the list if it ran after the list is cut.
            text: names[i];
            width: level.toReal();
            onWidthChanged(w) { io::println($"{i} {w}"); }
        }
        if (shown) ui::Item {
            for (i in range(0, names.length())) ui::Text { text: $"{names[i]} {level}"; }
        }
        else ui::Text { text: $"closed {level}"; }
    }
    onCompleted {
        ui::after(50, fun () { level = 1; });
        ui::after(100, fun () { names.pop(); level = 2; });
        ui::after(150, fun () { shown = false; names.clear(); level = 3; });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(5);
    const auto before = run.seen().statistics.bindings;
    run.iterate(20);
    const auto after = run.seen().statistics.bindings;
    EXPECT_EQ(run.output(), "1 1\n0 1\n0 2\n");
    EXPECT_TRUE(contains(run.tree(), "Text \"closed 3\"")) << run.tree();
    EXPECT_FALSE(contains(run.tree(), "Text \"a")) << run.tree();
    EXPECT_LT(after, before);
    expectNoErrors(run);
}

TEST(ComponentTests, NestedRepeatersAndConditions)
{
    ComponentRun run((R"ikizama(
import io;
import ui;
component Main : ui::Window {
    property rows : list<list<int>> = [[1, 2], [3]];
    property odd : bool = false;
    ui::Column {
        id: grid;
        for (r, row in rows) {
            ui::Text { text: $"row {r}"; }
            for (cell in row) if (!odd || cell % 2 == 1) ui::Text { text: $"{cell}"; }
        }
        ui::Text { text: "end"; }
    }
    fun texts() : string {
        return grid.children.map((c) => if (c is ui::Text) (c).text else "?").join(" ");
    }
    onCompleted {
        io::println(texts());
        odd = true;
        io::println(texts());
        rows = [[5], [1, 2], [3]];
        io::println(texts());
        odd = false;
        io::println(texts());
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);

    if (!run.errors().empty()) {
        GTEST_FAIL() << joined(run.errors());
    }

    EXPECT_EQ(run.output(),
              "row 0 1 2 row 1 3 end\n"
              "row 0 1 row 1 3 end\n"
              "row 0 5 row 1 1 row 2 3 end\n"
              "row 0 5 row 1 1 2 row 2 3 end\n");
    expectNoErrors(run);
}

TEST(ComponentTests, ErrorsOfTheCode)
{
    ComponentRun run((R"ikizama(
import ui;
component Main : ui::Window {
    property values : list<int> = [1];
    property at : int = 0;
    ui::Column {
        ui::Text { text: $"{values[at]}"; }
        for (x in if (at < 2) [1, 2] else [1 / (at - 2)]) ui::Text { text: $"x{x}"; }
        ui::MouseArea { width: 50.0; height: 20.0; onClicked { at += 2; } }
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    expectNoErrors(run);
    run.click(10, 60);
    // The value and the objects stay as they were.
    EXPECT_EQ(run.handlerCodes().size(), 2u) << joined(run.handlerErrors());
    EXPECT_TRUE(contains(run.tree(), "Text \"1\"")) << run.tree();
    EXPECT_TRUE(contains(run.tree(), "Text \"x2\"")) << run.tree();
}

TEST(ComponentTests, SourcesOfTheItems)
{
    ComponentRun run((R"ikizama(import ui;
component Card : ui::Rectangle { ui::Text { text: "in"; } }
component Main : ui::Window {
    ui::Column {
        Card { }
        Card { id: second; }
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_TRUE(contains(run.tree(), "Card #second")) << run.tree();
    EXPECT_TRUE(contains(run.tree(), "source=test.ikui:6:9")) << run.tree();
    EXPECT_EQ(run.seen().sources, "test.ikui:4:5 Main/Column\ntest.ikui:5:9 Main/Column/Card\ntest.ikui:2:11 Card\n");
    expectNoErrors(run);
}

// A component held only by its window, its handlers and bindings only by it: the collector keeps them all, and takes
// what is gone.
TEST(ComponentTests, Collection)
{
    ComponentRun run((R"ikizama(
import io;
import ui;
component Cell : ui::Item {
    property n : int;
    signal hit(n : int);
    ui::Text { text: $"{n}"; }
}
component Main : ui::Window {
    property round : int = 0;
    property sum : int = 0;
    ui::Column {
        id: cells;
        for (i in range(0, 20)) Cell { n: i + round; onHit(n) { sum += n; } }
        for (i in range(round, round + 5)) ui::Text { text: $"t{i}"; }
    }
    fun next() {
        round += 1;
        // Garbage, and the signals of every cell.
        const words = range(0, 200).map((i) => $"word {i}");
        for (cell in cells.children) { if (cell is Cell) { cell.hit(words.length() / 200); } }
        if (round < 40) { ui::after(16, next); } else { io::println($"{round} {sum} {cells.children.length()}"); }
    }
    onCompleted { ui::after(16, next); }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(120);
    EXPECT_EQ(run.output(), "40 800 25\n");
    EXPECT_TRUE(contains(run.tree(), "Text \"59\"")) << run.tree();
    EXPECT_TRUE(contains(run.tree(), "Text \"t44\"")) << run.tree();
    expectNoErrors(run);
}

// A change with 1000 bindings of a component that depend on it among 10,000 that do not, with the dependencies given by
// the compiler (docs/reactive.md, "Costs").
TEST(ComponentTests, Benchmark)
{
    if (std::getenv("IKIZAMA_GUI_BENCHMARK") == nullptr) {
        GTEST_SKIP() << "IKIZAMA_GUI_BENCHMARK=1 runs it";
    }

    for (const bool given : {true, false}) {
        ComponentRun run((std::string(R"ikizama(
import ui;
// Through a function, the binding records what it reads.
fun _same(n : int) : int { return n; }
var changer : () -> none = fun () { };
export fun change() { changer(); }
component Main : ui::Window {
    property count : int = 0;
    property other : int = 0;
    ui::Item {
        for (i in range(0, 1000)) ui::Rectangle { width: ()ikizama") +
                          (given ? "count" : "_same(count)") + R"ikizama( % 100 + i % 7).toReal(); }
        for (i in range(0, 10000)) ui::Rectangle { width: (other % 100 + i % 7).toReal(); }
    }
    onCompleted { changer = fun () { count += 1; }; }
}
)ikizama"));
        double each = 0;
        run.logic().onFrame = [&each](VmThread& thread) {
            if (each > 0) {
                return;
            }

            const int changes = 200;
            thread.graph().flush();
            const auto start = std::chrono::steady_clock::now();

            for (int index = 0; index < changes; ++index) {
                EXPECT_TRUE(thread.vm().call("change").ok());
                thread.graph().flush();
            }

            each = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() /
                   changes / 1000;
        };
        ASSERT_TRUE(run.start());
        run.iterate(2);
        std::printf("1000 dependents, %s: %.3f us each\n", given ? "given  " : "recorded", each);
        expectNoErrors(run);
    }
}

} // namespace ikizama::gui::tests
