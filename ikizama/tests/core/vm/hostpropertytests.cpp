// T78a: the classes of the host as a tree of items: properties read and written like fields, a hierarchy of classes of
// the host (subtypes, inherited members, redefinitions by the host), the enums and the attributes of a native module.

#include <ikizama/core/common/native.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/tests/global/runner.h>

#include <ikizama/core/common/bytecode.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;
using namespace ::ikizama::tests;

namespace {

const Type INT{VariableType::Int};
const Type STRING{VariableType::String};

struct ItemData
{
    RawString id;
    ikiint64_t x = 0;
    ikiint64_t width = 0;
    ikiint64_t height = 0;
    RawString text;
    ikiint64_t align = 0;
};

Constant integer(ikiint64_t value)
{
    GarbageObjectsListType unused;
    return createConstant(value, unused);
}

ItemData& item(const Constant& c)
{
    return *hostData<ItemData>(c);
}

// The module `ui`: `Item` (abstract: no constructor) with the properties `x` and `width` and the read-only `id`, the
// method `describe()`; `Rectangle : Item` (`height`, redefines `describe`); `Text : Item` (`text`, redefines the
// property `width`: ten per character).
const NativeRegistry& uiRegistry()
{
    static NativeRegistry registry;
    static const bool initialized = [] {
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        auto& ui = registry.module("ui");
        // T78a: `ui::Align`, with the values written (`Center` is 10).
        const auto& align = ui.addEnum("Align", {{"Start", 0}, {"Center", 10}, {"End", 20}});
        const auto alignType = align.type();
        ui.addEnum("Layer", {"Back", "Front"});
        // `ui::defaultAlign()` returns the int (the compiler gives it its enum); `ui::aligns()` a list made with makeEnum().
        ui.add("defaultAlign", Type::function({}, alignType), [](NativeContext&, std::span<const Constant>) {
            return integer(10);
        });
        ui.add("aligns",
               Type::function({}, Type::list(alignType)),
               [&align](NativeContext& context, std::span<const Constant>) {
                   return context.makeList({context.makeEnum(align, 20), context.makeEnum(align, 0)});
               });
        ui.add("alignName", Type::function({alignType}, STRING), [](NativeContext& context, auto args) {
            return context.makeString(std::to_string(args[0].p.data.as.ikiInt64));
        });
        // T78a: `#[ui::preview(300, height = 200, title = "...", dark = true)]` before a class, a function or a constant.
        using Parameter = NativeAttribute::Parameter;
        ui.attribute({"preview",
                      "Shows the declaration in the preview of the designer.",
                      AttributeTarget::Class | AttributeTarget::Function | AttributeTarget::Constant,
                      {{"width", Parameter::Kind::Int, true, true},
                       {"height", Parameter::Kind::Int},
                       {"scale", Parameter::Kind::Real},
                       {"title", Parameter::Kind::String},
                       {"dark", Parameter::Kind::Bool}}});
        auto& itemClass = ui.addClass("Item");
        itemClass.property(
            "align",
            alignType,
            [](NativeContext&, std::span<const Constant> args) { return integer(item(args[0]).align); },
            [](NativeContext&, std::span<const Constant> args) {
                item(args[0]).align = args[1].p.data.as.ikiInt64;
                return createConstant();
            });
        itemClass
            .property(
                "x",
                INT,
                [](NativeContext&, std::span<const Constant> args) { return integer(item(args[0]).x); },
                [](NativeContext&, std::span<const Constant> args) {
                    item(args[0]).x = args[1].p.data.as.ikiInt64;
                    return createConstant();
                })
            .property(
                "width",
                INT,
                [](NativeContext&, std::span<const Constant> args) { return integer(item(args[0]).width); },
                [](NativeContext&, std::span<const Constant> args) {
                    item(args[0]).width = args[1].p.data.as.ikiInt64;
                    return createConstant();
                },
                "The width, in pixels.")
            .property("id",
                      STRING,
                      [](NativeContext& context, std::span<const Constant> args) {
                          return context.makeString(item(args[0]).id);
                      })
            .method("describe", Type::function({}, STRING), [](NativeContext& context, std::span<const Constant> args) {
                return context.makeString("item " + item(args[0]).id);
            });

        auto& rectangle = ui.addClass("Rectangle");
        rectangle.base(itemClass)
            .constructor({INT, INT},
                         [&rectangle](NativeContext& context, std::span<const Constant> args) {
                             auto data = std::make_shared<ItemData>();
                             data->id = "rect";
                             data->width = args[0].p.data.as.ikiInt64;
                             data->height = args[1].p.data.as.ikiInt64;
                             return context.makeInstance(rectangle, data);
                         })
            .property(
                "height",
                INT,
                [](NativeContext&, std::span<const Constant> args) { return integer(item(args[0]).height); },
                [](NativeContext&, std::span<const Constant> args) {
                    item(args[0]).height = args[1].p.data.as.ikiInt64;
                    return createConstant();
                })
            .method("describe",
                    Type::function({}, STRING),
                    [](NativeContext& context, std::span<const Constant> args) {
                        const auto& data = item(args[0]);
                        return context.makeString("rectangle " + std::to_string(data.width) + "x" +
                                                  std::to_string(data.height));
                    })
            .method("area", Type::function({}, INT), [](NativeContext&, std::span<const Constant> args) {
                return integer(item(args[0]).width * item(args[0]).height);
            });

        auto& text = ui.addClass("Text");
        text.base(itemClass)
            .constructor({STRING},
                         [&text](NativeContext& context, std::span<const Constant> args) {
                             auto data = std::make_shared<ItemData>();
                             data->id = "text";
                             data->text = *args[0].p.data.as.ikiObject->toRawStringPtr();
                             return context.makeInstance(text, data);
                         })
            .property(
                "text",
                STRING,
                [](NativeContext& context, std::span<const Constant> args) {
                    return context.makeString(item(args[0]).text);
                },
                [](NativeContext&, std::span<const Constant> args) {
                    item(args[0]).text = *args[1].p.data.as.ikiObject->toRawStringPtr();
                    return createConstant();
                })
            .property(
                "width",
                INT,
                [](NativeContext&, std::span<const Constant> args) {
                    return integer(static_cast<ikiint64_t>(item(args[0]).text.size()) * 10);
                },
                [](NativeContext&, std::span<const Constant> args) {
                    // A text is as wide as its characters: the width given is ignored.
                    std::ignore = args;
                    return createConstant();
                });

        // `ui::frame(item)`: an item seen by a native function as its base class.
        ui.add("frame", Type::function({itemClass.type()}, STRING), [](NativeContext& context, auto args) {
            return context.makeString("[" + item(args[0]).id + " " + std::to_string(item(args[0]).width) + "]");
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

} // namespace

TEST(HostPropertyTests, readAndWrittenLikeFields)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run(R"(
import io;
import ui;

const r = ui::Rectangle(10, 20);
io::println($"{r.width} {r.height} {r.id}");
r.width = 100;
r.height += 5;
r.x -= 3;
io::println($"{r.width} {r.height} {r.x}");
// An assignment is an expression: its value is the value given.
io::println(r.width = 7);
var total = 0;
for (var i = 0; i < 3; i += 1) {
    r.x += i;
    total += r.x;
}
io::println($"{total} {r.area()}");
r.width;
)",
                                gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output, "10 20 rect\n100 25 -3\n7\n-5 175\n");
        ASSERT_TRUE(result.value.has_value());
        EXPECT_EQ(result.value->toIkiInt64(), 7);
    }
}

TEST(HostPropertyTests, optionalChains)
{
    const auto result = run(R"(
import io;
import ui;

fun find(found : bool) : ui::Rectangle? {
    return if (found) ui::Rectangle(3, 4) else none;
}

const a = find(true);
const b = find(false);
a?.width = 30;
b?.width = 30;
io::println($"{a?.width} {b?.width}");
io::println($"{a?.width ?? 0} {b?.height ?? -1}");
)");
    ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
    EXPECT_EQ(result.output, "30 none\n30 -1\n");
}

TEST(HostPropertyTests, aPropertyOfFunctionTypeIsCalled)
{
    // A property is a value: a method used as a value, kept in a variable, and properties of other values.
    const auto result = run(R"(
import io;
import ui;

const t = ui::Text("hello");
const describe = t.describe;
const widths = [t.width, ui::Rectangle(2, 3).width];
io::println($"{describe()} {widths[0]} {widths[1]} {t.text.length()}");
)");
    ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
    EXPECT_EQ(result.output, "item text 50 2 5\n");
}

TEST(HostPropertyTests, readOnlyPropertyCannotBeAssigned)
{
    const auto result = run(R"(
import ui;
const r = ui::Rectangle(1, 2);
r.id = "other";
r.id += "!";
)");
    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->code, "E0251") << result.diagnostics;
    EXPECT_NE(result.diagnostics.find("cannot assign to the read-only property `id`"), std::string::npos)
        << result.diagnostics;
    EXPECT_NE(result.diagnostics.find("4:3"), std::string::npos) << result.diagnostics;
    EXPECT_NE(result.diagnostics.find("5:3"), std::string::npos) << result.diagnostics;
}

TEST(HostPropertyTests, propertyTypesAreChecked)
{
    const auto result = run(R"(
import ui;
const r = ui::Rectangle(1, 2);
r.width = "wide";
)");
    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->code, "E0300") << result.diagnostics;

    const auto unknown = run(R"(
import ui;
const r = ui::Rectangle(1, 2);
r.widt = 3;
)");
    ASSERT_TRUE(unknown.error.has_value());
    EXPECT_EQ(unknown.error->code, "E0216") << unknown.diagnostics;
    EXPECT_NE(unknown.diagnostics.find("did you mean `width`?"), std::string::npos) << unknown.diagnostics;
}

TEST(HostPropertyTests, subclassesAreSubtypes)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run(R"(
import io;
import ui;

const items : list<ui::Item> = [ui::Rectangle(2, 3), ui::Text("hi")];
items.push(ui::Rectangle(1, 1));
for (item in items) {
    // The redefinitions of the host: `describe` of a rectangle, `width` of a text.
    io::println($"{item.describe()} {item.width} {ui::frame(item)}");
}
var widths = 0;
for (item in items) {
    item.width = 4;
    widths += item.width;
}
io::println(widths);
const first : ui::Item = items[0];
io::println($"{first is ui::Rectangle} {first is ui::Text}");
if (first is ui::Rectangle) {
    io::println(first.area());
}
for (item in items) {
    io::println(match (item) {
        ui::Text => "a text",
        r : ui::Rectangle if r.area() > 4 => "a big rectangle",
        ui::Rectangle => "a rectangle",
        ui::Item => "an item",
    });
}
const either : ui::Text | int = ui::Text("x");
io::println($"{either is ui::Text} {either is int}");
)",
                                gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output,
                  "rectangle 2x3 2 [rect 2]\n"
                  "item text 20 [text 0]\n"
                  "rectangle 1x1 1 [rect 1]\n"
                  "28\n"
                  "true false\n"
                  "12\n"
                  "a big rectangle\n"
                  "a text\n"
                  "a rectangle\n"
                  "true false\n");
    }
}

TEST(HostPropertyTests, matchCoversTheSubclassesOnlyThroughTheirBase)
{
    const auto result = run(R"(
import ui;
fun name(item : ui::Item) : string {
    return match (item) {
        ui::Text => "text",
        ui::Rectangle => "rectangle",
    };
}
)");
    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->code, "E0341") << result.diagnostics;

    const auto unreachable = run(R"(
import ui;
fun name(item : ui::Item) : string {
    return match (item) {
        ui::Item => "item",
        ui::Text => "text",
    };
}
)");
    EXPECT_NE(unreachable.diagnostics.find("W0010"), std::string::npos) << unreachable.diagnostics;
}

TEST(HostPropertyTests, aBaseIsNotItsSubclass)
{
    const auto result = run(R"(
import ui;
fun area(r : ui::Rectangle) : int { return r.area(); }
const item : ui::Item = ui::Text("a");
area(item);
)");
    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->code, "E0300") << result.diagnostics;

    const auto member = run(R"(
import ui;
const item : ui::Item = ui::Rectangle(1, 2);
item.area();
)");
    ASSERT_TRUE(member.error.has_value());
    EXPECT_EQ(member.error->code, "E0216") << member.diagnostics;
}

TEST(HostPropertyTests, scriptsCannotExtendTheClassesOfTheHostWithoutConstructor)
{
    // T78c: a class of the host with a constructor can be extended (hostsubclasstests.cpp).
    const auto result = run(R"(
import ui;
class Mine : ui::Item {
}
)");
    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->code, "E0230") << result.diagnostics;
}

TEST(HostPropertyTests, theRegistryResolvesInheritedMembers)
{
    const auto& registry = uiRegistry();
    const auto* rectangle = registry.findClass("ui::Rectangle");
    const auto* itemClass = registry.findClass("ui::Item");
    ASSERT_TRUE(rectangle && itemClass);
    EXPECT_EQ(rectangle->baseClass(), itemClass);
    EXPECT_TRUE(rectangle->isOrDerivesFrom("ui::Item"));
    EXPECT_FALSE(itemClass->isOrDerivesFrom("ui::Rectangle"));
    EXPECT_EQ(rectangle->propertyNames(), (std::vector<RawString>{"align", "height", "id", "width", "x"}));
    EXPECT_EQ(rectangle->methodNames(), (std::vector<RawString>{"area", "describe"}));
    const auto* describe = itemClass->findMethod("describe");
    ASSERT_NE(describe, nullptr);
    EXPECT_EQ(rectangle->implementationFor(*describe), rectangle->findMethod("describe"));
    EXPECT_EQ(registry.findClass("ui::Text")->implementationFor(*describe), describe);
    // The accessors are found by their types.
    EXPECT_EQ(registry.find("ui::Item::width", Type::function({itemClass->type()}, INT)),
              itemClass->findProperty("width")->getter.get());
    EXPECT_EQ(registry.find("ui::Item::width", Type::function({itemClass->type(), INT}, INT)),
              itemClass->findProperty("width")->setter.get());
    EXPECT_TRUE(isAssignable(itemClass->type(), rectangle->type()));
    EXPECT_FALSE(isAssignable(rectangle->type(), itemClass->type()));
}

TEST(HostPropertyTests, semanticModel)
{
    using ::ikizama::core::compiler::SemanticModel;
    const std::string text = R"(import ui;
const r = ui::Rectangle(1, 2);
r.width = r.height;
const item : ui::Item = r;
item.id;
)";
    ::ikizama::core::compiler::CompilationOptions options;
    options.semanticModel = true;
    options.natives = &uiRegistry();
    const auto compilation = ::ikizama::core::compiler::compileSource(UnicodeString::fromUTF8(text), options);
    ASSERT_TRUE(compilation.model);
    const auto& model = *compilation.model;
    const auto offset = [&text](const std::string& needle, int32_t delta = 0) {
        return static_cast<int32_t>(text.find(needle)) + delta;
    };
    // After `r.`: the properties (also the inherited ones) and the methods.
    const auto members = model.membersAt(0, offset("r.width", 2));
    ASSERT_TRUE(members.has_value());
    std::vector<std::string> names;

    for (const auto& member : *members) {
        names.push_back(member.name);
    }

    EXPECT_EQ(names, (std::vector<std::string>{"area", "describe", "align", "height", "id", "width", "x"}));
    // The property under the cursor, with its type and documentation.
    const auto width = model.memberAt(0, offset("r.width", 3));
    ASSERT_TRUE(width.has_value());
    EXPECT_EQ(width->kind, SemanticModel::Member::Kind::Property);
    EXPECT_EQ(width->type, INT);
    EXPECT_EQ(width->documentation, "The width, in pixels.");
    EXPECT_FALSE(width->isReadOnly);
    const auto id = model.memberAt(0, offset("item.id", 6));
    ASSERT_TRUE(id.has_value());
    EXPECT_EQ(id->name, "id");
    EXPECT_TRUE(id->isReadOnly);
    // After `item.` (the base class): only its members.
    const auto base = model.membersAt(0, offset("item.id", 5));
    ASSERT_TRUE(base.has_value());
    EXPECT_EQ(base->size(), 5u);
}

TEST(HostPropertyTests, enumsOfANativeModule)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run(R"(
import io;
import ui;
use ui::Align;

fun name(a : Align) : string {
    return match (a) {
        Align::Start => "start",
        Align::Center => "center",
        Align::End => "end",
    };
}

const r = ui::Rectangle(1, 1);
io::println($"{r.align} {name(r.align)}");
r.align = Align::End;
io::println($"{r.align} {r.align.toInt()} {name(r.align)}");
io::println($"{ui::defaultAlign()} {Align::Center.toInt()} {ui::alignName(Align::End)}");
for (a in ui::aligns()) {
    io::println($"{a} {name(a)}");
}
io::println($"{Align::values().length()} {Align::fromInt(10)} {ui::Layer::Front}");
const either : Align | int = ui::defaultAlign();
io::println($"{either is Align} {either is int}");
const keys = {Align::Start: "s", Align::End: "e"};
io::println(keys[r.align]);
)",
                                gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output,
                  "ui::Align::Start start\n"
                  "ui::Align::End 20 end\n"
                  "ui::Align::Center 10 20\n"
                  "ui::Align::End end\n"
                  "ui::Align::Start start\n"
                  "3 ui::Align::Center ui::Layer::Front\n"
                  "true false\n"
                  "e\n");
    }
}

TEST(HostPropertyTests, matchOnANativeEnumIsExhaustive)
{
    const auto result = run(R"(
import ui;
fun name(a : ui::Align) : string {
    return match (a) {
        ui::Align::Start => "start",
        ui::Align::End => "end",
    };
}
)");
    ASSERT_TRUE(result.error.has_value());
    EXPECT_EQ(result.error->code, "E0341") << result.diagnostics;
    EXPECT_NE(result.diagnostics.find("ui::Align::Center"), std::string::npos) << result.diagnostics;

    const auto unknown = run(R"(
import ui;
const a = ui::Align::Middle;
)");
    ASSERT_TRUE(unknown.error.has_value());
    EXPECT_EQ(unknown.error->code, "E0207") << unknown.diagnostics;
}

namespace {

::ikizama::core::compiler::Compilation compile(const std::string& text, const NativeRegistry& natives = uiRegistry())
{
    ::ikizama::core::compiler::CompilationOptions options;
    options.natives = &natives;
    return ::ikizama::core::compiler::compileSource(UnicodeString::fromUTF8(text), options);
}

std::string codes(const ::ikizama::core::compiler::Compilation& compilation)
{
    std::string text;

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        text += diagnostic.code + " " + diagnostic.message + "\n";
    }

    return text;
}

} // namespace

TEST(HostPropertyTests, attributesOfANativeModule)
{
    const auto compilation = compile(R"(
import ui;

#[ui::preview(300, height = 200, title = "Main", dark = true)]
export fun main() : ui::Item {
    return ui::Rectangle(1, 2);
}

#[ui::preview(width = 100, scale = 1.5)]
export const SMALL = 1;

#[deprecated("use main")]
export fun old() {}
)");
    ASSERT_TRUE(compilation.script) << codes(compilation);
    const auto check = [](const Function& script) {
        const auto* main = script.findExport("main");
        ASSERT_NE(main, nullptr);
        ASSERT_EQ(main->attributes.size(), 1u);
        EXPECT_EQ(main->attributes[0].name, "ui::preview");
        using Arguments = std::vector<std::pair<RawString, RawString>>;
        EXPECT_EQ(main->attributes[0].arguments,
                  (Arguments{{"dark", "true"}, {"height", "200"}, {"title", "Main"}, {"width", "300"}}));
        const auto* small = script.findExport("SMALL");
        ASSERT_NE(small, nullptr);
        ASSERT_EQ(small->attributes.size(), 1u);
        EXPECT_EQ(small->attributes[0].arguments, (Arguments{{"scale", "1.5"}, {"width", "100"}}));
        // The attributes of the language are not kept there.
        EXPECT_TRUE(script.findExport("old")->attributes.empty());
    };
    check(*compilation.script);
    // Kept by the .ikb file.
    const auto bytes = BytecodeWriter({}).write(*compilation.script);
    const auto program = BytecodeReader(&uiRegistry()).read(bytes);
    check(*program.script);
}

TEST(HostPropertyTests, attributesOfANativeModuleAreChecked)
{
    const auto errors = [](const std::string& text) {
        return codes(compile(text));
    };
    // Unknown, with a suggestion; of a module not imported.
    EXPECT_EQ(errors("import ui;\n#[ui::previw(1)]\nexport fun f() {}\n"), "E0242 unknown attribute `ui::previw`\n");
    const auto notImported = compile("#[ui::preview(1)]\nexport fun f() {}\n");
    EXPECT_EQ(codes(notImported), "E0242 unknown attribute `ui::preview`\n");
    EXPECT_NE(notImported.diagnostics.diagnostics()[0].notes.at(0).find("`import ui;`"), std::string::npos);
    // Written where it is not allowed, with arguments of the wrong kind, without the required one, twice.
    EXPECT_EQ(errors("import ui;\nexport fun f() {\n#[ui::preview(1)]\nvar x = 1;\nx += 1;\n}\n"),
              "E0243 the attribute `#[ui::preview]` cannot be written before a variable\n");
    EXPECT_EQ(errors("import ui;\n#[ui::preview(\"wide\")]\nexport fun f() {}\n"),
              "E0244 the argument `width` of `#[ui::preview]` is an int\n");
    EXPECT_EQ(errors("import ui;\n#[ui::preview(1.5)]\nexport fun f() {}\n"),
              "E0244 the argument `width` of `#[ui::preview]` is an int\n");
    EXPECT_EQ(errors("import ui;\n#[ui::preview(1, dark = 1)]\nexport fun f() {}\n"),
              "E0244 the argument `dark` of `#[ui::preview]` is `true` or `false`\n");
    EXPECT_EQ(errors("import ui;\n#[ui::preview(height = 2)]\nexport fun f() {}\n"),
              "E0244 the argument `width` of `#[ui::preview]` is required\n");
    EXPECT_EQ(errors("import ui;\n#[ui::preview(1)]\n#[ui::preview(2)]\nexport fun f() {}\n"),
              "E0245 the attribute `#[ui::preview]` is written twice\n");
    // The name of an import (an attribute of the language is never qualified).
    EXPECT_EQ(errors("import ui;\n#[ui::deprecated]\nexport fun f() {}\n"),
              "E0242 unknown attribute `ui::deprecated`\n");
}

TEST(HostPropertyTests, attributesInTheSemanticModel)
{
    const std::string text = "import ui;\n#[ui::preview(1)]\nfun f() {}\n";
    ::ikizama::core::compiler::CompilationOptions options;
    options.semanticModel = true;
    options.natives = &uiRegistry();
    const auto compilation = ::ikizama::core::compiler::compileSource(UnicodeString::fromUTF8(text), options);
    ASSERT_TRUE(compilation.model);
    const auto attribute = compilation.model->attributeAt(0, static_cast<int32_t>(text.find("preview")));
    ASSERT_TRUE(attribute.has_value());
    EXPECT_EQ(attribute->name, "ui::preview");
    EXPECT_EQ(attribute->description, "Shows the declaration in the preview of the designer.");
    const auto* definition = compilation.model->findAttribute(0, "ui::preview");
    ASSERT_NE(definition, nullptr);
    EXPECT_EQ(definition->parameters.size(), 5u);
    bool listed = false;

    for (const auto& [name, known] : compilation.model->attributesOf(0)) {
        listed = listed || name == "ui::preview";
    }

    EXPECT_TRUE(listed);
}

TEST(HostPropertyTests, theBytecodeChecksTheTypesOfTheHost)
{
    const auto compilation = compile(R"(
import ui;
export fun asItem(r : ui::Rectangle) : ui::Item {
    return r;
}
export const A = ui::Align::Center;
)");
    ASSERT_TRUE(compilation.script) << codes(compilation);
    const auto& host = compilation.script->hostTypes();
    ASSERT_EQ(host.classes.size(), 2u);
    EXPECT_EQ(host.classes[0].id, "ui::Rectangle");
    EXPECT_EQ(host.classes[0].ancestors, (std::vector<RawString>{"ui::Item"}));
    ASSERT_EQ(host.enums.size(), 2u);
    EXPECT_EQ(host.enums[0].id, "ui::Align");
    const auto bytes = BytecodeWriter({}).write(*compilation.script);
    EXPECT_NO_THROW(std::ignore = BytecodeReader(&uiRegistry()).read(bytes));

    // Another version of the module: `Rectangle` without its base, other values of `Align`.
    NativeRegistry other;
    ::ikizama::core::stdlib::addStandardLibrary(other);
    auto& ui = other.module("ui");
    ui.addClass("Item");
    ui.addClass("Rectangle");

    try {
        std::ignore = BytecodeReader(&other).read(bytes);
        FAIL() << "read with another class of the host";
    } catch (const BytecodeFormatException& e) {
        EXPECT_NE(
            std::string(e.what()).find("the class of the host 'ui::Rectangle' does not have the base classes ui::Item"),
            std::string::npos)
            << e.what();
    }

    NativeRegistry noBase;
    ::ikizama::core::stdlib::addStandardLibrary(noBase);
    auto& ui2 = noBase.module("ui");
    auto& item2 = ui2.addClass("Item");
    ui2.addClass("Rectangle").base(item2);
    ui2.addClass("Text").base(item2);
    ui2.addEnum("Align", {"Start", "Center", "End"});
    ui2.addEnum("Layer", {"Back", "Front"});

    try {
        std::ignore = BytecodeReader(&noBase).read(bytes);
        FAIL() << "read with other values of an enum";
    } catch (const BytecodeFormatException& e) {
        EXPECT_NE(std::string(e.what()).find("the enum 'ui::Align' of the host has other values"), std::string::npos)
            << e.what();
    }
}
