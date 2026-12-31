// U23: the models and the views of the module ui (module/models.cpp, module/views.cpp, docs/lists.md) from a program and in
// the components, headless at virtual time: the models and those made from them against the lists of the language, the rows
// that follow their elements, what is not made again, the views that come and go, the errors.
#include "scriptrun.h"

#include <gtest/gtest.h>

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

void expectNoErrors(ScriptRun& run)
{
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
    EXPECT_TRUE(run.warnings().empty()) << joined(run.warnings());
}

} // namespace

TEST(ViewScriptTests, ModelsFollowTheirSource)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;
use io::println;

const names = ui::ListModel(["fig", "apple", "kiwi"]);
fun show(model : ui::Model<string>) { println($"{model.count} {model.items.join(" ")}"); }
show(names);
names.append("banana");
names.insert(0, "date");
names.insertAll(1, ["plum", "pear"]);
show(names);
names.move(0, 6);
names.set(1, "peach");
show(names);
println($"{names.remove("fig")} {names.remove("none")} {names.indexOf("kiwi")} {names.get(0)}");
names.removeAt(0);
names.removeAll([3, 0, 0]);
show(names);
println(names.removeWhere((name) => name.length() == 5));
names.appendAll(["a", "b", "c"]);
names.replace(["c", "x", "kiwi"]);
show(names);

const long = names.filtered((name) => name.length() > 1);
const sorted = names.sorted((name) => name);
const back = long.sorted((name) => name, descending: true);
show(long); show(sorted); show(back);
names.appendAll(["lime", "b", "nut"]);
names.set(0, "cherry");
show(long); show(sorted); show(back);
names.clear();
show(back);
sorted.sortBy((name) => name.length(), descending: true);
names.appendAll(["one", "three", "two", "seven"]);
show(sorted);
sorted.descending = false;
show(sorted);

const search = ui::Property("");
const found = names.filtered((name) => name.contains(search.value));
found.filter = (name) => search.value == "" || name.contains(search.value);
const count = ui::Property(0);
count.bind(() => found.count);
count.onChanged((n) => println($"found {n}"));
show(found);
search.value = "e";
// Read at once, it is up to date.
show(found);
ui::after(20, fun () { names.append("eleven"); search.value = "t"; println(found.count); });
const _window = ui::Window();
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(6);
    EXPECT_EQ(run.output(),
              "3 fig apple kiwi\n"
              "7 date plum pear fig apple kiwi banana\n"
              "7 plum peach fig apple kiwi banana date\n"
              "true false 3 plum\n"
              "3 apple kiwi date\n"
              "1\n"
              "3 c x kiwi\n"
              "1 kiwi\n"
              "3 c kiwi x\n"
              "1 kiwi\n"
              "4 cherry kiwi lime nut\n"
              "6 b cherry kiwi lime nut x\n"
              "4 nut lime kiwi cherry\n"
              "0 \n"
              "4 three seven one two\n"
              "4 one two three seven\n"
              "4 one three two seven\n"
              "3 one three seven\n"
              "found 3\n"
              "2\n"
              "found 2\n");
    expectNoErrors(run);
}

TEST(ViewScriptTests, DerivedModelsAgreeWithTheLists)
{
    // Random changes of a model of numbers: after each one the filter and the two sorts are what the lists of the language
    // give, and so is a repeater over them.
    ScriptRun run(component(R"ikizama(
import ui;
import io;
import math;

class Number {
    public const value : int;
    public const key : int;
    fun init(value : int, key : int) { this.value = value; this.key = key; }
}

export component Main : ui::Window {
    property limit : int = 50;
    property sorts : bool = false;
    const random : math::Random = math::Random(5);
    var next : int = 0;
    const numbers : ui::ListModel<Number> = ui::ListModel<Number>();
    property kept : ui::Model<Number> = numbers.filtered((n) => n.key < limit);
    property ordered : ui::Model<Number> = numbers.sorted((n) => n.key);
    property both : ui::Model<Number> = numbers.sorted((n) => n.key, descending: true).filtered((n) => n.key % 3 != 0);

    ui::Column { id: column; for (n in both) ui::Text { text: $"{n.value}"; } }

    fun make() : Number {
        next += 1;
        return Number(next, random.nextInt(0, 99));
    }
    fun text(items : list<Number>) : string {
        return items.map((n) => $"{n.value}").join(" ");
    }
    fun check(step : int, what : string) {
        const all = numbers.items;
        const wanted = [
            all.filter((n) => n.key < limit),
            all.sortedBy((n) => n.key),
            all.sortedBy((n) => -n.key).filter((n) => n.key % 3 != 0),
        ];
        const given = [kept.items, ordered.items, both.items];
        for (i, items in given) {
            if (text(items) != text(wanted[i])) {
                io::println($"step {step} {what}: model {i} is {text(items)}, not {text(wanted[i])}");
            }
        }
    }
    onCompleted {
        for (step in range(0, 400)) {
            const count = numbers.count;
            const index = if (count > 0) random.nextInt(0, count - 1) else 0;
            const action = random.nextInt(0, 8);
            const what = $"{action}";
            if (action <= 1 || count < 4) {
                numbers.insertAll(index, range(0, random.nextInt(1, 4)).map((_i) => make()));
            } elif (action == 2) {
                numbers.insertAll(index, range(0, 30).map((_i) => make()));
            } elif (action == 3) {
                numbers.removeAt(index);
            } elif (action == 4) {
                numbers.move(index, random.nextInt(0, count - 1));
            } elif (action == 5) {
                numbers.set(index, make());
            } elif (action == 6) {
                limit = random.nextInt(0, 99);
            } elif (action == 7) {
                numbers.removeWhere((n) => n.key % 7 == step % 7);
            } else {
                numbers.replace(numbers.items.reversed());
            }
            check(step, what);
        }
        io::println($"checked {numbers.count > 0}");
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(3);
    EXPECT_EQ(run.output(), "checked true\n");
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(ViewScriptTests, RowsFollowTheirElements)
{
    ScriptRun run(component(R"ikizama(
import ui;
import io;

component Row : ui::Rectangle {
    property title : string = "";
    property number : int = 0;
    height: 20.0;
    ui::Text { text: $"{number} {title}"; }
    onCompleted { io::println($"made {title}"); }
}

export component Main : ui::Window {
    const names : ui::ListModel<string> = ui::ListModel(range(0, 100).map((i) => $"n{i}"));
    property prefix : string = "";
    width: 200.0;
    height: 60.0;
    ui::ListView {
        id: view;
        anchors.fill: parent;
        cacheMargin: 0.0;
        for (i, name in names) Row { title: prefix + name; number: i; onTitleChanged(t) { io::println($"-> {t} {i} {name}"); } }
    }
    onCompleted {
        ui::after(20, () => names.insert(1, "new"));
        ui::after(60, () => names.set(0, "first"));
        ui::after(120, () => view.scrollToIndex(50, ui::RowPosition::Start, animated: false));
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    std::size_t said = 0;
    const auto news = [&run, &said] {
        const std::string output = run.output();
        return output.substr(std::exchange(said, output.size()));
    };
    EXPECT_EQ(news(), "made n0\nmade n1\nmade n2\nmade n3\n");
    run.iterate(2);
    // The new row takes one that went out of sight; the others have another index, the same title.
    EXPECT_EQ(news(), "-> new 1 new\n");
    EXPECT_NE(run.tree().find("\"2 n1\""), std::string::npos) << run.tree();
    run.iterate(2);
    EXPECT_EQ(news(), "-> first 0 first\n");
    run.iterate(3);
    EXPECT_EQ(news().find("made"), std::string::npos) << run.output();
    EXPECT_NE(run.tree().find("\"50 n49\" [0,0 "), std::string::npos) << run.tree();
    expectNoErrors(run);
}

TEST(ViewScriptTests, ListsOfTheProgramKeepTheirRows)
{
    ScriptRun run(component(R"ikizama(
import ui;
import io;

export component Main : ui::Window {
    property names : list<string> = ["a", "b", "c", "d"];
    width: 200.0;
    height: 200.0;
    ui::ListView {
        id: view;
        anchors.fill: parent;
        currentIndex: 2;
        for (name in names) ui::Text { text: name; onCompleted { io::println($"made {name}"); } }
        if (names.length() == 0) ui::Text { text: "nothing"; }
        onSelectedIndexesChanged(rows) { io::println("selected " + rows.map((r) => $"{r}").join(",")); }
    }
    onCompleted {
        ui::after(20, () => names.push("e"));
        // A row goes, the one selected follows its element.
        ui::after(60, fun () { names = ["b", "c", "d", "e"]; });
        ui::after(100, fun () { names = []; });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    EXPECT_NE(run.tree().find("ListRow [0,33.88 200x16.94] selected current"), std::string::npos) << run.tree();
    run.iterate(8);
    EXPECT_EQ(run.output(),
              "selected 2\nmade a\nmade b\nmade c\nmade d\nmade e\n"
              "selected 1\n"
              "selected \n");
    EXPECT_NE(run.tree().find("\"nothing\" [0,0 "), std::string::npos) << run.tree();
    expectNoErrors(run);
}

TEST(ViewScriptTests, ViewsOfAProgram)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const window = ui::Window(width: 200.0, height: 100.0);
const numbers = ui::ListModel(range(0, 1000));
const view = ui::ListView(width: 200.0, height: 100.0, spacing: 5.0);
fun selected() : string { return view.selectedIndexes.map((r) => $"{r}").join(","); }
view.setRows(numbers, fun (number, index) {
    const text = ui::Text(height: 20.0);
    text.properties.text.bind(() => $"{index.value}: {number.value * 2}");
    return text;
});
window.content.add(view);
view.onActivated((index) => io::println($"activated {index}"));
view.currentIndex = 500;
ui::after(40, fun () {
    io::println($"{view.contentY > 12400.0 && view.contentY <= 12500.0} {view.contentHeight} {selected()} {view.isSelected(500)}");
    view.selectionMode = ui::SelectionMode::Multiple;
    view.selectRange(3, 5);
    view.select(9);
    view.deselect(4);
    io::println(selected());
    numbers.removeAll(view.selectedIndexes);
    io::println($"{selected()} {view.currentIndex} {view.count}");
    view.setRows(ui::ListModel(["x"]), (name, _index) => ui::Text(text: name.value));
    io::println(view.count);
});
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    EXPECT_NE(run.tree().find("\"500: 1000\""), std::string::npos) << run.tree();
    run.iterate(4);
    EXPECT_EQ(run.output(),
              "true 24995 500 true\n"
              "3,5,9,500\n"
              " 497 996\n"
              "1\n");
    EXPECT_NE(run.tree().find("\"x\""), std::string::npos) << run.tree();
    expectNoErrors(run);
}

TEST(ViewScriptTests, TableInAComponent)
{
    ScriptRun run(component(R"ikizama(
import ui;
import io;

class File {
    public const name : string;
    public const size : int;
    fun init(name : string, size : int) { this.name = name; this.size = size; }
}

export component Main : ui::Window {
    const files : ui::ListModel<File> = ui::ListModel([File("b.txt", 20), File("a.txt", 5), File("c.txt", 10)]);
    property shown : ui::SortedModel<File> = files.sorted((f) => f.name);
    property wide : bool = false;
    width: 300.0;
    height: 100.0;
    ui::TableView {
        id: table;
        anchors.fill: parent;
        ui::TableColumn { title: "Name"; stretch: 1.0; }
        ui::TableColumn { title: "Size"; width: if (wide) 150.0 else 100.0; alignment: ui::Alignment::End; }
        for (file in shown) {
            ui::Text { text: file.name; }
            ui::Text { text: $"{file.size}"; }
        }
        onSorted(column, descending) {
            if (column == 0) shown.sortBy((f) => f.name, descending);
            else shown.sortBy((f) => f.size, descending);
        }
    }
    onCompleted {
        ui::after(20, fun () { table.toggleSort(1); wide = true; });
        ui::after(60, fun () { table.toggleSort(1); table.columns[0].resize(80.0); });
        ui::after(100, () => io::println(table.columns.map((c) => $"{c.title} {c.x} {c.actualWidth}").join(", ")));
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    const auto rowOf = [&run](const std::string& text) {
        const std::string tree = run.tree();
        const std::size_t at = tree.find("\"" + text + "\"");
        return at == std::string::npos ? std::string("none") : tree.substr(at, tree.find(']', at) + 1 - at);
    };
    EXPECT_EQ(rowOf("a.txt"), "\"a.txt\" [8,4 184x16.94]");
    // The size at the end of its column.
    EXPECT_NE(rowOf("20").find(",28.94 "), std::string::npos) << rowOf("20");
    run.iterate(1);
    EXPECT_EQ(rowOf("a.txt"), "\"a.txt\" [8,4 134x16.94]");
    EXPECT_EQ(rowOf("c.txt"), "\"c.txt\" [8,28.94 134x16.94]");
    run.iterate(6);
    EXPECT_EQ(rowOf("b.txt"), "\"b.txt\" [8,4 64x16.94]");
    EXPECT_EQ(run.output(), "Name 0 80, Size 80 150\n");
    expectNoErrors(run);
}

TEST(ViewScriptTests, ViewsThatComeAndGo)
{
    // A view in a condition, a list in a row: what is taken away stops, and is collected.
    ScriptRun run(component(R"ikizama(
import ui;
import io;

export component Main : ui::Window {
    const groups : ui::ListModel<list<string>> = ui::ListModel([["a", "b"], ["c"]]);
    property shown : bool = true;
    property mark : string = "";
    width: 200.0;
    height: 300.0;
    if (shown) ui::ListView {
        anchors.fill: parent;
        for (group in groups) {
            ui::ListView {
                height: 40.0;
                for (name in group) ui::Text { text: name + mark; onTextChanged(t) { io::println(t); } }
            }
            for (name in group) ui::Text { text: name; }
            if (group.length() > 1) ui::Text { text: "many"; }
        }
    }
    onCompleted {
        ui::after(20, fun () { mark = "!"; });
        ui::after(40, () => groups.set(1, ["d", "e"]));
        ui::after(60, fun () { shown = false; });
        ui::after(80, fun () { mark = "?"; groups.clear(); });
        ui::after(100, fun () { groups.append(["z"]); shown = true; });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(9);
    const std::string output = run.output();
    EXPECT_EQ(output, "c!\nb!\na!\nd!\n");
    EXPECT_NE(run.tree().find("\"z?\""), std::string::npos) << run.tree();
    EXPECT_EQ(run.tree().find("\"a"), std::string::npos) << run.tree();
    expectNoErrors(run);
}

TEST(ViewScriptTests, Errors)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const window = ui::Window(width: 200.0, height: 100.0);
const numbers = ui::ListModel([1, 2, 3]);
fun attempt(f : () -> none) {
    try { f(); } catch (e) { io::println($"{e.code} {e.message}"); }
}
attempt(() => numbers.removeAt(3));
attempt(() => numbers.insert(5, 1));
attempt(fun () { numbers.get(-1); });
const view = ui::ListView();
attempt(() => view.scrollToIndex(-1));
// A filter that fails says so once.
const odd = numbers.filtered((n) => 10 / (n - 1) > 0);
io::println(odd.count);
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    EXPECT_EQ(run.output(),
              "E0509 index 3 out of range for a model of 3 elements\n"
              "E0509 index 5 out of range for a model of 4 elements\n"
              "E0509 index -1 out of range for a model of 3 elements\n"
              "E0505 no row -1 in a view of 0\n"
              "0\n");
    EXPECT_EQ(run.handlerErrors().size(), 1u);
}

TEST(ViewScriptTests, OneForAtATime)
{
    ScriptRun run(component(R"ikizama(
import ui;

export component Main : ui::Window {
    property more : bool = false;
    width: 100.0;
    height: 100.0;
    ui::ListView {
        anchors.fill: parent;
        if (more) for (name in ["x"]) ui::Text { text: name; }
        for (name in ["a", "b"]) ui::Text { text: name; }
    }
    onCompleted { ui::after(20, fun () { more = true; }); }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(4);
    EXPECT_EQ(run.handlerCodes(), (std::vector<std::string>{"U0014"}));
    EXPECT_NE(run.tree().find("\"b\""), std::string::npos) << run.tree();
    EXPECT_EQ(run.tree().find("\"x\""), std::string::npos) << run.tree();
}

} // namespace ikizama::gui::tests
