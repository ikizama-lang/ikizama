// U19: the semantic model of the components (`.ikui` files): their members, the objects of their tree, the names of the
// handlers, what can be written where, the incomplete code. With the module `ui` of the tests (componentsmodule.h).

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/tests/global/componentsmodule.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

using Kind = SemanticModel::SymbolInfo::Kind;
using Role = SemanticModel::Occurrence::Role;
using Spelling = SemanticModel::Occurrence::Spelling;
using TreeKind = SemanticModel::TreeMember::Kind;

struct Compiled
{
    Compilation compilation;
    // The text without the `|` that marks the point, and the point.
    std::string text;
    int32_t point = -1;

    [[nodiscard]] const SemanticModel& model() const
    {
        return *compilation.model;
    }

    [[nodiscard]] int32_t at(const std::string& needle, int32_t delta = 0, int n = 0) const
    {
        std::size_t position = text.find(needle);

        for (int i = 0; i < n && position != std::string::npos; ++i) {
            position = text.find(needle, position + 1);
        }

        EXPECT_NE(position, std::string::npos) << needle;
        return static_cast<int32_t>(position) + delta;
    }

    [[nodiscard]] const SemanticModel::SymbolInfo* symbolAt(const std::string& needle,
                                                            int32_t delta = 0,
                                                            int n = 0) const
    {
        const auto occurrence = model().symbolAt(0, at(needle, delta, n));
        return occurrence ? &model().symbol(occurrence->symbol) : nullptr;
    }

    // The texts of the references of a symbol, in order.
    [[nodiscard]] std::vector<std::string> references(const SemanticModel::SymbolInfo& symbol) const
    {
        std::vector<std::string> result;

        for (const auto& reference : model().references(symbol.id)) {
            result.push_back(text.substr(static_cast<std::size_t>(reference.span.start),
                                         static_cast<std::size_t>(reference.span.length())));
        }

        return result;
    }

    [[nodiscard]] std::vector<std::string> visible() const
    {
        std::vector<std::string> names;

        for (const auto& symbol : model().visibleSymbolsAt(0, point)) {
            names.push_back(symbol.name);
        }

        return names;
    }

    [[nodiscard]] std::string slice(const Span& span) const
    {
        return text.substr(static_cast<std::size_t>(span.start), static_cast<std::size_t>(span.length()));
    }
};

Compiled compile(std::string text)
{
    const auto mark = text.find('|');

    if (mark != std::string::npos) {
        text.erase(mark, 1);
    }

    CompilationOptions options;
    options.semanticModel = true;
    options.natives = &ikizama::tests::componentsRegistry();
    const MemoryModuleLoader loader;
    Compiled result{compileProgram("main.ikui", "main.ikui", text, loader, options),
                    text,
                    mark == std::string::npos ? -1 : static_cast<int32_t>(mark)};
    EXPECT_TRUE(result.compilation.model);
    EXPECT_EQ(result.compilation.model->internalError(), "");
    return result;
}

bool contains(const std::vector<std::string>& names, const std::string& name)
{
    return std::find(names.begin(), names.end(), name) != names.end();
}

// `<object>: <groups>.<prefix>`, with `!` when only objects can be there; empty when no member can be written.
std::string position(const std::string& text)
{
    const auto c = compile(text);
    const auto found = c.model().treePositionAt(0, c.point);

    if (!found) {
        return {};
    }

    const auto& object = found->component->objects[found->object];
    auto result = object.className + ": ";

    for (const auto& group : found->groups) {
        result += group + ".";
    }

    return result + found->prefix + (found->objectsOnly ? "!" : "");
}

const std::string CARD = R"IKUI(import ui;

// What a card shows.
component Card : ui::Item {
    // Its title.
    property title : string = "Card";
    property clicks : int = 0;
    signal opened(times : int, name : string);
    var visits : int = 0;

    width: 160.0;
    ui::Text { id: caption; text: $"{title} ({clicks})"; }
    ui::Area {
        onClicked(x) { clicks += x; visits += 1; opened(clicks, title); }
    }

    fun reset() { clicks = 0; caption.text = title; }
}

export component Main : ui::Item {
    property names : list<string> = ["a"];

    Card {
        id: first;
        title: "One";
        onOpened(n, which) { first.clicks = n; }
        onTitleChanged(t) { self.reset(); }
    }
    for (i, name in names) Card { id: each; title: each.title + name; }
}
)IKUI";

} // namespace

TEST(SemanticComponentTests, MembersOfAComponent)
{
    const auto c = compile(CARD);
    ASSERT_TRUE(c.compilation.succeeded());

    const auto* card = c.symbolAt("Card :");
    ASSERT_TRUE(card);
    EXPECT_EQ(card->kind, Kind::Class);
    EXPECT_TRUE(card->component);
    EXPECT_TRUE(card->treeObject);
    EXPECT_EQ(card->base, "ui::Item");
    EXPECT_EQ(card->documentation, "What a card shows.");

    const auto* title = c.symbolAt("title :");
    ASSERT_TRUE(title);
    EXPECT_EQ(title->kind, Kind::Property);
    EXPECT_EQ(title->type->toString(), "string");
    EXPECT_EQ(title->documentation, "Its title.");
    EXPECT_EQ(
        c.references(*title),
        (std::vector<std::string>{"title", "title", "title", "title", "title", "onTitleChanged", "title", "title"}));

    const auto* opened = c.symbolAt("opened(times");
    ASSERT_TRUE(opened);
    EXPECT_EQ(opened->kind, Kind::Signal);
    EXPECT_EQ(opened->type->toString(), "(int, string) -> none");
    EXPECT_EQ(opened->parameters, (std::vector<std::string>{"times", "name"}));
    EXPECT_EQ(c.references(*opened), (std::vector<std::string>{"opened", "opened", "onOpened"}));

    const auto* visits = c.symbolAt("visits :");
    ASSERT_TRUE(visits);
    EXPECT_EQ(visits->kind, Kind::Field);

    const auto* reset = c.symbolAt("reset();");
    ASSERT_TRUE(reset);
    EXPECT_EQ(reset->kind, Kind::Method);

    // The handlers are occurrences with their own spelling.
    const auto handler = c.model().symbolAt(0, c.at("onOpened", 3));
    ASSERT_TRUE(handler);
    EXPECT_EQ(handler->spelling, Spelling::Handler);
    EXPECT_EQ(handler->written("closed"), "onClosed");
    const auto changed = c.model().symbolAt(0, c.at("onTitleChanged", 3));
    ASSERT_TRUE(changed);
    EXPECT_EQ(changed->spelling, Spelling::ChangeHandler);
    EXPECT_EQ(changed->written("name"), "onNameChanged");
}

TEST(SemanticComponentTests, ObjectsByTheirId)
{
    const auto c = compile(CARD);
    const auto* caption = c.symbolAt("caption;");
    ASSERT_TRUE(caption);
    EXPECT_EQ(caption->kind, Kind::Object);
    EXPECT_EQ(caption->type->toString(), "ui::Text");
    EXPECT_FALSE(caption->inferred);
    EXPECT_EQ(c.references(*caption).size(), 2u);
    EXPECT_EQ(c.model().definition(0, c.at("caption.text"))->start, c.at("caption;"));

    // In a repeater: a constant of the function that makes the objects.
    const auto* each = c.symbolAt("each;");
    ASSERT_TRUE(each);
    EXPECT_EQ(each->kind, Kind::Object);
    EXPECT_EQ(each->type->toString(), "Card");
    EXPECT_FALSE(each->inferred);
    EXPECT_EQ(c.references(*each).size(), 2u);

    // The parameters of the handlers, also of a signal with several values.
    const auto* which = c.symbolAt("which");
    ASSERT_TRUE(which);
    EXPECT_EQ(which->kind, Kind::Parameter);
    EXPECT_EQ(which->type->toString(), "string");
    EXPECT_FALSE(which->inferred);
    EXPECT_EQ(c.symbolAt("x) {")->kind, Kind::Parameter);
}

TEST(SemanticComponentTests, TheContainerIsAReference)
{
    const auto c =
        compile("import ui;\n#[container(content)]\ncomponent Panel : ui::Item {\n    ui::Item { id: content; }\n}\n");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto* content = c.symbolAt("content)");
    ASSERT_TRUE(content);
    EXPECT_EQ(content->kind, Kind::Object);
    EXPECT_EQ(c.references(*content).size(), 2u);
}

TEST(SemanticComponentTests, MembersOfTheHost)
{
    const auto c = compile(CARD);
    // `width: 160.0;`, without an object before it.
    auto member = c.model().memberAt(0, c.at("width:", 2));
    ASSERT_TRUE(member);
    EXPECT_EQ(member->kind, SemanticModel::Member::Kind::Property);
    EXPECT_EQ(member->name, "width");
    EXPECT_EQ(member->type->toString(), "real");
    member = c.model().memberAt(0, c.at("onClicked", 2));
    ASSERT_TRUE(member);
    EXPECT_EQ(member->kind, SemanticModel::Member::Kind::Method);
    EXPECT_EQ(c.model().typeAt(0, c.at("self.reset", 1))->toString(), "Card");

    const auto changes = compile("import ui;\ncomponent A : ui::Item {\n    onWidthChanged(w) { }\n}\n");
    member = changes.model().memberAt(0, changes.at("onWidthChanged", 4));
    ASSERT_TRUE(member);
    EXPECT_EQ(member->name, "width");
}

TEST(SemanticComponentTests, VisibleNames)
{
    // In a handler: its parameters, the members of the component, then the names of the file; not the hidden ones.
    auto names = compile(R"IKUI(import ui;
const limit = 3;
component Card : ui::Item {
    property clicks : int = 0;
    ui::Text { id: caption; }
    ui::Area { onClicked(x) { | } }
    fun reset() { }
})IKUI")
                     .visible();
    for (const auto* name : {"x", "clicks", "caption", "reset", "limit", "Card", "ui"}) {
        EXPECT_TRUE(contains(names, name)) << name;
    }

    EXPECT_FALSE(contains(names, "init"));
    EXPECT_FALSE(contains(names, "_2"));
    EXPECT_LT(std::find(names.begin(), names.end(), "x"), std::find(names.begin(), names.end(), "clicks"));
    EXPECT_LT(std::find(names.begin(), names.end(), "clicks"), std::find(names.begin(), names.end(), "limit"));

    // In a repeater: its variables and its objects, also before their declaration; each branch has its own.
    names = compile(R"IKUI(import ui;
component A : ui::Item {
    for (i, name in ["a"]) { ui::Text { text: |name; } ui::Text { id: second; } }
    if (true) ui::Text { id: yes; } else ui::Text { id: no; }
})IKUI")
                .visible();
    for (const auto* name : {"i", "name", "second"}) {
        EXPECT_TRUE(contains(names, name)) << name;
    }

    EXPECT_FALSE(contains(names, "yes"));
    names = compile(R"IKUI(import ui;
component A : ui::Item {
    if (true) ui::Text { id: yes; } else ui::Text { id: no; text: |"a"; }
})IKUI")
                .visible();
    EXPECT_TRUE(contains(names, "no"));
    EXPECT_FALSE(contains(names, "yes"));
    EXPECT_FALSE(contains(names, "_index"));
    // Outside of the component its members are not visible.
    names = compile("import ui;\ncomponent A : ui::Item {\n    property p : int = 0;\n}\nconst q = |1;\n").visible();
    EXPECT_TRUE(contains(names, "A"));
    EXPECT_FALSE(contains(names, "p"));
}

TEST(SemanticComponentTests, WhereAMemberCanBeWritten)
{
    const std::string head = "import ui;\ncomponent A : ui::Item {\n    ";
    EXPECT_EQ(position(head + "|\n}"), "ui::Item: ");
    EXPECT_EQ(position(head + "wi|\n}"), "ui::Item: wi");
    EXPECT_EQ(position(head + "wi|\n    ui::Text { text: \"a\"; }\n}"), "ui::Item: wi");
    EXPECT_EQ(position(head + "ui::Text { | }\n}"), "ui::Text: ");
    EXPECT_EQ(position(head + "ui::Text { text: \"a\"; he| }\n}"), "ui::Text: he");
    EXPECT_EQ(position(head + "ui::Text { text: \"a\"; } |\n}"), "ui::Item: ");
    EXPECT_EQ(position(head + "box.|\n}"), "ui::Item: box.");
    EXPECT_EQ(position(head + "box.ma|\n    width: 1.0;\n}"), "ui::Item: box.ma");
    EXPECT_EQ(position(head + "box.m|argin: 1.0;\n}"), "ui::Item: box.m");
    EXPECT_EQ(position(head + "// a comment\n    |\n}"), "ui::Item: ");
    EXPECT_EQ(position(head + "onWidthChanged { } |\n}"), "ui::Item: ");
    EXPECT_EQ(position(head + "ui::Text {\n        |"), "ui::Text: ");
    // Only objects after a repeater or a condition, and in their braces.
    EXPECT_EQ(position(head + "for (x in [1]) |\n}"), "ui::Item: !");
    EXPECT_EQ(position(head + "for (x in [1]) { | }\n}"), "ui::Item: !");
    EXPECT_EQ(position(head + "for (x in [1]) { ui::Text { | } }\n}"), "ui::Text: ");
    EXPECT_EQ(position(head + "if (true) ui::Text { } else |\n}"), "ui::Item: !");
    EXPECT_EQ(position(head + "if (true) { ui::Text { } }\n    |\n}"), "ui::Item: ");
    EXPECT_EQ(position(head + "ui::|\n}"), "ui::Item: !");
    EXPECT_EQ(position(head + "width: 1.0; ui::Te|\n}"), "ui::Item: Te!");
    // Not in the values, in the code, in the comments and outside.
    EXPECT_EQ(position(head + "width: |\n}"), "");
    EXPECT_EQ(position(head + "width: 1|.0;\n}"), "");
    EXPECT_EQ(position(head + "width: 1.0 + |;\n}"), "");
    EXPECT_EQ(position(head + "onWidthChanged { | }\n}"), "");
    EXPECT_EQ(position(head + "onWidthChanged(w) { | }\n}"), "");
    EXPECT_EQ(position(head + "onWidthChanged(w) { const a = 1; | }\n}"), "");
    EXPECT_EQ(position(head + "fun f() { const a = 1; | }\n}"), "");
    EXPECT_EQ(position(head + "property p : |int = 1;\n}"), "");
    EXPECT_EQ(position(head + "for (x in |[1]) ui::Text { }\n}"), "");
    EXPECT_EQ(position(head + "if (tr|ue) ui::Text { }\n}"), "");
    EXPECT_EQ(position(head + "// a com|ment\n}"), "");
    EXPECT_EQ(position(head + "\n}\n|"), "");
    EXPECT_EQ(position(head + "width: ui::|\n}"), "");
}

TEST(SemanticComponentTests, TypeOfTheValueBeingWritten)
{
    const auto type = [](const std::string& member) {
        const auto c =
            compile("import ui;\ncomponent A : ui::Item {\n    property p : bool = true;\n    " + member + "\n}");
        const auto found = c.model().assignedTypeAt(0, c.point);
        return found ? found->toString() : std::string();
    };
    EXPECT_EQ(type("width: |"), "real");
    EXPECT_EQ(type("width: 1.0|;"), "real");
    EXPECT_EQ(type("ui::Text { text: | }"), "string");
    EXPECT_EQ(type("box.margin: |;"), "real");
    EXPECT_EQ(type("A { p: |; }"), "bool");
    EXPECT_EQ(type("width: 1.0; |"), "");
    EXPECT_EQ(type("wi|dth: 1.0;"), "");
    EXPECT_EQ(type("nothing: |;"), "");
}

// DU15: every node of the tree and where it is written.
TEST(SemanticComponentTests, ElementsOfAView)
{
    // U23: the element and the index of the `for` of a view are what they hold, not the objects that hold them.
    const auto compiled = compile(R"(
import ui;

class Task {
    public const title : string;
    fun init(title : string) { this.title = title; }
}

component Main : ui::Item {
    property tasks : list<Task> = [Task("a")];
    ui::View {
        for (index, task in tasks) ui::Text { text: $"{index} {task.title}"; onTextChanged(t) { task; ui::settle(); } }
    }
}
)");
    const auto* task = compiled.symbolAt("task in");
    ASSERT_NE(task, nullptr);
    EXPECT_EQ(task->type->toString(), "Task");
    EXPECT_EQ(compiled.references(*task), (std::vector<std::string>{"task", "task", "task"}));
    const auto* index = compiled.symbolAt("index, task");
    ASSERT_NE(index, nullptr);
    EXPECT_EQ(index->type->toString(), "int");
    EXPECT_EQ(compiled.model().typeAt(0, compiled.at("task.title"))->toString(), "Task");
    const auto members = compile(std::string(compiled.text).replace(std::size_t(compiled.at("task;")), 5, "task.|;"));
    const auto offered = members.model().membersAt(0, members.point);
    ASSERT_TRUE(offered);
    EXPECT_TRUE(
        std::any_of(offered->begin(), offered->end(), [](const auto& member) { return member.name == "title"; }));
}

TEST(SemanticComponentTests, TheTreeOfTheObjects)
{
    const auto c = compile(R"IKUI(import ui;
component A : ui::Item {
    property p : int = 1;
    width: 160.0;
    ui::Text { id: a; text: $"{p}"; box.margin: -2.0; }
    onWidthChanged(w) { p = 2; }
    for (x in [1]) { ui::Text { } ui::Text { id: b; } }
    if (p > 1) ui::Area { } else ui::Text { }
}
)IKUI");
    ASSERT_TRUE(c.compilation.succeeded());
    const auto components = c.model().components(0);
    ASSERT_EQ(components.size(), 1u);
    const auto& tree = *components.front();
    EXPECT_EQ(tree.name, "A");
    ASSERT_TRUE(tree.symbol);
    EXPECT_EQ(c.model().symbol(*tree.symbol).name, "A");
    ASSERT_EQ(tree.objects.size(), 6u);

    const auto& root = tree.objects[0];
    EXPECT_EQ(root.className, "ui::Item");
    EXPECT_EQ(root.type->toString(), "A");
    EXPECT_FALSE(root.parent);
    EXPECT_EQ(c.slice(root.body).front(), '\n');
    ASSERT_EQ(root.members.size(), 6u);
    EXPECT_EQ(root.members[0].kind, TreeKind::Declaration);
    EXPECT_EQ(c.slice(root.members[0].range), "property p : int = 1;");
    EXPECT_EQ(root.members[1].kind, TreeKind::Property);
    EXPECT_TRUE(root.members[1].isLiteral);
    EXPECT_EQ(c.slice(*root.members[1].value), "160.0");
    EXPECT_EQ(root.members[2].kind, TreeKind::Object);
    EXPECT_EQ(root.members[2].object, 1u);
    EXPECT_EQ(root.members[3].kind, TreeKind::Handler);
    EXPECT_EQ(c.slice(*root.members[3].value), "{ p = 2; }");
    EXPECT_EQ(root.members[4].kind, TreeKind::Repeat);
    EXPECT_EQ(c.slice(*root.members[4].value), "[1]");
    ASSERT_EQ(root.members[4].blocks.size(), 1u);
    EXPECT_TRUE(root.members[4].blocks[0].braces);
    EXPECT_EQ(c.slice(root.members[4].blocks[0].range), "{ ui::Text { } ui::Text { id: b; } }");
    EXPECT_EQ(root.members[4].blocks[0].members.size(), 2u);
    EXPECT_EQ(root.members[5].kind, TreeKind::Condition);
    ASSERT_EQ(root.members[5].blocks.size(), 2u);
    EXPECT_EQ(c.slice(*root.members[5].blocks[0].condition), "p > 1");
    EXPECT_FALSE(root.members[5].blocks[1].condition);

    const auto& text = tree.objects[1];
    EXPECT_EQ(text.id, "a");
    EXPECT_EQ(text.type->toString(), "ui::Text");
    EXPECT_EQ(text.parent, 0u);
    EXPECT_EQ(c.slice(text.body), " id: a; text: $\"{p}\"; box.margin: -2.0; ");
    ASSERT_EQ(text.members.size(), 3u);
    EXPECT_FALSE(text.members[1].isLiteral);
    EXPECT_EQ(text.members[2].name, "box.margin");
    EXPECT_TRUE(text.members[2].isLiteral);
    EXPECT_EQ(c.slice(text.members[2].range), "box.margin: -2.0;");
}

TEST(SemanticComponentTests, IncompleteCodeKeepsTheRest)
{
    // A name alone on its line does not take the next members with it.
    const auto c = compile(R"IKUI(import ui;
component A : ui::Item {
    wid
    height: 3.0;
    anchors.
    ui::Text { id: a; text }
    foo bar baz
    ui::Text { id: b; }
}
)IKUI");
    EXPECT_FALSE(c.compilation.succeeded());
    const auto components = c.model().components(0);
    ASSERT_EQ(components.size(), 1u);
    ASSERT_EQ(components.front()->objects.size(), 3u);
    EXPECT_EQ(components.front()->objects[1].id, "a");
    EXPECT_EQ(components.front()->objects[2].id, "b");
    EXPECT_EQ(components.front()->objects[0].members[0].name, "height");
}

TEST(SemanticComponentTests, Outline)
{
    const auto c = compile(CARD);
    const auto symbols = c.model().documentSymbols(0);
    ASSERT_EQ(symbols.size(), 2u);
    const auto& card = symbols[0];
    EXPECT_EQ(card.name, "Card");
    EXPECT_EQ(card.detail, "ui::Item");
    std::vector<std::string> names;

    for (const auto& child : card.children) {
        names.push_back(child.name + " " + child.detail);
    }

    EXPECT_EQ(names,
              (std::vector<std::string>{"title string",
                                        "clicks int",
                                        "opened (int, string) -> none",
                                        "visits int",
                                        "caption ui::Text",
                                        "ui::Area ",
                                        "reset () -> none"}));
    // The objects of a repeater are there too.
    ASSERT_EQ(symbols[1].children.size(), 3u);
    EXPECT_EQ(symbols[1].children[2].name, "each");
}

// A compiled library of components (`ikizamac --lib`): its documentation and the names of the values of its signals are in
// the file, for the programs that import it.
TEST(SemanticComponentTests, ComponentsOfACompiledLibrary)
{
    const auto& natives = ikizama::tests::componentsRegistry();
    const MemoryModuleLoader loader;
    const auto library = [&](bool debugInfo) {
        CompilationOptions options;
        options.natives = &natives;
        options.libraryName = "cards";
        const auto compilation = compileProgram("cards.ikui",
                                                "cards.ikui",
                                                R"IKUI(import ui;
// What a card shows.
export component Card : ui::Item {
    // Its title.
    property title : string = "";
    // Somebody opened it.
    signal opened(times : int, name : string);
    // Starts again.
    fun reset() { }
}
// Where it goes.
export enum Place {
    // On the left.
    Start,
    End
}
// The width of a card.
export const WIDTH = 3;
)IKUI",
                                                loader,
                                                options);
        EXPECT_TRUE(compilation.succeeded());
        BytecodeWriter::Options write;
        write.debugInfo = debugInfo;
        write.sourceName = "cards.ikui";
        write.library = LibraryInfo{"cards", "1.0"};
        return BytecodeWriter(write).write(*compilation.script);
    };
    const auto documentation = [&](bool debugInfo) {
        MemoryLibraryLoader libraries(&natives);
        libraries.add("cards", library(debugInfo));
        CompilationOptions options;
        options.semanticModel = true;
        options.natives = &natives;
        options.libraries = &libraries;
        const std::string text =
            "import ui;\nimport cards;\ncomponent A : ui::Item {\n    cards::Card { title: \"a\"; "
            "onOpened(n, which) { io(n, which); } onCompleted { self.reset(); } }\n}\n"
            "fun io(_a : int, _b : string) { const _c = cards::WIDTH; const _d = cards::Place::Start; }\n";
        Compiled c{compileProgram("main.ikui", "main.ikui", text, loader, options), text, -1};
        EXPECT_TRUE(c.compilation.succeeded());
        std::vector<std::string> result;
        result.push_back(c.symbolAt("Card {")->documentation);
        result.push_back(c.model().memberAt(0, c.at("title:", 1))->documentation);
        const auto signal = c.model().memberAt(0, c.at("onOpened", 3));
        EXPECT_EQ(signal->kind, SemanticModel::Member::Kind::Signal);
        EXPECT_EQ(signal->parameters, (std::vector<std::string>{"times", "name"}));
        result.push_back(signal->documentation);
        result.push_back(c.symbolAt("reset()")->documentation);
        result.push_back(c.symbolAt("WIDTH")->documentation);
        result.push_back(c.symbolAt("Place::")->documentation);
        result.push_back(c.symbolAt("Start;")->documentation);
        return result;
    };
    EXPECT_EQ(documentation(true),
              (std::vector<std::string>{"What a card shows.",
                                        "Its title.",
                                        "Somebody opened it.",
                                        "Starts again.",
                                        "The width of a card.",
                                        "Where it goes.",
                                        "On the left."}));
    // `--no-debug-info`.
    EXPECT_EQ(documentation(false), std::vector<std::string>(7));
}
