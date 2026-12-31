// T34a: classes of the host, registered by an application next to its native functions: instances that hold data of
// the host, native methods, constructor, finalizer when the GC collects an instance.

#include <algorithm>
#include <ikizama/core/common/native.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/tests/global/runner.h>

#include <gtest/gtest.h>

#include <ostream>

using namespace ::ikizama::core::common;
using namespace ::ikizama::tests;

namespace {

const Type NONE{VariableType::None};
const Type INT{VariableType::Int};
const Type STRING{VariableType::String};

struct ActorData
{
    RawString name;
    ikiint64_t x = 0;
};

// The instances that are alive (created and not finalized yet).
int g_aliveActors = 0;

std::shared_ptr<void> newActor(RawString name)
{
    ++g_aliveActors;
    return std::shared_ptr<ActorData>(new ActorData{std::move(name)}, [](ActorData* data) {
        --g_aliveActors;
        delete data;
    });
}

// `stage::Actor(name)`, `actor.move(dx)`, `actor.x()`, `actor.say(text)`; `stage::Scene` without constructor, made by
// `stage::scene()`.
const NativeRegistry& stageRegistry()
{
    static NativeRegistry registry;
    static const bool initialized = [] {
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        auto& stage = registry.module("stage");
        auto& actor = stage.addClass("Actor");
        actor.constructor({STRING}, [&actor](NativeContext& context, std::span<const Constant> args) {
            return context.makeInstance(actor, newActor(*args[0].p.data.as.ikiObject->toRawStringPtr()));
        });
        actor.method("move", Type::function({INT}, NONE), [](NativeContext&, std::span<const Constant> args) {
            hostData<ActorData>(args[0])->x += args[1].p.data.as.ikiInt64;
            return createConstant();
        });
        actor.method("x", Type::function({}, INT), [](NativeContext&, std::span<const Constant> args) {
            GarbageObjectsListType unused;
            return createConstant(hostData<ActorData>(args[0])->x, unused);
        });
        actor.method("say", Type::function({STRING}, NONE), [](NativeContext& context, std::span<const Constant> args) {
            context.out() << hostData<ActorData>(args[0])->name << ": "
                          << *args[1].p.data.as.ikiObject->toRawStringPtr() << "\n";
            return createConstant();
        });
        // T61: static functions (with overloads) and constants of a class of the host.
        actor.staticFunction("named",
                             Type::function({STRING}, actor.type()),
                             [&actor](NativeContext& context, std::span<const Constant> args) {
                                 return context.makeInstance(actor,
                                                             newActor(*args[0].p.data.as.ikiObject->toRawStringPtr()));
                             });
        actor.staticFunction("count", Type::function({}, INT), [](NativeContext&, std::span<const Constant>) {
            GarbageObjectsListType unused;
            return createConstant(ikiint64_t{g_aliveActors}, unused);
        });
        actor.staticFunction("count", Type::function({INT}, INT), [](NativeContext&, std::span<const Constant> args) {
            GarbageObjectsListType unused;
            return createConstant(ikiint64_t{g_aliveActors} + args[0].p.data.as.ikiInt64, unused);
        });
        actor.constant("MAX", Variant(ikiint64_t{3}));
        // T34c: `stage::Tag(name)`, printable, ordered and a key by its name.
        auto& tag = stage.addClass("Tag");
        const Type BOOL{VariableType::Bool};
        const auto name = [](const Constant& c) {
            return *hostData<RawString>(c);
        };
        tag.constructor({STRING}, [&tag](NativeContext& context, std::span<const Constant> args) {
            return context.makeInstance(tag,
                                        std::make_shared<RawString>(*args[0].p.data.as.ikiObject->toRawStringPtr()));
        });
        tag.method(
            "toString", Type::function({}, STRING), [name](NativeContext& context, std::span<const Constant> args) {
                return context.makeString("#" + name(args[0]));
            });
        tag.method(
            "equals", Type::function({tag.type()}, BOOL), [name](NativeContext&, std::span<const Constant> args) {
                GarbageObjectsListType unused;
                return createConstant(static_cast<ikibool_t>(name(args[0]) == name(args[1])), unused);
            });
        tag.method(
            "compare", Type::function({tag.type()}, INT), [name](NativeContext&, std::span<const Constant> args) {
                GarbageObjectsListType unused;
                return createConstant(ikiint64_t{name(args[0]).compare(name(args[1]))}, unused);
            });
        tag.method("hash", Type::function({}, INT), [name](NativeContext&, std::span<const Constant> args) {
            GarbageObjectsListType unused;
            return createConstant(static_cast<ikiint64_t>(name(args[0]).size()), unused);
        });
        tag.implements(TypeConstraint::Printable).implements(TypeConstraint::Ordered).implements(TypeConstraint::Key);
        // T34d: `a + b` joins the names, `3 * t` repeats it (a right-hand method only), `-t` reverses it.
        tag.method("add", Type::function({tag.type()}, tag.type()), [&tag, name](NativeContext& context, auto args) {
            return context.makeInstance(tag, std::make_shared<RawString>(name(args[0]) + name(args[1])));
        });
        tag.method("multiplyRight", Type::function({INT}, tag.type()), [&tag, name](NativeContext& context, auto args) {
            RawString repeated;

            for (ikiint64_t i = 0; i < args[1].p.data.as.ikiInt64; ++i) {
                repeated += name(args[0]);
            }

            return context.makeInstance(tag, std::make_shared<RawString>(repeated));
        });
        tag.method("negate", Type::function({}, tag.type()), [&tag, name](NativeContext& context, auto args) {
            auto reversed = name(args[0]);
            std::reverse(reversed.begin(), reversed.end());
            return context.makeInstance(tag, std::make_shared<RawString>(reversed));
        });
        tag.implements(TypeConstraint::Add).implements(TypeConstraint::Multiply).implements(TypeConstraint::Negate);
        auto& scene = stage.addClass("Scene");
        stage.add(
            "scene", Type::function({}, scene.type()), [&scene](NativeContext& context, std::span<const Constant>) {
                return context.makeInstance(scene, std::make_shared<int>(0));
            });
        return true;
    }();
    std::ignore = initialized;
    return registry;
}

RunResult run(const std::string& source, bool gcStress = false)
{
    RunOptions options;
    options.natives = &stageRegistry();
    options.gcStress = gcStress;
    options.roundTrip = true;
    return runSource(UnicodeString::fromUTF8(source), options);
}

} // namespace

TEST(HostClassTests, constructorMethodsAndData)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run(R"(
import io;
import stage;
use stage::Actor;

class Duet {
    public var lead : Actor;
    public var second : stage::Actor;
    fun init(lead : Actor, second : Actor) {
        this.lead = lead;
        this.second = second;
    }
    fun total() : int {
        return this.lead.x() + this.second.x();
    }
}

fun walk(actor : Actor, steps : int) : Actor {
    actor.move(steps);
    return actor;
}

const hana = Actor("hana");
hana.say("konnichiwa");
const duet = Duet(walk(hana, 3), Actor("soa"));
duet.second.move(10);
const say = duet.second.say;
say("annyeong");
io::println(hana == duet.lead);
io::println(hana == duet.second);
duet.total();
)",
                                gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output, "hana: konnichiwa\nsoa: annyeong\ntrue\nfalse\n");
        ASSERT_TRUE(result.value.has_value());
        EXPECT_EQ(result.value->toIkiInt64(), 13);
        // The VM is gone: every instance was finalized.
        EXPECT_EQ(g_aliveActors, 0);
    }
}

TEST(HostClassTests, collectedInstancesAreFinalized)
{
    // 1000 instances, all garbage but the last: the GC finalizes them while the program runs.
    const auto result = run(R"(
import stage;
var last = stage::Actor("first");
for (var i = 0; i < 1000; i = i + 1) {
    last = stage::Actor("extra");
}
last.move(1);
last.x();
)",
                            true);
    ASSERT_FALSE(result.error.has_value()) << toString(*result.error);
    EXPECT_EQ(result.value->toIkiInt64(), 1);
    EXPECT_EQ(g_aliveActors, 0);
}

TEST(HostClassTests, errors)
{
    const auto noConstructor = run("import stage;\nvar s = stage::Scene();");
    ASSERT_TRUE(noConstructor.error.has_value());
    EXPECT_EQ(noConstructor.error->code, "E0221");

    const auto fromFunction = run("import stage;\nconst s : stage::Scene = stage::scene();\ns == stage::scene();");
    ASSERT_FALSE(fromFunction.error.has_value()) << toString(*fromFunction.error);
    EXPECT_EQ(fromFunction.value->toIkiBool(), false);

    const auto unknownMethod = run("import stage;\nconst a = stage::Actor(\"x\");\na.mov(1);");
    ASSERT_TRUE(unknownMethod.error.has_value());
    EXPECT_EQ(unknownMethod.error->code, "E0216");
    EXPECT_NE(unknownMethod.diagnostics.find("did you mean `move`?"), std::string::npos) << unknownMethod.diagnostics;

    const auto wrongType = run("import stage;\nconst a : stage::Actor = stage::scene();");
    ASSERT_TRUE(wrongType.error.has_value());
    EXPECT_EQ(wrongType.error->code, "E0300");

    // T34: a class of the host cannot be extended; T78c: unless it has a constructor (hostsubclasstests.cpp).
    const auto extended = run("import stage;\nclass Hero : stage::Scene { }");
    ASSERT_TRUE(extended.error.has_value());
    EXPECT_EQ(extended.error->code, "E0230");
    EXPECT_NE(extended.diagnostics.find("a class of the host without constructor"), std::string::npos)
        << extended.diagnostics;
    EXPECT_FALSE(run("import stage;\nclass Hero : stage::Actor { }\nHero(\"hero\");").error.has_value());
}

// T61: the static functions and constants of a class of the host, through the name of the class.
TEST(HostClassTests, staticMembers)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run(R"(
import io;
import stage;
use stage::Actor;
const mio = Actor::named("mio");
mio.say("hi");
io::println(stage::Actor::MAX + Actor::count(10) - Actor::count());
const make = Actor::named;
make("ren").say("yo");
)",
                                gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output, "mio: hi\n13\nren: yo\n");
    }

    const auto unknown = run("import stage;\nstage::Actor::find(\"x\");");
    ASSERT_TRUE(unknown.error.has_value());
    EXPECT_EQ(unknown.error->code, "E0207");
    EXPECT_NE(unknown.diagnostics.find("class `stage::Actor` has no static member `find`"), std::string::npos)
        << unknown.diagnostics;

    const auto constant = run("import stage;\nstage::Actor::MAX = 2;");
    ASSERT_TRUE(constant.error.has_value());
    EXPECT_EQ(constant.error->code, "E0206");

    const auto& registry = stageRegistry();
    const auto actor = registry.findModule("stage")->findClass("Actor")->type();
    EXPECT_NE(registry.find("stage::Actor::named", Type::function({STRING}, actor)), nullptr);
    EXPECT_NE(registry.find("stage::Actor::count", Type::function({INT}, INT)), nullptr);
    EXPECT_EQ(registry.find("stage::Actor::count", Type::function({STRING}, INT)), nullptr);
}

// The constructor, the methods and the classes of the host are found by name and type in a .ikb file.
TEST(HostClassTests, registryFindsMethodsByQualifiedName)
{
    const auto& registry = stageRegistry();
    const auto actor = registry.findModule("stage")->findClass("Actor")->type();
    EXPECT_NE(registry.find("stage::Actor::move", Type::function({actor, INT}, NONE)), nullptr);
    EXPECT_NE(registry.find("stage::Actor::init", Type::function({STRING}, actor)), nullptr);
    EXPECT_EQ(registry.find("stage::Actor::move", Type::function({INT}, NONE)), nullptr);
    EXPECT_EQ(registry.find("stage::Nobody::move", Type::function({actor, INT}, NONE)), nullptr);
}

// T58: the methods of the basic types are functions of the registry of the compilation: they work in an application
// with the standard library (also from the .ikb), and without its library they are not there.
TEST(HostClassTests, methodsOfBasicTypesFromTheRegistry)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run("import io;\nio::println(\" hana \".trim().toUpper());\n2.5.round();\n", gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output, "HANA\n");
        ASSERT_TRUE(result.value.has_value());
        EXPECT_EQ(result.value->toIkiInt64(), 3);
    }

    NativeRegistry sandbox;
    ::ikizama::core::stdlib::addStandardLibrary(sandbox, {"io", "math"});
    RunOptions options;
    options.natives = &sandbox;
    const auto withoutStrings = runSource(UnicodeString::fromUTF8("const _n = \"hana\".length();\n"), options);
    ASSERT_TRUE(withoutStrings.error.has_value());
    EXPECT_EQ(withoutStrings.error->code, "E0216");
    EXPECT_NE(withoutStrings.diagnostics.find("the library `strings` is not available"), std::string::npos)
        << withoutStrings.diagnostics;
    const auto withMath = runSource(UnicodeString::fromUTF8("2.5.round();\n"), options);
    ASSERT_FALSE(withMath.error.has_value()) << toString(*withMath.error) << withMath.diagnostics;
    EXPECT_EQ(withMath.value->toIkiInt64(), 3);
}

// T34c: a class of the host that implements the constraints with its native methods.
TEST(HostClassTests, operators)
{
    // T34d: the operators of a class of the host, also through a type parameter.
    for (const bool gcStress : {false, true}) {
        const auto result = run(R"(
import io;
import stage;
use stage::Tag;

fun twice<T : add + negate>(value : T) : T {
    return -(value + value);
}

io::println(Tag("a") + Tag("b"));
io::println(3 * Tag("ab"));
io::println(-Tag("abc"));
io::println(twice(Tag("xy")));
)",
                                gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output, "#ab\n#ababab\n#cba\n#yxyx\n");
    }
}

TEST(HostClassTests, contracts)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run(R"(
import io;
import math;
import stage;
use stage::Tag;

const counts : map<Tag, int> = {Tag("a"): 1, Tag("bb"): 2};
counts[Tag("a")] = 3;
io::println(counts[Tag("a")] + counts.length());
io::println(Tag("a") == Tag("a"));
io::println(Tag("a") === Tag("a"));
io::println(Tag("a") < Tag("b"));
io::println(math::max(Tag("x"), Tag("y")));
io::println($"{Tag("z")}!");
)",
                                gcStress);
        ASSERT_FALSE(result.error.has_value()) << toString(*result.error) << result.diagnostics;
        EXPECT_EQ(result.output, "5\ntrue\nfalse\ntrue\n#y\n#z!\n");
    }
}
