// U23b: the trees (module/treemodel.cpp, docs/lists.md) from a program and in the components, headless at virtual time: the
// model against a plain tree walked by the language, under random changes; when the functions of the program are called; the
// rows of a TreeView and of a TableView, their arrows, the keyboard, the current row of what is closed.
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

// A tree of the tests, and the text of its rows: each with its depth, `+` closed with something inside, `-` open.
const std::string Files = R"ikizama(
import ui;
import io;
use io::println;

class File {
    public const name : string;
    public const files : ui::ListModel<File>;
    fun init(name : string, files : list<File> = []) { this.name = name; this.files = ui::ListModel(files); }
}
export fun rows(tree : ui::TreeModel<File>) : string {
    return range(0, tree.count).map((i) => $"{tree.depth(i)}{if (tree.isExpanded(i)) "-" else if (tree.hasChildren(i)) "+" else " "}{tree.get(i).name}").join(" ");
}
)ikizama";

} // namespace

TEST(TreeScriptTests, OpensAndCloses)
{
    ScriptRun run(ScriptRun::source(Files + R"ikizama(
const deep = File("deep", [File("d1"), File("d2")]);
const a = File("a", [File("a1"), deep, File("a2")]);
const b = File("b", [File("b1")]);
const tree = ui::TreeModel([a, b, File("c")], (f) => f.files);
println(rows(tree));
tree.expand(0);
tree.expand(2);
println(rows(tree));
println($"{tree.count} {tree.parentIndex(0)} {tree.parentIndex(1)} {tree.parentIndex(4)} {tree.parentIndex(5)}");
// What was open in it is open again.
tree.collapse(0);
println(rows(tree));
tree.toggle(0);
println(rows(tree));
// Nothing inside.
tree.expand(1);
tree.collapse(1);
tree.collapseAll();
println(rows(tree));
tree.expandAll(1);
println(rows(tree));
tree.expandAll();
println(rows(tree));
tree.collapseAll();
println($"{tree.reveal(deep.files.get(1))} {rows(tree)}");
println($"{tree.reveal(File("other"))} {tree.reveal(b.files.get(0), (f) => f.name == "b")} {tree.reveal(b.files.get(0), (f) => f.name == "a")}");
// No such row: the questions have an answer (a row that goes may still ask), the others an error.
println($"{tree.depth(99)} {tree.isExpanded(-1)} {tree.hasChildren(99)} {tree.parentIndex(99)}");
try { tree.expand(99); } catch (e) { println(e.message); }
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(1);
    EXPECT_EQ(run.output(),
              "0+a 0+b 0 c\n"
              "0-a 1 a1 1-deep 2 d1 2 d2 1 a2 0+b 0 c\n"
              "8 -1 0 2 0\n"
              "0+a 0+b 0 c\n"
              "0-a 1 a1 1-deep 2 d1 2 d2 1 a2 0+b 0 c\n"
              "0+a 0+b 0 c\n"
              "0-a 1 a1 1+deep 1 a2 0-b 1 b1 0 c\n"
              "0-a 1 a1 1-deep 2 d1 2 d2 1 a2 0-b 1 b1 0 c\n"
              "4 0-a 1 a1 1-deep 2 d1 2 d2 1 a2 0+b 0 c\n"
              "-1 7 -1\n"
              "0 false false -1\n"
              "index 99 out of range for a model of 9 elements\n");
    expectNoErrors(run);
}

TEST(TreeScriptTests, AgreesWithAPlainTree)
{
    // Two models over the same nodes, the children given as a model and as a list, against the walk of the nodes that a set
    // of the open ones says; and a filter that keeps everything, which knows only the changes that the model tells.
    ScriptRun run(component(R"ikizama(
import ui;
import io;
import math;

class Node {
    public const id : int;
    public const nodes : ui::ListModel<Node> = ui::ListModel<Node>();
    public var parent : Node? = none;
    public var isOpen : bool = false;
    fun init(id : int) { this.id = id; }

    fun walk(depth : int, rows : list<string>) {
        for (node in this.nodes.items) {
            const some = node.nodes.count > 0;
            rows.push($"{node.id}:{depth}{if (!some) "" else if (node.isOpen) "-" else "+"}");
            if (node.isOpen) {
                node.walk(depth + 1, rows);
            }
        }
    }
    // It left the tree: nothing is remembered of it.
    fun forget() {
        this.isOpen = false;
        for (node in this.nodes.items) { node.forget(); }
    }
    fun openAll(isOpen : bool) {
        this.isOpen = isOpen && (this.isOpen || this.nodes.count > 0);
        for (node in this.nodes.items) { node.openAll(isOpen); }
    }
}

export component Main : ui::Window {
    const random : math::Random = math::Random(11);
    const root : Node = Node(0);
    const all : list<Node> = [root];
    const byModel : ui::TreeModel<Node> = ui::TreeModel(root.nodes, (n) => n.nodes);
    const byList : ui::TreeModel<Node> = ui::TreeModel(root.nodes, (n) => n.nodes.items);
    const told : ui::Model<Node> = byModel.filtered((_n) => true);
    const toldByList : ui::Model<Node> = byList.filtered((_n) => true);
    width: 200.0;
    height: 120.0;
    ui::TreeView { id: view; anchors.fill: parent; for (n in byModel) ui::Text { text: $"{n.id}"; height: 10.0 + (n.id % 4).toReal() * 5.0; } }

    fun make(under : Node) : Node {
        const node = Node(all.length());
        node.parent = under;
        all.push(node);
        return node;
    }
    fun rows(tree : ui::TreeModel<Node>) : list<string> {
        return range(0, tree.count).map((i) => $"{tree.get(i).id}:{tree.depth(i)}{if (tree.isExpanded(i)) "-" else if (tree.hasChildren(i)) "+" else ""}");
    }
    var largest : int = 0;
    fun check(step : int, what : int) {
        largest = if (byModel.count > largest) byModel.count else largest;
        const wanted : list<string> = [];
        root.walk(0, wanted);
        for (i, given in [rows(byModel), rows(byList)]) {
            if (given != wanted) {
                io::println($"step {step} action {what}: tree {i} is {given.join(" ")}, not {wanted.join(" ")}");
            }
        }
        const ids = byModel.items.map((n) => n.id);
        if (told.items.map((n) => n.id) != ids || toldByList.items.map((n) => n.id) != ids) {
            io::println($"step {step} action {what}: the changes told are others");
        }
        for (i, n in byModel.items) {
            const parent = byModel.parentIndex(i);
            const around = if (parent < 0) root else byModel.get(parent);
            if (n.parent is Node && n.parent != around) { io::println($"step {step}: the parent of {n.id}"); }
        }
    }
    fun attached(node : Node) : bool {
        if (node == root) { return true; }
        const parent = node.parent;
        return parent is Node && attached(parent);
    }
    fun change(step : int) {
        const alive = all.filter((n) => attached(n));
        const node = alive[random.nextInt(0, alive.length() - 1)];
        const count = node.nodes.count;
        const index = if (count > 0) random.nextInt(0, count - 1) else 0;
        const row = if (byModel.count > 0) random.nextInt(0, byModel.count - 1) else -1;
        const action = if (alive.length() < 8) 0 else random.nextInt(0, 12);
        if (action <= 2) {
            node.nodes.insertAll(index, range(0, random.nextInt(1, 4)).map((_i) => make(node)));
        } elif (action == 3 && count > 0) {
            const gone = node.nodes.get(index);
            gone.forget();
            gone.parent = none;
            node.nodes.removeAt(index);
        } elif (action == 4 && count > 1) {
            node.nodes.move(index, random.nextInt(0, count - 1));
        } elif (action == 5 && count > 1) {
            node.nodes.replace(node.nodes.items.reversed());
        } elif (action == 6 && count > 0) {
            // Another one in its place.
            const gone = node.nodes.get(index);
            const added = make(node);
            // It is as open as the one it takes the place of, when there is something in it.
            added.isOpen = gone.isOpen;
            gone.forget();
            gone.parent = none;
            node.nodes.set(index, added);
        } elif (action == 7 && count > 2) {
            const gone = [node.nodes.get(0), node.nodes.get(count - 1)];
            for (n in gone) { n.forget(); n.parent = none; }
            node.nodes.removeWhere((n) => gone.contains(n));
        } elif (action >= 8 && action <= 10 && row >= 0) {
            const at = byModel.get(row);
            at.isOpen = if (at.nodes.count > 0) !at.isOpen else at.isOpen;
            byModel.toggle(row);
            byList.toggle(row);
        } elif (action == 11 && step % 7 == 0) {
            root.openAll(true);
            byModel.expandAll();
            byList.expandAll();
        } elif (action == 12 && step % 5 == 0) {
            root.openAll(false);
            byModel.collapseAll();
            byList.collapseAll();
        }
        check(step, action);
    }
    onCompleted {
        // Several in a frame, then what the view makes of them.
        var step = 0;
        ui::every(16, fun () {
            for (_i in range(0, 6)) {
                step += 1;
                if (step <= 600) { change(step); }
            }
            if (step == 606) { io::println($"checked {largest > 40} {view.count == byModel.count}"); }
        });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(105);
    EXPECT_EQ(run.output(), "checked true true\n");
    expectNoErrors(run);
}

TEST(TreeScriptTests, FunctionsAreCalledWhenNeeded)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

var asked = "";
fun said() : string { const text = asked; asked = ""; return text; }
// Folders without an end: a number has ten others inside.
fun inside(n : int) : list<int> { asked += $" {n}"; return range(0, 10).map((i) => n * 10 + i); }

const eager = ui::TreeModel([1, 2, 3], (n) => inside(n));
io::println($"made:{said()}");
eager.expand(0);
io::println($"opened:{said()}");
io::println($"{eager.hasChildren(11)} asked:{said()}");
eager.expand(11);
io::println($"opened after:{said()}");
eager.collapse(11);
eager.expand(11);
io::println($"opened again:{said()}");

const lazy = ui::TreeModel([1, 2, 3], (n) => inside(n), hasChildren: (n) => n < 100);
const window = ui::Window(width: 200.0, height: 100.0);
const view = ui::TreeView(width: 200.0, height: 100.0);
view.setRows(lazy, (n, _index) => ui::Text(text: $"{n.value}", height: 20.0));
window.content.add(view);
ui::after(40, fun () {
    io::println($"in sight:{said()} {lazy.hasChildren(0)}");
    lazy.expand(1);
    lazy.expandAll(2);
    io::println($"{lazy.count} {lazy.hasChildren(2)}");
    said();
    io::println($"{lazy.reveal(357, (n) => n == 3 || n == 35)} asked:{said()}");
    lazy.refresh();
    const again = said().split(" ").length() - 1;
    io::println($"{again} {lazy.count}");
});
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(5);
    EXPECT_EQ(run.output(),
              "made:\n"
              "opened: 1\n"
              "true asked: 2\n"
              "opened after:\n"
              "opened again: 2\n"
              "in sight: true\n"
              "333 false\n"
              // The rows before it: 111 of each of the first two, 3, eleven of each one before 35, 35, seven.
              "286 asked:\n"
              "33 333\n");
    expectNoErrors(run);
}

TEST(TreeScriptTests, PropertiesAndModelsAreFollowed)
{
    ScriptRun run(component(Files + R"ikizama(
export component Main : ui::Window {
    const roots : list<File> = [File("a", [File("ax"), File("ay", [File("ayx")])]), File("b", [File("bx")])];
    property search : string = "";
    property reversed : bool = false;
    property tree : ui::TreeModel<File> = ui::TreeModel(roots, (f) => shown(f));
    property text : string = rows(tree);
    width: 200.0;
    height: 200.0;

    fun shown(file : File) : ui::Model<File> {
        const found = file.files.filtered((f) => f.name.contains(search));
        return if (reversed) found.sorted((f) => f.name, descending: true) else found;
    }
    onTextChanged(text) { println(text); }
    onCompleted {
        ui::after(20, () => tree.expandAll());
        ui::after(40, fun () { search = "y"; });
        ui::after(60, fun () { search = ""; reversed = true; });
        // Closed, what changes in it is known all the same.
        ui::after(80, fun () { tree.collapse(0); roots[0].files.clear(); });
        ui::after(100, fun () { roots[0].files.append(File("new")); });
        // It was closed; the ones at the top: `b` stays open.
        ui::after(120, fun () { tree.roots = [roots[1], File("c", [File("cx")]), roots[0]]; });
        ui::after(140, fun () { roots[1].files.set(0, File("other", [File("x")])); });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(12);
    EXPECT_EQ(run.output(),
              "0-a 1 ax 1-ay 2 ayx 0-b 1 bx\n"
              "0-a 1-ay 2 ayx 0 b\n"
              "0-a 1-ay 2 ayx 1 ax 0-b 1 bx\n"
              "0 a 0-b 1 bx\n"
              "0+a 0-b 1 bx\n"
              "0-b 1 bx 0+c 0+a\n"
              "0-b 1+other 0+c 0+a\n");
    expectNoErrors(run);
}

TEST(TreeScriptTests, WhatComesBackIsAsItWas)
{
    ScriptRun run(ScriptRun::source(Files + R"ikizama(
const deep = File("deep", [File("d1")]);
const a = File("a", [deep, File("a1")]);
const b = File("b", [File("b1")]);
const search = ui::Property("");
const roots = ui::ListModel([a, b]);
const tree = ui::TreeModel(roots.filtered((f) => f.name.contains(search.value)), (f) => f.files);
tree.expandAll();
tree.collapse(4);
println(rows(tree));
search.value = "x";
println($"none: {rows(tree)}");
search.value = "";
println(rows(tree));
// Moved in another one, open as it was; what was closed meanwhile is closed.
a.files.remove(deep);
b.files.append(deep);
tree.expand(tree.indexOf(b));
println(rows(tree));
roots.remove(b);
tree.collapseAll();
roots.append(b);
println(rows(tree));
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(1);
    EXPECT_EQ(run.output(),
              "0-a 1-deep 2 d1 1 a1 0+b\n"
              "none: \n"
              "0-a 1-deep 2 d1 1 a1 0+b\n"
              "0-a 1 a1 0-b 1 b1 1-deep 2 d1\n"
              "0+a 0+b\n");
    expectNoErrors(run);
}

TEST(TreeScriptTests, VeryDeepTrees)
{
    // A number has the next one inside: opened to the bottom, taken away, back, gone.
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const roots = ui::ListModel([0]);
const tree = ui::TreeModel(roots, (n) => if (n < 20000) [n + 1] else []);
tree.expandAll();
io::println($"{tree.count} {tree.depth(20000)} {tree.reveal(19999)}");
roots.clear();
io::println(tree.count);
roots.append(0);
io::println(tree.count);
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(1);
    EXPECT_EQ(run.output(), "20001 20000 19999\n0\n20001\n");
    expectNoErrors(run);
}

TEST(TreeScriptTests, WhatComesLaterOpens)
{
    // Files read when their folder is opened, which arrive after: it opens when they do.
    ScriptRun run(ScriptRun::source(Files + R"ikizama(
class Lazy {
    public const name : string;
    public const files : ui::ListModel<Lazy> = ui::ListModel<Lazy>();
    fun init(name : string) { this.name = name; }
    fun load() : ui::Model<Lazy> {
        ui::after(30, () => this.files.append(Lazy(this.name + "x")));
        return this.files;
    }
}
const tree = ui::TreeModel([Lazy("a"), Lazy("b")], (f) => f.load(), hasChildren: (f) => f.name.length() < 3);
fun show() { println(range(0, tree.count).map((i) => $"{tree.get(i).name}{if (tree.isExpanded(i)) "-" else if (tree.hasChildren(i)) "+" else ""}").join(" ")); }
const _window = ui::Window();
show();
tree.expand(0);
show();
ui::after(60, () => show());
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(6);
    EXPECT_EQ(run.output(),
              "a+ b+\n"
              "a b+\n"
              "a- ax+ b+\n");
    expectNoErrors(run);
}

TEST(TreeScriptTests, FunctionsThatFailOrChangeTheTree)
{
    ScriptRun run(ScriptRun::source(R"ikizama(
import ui;
import io;

const numbers = ui::ListModel([1, 2, 0, 4]);
const failing = ui::TreeModel(numbers, (n) => [10 / n]);
failing.expandAll(1);
fun show(model : ui::Model<int>) { io::println(model.items.map((n) => $"{n}").join(" ")); }
show(failing);
// The function takes away what it is asked about.
const tree : ui::TreeModel<int> = ui::TreeModel(numbers, fun (n) {
    if (n == 2) { numbers.clear(); }
    return [n + 10];
});
tree.expandAll(1);
show(tree);
numbers.appendAll([5, 6]);
tree.expand(1);
show(tree);
const words = ["a", "b"];
const plain = ui::TreeModel(words, (w) => if (w.length() < 2) [w + "!"] else []);
plain.expandAll();
words.push("c");
plain.refresh();
io::println(plain.items.join(" "));
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(1);
    EXPECT_EQ(run.output(),
              "1 10 2 5 0 4\n"
              "\n"
              "5 6 16\n"
              "a a! b b! c\n");
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    // Said once.
    EXPECT_EQ(run.handlerErrors().size(), 1u) << joined(run.handlerErrors());
}

TEST(TreeScriptTests, ViewsOfATree)
{
    ScriptRun run(component(Files + R"ikizama(
export component Main : ui::Window {
    const a : File = File("a", [File("a1"), File("a2", [File("a21")])]);
    const tree : ui::TreeModel<File> = ui::TreeModel([a, File("b")], (f) => f.files);
    width: 200.0;
    height: 200.0;
    ui::TreeView {
        id: view;
        width: 200.0;
        height: 100.0;
        for (i, f in tree) ui::Text { text: f.name + (if (tree.isExpanded(i)) "!" else ""); height: 20.0; }
        onCurrentIndexChanged(index) { println($"current {index}"); }
    }
    ui::TableView {
        y: 100.0;
        width: 200.0;
        height: 100.0;
        ui::TableColumn { title: "Size"; width: 50.0; visible: false; }
        ui::TableColumn { title: "Name"; width: 80.0; }
        ui::TableColumn { title: "Files"; width: 60.0; }
        for (f in tree) {
            ui::Text { text: "none"; height: 12.0; }
            ui::Text { text: "." + f.name; height: 12.0; }
            ui::Text { text: $"{f.files.count}"; height: 12.0; }
        }
    }
    onCompleted {
        ui::after(20, () => tree.expandAll());
        ui::after(40, fun () { view.currentIndex = 3; });
        // The row chosen goes with the one around it.
        ui::after(60, () => tree.collapse(2));
        ui::after(80, () => tree.collapseAll());
        ui::after(100, fun () { tree.expand(0); view.currentIndex = 1; view.indentation = 30.0; });
        ui::after(120, () => a.files.removeAt(0));
        ui::after(140, fun () { this.content.layoutDirection = ui::LayoutDirection::RightToLeft; });
    }
}
)ikizama"));
    ASSERT_TRUE(run.start());
    run.iterate(2);
    const auto has = [&run](const std::string& text) {
        const bool found = run.tree().find(text) != std::string::npos;
        EXPECT_TRUE(found) << text << "\n" << run.tree();
    };
    has("TreeRow [0,0 200x20] collapsed index=0 depth=0");
    has("\"a\" [24,0 176x20]");
    // No arrow, the same room.
    has("\"b\" [24,20 176x20]");
    run.iterate(1);
    has("TreeRow [0,0 200x20] expanded index=0 depth=0");
    has("\"a!\" [24,0 176x20]");
    has("\"a21\" [56,60 144x20]");
    has("RowArrow [16,40 24x20]");
    // In the first column that is shown, from its start.
    has("TableRow [0,100 200x20] expanded index=0 depth=0");
    has("\".a21\" [56,164 16x12]");
    has("\"0\" [88,164 44x12]");
    run.iterate(5);
    EXPECT_EQ(run.output(), "current 3\ncurrent 2\ncurrent 0\ncurrent 1\n");
    has("\"a1\" [54,20 146x20]");
    run.iterate(1);
    // What took its place.
    has("TreeRow [0,20 200x20] selected current collapsed index=1 depth=1");
    run.iterate(1);
    has("RowArrow [146,20 24x20]");
    has("\"a2\" [0,20 146x20]");
    has("\".a2\" [128,124 32x12]");
    expectNoErrors(run);
}

} // namespace ikizama::gui::tests
