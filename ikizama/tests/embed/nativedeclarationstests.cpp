// T80: the declarations of the native modules of an application (common/nativedeclarations.h): written from the
// registry of the application, read into a registry of declarations only, with which the tools compile the scripts that
// the application then runs.

#include <ikizama/core/common/nativedeclarations.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/embed.h>

#include <gtest/gtest.h>

#include <memory>
#include <string>

using namespace ::ikizama::embed;
using ::ikizama::core::common::GarbageObjectsListType;
using ::ikizama::core::common::NativeDeclarationsError;
using ::ikizama::core::common::readNativeDeclarations;
using ::ikizama::core::common::TypeConstraint;
using ::ikizama::core::common::writeNativeDeclarations;

namespace {

const Type INT{VariableType::Int};
const Type REAL{VariableType::Real};
const Type STRING{VariableType::String};
const Type BOOL{VariableType::Bool};
const Type NONE{VariableType::None};

struct Prop
{
    std::string name;
    std::int64_t position = 0;
    virtual ~Prop() = default;
};

struct Actor : Prop
{
    std::int64_t mood = 0;
};

// The value of a box: a scalar or a string (a value of a script held by the host would be a TracedValue).
struct Box
{
    Variant value;
};

Constant toConstant(NativeContext& context, const Variant& value)
{
    if (value.variableType() == VariableType::String) {
        return context.makeString(value.toString());
    }

    GarbageObjectsListType unused;
    return value.toConstant(unused);
}

Constant text(NativeContext& context, const std::string& value)
{
    return context.makeString(value);
}

Constant integer(std::int64_t value)
{
    GarbageObjectsListType unused;
    return ::ikizama::core::common::createConstant(value, unused);
}

// Every kind of declaration, in two modules: `app` (an enum, classes with a base, a generic class and its subclass, an
// overridable method, a printable class, static functions with overloads, constants, properties, default values of
// every kind, overloads, a function that converts its argument to text, an attribute, documentation) and `extra` (a
// class whose base is a class of `app`).
void addApp(NativeRegistry& registry)
{
    Library app(registry, "app");
    const auto& mood = app.enumeration("Mood", {{"Calm", 0}, {"Happy", 5}});
    auto prop = app.klass<Prop>("Prop")
                    .property(
                        "name", [](const Prop& p) { return p.name; }, "The name, given by its constructor.")
                    .property(
                        "position",
                        [](const Prop& p) { return p.position; },
                        [](Prop& p, std::int64_t position) { p.position = position; })
                    .method("describe", [](const Prop& p) { return "prop " + p.name; });
    auto actor = app.klass<Actor>("Actor")
                     .base(prop)
                     .constructor(
                         [](std::string name) {
                             Actor actor;
                             actor.name = std::move(name);
                             return actor;
                         },
                         {"name"})
                     .method("greet", [](const Actor& a) { return "I am " + a.name + "."; })
                     .method("toString", [](const Actor& a) { return "Actor(" + a.name + ")"; })
                     .method("describe", [](const Actor& a) { return "actor " + a.name; })
                     .method("say",
                             [](const Actor& a, std::string words, std::int64_t times) {
                                 std::string out;

                                 for (std::int64_t i = 0; i < times; ++i) {
                                     out += a.name + ": " + words + (i + 1 < times ? " " : "");
                                 }

                                 return out;
                             },
                             {"words", {"times", Variant(std::int64_t{1})}})
                     .overridable({"greet"});
    auto& actorClass = actor.native();
    actorClass.implements(TypeConstraint::Printable);
    actorClass.property(
        "mood",
        mood.type(),
        [](NativeContext&, std::span<const Constant> args) { return integer(hostData<Actor>(args[0])->mood); },
        [](NativeContext&, std::span<const Constant> args) {
            hostData<Actor>(args[0])->mood = args[1].p.data.as.ikiInt64;
            return createConstant();
        },
        "How the actor feels.");
    // U10: the metadata of the properties and the children of a class, for the tools (DU15).
    actorClass.metadata("mood", {"Appearance", Variant(std::int64_t{5}), 0.0, 10.0, 5.0, "mood-picker"});
    prop.native().children("app::Prop");
    actorClass.staticFunction("named",
                              Type::function({STRING}, actorClass.type()),
                              [&actorClass](NativeContext& context, std::span<const Constant> args) {
                                  auto data = std::make_shared<Actor>();
                                  data->name = std::string(TypeOf<std::string>::from(args[0]));
                                  return context.makeInstance(actorClass, data);
                              });
    actorClass.staticFunction("named",
                              Type::function({INT}, STRING),
                              [](NativeContext& context, std::span<const Constant> args) {
                                  return text(context, "number " + std::to_string(args[0].p.data.as.ikiInt64));
                              },
                              {{"number"}});
    actorClass.constant("MAX", Variant(std::int64_t{3}));
    actorClass.document({}, "Someone on the stage.")
        .document("init", "Makes an actor with its name.")
        .document("greet", "What the actor says first.")
        .document("named", "Finds an actor.")
        .document("MAX", "The most actors on the stage.");

    // A generic class `Box<T : ordered>`, its subclass `IntBox : Box<int>`.
    auto& module = app.module();
    const auto T = Type::typeParameter("T", "T", TypeConstraint::Ordered);
    const auto U = Type::typeParameter("U", "U");
    auto& box = module.addClass("Box");
    box.typeParameters({T});
    box.constructor({T},
                    [&box](NativeContext& context, std::span<const Constant> args) {
                        auto data = std::make_shared<Box>();
                        data->value = Variant::fromConstant(args[0]);
                        return context.makeInstance(box, data);
                    })
        .method("get",
                Type::function({}, T),
                [](NativeContext& context, std::span<const Constant> args) {
                    return toConstant(context, hostData<Box>(args[0])->value);
                })
        .method("pairWith",
                Type::genericFunction({U}, {box.type().withTypeArguments({U})}, STRING),
                [](NativeContext& context, std::span<const Constant>) { return text(context, "pair"); })
        .property("value",
                  T,
                  [](NativeContext& context, std::span<const Constant> args) {
                      return toConstant(context, hostData<Box>(args[0])->value);
                  },
                  {});
    auto& intBox = module.addClass("IntBox");
    intBox.base(box, {INT})
        .constructor({},
                     [&intBox](NativeContext& context, std::span<const Constant>) {
                         auto data = std::make_shared<Box>();
                         data->value = Variant(std::int64_t{7});
                         return context.makeInstance(intBox, data);
                     })
        .method("doubled", Type::function({}, INT), [](NativeContext&, std::span<const Constant> args) {
            return integer(std::get<ikiint64_t>(hostData<Box>(args[0])->value) * 2);
        });

    app.function("score", [](std::int64_t level) { return level * 100; }, {"level"})
        .function("score", [](std::string name) { return static_cast<std::int64_t>(name.size()); })
        .function("greeting",
                  [](std::string name, double scale, bool loud) {
                      return (loud ? "HELLO " : "hello ") + name + " x" + std::to_string(static_cast<int>(scale * 10));
                  },
                  {{"name", Variant(std::string("you"))}, {"scale", Variant(1.0)}, {"loud", Variant(false)}});
    module
        .add("show",
             Type::function({STRING}, STRING),
             [](NativeContext& context, std::span<const Constant> args) {
                 return text(context, "<" + std::string(TypeOf<std::string>::from(args[0])) + ">");
             })
        .convertToText("show", Type::function({STRING}, STRING));
    module.add("names",
               Type::function({Type::list(prop.type()), mood.type()}, Type::list(STRING)),
               [](NativeContext& context, std::span<const Constant>) { return context.makeList({}); });
    module.constant("PI", Variant(3.0)).constant("VERSION", Variant(std::string("1.2"))).constant("NOTHING", Variant());
    module.document({}, "The application.")
        .document("score", "The score of a level.")
        .document("Mood", "How an actor feels.")
        .document("PI", "Almost.");

    NativeAttribute preview;
    preview.name = "preview";
    preview.description = "Shows the declaration in the preview.";
    preview.targets = AttributeTarget::Class | AttributeTarget::Function;
    preview.parameters = {{"width", NativeAttribute::Parameter::Kind::Int, true, true},
                          {"title", NativeAttribute::Parameter::Kind::String, false, false},
                          {"scale", NativeAttribute::Parameter::Kind::Real, false, false}};
    app.attribute(std::move(preview));

    // A class of another module whose base is a class of `app`.
    auto& extra = registry.module("extra");
    auto& hero = extra.addClass("Hero");
    hero.base(actorClass)
        .constructor({},
                     [&hero](NativeContext& context, std::span<const Constant>) {
                         auto data = std::make_shared<Actor>();
                         data->name = "hero";
                         return context.makeInstance(hero, data);
                     })
        .method("greet", Type::function({}, STRING), [](NativeContext& context, std::span<const Constant>) {
            return text(context, "A hero greets.");
        });
}

// The registry of the application: the standard library and its modules.
struct Application
{
    Application()
    {
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        addApp(registry);
    }

    NativeRegistry registry;
};

// The registry of the tools: the standard library and the declarations.
std::unique_ptr<NativeRegistry> declared(const std::string& declarations)
{
    auto registry = std::make_unique<NativeRegistry>();
    ::ikizama::core::stdlib::addStandardLibrary(*registry);
    readNativeDeclarations(declarations, *registry, "app.natives.json");
    return registry;
}

const char* const SCRIPT = R"(import app;
import extra;
import io;

#[app::preview(300, title = "Main")]
class Mine : app::Actor {
    fun init() {
        super.init("mine");
    }
    override fun greet() : string {
        return "custom " + super.greet();
    }
}

const a = app::Actor("ann");
a.position = 4;
a.mood = app::Mood::Happy;
io::println($"{a.greet()} {a.name} {a.position} {a.mood == app::Mood::Happy}");
io::println($"{a.say("hi", times: 2)} {a.describe()} {a}");
const p : app::Prop = a;
io::println(p.describe());
io::println($"{app::Actor::named("bo").name} {app::Actor::named(3)} {app::Actor::MAX}");
io::println(Mine().greet());
const b = app::Box("x");
io::println($"{b.get()} {b.value} {b.pairWith(app::Box(1))}");
io::println($"{app::IntBox().doubled()} {app::IntBox().get()}");
io::println($"{app::score(3)} {app::score("four")} {app::greeting()} {app::greeting("al", loud: true)}");
io::println($"{app::show(42)} {app::names([p], app::Mood::Calm).length()} {app::PI} {app::VERSION}");
io::println($"{extra::Hero().greet()} {extra::Hero().name}");
)";

const char* const OUTPUT =
    "I am ann. ann 4 true\n"
    "ann: hi ann: hi actor ann Actor(ann)\n"
    "actor ann\n"
    "bo number 3 3\n"
    "custom I am mine.\n"
    "x x pair\n"
    "14 7\n"
    "300 4 hello you x10 HELLO al x10\n"
    "<42> 0 3 1.2\n"
    "A hero greets. hero\n";

} // namespace

TEST(NativeDeclarationsTests, roundTripKeepsEveryDeclaration)
{
    const Application application;
    const auto written = writeNativeDeclarations(application.registry, {"app", "extra"});
    const auto tools = declared(written);
    EXPECT_EQ(writeNativeDeclarations(*tools, {"app", "extra"}), written);

    // A few lines of the file, as an application author reads them.
    EXPECT_NE(written.find(R"("ikizama-natives": 1)"), std::string::npos) << written;
    EXPECT_NE(written.find(R"({"name": "greet", "type": "()->string", "overridable": true, "documentation": )"),
              std::string::npos)
        << written;
    EXPECT_NE(written.find(R"("base": "app::Box<int>")"), std::string::npos) << written;
    EXPECT_NE(written.find(R"("typeParameters": ["'T:ordered"])"), std::string::npos) << written;
    EXPECT_NE(written.find(R"({"name": "scale", "default": 1.0})"), std::string::npos) << written;
    // `app` is written before `extra`, whose class extends one of its classes.
    EXPECT_LT(written.find(R"("name": "app")"), written.find(R"("name": "extra")"));

    // Only the modules asked for (not the standard library).
    EXPECT_EQ(written.find(R"("name": "io")"), std::string::npos);
    EXPECT_NE(writeNativeDeclarations(application.registry).find(R"("name": "io")"), std::string::npos);

    // The documentation, for the tools.
    const auto* actor = tools->findClass("app::Actor");
    ASSERT_NE(actor, nullptr);
    EXPECT_EQ(actor->documentation(), "Someone on the stage.");
    EXPECT_EQ(actor->constructorFunction()->documentation, "Makes an actor with its name.");
    EXPECT_EQ(actor->findMethod("greet")->documentation, "What the actor says first.");
    EXPECT_EQ(actor->findProperty("mood")->documentation, "How the actor feels.");
    EXPECT_EQ(actor->constantDocumentation("MAX"), "The most actors on the stage.");
    EXPECT_EQ(tools->findModule("app")->documentation(), "The application.");
    EXPECT_EQ(tools->findModule("app")->overloads("score").front()->documentation, "The score of a level.");
    EXPECT_EQ(tools->findEnum("app::Mood")->documentation, "How an actor feels.");
    EXPECT_EQ(tools->findModule("app")->findAttribute("preview")->description, "Shows the declaration in the preview.");

    // U10: the metadata of the properties and the children of the classes.
    EXPECT_NE(written.find(R"("group": "Appearance",)"), std::string::npos) << written;
    EXPECT_NE(written.find(R"("maximum": 10.0,)"), std::string::npos) << written;
    EXPECT_NE(written.find(R"("editor": "mood-picker")"), std::string::npos) << written;
    EXPECT_NE(written.find(R"("children": "app::Prop")"), std::string::npos) << written;
    const auto& metadata = actor->findProperty("mood")->metadata;
    EXPECT_EQ(metadata.group, "Appearance");
    EXPECT_EQ(metadata.defaultValue, Variant(std::int64_t{5}));
    EXPECT_EQ(metadata.maximum, 10.0);
    EXPECT_EQ(metadata.editor, "mood-picker");
    EXPECT_TRUE(actor->findProperty("position")->metadata.empty());
    EXPECT_EQ(tools->findClass("app::Prop")->ownChildren(), "app::Prop");
    EXPECT_EQ(actor->ownChildren(), "");
    EXPECT_EQ(actor->childrenClass(), "app::Prop");
}

TEST(NativeDeclarationsTests, programCompiledWithTheDeclarationsRunsInTheApplication)
{
    const Application application;
    const auto tools = declared(writeNativeDeclarations(application.registry, {"app", "extra"}));

    Options toolOptions;
    toolOptions.natives = tools.get();
    Vm toolVm(std::move(toolOptions));
    auto compiled = toolVm.compile(SCRIPT, "scene.iki");
    ASSERT_TRUE(compiled.ok()) << compiled.error().text;

    // The same bytes as a compilation by the application itself.
    std::string output;
    Options appOptions;
    appOptions.natives = &application.registry;
    appOptions.onOutput = [&output](std::string_view text) {
        output += text;
    };
    Vm appVm(std::move(appOptions));
    auto direct = appVm.compile(SCRIPT, "scene.iki");
    ASSERT_TRUE(direct.ok()) << direct.error().text;
    EXPECT_EQ(compiled.value().bytecode(), direct.value().bytecode());

    // The .ikb of the tools runs in the application.
    const auto bytecode = compiled.value().bytecode();
    auto loaded = appVm.load(bytecode, "scene.ikb");
    ASSERT_TRUE(loaded.ok()) << loaded.error().text;
    auto result = appVm.run(loaded.value());
    ASSERT_TRUE(result.ok()) << result.error().text;
    EXPECT_EQ(output, OUTPUT);

    // Run by the tools, the first call of a declared function stops the program (E0516).
    std::string toolOutput;
    Options runOptions;
    runOptions.natives = tools.get();
    runOptions.onOutput = [&toolOutput](std::string_view text) {
        toolOutput += text;
    };
    Vm runVm(std::move(runOptions));
    auto failed = runVm.run(compiled.value());
    ASSERT_FALSE(failed.ok());
    EXPECT_EQ(failed.error().code, "E0516");
    EXPECT_EQ(failed.error().message,
              "'app::Actor' is only declared (by app.natives.json): the program runs in the application that defines "
              "its module");
    EXPECT_EQ(toolOutput, "");
}

TEST(NativeDeclarationsTests, diagnosticsWithADeclaredModule)
{
    const Application application;
    const auto tools = declared(writeNativeDeclarations(application.registry, {"app", "extra"}));
    Options options;
    options.natives = tools.get();
    Vm vm(std::move(options));

    const auto errorOf = [&vm](const std::string& source) {
        auto program = vm.compile(source, "bad.iki");
        return program.ok() ? std::string("compiled") : program.error().text;
    };
    // A read-only property, a wrong argument, a missing member, a method that cannot be overridden.
    EXPECT_NE(errorOf("import app;\nconst a = app::Actor(\"x\");\na.name = \"y\";\n").find("E0"), std::string::npos);
    EXPECT_NE(errorOf("import app;\napp::score(true);\n").find("error[E0"), std::string::npos);
    EXPECT_NE(errorOf("import app;\napp::Actor(\"x\").fly();\n").find("error[E0"), std::string::npos);
    EXPECT_NE(errorOf("import app;\nclass M : app::Actor {\n    fun init() {\n        super.init(\"m\");\n    }\n"
                      "    override fun describe() : string {\n        return \"m\";\n    }\n}\n")
                  .find("error[E0"),
              std::string::npos);
    // The attribute of the module is checked with its parameters.
    EXPECT_NE(errorOf("import app;\n#[app::preview(title = \"no width\")]\nfun f() {\n}\nf();\n").find("error[E0"),
              std::string::npos);
    EXPECT_EQ(errorOf("import app;\n#[app::preview(10)]\nfun f() {\n}\nf();\n"), "compiled");
}

// U14: a read-only property redefined with a more specific type: each class gives its own view.
void addViews(NativeRegistry& registry)
{
    auto& app = registry.module("app");
    const auto view = [&app](const char* name, const NativeClass* base, const char* member) -> NativeClass& {
        auto& klass = app.addClass(name);

        if (base) {
            klass.base(*base);
        }

        klass.property(member,
                       STRING,
                       [member](NativeContext& context, std::span<const Constant>) { return text(context, member); },
                       {});
        return klass;
    };
    auto& itemView = view("ItemView", nullptr, "x");
    auto& textView = view("TextView", &itemView, "text");
    const auto item = [&app](const char* name, const NativeClass* base, const NativeClass& view) -> NativeClass& {
        auto& klass = app.addClass(name);

        if (base) {
            klass.base(*base);
        }

        klass
            .constructor({},
                         [&klass](NativeContext& context, std::span<const Constant>) {
                             return context.makeInstance(klass, std::make_shared<int>(0));
                         })
            .property("view",
                      view.type(),
                      [&view](NativeContext& context, std::span<const Constant>) {
                          return context.makeInstance(view, std::make_shared<int>(0));
                      },
                      {});
        return klass;
    };
    auto& base = item("Item", nullptr, itemView);
    item("Text", &base, textView);
}

TEST(NativeDeclarationsTests, aReadOnlyPropertyIsRedefinedWithASubclass)
{
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    addViews(registry);
    // Written and read back as the same declarations.
    const auto json = writeNativeDeclarations(registry, {"app"});
    const auto tools = declared(json);
    EXPECT_EQ(writeNativeDeclarations(*tools, {"app"}), json);

    Options options;
    options.natives = &registry;
    std::string output;
    options.onOutput = [&output](std::string_view written) {
        output += written;
    };
    Vm vm(std::move(options));
    // The type of the class of the variable; through the base the redefinition runs.
    auto program = vm.compile(R"(
import app;
import io;
const words = app::Text();
io::println($"{words.view.x} {words.view.text}");
const item : app::Item = words;
io::println($"{item.view is app::TextView}");
)");
    ASSERT_TRUE(program.ok()) << program.error().text;
    const auto result = vm.run(program.value());
    ASSERT_TRUE(result.ok()) << result.error().text;
    EXPECT_EQ(output, "x text\ntrue\n");
    EXPECT_FALSE(vm.compile("import app;\nconst item = app::Item();\nitem.view.text;\n").ok());
}

// T44: a parameter that takes a regular expression, checked by the compiler of the tools too.
TEST(NativeDeclarationsTests, aPatternIsAParameterOfTheDeclarations)
{
    NativeRegistry registry;
    std::vector<NativeParameter> parameters{{"pattern"}, {"text"}};
    parameters[0].regex = true;
    registry.module("game").add(
        "filter",
        Type::function({STRING, STRING}, NONE),
        [](NativeContext&, std::span<const Constant>) { return ::ikizama::core::common::createConstant(); },
        parameters);
    NativeRegistry declared;
    readNativeDeclarations(writeNativeDeclarations(registry), declared);
    EXPECT_EQ(writeNativeDeclarations(declared), writeNativeDeclarations(registry));
    const auto functions = declared.findModule("game")->overloads("filter");
    ASSERT_EQ(functions.size(), 1u);
    EXPECT_TRUE(functions[0]->parameters.at(0).regex);
    EXPECT_FALSE(functions[0]->parameters.at(1).regex);

    Vm vm(Options{.natives = &declared});
    const auto result = vm.compile("import game;\ngame::filter(\"[a\", \"[a\");", "main.iki");
    ASSERT_FALSE(result.ok());
    ASSERT_EQ(result.error().diagnostics.size(), 1u);
    EXPECT_EQ(result.error().diagnostics[0].code, "E0352");
}

TEST(NativeDeclarationsTests, invalidDeclarationsAreRefused)
{
    const auto refused = [](const std::string& text) -> std::string {
        NativeRegistry registry;

        try {
            readNativeDeclarations(text, registry, "bad.json");
        } catch (const NativeDeclarationsError& error) {
            return error.what();
        }

        return "accepted";
    };
    EXPECT_EQ(refused("{"), "bad.json: expected a member name at offset 1");
    EXPECT_EQ(refused("[]"), "bad.json: the declarations are not a JSON object");
    EXPECT_EQ(refused(R"({"modules": []})"),
              "bad.json: not a file of declarations of native modules (\"ikizama-natives\" is missing)");
    EXPECT_EQ(refused(R"({"ikizama-natives": 2, "modules": []})"),
              "bad.json: version 2 of the declarations is not supported (this version reads version 1)");
    EXPECT_EQ(refused(R"({"ikizama-natives": 1, "modules": [{"name": "m"}, {"name": "m"}]})"),
              "bad.json: the module 'm' is declared twice");
    EXPECT_EQ(
        refused(R"({"ikizama-natives": 1, "modules": [{"name": "m", "functions": [{"name": "f", "type": "(int"}]}]})"),
        "bad.json: the type '(int' of the function 'm::f' cannot be read");
    EXPECT_EQ(
        refused(
            R"({"ikizama-natives": 1, "modules": [{"name": "m", "functions": [{"name": "f", "type": "()->m::C"}]}]})"),
        "bad.json: the type '()->m::C' of the function 'm::f' names the class 'm::C', which is not a class of the host "
        "declared here");
    EXPECT_EQ(
        refused(R"({"ikizama-natives": 1, "modules": [{"name": "m", "functions": [{"name": "f", "type": "int"}]}]})"),
        "bad.json: the type of the function 'm::f' is not a function type");
    EXPECT_EQ(refused(R"({"ikizama-natives": 1, "modules": [{"name": "m", "classes": [{"name": "A", "base": "m::B"},
        {"name": "B", "base": "m::C"}, {"name": "C"}]}]})"),
              "bad.json: the base 'm::B' of the class 'm::A' is declared after it");
    EXPECT_EQ(refused(R"({"ikizama-natives": 1, "modules": [{"name": "m", "classes": [{"name": "A",
        "implements": ["printable"]}]}]})"),
              "bad.json: the class 'm::A' implements 'printable' without its methods");
    EXPECT_EQ(refused(R"({"ikizama-natives": 1, "modules": [{"name": "m", "functions": [{"name": "f",
        "type": "(int)->none", "parameters": [{"name": "x", "default": "no"}]}]}]})"),
              "bad.json: the default value of 'x' of the function 'm::f' is not of the type of the parameter");
    EXPECT_EQ(refused(R"({"ikizama-natives": 1, "modules": [{"name": "m", "enums": [{"name": "E",
        "members": [["A", 0], ["B", 0]]}]}]})"),
              "bad.json: the enum 'm::E' has two values with the same name or int");
    EXPECT_EQ(refused(R"({"ikizama-natives": 1, "modules": [{"name": "m", "attributes": [{"name": "a",
        "targets": ["everything"]}]}]})"),
              "bad.json: the attribute 'm::a' has an unknown target");

    // A module that the registry already has (the standard library).
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    EXPECT_THROW(readNativeDeclarations(R"({"ikizama-natives": 1, "modules": [{"name": "io"}]})", registry),
                 NativeDeclarationsError);
}
