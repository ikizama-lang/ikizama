// T78c: classes of the scripts that extend a class of the host: the instance holds the data of the host (made by the
// constructor of the host in `super.init(...)`) and the fields of the script; the host calls the methods that the
// script overrides; `super.m()` runs the method of the host.

#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/tests/global/runner.h>

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/vm/linker.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>

#include <sstream>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;
using namespace ::ikizama::tests;

namespace {

const Type INT{VariableType::Int};
const Type STRING{VariableType::String};
const Type BOOL{VariableType::Bool};

// The items alive (made by a constructor of the host, not finalized yet).
int g_itemsAlive = 0;

struct ItemData
{
    RawString name;
    ikiint64_t width = 0;
    ikiint64_t height = 0;

    ItemData()
    {
        ++g_itemsAlive;
    }
    ItemData(const ItemData&) = delete;
    ItemData& operator=(const ItemData&) = delete;
    ~ItemData()
    {
        --g_itemsAlive;
    }
};

struct PointData
{
    ikiint64_t x = 0;
    ikiint64_t y = 0;
};

Constant integer(ikiint64_t value)
{
    GarbageObjectsListType unused;
    return createConstant(value, unused);
}

Constant boolean(bool value)
{
    GarbageObjectsListType unused;
    return createConstant(static_cast<ikibool_t>(value), unused);
}

RawString text(const Constant& c)
{
    return *c.p.data.as.ikiObject->toRawStringPtr();
}

ItemData& item(const Constant& c)
{
    auto* data = hostData<ItemData>(c);

    if (!data) {
        throw NativeError("E0508", "not an item");
    }

    return *data;
}

// The module `ui`:
// - `Item(name : string = "item")` with the property `width`, the read-only `name`, the overridable methods
//   `describe() : string` and `paint(times : int) : string`, the method `render() : string` (not overridable) that
//   calls `describe` through NativeContext::callMethod(), `tag() : string` (not overridable);
// - `Rectangle(width, height) : Item`, which redefines `describe`;
// - `Model<T>()`, with the overridable `label(value : T) : string` and `show(value : T) : string`, which calls it;
// - `Point(x, y)`, `key` and `printable` (equals, hash, toString);
// - `Panel`, without constructor;
// - `ui::describeAll(items : list<Item>) : string` and `ui::paintTwice(item : Item) : string`, which call the methods.
const NativeRegistry& uiRegistry()
{
    static NativeRegistry registry;
    static const bool initialized = [] {
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        auto& ui = registry.module("ui");
        auto& itemClass = ui.addClass("Item");
        itemClass
            .constructor({STRING},
                         [&itemClass](NativeContext& context, std::span<const Constant> args) {
                             auto data = std::make_shared<ItemData>();
                             data->name = text(args[0]);
                             return context.makeInstance(itemClass, data);
                         },
                         {{"name", Variant(RawString("item"))}})
            .property(
                "width",
                INT,
                [](NativeContext&, std::span<const Constant> args) { return integer(item(args[0]).width); },
                [](NativeContext&, std::span<const Constant> args) {
                    item(args[0]).width = args[1].p.data.as.ikiInt64;
                    return createConstant();
                })
            .property("name",
                      STRING,
                      [](NativeContext& context, std::span<const Constant> args) {
                          return context.makeString(item(args[0]).name);
                      })
            .method("describe",
                    Type::function({}, STRING),
                    [](NativeContext& context, std::span<const Constant> args) {
                        return context.makeString("item " + item(args[0]).name);
                    })
            .method("paint",
                    Type::function({INT}, STRING),
                    [](NativeContext& context, std::span<const Constant> args) {
                        return context.makeString("painted " + item(args[0]).name + " " +
                                                  std::to_string(args[1].p.data.as.ikiInt64));
                    })
            .method("render",
                    Type::function({}, STRING),
                    [](NativeContext& context, std::span<const Constant> args) {
                        const auto described = context.callMethod(args[0], "describe", {});
                        return context.makeString("<" + text(described) + ">");
                    })
            .method("tag",
                    Type::function({}, STRING),
                    [](NativeContext& context, std::span<const Constant> args) {
                        return context.makeString("#" + item(args[0]).name);
                    })
            .overridable({"describe", "paint"});

        auto& rectangle = ui.addClass("Rectangle");
        rectangle.base(itemClass)
            .constructor({INT, INT},
                         [&rectangle](NativeContext& context, std::span<const Constant> args) {
                             auto data = std::make_shared<ItemData>();
                             data->name = "rect";
                             data->width = args[0].p.data.as.ikiInt64;
                             data->height = args[1].p.data.as.ikiInt64;
                             return context.makeInstance(rectangle, data);
                         })
            .method("describe", Type::function({}, STRING), [](NativeContext& context, std::span<const Constant> args) {
                const auto& data = item(args[0]);
                return context.makeString("rectangle " + std::to_string(data.width) + "x" +
                                          std::to_string(data.height));
            });

        const auto T = Type::typeParameter("T", "T");
        auto& model = ui.addClass("Model");
        model.typeParameters({T})
            .constructor({},
                         [&model](NativeContext& context, std::span<const Constant>) {
                             return context.makeInstance(model, std::make_shared<int>(0));
                         })
            .method("label",
                    Type::function({T}, STRING),
                    [](NativeContext& context, std::span<const Constant>) { return context.makeString("?"); })
            .method("show",
                    Type::function({T}, STRING),
                    [](NativeContext& context, std::span<const Constant> args) {
                        const auto label = context.callMethod(args[0], "label", args.subspan(1));
                        return context.makeString("[" + text(label) + "]");
                    })
            .overridable({"label"});

        auto& point = ui.addClass("Point");
        const auto pointOf = [](const Constant& c) -> PointData& {
            return *hostData<PointData>(c);
        };
        point
            .constructor({INT, INT},
                         [&point](NativeContext& context, std::span<const Constant> args) {
                             auto data = std::make_shared<PointData>();
                             data->x = args[0].p.data.as.ikiInt64;
                             data->y = args[1].p.data.as.ikiInt64;
                             return context.makeInstance(point, data);
                         })
            .property("x", INT, [pointOf](NativeContext&, auto args) { return integer(pointOf(args[0]).x); })
            .method("equals",
                    Type::function({point.type()}, BOOL),
                    [pointOf](NativeContext&, std::span<const Constant> args) {
                        return boolean(pointOf(args[0]).x == pointOf(args[1]).x &&
                                       pointOf(args[0]).y == pointOf(args[1]).y);
                    })
            .method("hash",
                    Type::function({}, INT),
                    [pointOf](NativeContext&, std::span<const Constant> args) {
                        return integer(pointOf(args[0]).x * 31 + pointOf(args[0]).y);
                    })
            .method("toString",
                    Type::function({}, STRING),
                    [pointOf](NativeContext& context, std::span<const Constant> args) {
                        return context.makeString("(" + std::to_string(pointOf(args[0]).x) + ", " +
                                                  std::to_string(pointOf(args[0]).y) + ")");
                    })
            .implements(TypeConstraint::Key)
            .implements(TypeConstraint::Printable);

        ui.addClass("Panel").method(
            "size", Type::function({}, INT), [](NativeContext&, std::span<const Constant>) { return integer(0); });

        ui.add("describeAll",
               Type::function({Type::list(itemClass.type())}, STRING),
               [](NativeContext& context, std::span<const Constant> args) {
                   RawString result;
                   const auto* list = static_cast<const ListObject*>(args[0].p.data.as.ikiObject);
                   const auto items = list->items();

                   for (const auto& element : items) {
                       result += (result.empty() ? "" : ", ") + text(context.callMethod(element, "describe", {}));
                   }

                   return context.makeString(result);
               });
        ui.add("paintTwice",
               Type::function({itemClass.type()}, STRING),
               [](NativeContext& context, std::span<const Constant> args) {
                   const auto two = integer(2);
                   return context.makeString(text(context.callMethod(args[0], "paint", std::span(&two, 1))) + "; " +
                                             item(args[0]).name);
               });
        return true;
    }();
    std::ignore = initialized;
    return registry;
}

RunResult run(const std::string& source, bool gcStress = false)
{
    RunOptions options;
    options.natives = &uiRegistry();
    options.gcStress = gcStress;
    options.roundTrip = true;
    return runSource(UnicodeString::fromUTF8(source), options);
}

void expectOutput(const std::string& source, const std::string& output)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run(source, gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output, output) << (gcStress ? "with GC stress" : "");
    }
}

void expectError(const std::string& source, const std::string& code, const std::string& message = {})
{
    const auto result = run(source);
    ASSERT_TRUE(result.error.has_value()) << "expected " << code;
    EXPECT_EQ(result.error->code, code) << result.diagnostics;

    if (!message.empty()) {
        EXPECT_NE(result.error->message.find(message), std::string::npos) << result.error->message;
    }
}

} // namespace

TEST(HostSubclassTests, fieldsMethodsAndTheMembersOfTheHost)
{
    expectOutput(R"src(
import io;
import ui;

class Counter : ui::Item {
    public var count : int;

    fun init(name : string, start : int) {
        super.init(name);
        this.count = start;
        this.width = 10;
    }

    fun increment() : int {
        this.count += 1;
        this.width += this.count;
        return this.count;
    }
}

const c = Counter("c", 5);
c.increment();
io::println($"{c.count} {c.width} {c.name} {c.describe()} {c.tag()} {c.render()}");
// The host sees it as an item.
const item : ui::Item = c;
item.width = 3;
io::println($"{c.width} {ui::describeAll([c, ui::Item("plain")])}");
)src",
                 "6 16 c item c #c <item c>\n3 item c, item plain\n");
}

TEST(HostSubclassTests, theImplicitInitTakesTheParametersOfTheHost)
{
    expectOutput(R"src(
import io;
import ui;

class Plain : ui::Item {
}

class Sized : ui::Rectangle {
    public var label : string = "sized";
    fun area() : int { return this.width * 2; }
}

io::println($"{Plain("p").name} {Plain().name} {Plain(name: "n").name}");
const s = Sized(3, 4);
io::println($"{s.describe()} {s.area()} {s.label}");
)src",
                 "p item n\nrectangle 3x4 6 sized\n");
}

TEST(HostSubclassTests, overridesAreCalledByTheHost)
{
    expectOutput(R"src(
import io;
import ui;

class Button : ui::Item {
    var clicks : int = 0;
    fun init() {
        super.init("button");
    }
    override fun describe() : string {
        this.clicks += 1;
        return $"button ({super.describe()}, {this.clicks})";
    }
    override fun paint(times : int) : string {
        return "button x" + times.toString();
    }
}

class RoundButton : Button {
    override fun describe() : string {
        return "round " + super.describe();
    }
}

const b = Button();
io::println(b.describe());
io::println(b.render());
const items : list<ui::Item> = [b, RoundButton(), ui::Item("i"), ui::Rectangle(1, 2)];
for (it in items) {
    io::println(it.describe());
}
io::println(ui::describeAll(items));
io::println(ui::paintTwice(b));
io::println(ui::paintTwice(ui::Item("x")));
// A method of the host as a value runs the override too.
const f = items[1].describe;
io::println(f());
)src",
                 "button (item button, 1)\n<button (item button, 2)>\nbutton (item button, 3)\nround button (item "
                 "button, 1)\nitem i\nrectangle 1x2\nbutton (item button, 4), round button (item button, 2), item i, "
                 "rectangle 1x2\nbutton x2; button\npainted x 2; x\nround button (item button, 3)\n");
}

TEST(HostSubclassTests, extendingASubclassOfTheHost)
{
    expectOutput(R"src(
import io;
import ui;

class Framed : ui::Rectangle {
    override fun describe() : string {
        return "framed " + super.describe();
    }
}

const f = Framed(2, 3);
const item : ui::Item = f;
io::println(item.describe());
io::println(item.render());
io::println(ui::describeAll([f]));
)src",
                 "framed rectangle 2x3\n<framed rectangle 2x3>\nframed rectangle 2x3\n");
}

TEST(HostSubclassTests, isAndMatch)
{
    expectOutput(R"src(
import io;
import ui;

class Button : ui::Item {
    fun press() : string { return "pressed " + this.name; }
}

fun kind(it : ui::Item) : string {
    if (it is Button) {
        return it.press();
    }
    return match (it) {
        r : ui::Rectangle => "rectangle " + r.width.toString(),
        _ => "item",
    };
}

io::println(kind(Button("b")));
io::println(kind(ui::Rectangle(4, 1)));
io::println(kind(ui::Item()));
const both : Button | ui::Rectangle = Button("u");
io::println(both is Button);
)src",
                 "pressed b\nrectangle 4\nitem\ntrue\n");
}

TEST(HostSubclassTests, aGenericBase)
{
    expectOutput(R"src(
import io;
import ui;

class Labels : ui::Model<int> {
    var prefix : string;
    fun init(prefix : string) {
        super.init();
        this.prefix = prefix;
    }
    override fun label(value : int) : string {
        return this.prefix + value.toString();
    }
}

class Names<T> : ui::Model<T> {
}

const l = Labels("n");
io::println(l.show(4));
io::println(l.label(5));
io::println(Names<string>().show("x"));
const m : ui::Model<int> = l;
io::println(m.show(6));
)src",
                 "[n4]\nn5\n[?]\n[n6]\n");
}

TEST(HostSubclassTests, theContractsOfTheHost)
{
    expectOutput(R"src(
import io;
import ui;

class Named : ui::Point {
    var label : string;
    fun init(x : int, y : int, label : string) {
        super.init(x, y);
        this.label = label;
    }
}

#[derive(equatable, printable)]
class Tagged : ui::Point {
    const tag : string;
    fun init(tag : string) {
        super.init(1, 2);
        this.tag = tag;
    }
}

const a = Named(1, 2, "a");
const b = Named(1, 2, "b");
io::println($"{a == b} {a == Named(2, 2, "c")} {a}");
const counts = {a: 1};
io::println(counts.get(b, 0));
io::println($"{Tagged("t") == Tagged("t")} {Tagged("t") == Tagged("u")} {Tagged("t")}");
)src",
                 "true false (1, 2)\n1\ntrue false Tagged($host: (1, 2), tag: \"t\")\n");
}

TEST(HostSubclassTests, theDataOfTheHostIsFinalized)
{
    for (const bool gcStress : {false, true}) {
        const auto before = g_itemsAlive;
        {
            const auto result = run(R"src(
import ui;

class Leaf : ui::Item {
    public var next : Leaf? = none;
}

var last : Leaf? = none;
for (var i = 0; i < 50; i += 1) {
    const leaf = Leaf("leaf");
    leaf.next = last;
    if (i % 10 == 0) {
        last = leaf;
    }
}
)src",
                                    gcStress);
            ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        }
        EXPECT_EQ(g_itemsAlive, before);
    }
}

TEST(HostSubclassTests, superInitIsRequiredWithParameters)
{
    expectError(R"src(
import ui;
class Sized : ui::Rectangle {
    fun init() {
    }
}
)src",
                "E0241",
                "does not call the constructor of `ui::Rectangle`");
    expectError(R"src(
import ui;
class Sized : ui::Rectangle {
    fun init() {
        super.init("wide", 2);
    }
}
)src",
                "E0300");
}

TEST(HostSubclassTests, onlyTheOverridableMethodsAreOverridden)
{
    expectError(R"src(
import ui;
class Mine : ui::Item {
    override fun tag() : string { return "mine"; }
}
)src",
                "E0252",
                "the method `tag` of `ui::Item` cannot be overridden");
    expectError(R"src(
import ui;
class Mine : ui::Item {
    fun describe() : string { return "mine"; }
}
)src",
                "E0232");
    expectError(R"src(
import ui;
class Mine : ui::Item {
    override fun describe(n : int) : string { return "mine"; }
}
)src",
                "E0234");
    expectError(R"src(
import ui;
class Mine : ui::Item {
    private override fun describe() : string { return "mine"; }
}
)src",
                "E0234");
    expectError(R"src(
import ui;
class Mine : ui::Item {
    var width : int = 3;
}
)src",
                "E0235",
                "the field `width` of `Mine` has the name of a member of `ui::Item`");
    expectError(R"src(
import ui;
class Mine : ui::Item {
    fun name() : string { return "mine"; }
}
)src",
                "E0235");
    expectError(R"src(
import ui;
class Mine : ui::Item {
    override fun describ() : string { return "mine"; }
}
)src",
                "E0233");
}

TEST(HostSubclassTests, superOnTheMembersOfTheHost)
{
    expectError(R"src(
import ui;
class Mine : ui::Item {
    fun w() : int { return super.width; }
}
)src",
                "E0240");
}

TEST(HostSubclassTests, aClassOfTheHostWithoutConstructorCannotBeExtended)
{
    expectError(R"src(
import ui;
class Mine : ui::Panel {
}
)src",
                "E0230",
                "cannot extend `ui::Panel`");
}

TEST(HostSubclassTests, derivedConstraintsNeedTheClassOfTheHost)
{
    expectError(R"src(
import ui;
#[derive(ordered)]
class Mine : ui::Item {
}
)src",
                "E0249",
                "its class of the host `ui::Item` is not ordered");
}

TEST(HostSubclassTests, theInstanceIsUsedOnlyAfterSuperInit)
{
    // The instance reaches the host only after its `super.init(...)` (T34: `this` is not used before it).
    expectError(R"src(
import ui;
class Early : ui::Item {
    var painted : string;
    fun init() {
        this.painted = ui::paintTwice(this);
        super.init("early");
    }
}
Early();
)src",
                "E0241",
                "`super.init(...)` must come before the other statements of `init`");
}

TEST(HostSubclassTests, semanticModel)
{
    const std::string text = R"src(import ui;
class Button : ui::Item {
    public var clicks : int = 0;
    override fun describe() : string { return "b"; }
}
const b = Button();
b.width;
)src";
    ::ikizama::core::compiler::CompilationOptions options;
    options.semanticModel = true;
    options.natives = &uiRegistry();
    const auto compilation = ::ikizama::core::compiler::compileSource(UnicodeString::fromUTF8(text), options);
    ASSERT_TRUE(compilation.model);
    // After `b.`: its fields and methods, and the members of the class of the host (`describe` once).
    const auto members = compilation.model->membersAt(0, static_cast<int32_t>(text.find("b.width")) + 2);
    ASSERT_TRUE(members.has_value());
    std::vector<std::string> names;

    for (const auto& member : *members) {
        names.push_back(member.name);
    }

    for (const auto* expected : {"clicks", "describe", "width", "name", "render", "paint"}) {
        EXPECT_NE(std::find(names.begin(), names.end(), expected), names.end()) << expected;
    }

    EXPECT_EQ(std::count(names.begin(), names.end(), "describe"), 1);
    EXPECT_EQ(std::find(names.begin(), names.end(), "$host"), names.end());
}

TEST(HostSubclassTests, aCompiledLibraryExportsASubclass)
{
    using namespace ::ikizama::core::compiler;
    using namespace ::ikizama::core::vm;
    const auto errorsOf = [](const Compilation& compilation) {
        std::string text;

        for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
            text += diagnostic.code + " " + diagnostic.message + "\n";
        }

        return text;
    };
    CompilationOptions libraryOptions;
    libraryOptions.natives = &uiRegistry();
    libraryOptions.libraryName = "widgets";
    const auto library = compileProgram("widgets.iki",
                                        "widgets.iki",
                                        R"src(
import ui;
export class Button : ui::Item {
    public var clicks : int = 0;
    fun init(name : string) {
        super.init(name);
    }
    override fun describe() : string {
        return "button " + super.describe();
    }
    fun click() : int {
        this.clicks += 1;
        return this.clicks;
    }
}
)src",
                                        MemoryModuleLoader{},
                                        libraryOptions);
    ASSERT_TRUE(library.succeeded()) << errorsOf(library);
    MemoryLibraryLoader libraries(&uiRegistry());
    libraries.add("widgets",
                  BytecodeWriter({true, "widgets.iki", {}, LibraryInfo{"widgets", "1.0.0"}}).write(*library.script));

    // The program does not import `ui` itself to use the class.
    CompilationOptions options;
    options.natives = &uiRegistry();
    options.libraries = &libraries;
    const auto program = compileProgram("main.iki",
                                        "main.iki",
                                        R"src(
import io;
import widgets;
class Big : widgets::Button {
    override fun describe() : string {
        return "big " + super.describe();
    }
}
const b = Big("b");
b.click();
io::println($"{b.click()} {b.describe()} {b.render()} {b.width}");
)src",
                                        MemoryModuleLoader{},
                                        options);
    ASSERT_TRUE(program.succeeded()) << errorsOf(program);
    const auto bytes = BytecodeWriter({true, "main.iki", {}}).write(*program.script);

    for (const bool gcStress : {false, true}) {
        const auto read = BytecodeReader(&uiRegistry()).read(bytes);
        std::ostringstream out;
        const auto linked = link(read.script, read.sourceNames, &libraries);
        VirtualMachine vm(out);
        vm.setGcStressMode(gcStress);

        try {
            std::ignore = vm.interpret(linked);
        } catch (const VirtualMachineException& e) {
            std::string text;
            e.toString().toUTF8String(text);
            FAIL() << text;
        }

        EXPECT_EQ(out.str(), "2 big button item b <big button item b> 0\n");
    }
}

TEST(HostSubclassTests, theBytecodeChecksTheClassOfTheHost)
{
    ::ikizama::core::compiler::CompilationOptions options;
    options.natives = &uiRegistry();
    const auto compilation = ::ikizama::core::compiler::compileSource(UnicodeString::fromUTF8(R"src(
import ui;
class Framed : ui::Rectangle {
}
Framed(1, 2);
)src"),
                                                                      options);
    ASSERT_TRUE(compilation.script);
    const auto bytes = BytecodeWriter({}).write(*compilation.script);
    EXPECT_NO_THROW(std::ignore = BytecodeReader(&uiRegistry()).read(bytes));

    // Another version of the module: `Rectangle` without its base.
    NativeRegistry other;
    ::ikizama::core::stdlib::addStandardLibrary(other);
    auto& ui = other.module("ui");
    ui.addClass("Item");
    ui.addClass("Rectangle").constructor({INT, INT}, [](NativeContext&, std::span<const Constant>) {
        return createConstant();
    });

    try {
        std::ignore = BytecodeReader(&other).read(bytes);
        FAIL() << "read with another class of the host";
    } catch (const BytecodeFormatException& e) {
        EXPECT_NE(std::string(e.what()).find("does not extend the class of the host 'ui::Rectangle' as declared"),
                  std::string::npos)
            << e.what();
    }
}
