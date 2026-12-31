// T45: the embedding API (ikizama/embed.h), from the point of view of an application.

#include <ikizama/embed.h>
#include <ikizama/tests/global/componentsmodule.h>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <sstream>
#include <thread>

using namespace ::ikizama::embed;
using ::ikizama::core::common::GarbageObjectsListType;

namespace {

// A VM whose io::print goes to a string.
struct TestVm
{
    explicit TestVm(Options options = {})
    {
        if (!options.onOutput) {
            options.onOutput = [this](std::string_view text) {
                output += text;
            };
        }

        vm = std::make_unique<Vm>(std::move(options));
    }

    // Compiles and runs; fails the test on errors.
    void run(const std::string& source)
    {
        auto program = vm->compile(source, "test.iki");
        ASSERT_TRUE(program.ok()) << program.error().text;
        auto result = vm->run(program.value());
        ASSERT_TRUE(result.ok()) << result.error().text;
    }

    std::string output;
    std::unique_ptr<Vm> vm;
};

} // namespace

TEST(EmbedTests, compileRunCallAndExports)
{
    TestVm t;
    t.run(R"(
import io;
export var counter = 10;
export const name = "ikizama";
export fun add(a : int, b : int) : int {
    return a + b;
}
export namespace geo {
    fun area(w : real, h : real) : real {
        return w * h;
    }
}
fun hidden() {
}
io::println("ran");
)");
    EXPECT_EQ(t.output, "ran\n");

    auto sum = t.vm->call("add", {Value(40), Value(2)});
    ASSERT_TRUE(sum.ok()) << sum.error().text;
    EXPECT_EQ(sum.value().asInt(), 42);

    auto area = t.vm->call("geo::area", {2.0, 3.5});
    ASSERT_TRUE(area.ok()) << area.error().text;
    EXPECT_DOUBLE_EQ(area.value().asReal(), 7.0);

    EXPECT_EQ(t.vm->get("counter").value().asInt(), 10);
    EXPECT_EQ(t.vm->get("name").value().asString(), "ikizama");
    EXPECT_FALSE(t.vm->set("counter", Value(11)).has_value());
    EXPECT_EQ(t.vm->get("counter").value().asInt(), 11);

    // Not exported, wrong kind, wrong types: usage errors, the VM is still usable.
    EXPECT_EQ(t.vm->call("hidden").error().kind, Error::Kind::Usage);
    EXPECT_EQ(t.vm->set("name", Value("x"))->kind, Error::Kind::Usage);
    EXPECT_EQ(t.vm->set("counter", Value("x"))->kind, Error::Kind::Usage);
    const auto wrong = t.vm->call("add", {Value(1), Value("two")});
    ASSERT_FALSE(wrong.ok());
    EXPECT_EQ(wrong.error().message, "argument 2: expected `int`, found `string`");
    EXPECT_EQ(t.vm->call("add", {Value(1)}).error().kind, Error::Kind::Usage);
    EXPECT_EQ(t.vm->call("add", {Value(1), Value(2)}).value().asInt(), 3);
}

// T32b: the value of an enum reaches the host as its int, and comes back as the value of its enum (tagged): compared,
// tested and printed like the values made by the program, also before the program used the enum.
TEST(EmbedTests, valuesOfEnumsFromTheHost)
{
    TestVm t;
    t.run(R"(
import io;
enum Color { Red, Green = 5 }
enum Mood { Calm }
export var favorite : Color? = none;
export fun describe(c : Color) : string {
    return $"{c} {c == Color::Green}";
}
export fun which(x : Color | int) : string {
    return typeof(x);
}
export fun mood(m : Mood) : string {
    const any : Mood | int = m;
    return $"{any}";
}
export fun green() : Color {
    return Color::Green;
}
export fun favoriteText() : string {
    return $"{favorite}";
}
)");
    const auto green = t.vm->call("green");
    ASSERT_TRUE(green.ok()) << green.error().text;
    EXPECT_EQ(green.value().asInt(), 5);
    EXPECT_EQ(t.vm->call("describe", {green.value()}).value().asString(), "Color::Green true");
    EXPECT_EQ(t.vm->call("describe", {Value(0)}).value().asString(), "Color::Red false");
    // A union with an int: the int.
    EXPECT_EQ(t.vm->call("which", {Value(5)}).value().asString(), "int");
    // An enum that the program has not used yet: tagged, printed by its value until the program makes one of its values.
    EXPECT_EQ(t.vm->call("mood", {Value(0)}).value().asString(), "Mood(0)");
    EXPECT_FALSE(t.vm->set("favorite", Value(5)).has_value());
    EXPECT_EQ(t.vm->call("favoriteText").value().asString(), "Color::Green");
}

// T64: the value of an enum with data reaches the host as an opaque value, given back to the program.
TEST(EmbedTests, valuesOfEnumsWithData)
{
    TestVm t;
    t.run(R"(
enum Shape { Empty, Circle(real) }
export fun circle(r : real) : Shape {
    return Shape::Circle(r);
}
export fun describe(s : Shape) : string {
    if (s is Shape::Circle) {
        return $"{s} {s.0}";
    }
    return s.name();
}
)");
    const auto circle = t.vm->call("circle", {Value(1.5)});
    ASSERT_TRUE(circle.ok()) << circle.error().text;
    EXPECT_EQ(circle.value().kind(), Value::Kind::Object);
    t.vm->collectGarbage();
    const auto text = t.vm->call("describe", {circle.value()});
    ASSERT_TRUE(text.ok()) << text.error().text;
    EXPECT_EQ(text.value().asString(), "Shape::Circle(1.5) 1.5");
    // Not a value of the enum.
    EXPECT_FALSE(t.vm->call("describe", {Value(1)}).ok());
}

TEST(EmbedTests, programExports)
{
    Vm vm;
    auto program = vm.compile("export var x = 1; export fun f() : int { return 2; } var y = 3; y = x;");
    ASSERT_TRUE(program.ok()) << program.error().text;
    const auto& exports = program.value().exports();
    ASSERT_EQ(exports.size(), 2u);
    EXPECT_EQ(exports[0].name, "f");
    EXPECT_EQ(exports[0].kind, Export::Kind::Function);
    EXPECT_EQ(exports[0].type.toString(), "() -> int");
    EXPECT_EQ(exports[1].name, "x");
    EXPECT_EQ(exports[1].kind, Export::Kind::Variable);
}

// T61: the public static members of the exported classes are exports of the program (`Point::count`).
TEST(EmbedTests, staticMembersAreExports)
{
    TestVm t;
    t.run(R"(
export class Point {
    public static var count = 1;
    protected static var shared = 2;
    static var hidden = 3;
    static fun twice(x : int) : int { return 2 * x + Point::shared + Point::hidden - 5; }
}
class Private { public static var n = 4; }
Private::n += 1;
)");
    auto count = t.vm->get("Point::count");
    ASSERT_TRUE(count.ok()) << count.error().text;
    EXPECT_EQ(count.value().asInt(), 1);
    EXPECT_FALSE(t.vm->set("Point::count", Value(5)).has_value());
    EXPECT_EQ(t.vm->get("Point::count").value().asInt(), 5);
    auto twice = t.vm->call("Point::twice", {Value(21)});
    ASSERT_TRUE(twice.ok()) << twice.error().text;
    EXPECT_EQ(twice.value().asInt(), 42);
    EXPECT_FALSE(t.vm->get("Point::shared").ok());
    EXPECT_FALSE(t.vm->get("Point::hidden").ok());
    EXPECT_FALSE(t.vm->get("Private::n").ok());
}

TEST(EmbedTests, errorsAreValues)
{
    TestVm t;
    const auto compile = t.vm->compile("var a : int = \"text\";", "bad.iki");
    ASSERT_FALSE(compile.ok());
    EXPECT_EQ(compile.error().kind, Error::Kind::Compile);
    EXPECT_EQ(compile.error().code, "E0300");
    EXPECT_NE(compile.error().text.find("--> bad.iki:1:15"), std::string::npos) << compile.error().text;

    // A runtime error in a call: the VM goes on.
    t.run("export fun divide(a : int, b : int) : int {\n    return a / b;\n}");
    const auto failed = t.vm->call("divide", {Value(1), Value(0)});
    ASSERT_FALSE(failed.ok());
    EXPECT_EQ(failed.error().kind, Error::Kind::Runtime);
    EXPECT_EQ(failed.error().code, "E0500");
    EXPECT_NE(failed.error().text.find("2 |     return a / b;"), std::string::npos) << failed.error().text;
    EXPECT_NE(failed.error().text.find("at <host> (native)"), std::string::npos) << failed.error().text;
    EXPECT_EQ(t.vm->call("divide", {Value(9), Value(3)}).value().asInt(), 3);

    // A runtime error of the top-level code: the program cannot be called.
    auto program = t.vm->compile("export fun f() : int { return 1; }\nvar zero = 0;\nzero = 1 / zero;");
    ASSERT_TRUE(program.ok());
    EXPECT_EQ(t.vm->run(program.value()).error().code, "E0500");
    EXPECT_EQ(t.vm->call("f").error().kind, Error::Kind::Usage);

    // Nothing ran.
    Vm empty;
    EXPECT_EQ(empty.call("f").error().kind, Error::Kind::Usage);
    EXPECT_EQ(empty.load(std::vector<std::byte>(10)).error().kind, Error::Kind::Load);
}

// T63: the host names the parameters of its functions and gives their default values; a function of the script with
// default values is called by the host with all its arguments.
TEST(EmbedTests, namesAndDefaultValuesOfTheHost)
{
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    Library(registry, "game")
        .function("bonus",
                  [](std::int64_t level, std::int64_t extra) { return level * 10 + extra; },
                  {"level", {"extra", Variant(std::int64_t{5})}});

    TestVm t(Options{.natives = &registry});
    t.run(R"(
import game;
export fun play(level : int, times : int = 2) : int {
    return game::bonus(level) + game::bonus(extra: times, level: level);
}
)");
    EXPECT_EQ(t.vm->call("play", {Value(3), Value(1)}).value().asInt(), 35 + 31);
}

TEST(EmbedTests, functionsOfTheHost)
{
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    int notified = 0;
    Library(registry, "game")
        .function("score",
                  [](std::int64_t level, double bonus) { return level * 100 + static_cast<std::int64_t>(bonus); })
        .function("title", [](std::string name) { return "~ " + name + " ~"; })
        .function("notify", [&notified]() { ++notified; })
        .function("fail", [](bool host) -> bool {
            if (host) {
                throw HostError("the save file is locked");
            }

            throw std::runtime_error("disk on fire");
        });

    TestVm t(Options{.natives = &registry});
    t.run(R"(
import game;
import io;
export fun play(level : int) : string {
    game::notify();
    return game::title("level " + game::score(level, 0.5));
}
export fun broken(host : bool) : bool {
    return game::fail(host);
}
)");
    EXPECT_EQ(t.vm->call("play", {Value(3)}).value().asString(), "~ level 300 ~");
    EXPECT_EQ(notified, 1);

    for (const bool host : {true, false}) {
        const auto failed = t.vm->call("broken", {Value(host)});
        ASSERT_FALSE(failed.ok());
        EXPECT_EQ(failed.error().code, "E0508");
        EXPECT_EQ(failed.error().message, host ? "the save file is locked" : "error in the host: disk on fire");
        EXPECT_NE(failed.error().text.find("at game::fail (native)"), std::string::npos) << failed.error().text;
    }
}

// T65: bytes between the host and the scripts: Value::Kind::Bytes, and `Bytes` in the typed functions of the host.
TEST(EmbedTests, bytesAndTheHost)
{
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    Library(registry, "codec")
        .function("checksum",
                  [](const Bytes& data) {
                      std::int64_t sum = 0;

                      for (const auto byte : data) {
                          sum += byte;
                      }

                      return sum;
                  })
        .function("header",
                  [](std::int64_t size) { return Bytes{0x89, 'P', 'N', 'G', static_cast<std::uint8_t>(size)}; });

    TestVm t(Options{.natives = &registry});
    t.run(R"(
import codec;
import io;
export fun sum(data : bytes) : int {
    return codec::checksum(data) + data.length();
}
export fun header() : bytes {
    return codec::header(255);
}
io::println(codec::header(0));
)");
    EXPECT_EQ(t.output, "b\"\\x89PNG\\x00\"\n");
    const auto sum = t.vm->call("sum", {Value(Bytes{1, 2, 255})});
    ASSERT_TRUE(sum.ok()) << sum.error().text;
    EXPECT_EQ(sum.value().asInt(), 258 + 3);
    const auto header = t.vm->call("header", {});
    ASSERT_TRUE(header.ok()) << header.error().text;
    ASSERT_EQ(header.value().kind(), Value::Kind::Bytes);
    EXPECT_EQ(header.value().asBytes(), (Bytes{0x89, 'P', 'N', 'G', 255}));
    EXPECT_EQ(header.value().toString(), "b\"\\x89PNG\\xff\"");
    // A string is not bytes.
    const auto wrong = t.vm->call("sum", {Value("text")});
    ASSERT_FALSE(wrong.ok());
}

TEST(EmbedTests, nestedCallsHostScriptHost)
{
    // host -> script `outer` -> host `apply` -> script function value -> host `log` -> ...
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    Vm* vm = nullptr;
    std::string log;
    const auto intToInt = Type::function({Type(VariableType::Int)}, Type(VariableType::Int));
    registry.module("host").add("apply",
                                Type::function({intToInt, Type(VariableType::Int)}, Type(VariableType::Int)),
                                [&](NativeContext& context, std::span<const Constant> args) {
                                    const auto f = Value::fromConstant(*vm, args[0], intToInt);
                                    const auto x = Value::fromConstant(*vm, args[1], Type(VariableType::Int));
                                    auto result = vm->invoke(f, {x});

                                    if (!result.ok()) {
                                        // The error of the script goes on as an error of this function.
                                        throw HostError(result.error().message);
                                    }

                                    return result.value().toConstant(context);
                                });
    Library(registry, "host").function("log", [&log](std::string text) { log += text + ";"; });

    TestVm t(Options{.natives = &registry});
    vm = t.vm.get();
    t.run(R"(
import host;
fun square(x : int) : int {
    host::log("square " + x);
    return x * x;
}
fun twice(x : int) : int {
    return host::apply(square, x) * 2;
}
fun fails(x : int) : int {
    return x / 0;
}
export fun outer(x : int) : int {
    return host::apply(twice, x) + 1;
}
export fun failing() : int {
    return host::apply(fails, 1);
}
)");
    const auto result = t.vm->call("outer", {Value(3)});
    ASSERT_TRUE(result.ok()) << result.error().text;
    EXPECT_EQ(result.value().asInt(), 19);
    EXPECT_EQ(log, "square 3;");

    const auto failed = t.vm->call("failing");
    ASSERT_FALSE(failed.ok());
    EXPECT_EQ(failed.error().code, "E0508");
    EXPECT_EQ(failed.error().message, "integer division by 0");
    // The VM is consistent after the error inside the nested call.
    EXPECT_EQ(t.vm->call("outer", {Value(2)}).value().asInt(), 9);
}

TEST(EmbedTests, callsFromTheHostWhileTheTopLevelRuns)
{
    // U10: an event loop run by a native function (`ui::run()`) calls the handlers the script gave it while the top level
    // is still running; a runtime error of a handler goes back to the host, and the top level goes on after the loop.
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    Vm* vm = nullptr;
    const auto handlerType = Type::function({Type(VariableType::Int)}, Type());
    std::vector<Value> handlers;
    std::vector<std::string> errors;
    auto& loop = registry.module("loop");
    loop.add("on", Type::function({handlerType}, Type()), [&](NativeContext&, std::span<const Constant> args) {
        handlers.push_back(Value::fromConstant(*vm, args[0], handlerType));
        return createConstant();
    });
    loop.add("run", Type::function({}, Type()), [&](NativeContext&, std::span<const Constant>) {
        for (int event = 1; event <= 3; ++event) {
            for (const auto& handler : handlers) {
                if (auto result = vm->invoke(handler, {Value(event)}); !result.ok()) {
                    errors.push_back(result.error().message);
                }
            }
        }

        return createConstant();
    });

    TestVm t(Options{.natives = &registry});
    vm = t.vm.get();
    t.run(R"(
import loop;
import io;
var total = 0;
loop::on(fun (n) { total += n; });
loop::on(fun (n) { if (n == 2) { panic("two"); } });
loop::run();
io::println("after the loop: " + total);
export fun sum() : int { return total; }
)");
    EXPECT_EQ(t.output, "after the loop: 6\n");
    EXPECT_EQ(errors, std::vector<std::string>{"two"});
    EXPECT_EQ(t.vm->call("sum").value().asInt(), 6);
}

TEST(EmbedTests, functionValuesAndInstances)
{
    TestVm t;
    t.run(R"(
class Counter {
    public var count : int;
    fun next() : int {
        this.count = this.count + 1;
        return this.count;
    }
}
export fun make() : Counter {
    return Counter();
}
export fun read(c : Counter) : int {
    return c.count;
}
export fun stepper(c : Counter) : () -> int {
    return c.next;
}
)");
    auto counter = t.vm->call("make");
    ASSERT_TRUE(counter.ok()) << counter.error().text;
    EXPECT_EQ(counter.value().kind(), Value::Kind::Object);
    EXPECT_EQ(counter.value().toString(), "<Counter>");

    auto step = t.vm->call("stepper", {counter.value()});
    ASSERT_TRUE(step.ok()) << step.error().text;

    // The instance and the bound method survive collections while the host holds them.
    for (int i = 0; i < 3; ++i) {
        t.vm->collectGarbage();
        ASSERT_TRUE(t.vm->invoke(step.value()).ok());
    }

    EXPECT_EQ(t.vm->call("read", {counter.value()}).value().asInt(), 3);

    // A value of another VM is refused.
    TestVm other;
    other.run("export fun f() {}");
    EXPECT_EQ(other.vm->invoke(step.value()).error().kind, Error::Kind::Usage);

    const auto expired = step.value();
    t.vm.reset();
    EXPECT_TRUE(expired.isExpired());
}

// T45a: the host names the functions it gets: exported, returned by the script, not exported.
// U14: a function called with Constants: the values keep what a Value does not hold (the enum of an int).
TEST(EmbedTests, functionsCalledWithConstants)
{
    TestVm t;
    t.run(R"src(
enum Mood { Calm, Angry }
export fun next(mood : Mood) : Mood { return if (mood == Mood::Calm) Mood::Angry else Mood::Calm; }
export fun calm() : Mood { return Mood::Calm; }
export fun shown(mood : Mood) : string { return $"{mood}"; }
var zero = 0;
export fun fails() : int { return 1 / zero; }
)src");
    const auto function = [&t](const char* name) {
        const auto value = t.vm->get(name);
        EXPECT_TRUE(value.ok()) << name;
        return value.value().toConstant(t.vm->machine());
    };
    const auto calm = t.vm->invokeConstant(function("calm"));
    ASSERT_TRUE(calm.ok()) << calm.error().text;
    const auto angry = t.vm->invokeConstant(function("next"), std::span(&calm.value(), 1));
    ASSERT_TRUE(angry.ok()) << angry.error().text;
    EXPECT_EQ(angry.value().p.data.tag, calm.value().p.data.tag);
    EXPECT_NE(angry.value().p.data.tag, createConstant().p.data.tag);
    const auto shown = t.vm->invokeConstant(function("shown"), std::span(&angry.value(), 1));
    ASSERT_TRUE(shown.ok()) << shown.error().text;
    EXPECT_EQ(*shown.value().p.data.as.ikiObject->toRawStringPtr(), "Mood::Angry");
    // The errors are values.
    const auto failed = t.vm->invokeConstant(function("fails"));
    ASSERT_FALSE(failed.ok());
    EXPECT_EQ(failed.error().code, "E0500");
    const auto notAFunction = t.vm->invokeConstant(angry.value());
    ASSERT_FALSE(notAFunction.ok());
    EXPECT_EQ(notAFunction.error().kind, Error::Kind::Usage);
}

TEST(EmbedTests, functionNames)
{
    TestVm t;
    t.run(R"(
fun outro() {}
export fun intro() {}
export fun pick(first : bool) : () -> none {
    if (first) {
        return intro;
    }
    return outro;
}
export var count = 3;
)");
    auto intro = t.vm->get("intro");
    ASSERT_TRUE(intro.ok()) << intro.error().text;
    EXPECT_EQ(intro.value().functionName(), "intro");
    auto outro = t.vm->call("pick", {false});
    ASSERT_TRUE(outro.ok()) << outro.error().text;
    EXPECT_EQ(outro.value().functionName(), "outro");
    EXPECT_EQ(t.vm->call("pick", {true}).value().functionName(), "intro");
    EXPECT_EQ(t.vm->get("count").value().functionName(), "");
    EXPECT_EQ(Value(42).functionName(), "");
    const auto expired = outro.value();
    t.vm.reset();
    EXPECT_EQ(expired.functionName(), "");
}

TEST(EmbedTests, hostObjectsAreCollectedWhenNotHeld)
{
    static std::atomic<int> alive{0};
    NativeRegistry registry;
    auto& klass = registry.module("res").addClass("Texture");
    registry.module("res").add(
        "load", Type::function({}, klass.type()), [&klass](NativeContext& context, std::span<const Constant>) {
            ++alive;
            return context.makeInstance(klass, std::shared_ptr<int>(new int(7), [](int* p) {
                                            --alive;
                                            delete p;
                                        }));
        });

    TestVm t(Options{.natives = &registry});
    t.run(
        "import res;\nexport fun load() : res::Texture {\n    return res::load();\n}\nexport fun "
        "loadMany() {\n    for (var i = 0; i < 100; i = i + 1) {\n        res::load();\n    }\n}");
    auto kept = t.vm->call("load");
    ASSERT_TRUE(kept.ok());
    EXPECT_EQ(*kept.value().hostData<int>(), 7);
    ASSERT_TRUE(t.vm->call("loadMany").ok());
    t.vm->collectGarbage();
    EXPECT_EQ(alive.load(), 1); // only the one the host holds
    kept = Value();
    t.vm->collectGarbage();
    EXPECT_EQ(alive.load(), 0);
}

TEST(EmbedTests, limitsAndInterrupt)
{
    // Steps: each call has its own budget.
    {
        TestVm t(Options{.stepLimit = 1000});
        t.run(
            "export fun loop(n : int) : int {\n    var i = 0;\n    while (i < n) {\n        i = i + 1;\n    }\n    "
            "return i;\n}");
        EXPECT_EQ(t.vm->call("loop", {Value(500)}).value().asInt(), 500);
        EXPECT_EQ(t.vm->call("loop", {Value(500)}).value().asInt(), 500);
        EXPECT_EQ(t.vm->call("loop", {Value(5000)}).error().code, "E0504");
    }
    // Memory.
    {
        TestVm t(Options{.memoryLimit = 1 << 20});
        t.run(
            "export fun grow() : int {\n    var text = \"x\";\n    while (true) {\n        text = text + text;\n    "
            "}\n    return 0;\n}");
        const auto failed = t.vm->call("grow");
        ASSERT_FALSE(failed.ok());
        EXPECT_EQ(failed.error().code, "E0506");
        t.vm->collectGarbage();
        EXPECT_LT(t.vm->memoryInUse(), std::size_t(1) << 20);
    }
    // Interrupt from another thread.
    {
        TestVm t;
        t.run("export fun forever() {\n    while (true) {\n    }\n}");
        std::thread stopper([&t] {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            t.vm->interrupt();
        });
        const auto stopped = t.vm->call("forever");
        stopper.join();
        ASSERT_FALSE(stopped.ok());
        EXPECT_EQ(stopped.error().code, "E0507");
    }
    // T44: a regular expression that tries too many ways, one native call.
    {
        const auto* const source =
            "import regex;\nexport fun slow() : bool {\n    return regex::Regex(\"(a+)+b\").contains(\"a\".repeat(60));\n}";
        TestVm limited(Options{.stepLimit = 100000});
        limited.run(source);
        EXPECT_EQ(limited.vm->call("slow").error().code, "E0504");
        TestVm t;
        t.run(source);
        std::thread stopper([&t] {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            t.vm->interrupt();
        });
        const auto stopped = t.vm->call("slow");
        stopper.join();
        ASSERT_FALSE(stopped.ok());
        EXPECT_EQ(stopped.error().code, "E0507");
    }
    // T82: a program that waits, also for longer than the clocks can tell.
    {
        const auto* const source =
            "import time;\nexport fun wait() {\n    time::sleep(time::Duration::milliseconds(9223372036854775807));\n}";
        TestVm limited(Options{.stepLimit = 5});
        limited.run(source);
        EXPECT_EQ(limited.vm->call("wait").error().code, "E0504");
        TestVm t;
        t.run(source);
        std::thread stopper([&t] {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            t.vm->interrupt();
        });
        const auto stopped = t.vm->call("wait");
        stopper.join();
        ASSERT_FALSE(stopped.ok());
        EXPECT_EQ(stopped.error().code, "E0507");
    }
}

// T85: the time measured by the host is the reason of the interruption; one that came too late is forgotten.
TEST(EmbedTests, timeLimitOfTheHost)
{
    TestVm t;
    t.run("export fun forever() {\n    while (true) {\n    }\n}\nexport fun once() : int {\n    return 1;\n}");
    t.vm->interrupt(std::chrono::milliseconds(1500));
    const auto stopped = t.vm->call("forever");
    ASSERT_FALSE(stopped.ok());
    EXPECT_EQ(stopped.error().code, "E0507");
    EXPECT_EQ(stopped.error().message, "time limit exceeded: the program ran for more than 1.5 seconds");

    // The next interruption has its own reason.
    t.vm->interrupt();
    EXPECT_EQ(t.vm->call("forever").error().message, "interrupted by the host");

    t.vm->interrupt(std::chrono::milliseconds(1500));
    t.vm->cancelInterrupt();
    EXPECT_TRUE(t.vm->call("once").ok());
}

// T43: a generator is an object for the host: it keeps its place between the calls, survives the collections while the
// host holds it and is collected when nobody does; the limits stop a generator that never ends.
TEST(EmbedTests, generatorsAndTheHost)
{
    TestVm t(Options{.stepLimit = 100000});
    t.run(R"(
export fun counter(start : int) : generator<int> {
    var n = start;
    while (true) {
        yield n;
        n = n + 1;
    }
}
export fun take(g : generator<int>) : int {
    return g.next();
}
export fun drain(g : generator<int>) : int {
    var total = 0;
    for (v in g) {
        total = total + v;
    }
    return total;
}
export fun broken(zero : int) : generator<int> {
    yield 1;
    yield 1 / zero;
}
export fun many() {
    for (var i = 0; i < 100; i = i + 1) {
        counter(i).next();
    }
}
)");
    auto g = t.vm->call("counter", {Value(10)});
    ASSERT_TRUE(g.ok()) << g.error().text;
    EXPECT_EQ(g.value().kind(), Value::Kind::Object);

    for (int i = 0; i < 3; ++i) {
        t.vm->collectGarbage();
        EXPECT_EQ(t.vm->call("take", {g.value()}).value().asInt(), 10 + i);
    }

    // A generator that never ends meets the step limit; the VM goes on.
    EXPECT_EQ(t.vm->call("drain", {g.value()}).error().code, "E0504");
    auto other = t.vm->call("counter", {Value(0)});
    ASSERT_TRUE(other.ok()) << other.error().text;
    EXPECT_EQ(t.vm->call("take", {other.value()}).value().asInt(), 0);

    // An error in the body of a generator goes to the host, and the generator is over.
    auto failing = t.vm->call("broken", {Value(0)});
    ASSERT_TRUE(failing.ok()) << failing.error().text;
    EXPECT_EQ(t.vm->call("take", {failing.value()}).value().asInt(), 1);
    EXPECT_EQ(t.vm->call("take", {failing.value()}).error().code, "E0500");
    EXPECT_EQ(t.vm->call("take", {failing.value()}).error().code, "E0514");

    // The generators nobody holds are collected.
    g = t.vm->call("counter", {Value(0)});
    other = t.vm->call("counter", {Value(0)});
    failing = t.vm->call("broken", {Value(0)});
    t.vm->collectGarbage();
    const auto before = t.vm->memoryInUse();
    ASSERT_TRUE(t.vm->call("many").ok());
    t.vm->collectGarbage();
    EXPECT_EQ(t.vm->memoryInUse(), before);
}

// T44h: lists that share their elements: 40 small instances whose text would have 2^40 parts.
TEST(EmbedTests, theTextOfAValueIsUnderTheMemoryLimit)
{
    TestVm t(Options{.memoryLimit = 1 << 20});
    t.run(R"src(
import debug;

class Pair {
    var parts : list<Pair>;

    fun init(parts : list<Pair>) {
        this.parts = parts;
    }
}

export fun show() : string {
    var pair = Pair([]);
    for (i in range(0, 40)) {
        pair = Pair([pair, pair]);
    }
    return debug::inspect(pair);
}
)src");
    const auto failed = t.vm->call("show");
    ASSERT_FALSE(failed.ok());
    EXPECT_EQ(failed.error().code, "E0506");
}

// T47: the memory limit counts the growth of the containers (a list that grows without new objects), and a script can
// catch it: the variables of the `try` block go with the error.
TEST(EmbedTests, theMemoryLimitCanBeCaught)
{
    TestVm t(Options{.memoryLimit = 1 << 20});
    t.run(R"src(
export fun fill() : int {
    const numbers : list<int> = [];
    while (true) {
        numbers.push(1);
    }
    return numbers.length();
}

export fun build() : string {
    var count = 0;
    try {
        // Dropped with the block when the error leaves it: the catch block can allocate.
        const parts : list<string> = [];
        while (true) {
            parts.push($"part {parts.length()}");
            count = parts.length();
        }
    } catch (e) {
        return $"{e.code} after {count > 1000}";
    }
    return "";
}
)src");
    EXPECT_EQ(t.vm->call("fill").error().code, "E0506");
    t.vm->collectGarbage();
    EXPECT_LT(t.vm->memoryInUse(), std::size_t(1) << 20);
    const auto built = t.vm->call("build");
    ASSERT_TRUE(built.ok()) << built.error().message;
    EXPECT_EQ(built.value().asString(), "E0506 after true");
    // The script let go of the parts: it can run again.
    EXPECT_EQ(t.vm->call("build").value().asString(), "E0506 after true");
}

// T42: the limits of the host on the time are not runtime errors that a script can catch; the handlers of a script work across the
// calls between the host and the script, and the VM stays consistent after an error that leaves them.
TEST(EmbedTests, errorHandlingAndTheHost)
{
    {
        TestVm t(Options{.stepLimit = 1000});
        t.run(
            "export fun loop() : int {\n    try {\n        while (true) {\n        }\n    } catch (_e) {\n        "
            "return 1;\n    }\n    return 0;\n}");
        EXPECT_EQ(t.vm->call("loop").error().code, "E0504");
    }
    {
        TestVm t(Options{.memoryLimit = 1 << 20});
        t.run(
            "export fun grow() : int {\n    var text = \"x\";\n    try {\n        while (true) {\n            text = "
            "text + text;\n        }\n    } finally {\n        text = \"\";\n    }\n    return 0;\n}");
        EXPECT_EQ(t.vm->call("grow").error().code, "E0506");
    }

    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    Vm* vm = nullptr;
    const auto intToInt = Type::function({Type(VariableType::Int)}, Type(VariableType::Int));
    registry.module("host").add("apply",
                                Type::function({intToInt, Type(VariableType::Int)}, Type(VariableType::Int)),
                                [&](NativeContext& context, std::span<const Constant> args) {
                                    const auto f = Value::fromConstant(*vm, args[0], intToInt);
                                    auto result =
                                        vm->invoke(f, {Value::fromConstant(*vm, args[1], Type(VariableType::Int))});
                                    if (!result.ok()) {
                                        throw HostError(result.error().code + " " + result.error().message);
                                    }

                                    return result.value().toConstant(context);
                                });
    TestVm t(Options{.natives = &registry});
    vm = t.vm.get();
    t.run(R"(
import host;
fun fails(x : int) : int {
    return x / 0;
}
fun safe(x : int) : int {
    try {
        return x / 0;
    } catch (_e) {
        return -x;
    }
}
export fun outside() : string {
    try {
        return $"{host::apply(fails, 1)}";
    } catch (e) {
        return e.code + ": " + e.message;
    }
}
export fun inside() : int {
    return host::apply(safe, 5);
}
export fun stops() : int {
    try {
        return 1;
    } finally {
        panic("stopped in the finally block");
    }
}
export fun make() : error {
    return error("made", "my.code");
}
)");
    // An error in a function called by the host from a native function: the native function fails (E0508), which the
    // script catches.
    EXPECT_EQ(t.vm->call("outside").value().asString(), "E0508: E0500 integer division by 0");
    // A handler of a function called by the host.
    EXPECT_EQ(t.vm->call("inside").value().asInt(), -5);
    const auto stopped = t.vm->call("stops");
    ASSERT_FALSE(stopped.ok());
    EXPECT_EQ(stopped.error().code, "E0513");
    EXPECT_EQ(stopped.error().message, "stopped in the finally block");
    // Consistent after the error.
    EXPECT_EQ(t.vm->call("inside").value().asInt(), -5);
    EXPECT_EQ(t.vm->call("outside").value().asString(), "E0508: E0500 integer division by 0");
    // An error reaches the host as an opaque value.
    const auto made = t.vm->call("make");
    ASSERT_TRUE(made.ok()) << made.error().text;
    EXPECT_EQ(made.value().kind(), Value::Kind::Object);
    EXPECT_EQ(made.value().toString(), "<error>");
}

// T33: the types of the values of a generic function are known only to the compiler: the host cannot call it (its
// non-generic callers it can).
TEST(EmbedTests, genericFunctions)
{
    TestVm t;
    t.run(
        "export fun id<T>(x : T) : T {\n    return x;\n}\nexport fun twice(x : int) : int {\n    return id(x) * 2;\n}");
    EXPECT_EQ(t.vm->call("twice", {Value(4)}).value().asInt(), 8);
    const auto direct = t.vm->call("id", {Value(4)});
    ASSERT_FALSE(direct.ok());
    EXPECT_EQ(direct.error().kind, Error::Kind::Usage);
    EXPECT_EQ(direct.error().message, "`id` is a generic function: the host cannot call it");
    const auto value = t.vm->get("id");
    ASSERT_TRUE(value.ok());
    EXPECT_EQ(t.vm->invoke(value.value(), {Value(4)}).error().kind, Error::Kind::Usage);
}

TEST(EmbedTests, sandboxAndBytecode)
{
    // A sandbox without io.
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry, {"math"});
    Vm sandbox(Options{.natives = &registry});
    EXPECT_EQ(sandbox.compile("import io;").error().code, "E0214");
    ASSERT_TRUE(sandbox.compile("import math;\nexport fun f() : int {\n    return math::abs(-3);\n}").ok());

    // Compiled once, saved as .ikb, loaded by another VM.
    TestVm t;
    auto program =
        t.vm->compile("import io;\nexport fun hello(name : string) {\n    io::println(\"hello \" + name);\n}");
    ASSERT_TRUE(program.ok());
    const auto bytes = program.value().bytecode();
    TestVm other;
    auto loaded = other.vm->load(bytes, "hello.ikb");
    ASSERT_TRUE(loaded.ok()) << loaded.error().text;
    ASSERT_TRUE(other.vm->run(loaded.value()).ok());
    ASSERT_TRUE(other.vm->call("hello", {Value("ikb")}).ok());
    EXPECT_EQ(other.output, "hello ikb\n");
}

// T28: compiled libraries, from the bytes the application has (e.g. the files of a mod).
TEST(EmbedTests, compiledLibraries)
{
    ::ikizama::core::common::MemoryLibraryLoader libraries(&::ikizama::core::stdlib::standardLibrary());
    TestVm t(Options{.libraries = &libraries});
    auto library = t.vm->compileLibrary(R"(
import io;
export var greeted = 0;
export class Greeter {
    public var name : string;
    fun init(name : string) { this.name = name; }
    fun greet() { greeted = greeted + 1; io::println("hello " + this.name); }
}
)",
                                        "greetings",
                                        "1.0.0",
                                        "greetings.iki");
    ASSERT_TRUE(library.ok()) << library.error().text;
    libraries.add("greetings", library.value());

    auto program = t.vm->compile(R"(import greetings;
export fun run() : int {
    greetings::Greeter("hana").greet();
    return greetings::greeted;
}
)");
    ASSERT_TRUE(program.ok()) << program.error().text;
    ASSERT_TRUE(t.vm->run(program.value()).ok());
    EXPECT_EQ(t.vm->call("run", {}).value().asInt(), 1);
    EXPECT_EQ(t.vm->call("run", {}).value().asInt(), 2);
    EXPECT_EQ(t.output, "hello hana\nhello hana\n");

    // The program, saved, needs the library where it runs.
    TestVm other;
    auto loaded = other.vm->load(program.value().bytecode());
    ASSERT_TRUE(loaded.ok());
    const auto run = other.vm->run(loaded.value());
    ASSERT_FALSE(run.ok());
    EXPECT_EQ(run.error().kind, Error::Kind::Link);
    EXPECT_EQ(run.error().code, "E0600");
    EXPECT_EQ(run.error().message, "cannot find the library `greetings`");

    // A library is not a program; a library name must be a name.
    EXPECT_EQ(t.vm->load(library.value()).error().kind, Error::Kind::Load);
    EXPECT_EQ(t.vm->compileLibrary("", "two words", "1").error().kind, Error::Kind::Usage);
    EXPECT_EQ(t.vm->compileLibrary("1 +", "broken", "1").error().kind, Error::Kind::Compile);
}

TEST(EmbedTests, independentVmsInParallel)
{
    // One program, run by eight VMs in eight threads at the same time.
    Vm compiler;
    auto program = compiler.compile(R"(
class Box {
    public var value : int;
}
export fun work(seed : int) : int {
    var total = 0;
    for (var i = 0; i < 2000; i = i + 1) {
        const box = Box();
        box.value = seed + i;
        const text = "n" + box.value;
        total = total + box.value - seed;
    }
    return total;
}
)");
    ASSERT_TRUE(program.ok()) << program.error().text;

    std::vector<std::int64_t> results(8, -1);
    std::vector<std::thread> threads;

    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&, i] {
            Vm vm;

            if (vm.run(program.value()).ok()) {
                const auto result = vm.call("work", {Value(i)});
                results[static_cast<std::size_t>(i)] = result.ok() ? result.value().asInt() : -2;
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    for (const auto result : results) {
        EXPECT_EQ(result, 1999 * 2000 / 2);
    }
}

namespace {

// T78a: the data of the classes of the typed API.
struct Item
{
    std::int64_t width = 0;
    std::string name = "item";
    virtual ~Item() = default;
};

struct Rectangle : Item
{
    std::int64_t height = 0;
};

} // namespace

namespace {

// T78b.
struct Signal
{
    std::vector<Value> handlers;
};

struct Counter
{
    std::int64_t count = 0;
};

} // namespace

TEST(EmbedTests, genericClassesOfTheHost)
{
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry, {"io"});
    Vm* vm = nullptr;
    Library ui(registry, "ui");
    const auto t = Type::typeParameter("T", "T");
    const auto handlerType = Type::function({t}, Type());
    // `ui::Signal<T>`: the host keeps the handlers (pinned Values) and calls them.
    auto signal = ui.klass<Signal>("Signal").typeParameters({t}).constructor([] { return Signal{}; });
    signal.native()
        .method("connect",
                Type::function({handlerType}, Type()),
                [&vm, handlerType](NativeContext&, std::span<const Constant> args) {
                    hostData<Signal>(args[0])->handlers.push_back(Value::fromConstant(*vm, args[1], handlerType));
                    return createConstant();
                })
        .method("emit", Type::function({t}, Type()), [&vm, t](NativeContext&, std::span<const Constant> args) {
            // A copy: a handler may connect another one.
            const auto handlers = hostData<Signal>(args[0])->handlers;

            for (const auto& handler : handlers) {
                const auto result = vm->invoke(handler, {Value::fromConstant(*vm, args[1], t)});

                if (!result.ok()) {
                    throw HostError(result.error().message);
                }
            }

            return createConstant();
        });
    // A generic base with typed members, and a subclass that gives it its type argument.
    auto counter =
        ui.klass<Counter>("Counted").typeParameters({t}).method("count", [](const Counter& c) { return c.count; });
    ui.klass<Counter>("Clicks")
        .base(counter, {Type(VariableType::Int)})
        .constructor([](std::int64_t start) { return Counter{start}; })
        .method("click", [](Counter& c) { ++c.count; });

    TestVm test(Options{.natives = &registry});
    vm = test.vm.get();
    test.run(R"(
import io;
import ui;
// The handlers are called back by the host: from a function that the host calls (not from the top-level code).
export fun main() {
    const changed = ui::Signal<int>();
    changed.connect((x) => io::println($"first {x}"));
    changed.connect((x) => io::println($"second {x * 2}"));
    changed.emit(21);
    const moved = ui::Signal<(int, string)>();
    moved.connect((p) => io::println($"moved {p.0} {p.1}"));
    moved.emit((3, "up"));
}
const clicks = ui::Clicks(1);
clicks.click();
const counted : ui::Counted<int> = clicks;
io::println(counted.count());
)");
    const auto result = test.vm->call("main");
    ASSERT_TRUE(result.ok()) << result.error().text;
    EXPECT_EQ(test.output, "2\nfirst 21\nsecond 42\nmoved 3 up\n");
}

// T78c: a class of the scripts extends a class of the host; the host calls the method it overrides.
TEST(EmbedTests, scriptsExtendTheClassesOfTheHost)
{
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry, {"io"});
    Library ui(registry, "ui");
    ui.klass<Item>("Item")
        .constructor([](std::string name) {
            Item i;
            i.name = std::move(name);
            return i;
        })
        .property(
            "width", [](const Item& i) { return i.width; }, [](Item& i, std::int64_t w) { i.width = w; })
        .method("paint", [](const Item& i, std::int64_t times) { return i.name + " x" + std::to_string(times); })
        .method("name", [](const Item& i) { return i.name; })
        .overridable({"paint"});

    TestVm t(Options{.natives = &registry});
    t.run(R"src(
import ui;

class Button : ui::Item {
    var pressed : int = 0;
    fun init() {
        super.init("button");
        this.width = 40;
    }
    override fun paint(times : int) : string {
        this.pressed += times;
        return $"[{super.paint(times)}] {this.pressed}";
    }
}

export fun button() : ui::Item {
    return Button();
}
export fun plain() : ui::Item {
    return ui::Item("plain");
}
)src");
    const auto button = t.vm->call("button");
    ASSERT_TRUE(button.ok()) << button.error().text;
    // The host reads its data, and calls the override.
    const auto* data = button.value().hostData<Item>();
    ASSERT_NE(data, nullptr);
    EXPECT_EQ(data->width, 40);
    EXPECT_EQ(data->name, "button");
    const auto painted = t.vm->callMethod(button.value(), "paint", {2});
    ASSERT_TRUE(painted.ok()) << painted.error().text;
    EXPECT_EQ(painted.value().asString(), "[button x2] 2");
    const auto again = t.vm->callMethod(button.value(), "paint", {3});
    ASSERT_TRUE(again.ok()) << again.error().text;
    EXPECT_EQ(again.value().asString(), "[button x3] 5");
    const auto name = t.vm->callMethod(button.value(), "name");
    ASSERT_TRUE(name.ok()) << name.error().text;
    EXPECT_EQ(name.value().asString(), "button");
    // An instance of the class of the host runs its own method.
    const auto plain = t.vm->call("plain");
    ASSERT_TRUE(plain.ok());
    const auto plainPaint = t.vm->callMethod(plain.value(), "paint", {1});
    ASSERT_TRUE(plainPaint.ok()) << plainPaint.error().text;
    EXPECT_EQ(plainPaint.value().asString(), "plain x1");
    // Wrong uses.
    EXPECT_FALSE(t.vm->callMethod(button.value(), "missing").ok());
    EXPECT_FALSE(t.vm->callMethod(button.value(), "paint", {"two"}).ok());
    EXPECT_FALSE(t.vm->callMethod(Value(3), "paint", {1}).ok());
}

TEST(EmbedTests, typedClassesWithPropertiesAndBases)
{
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry, {"io"});
    Library ui(registry, "ui");
    const auto& align = ui.enumeration("Align", {"Start", "Center", "End"});
    ui.enumeration("Weight", {{"Light", 300}, {"Bold", 700}});
    ui.attribute({"preview", "Shown by the designer.", AttributeTarget::Function | AttributeTarget::Class, {}});
    auto item = ui.klass<Item>("Item")
                    .property(
                        "width",
                        [](const Item& i) { return i.width; },
                        [](Item& i, std::int64_t width) { i.width = width; },
                        "The width.")
                    .property("name", [](const Item& i) { return i.name; })
                    .method("grow", [](Item& i, std::int64_t by) { i.width += by; })
                    .method("describe", [](const Item& i) { return "item " + std::to_string(i.width); });
    ui.klass<Rectangle>("Rectangle")
        .base(item)
        .constructor([](std::int64_t width, std::int64_t height) {
            Rectangle r;
            r.width = width;
            r.height = height;
            r.name = "rectangle";
            return r;
        })
        .property(
            "height", [](const Rectangle& r) { return r.height; }, [](Rectangle& r, std::int64_t h) { r.height = h; })
        .method("describe",
                [](const Rectangle& r) { return std::to_string(r.width) + "x" + std::to_string(r.height); });
    EXPECT_EQ(align.members.size(), 3u);

    TestVm t(Options{.natives = &registry});
    t.run(R"(
import io;
import ui;

#[ui::preview]
export fun make() : ui::Item {
    const r = ui::Rectangle(2, 3);
    r.width += 5;
    r.grow(1);
    r.height = r.width * 2;
    return r;
}

const items : list<ui::Item> = [make()];
for (item in items) {
    io::println($"{item.name} {item.describe()} {item.width}");
}
io::println($"{ui::Align::End} {ui::Weight::Bold.toInt()}");
)");
    EXPECT_EQ(t.output, "rectangle 8x16 8\nui::Align::End 700\n");
    const auto made = t.vm->call("make");
    ASSERT_TRUE(made.ok()) << made.error().text;
    const auto* data = made.value().hostData<Item>();
    ASSERT_NE(data, nullptr);
    EXPECT_EQ(data->width, 8);
    EXPECT_EQ(static_cast<const Rectangle*>(data)->height, 16);
}

// U32: the components of a file of components (Program::components()), and another one shown than the file's own
// (CompilerOptions::shownComponent, the preview of ikizama-gui); E0267 for one that is not there.
TEST(EmbedTests, componentsOfAFileAndTheOneShown)
{
    const char* source = R"(import ui;

component Settings {
    property dark : bool = false;
}

component Label : ui::Text {
    text: "label";
}

export component Main : ui::Item {
    ui::Text { text: "main"; }
}
)";
    std::ostringstream out;
    Options options;
    options.natives = &::ikizama::tests::componentsRegistry();
    options.output = &out;
    Vm vm(options);
    auto program = vm.compile(source, "cards.ikui");
    ASSERT_TRUE(program.ok()) << program.error().text;
    const auto components = program.value().components();
    ASSERT_EQ(components.size(), 3U);
    EXPECT_EQ(components[0].name, "Settings");
    EXPECT_TRUE(components[0].base.empty());
    EXPECT_EQ(components[1].name, "Label");
    EXPECT_EQ(components[1].base, "ui::Text");
    EXPECT_FALSE(components[1].exported);
    EXPECT_EQ(components[1].line, 7);
    EXPECT_EQ(components[1].column, 11);
    EXPECT_TRUE(components[2].exported);
    ASSERT_TRUE(vm.run(program.value()).ok());
    EXPECT_EQ(out.str(), "shown: Item [Text \"main\"]\n");

    auto shown = vm.compilerOptions();
    shown.shownComponent = "Label";
    vm.setCompilerOptions(shown);
    auto label = vm.compile(source, "cards.ikui");
    ASSERT_TRUE(label.ok()) << label.error().text;
    out.str("");
    ASSERT_TRUE(vm.run(label.value()).ok());
    EXPECT_EQ(out.str(), "shown: Text \"label\"\n");

    // A component without a base cannot be shown, and a program is not a file of components.
    for (const auto& [name, file] : {std::pair{"Settings", "cards.ikui"}, std::pair{"Labl", "cards.ikui"}}) {
        shown.shownComponent = name;
        vm.setCompilerOptions(shown);
        auto missing = vm.compile(source, file);
        ASSERT_FALSE(missing.ok());
        EXPECT_EQ(missing.error().code, "E0267");
        EXPECT_NE(missing.error().text.find("can be shown: `Label`, `Main`"), std::string::npos)
            << missing.error().text;
    }

    EXPECT_NE(vm.compile(source, "cards.ikui").error().text.find("did you mean `Label`?"), std::string::npos);
    auto script = vm.compile("const x = 1;", "main.iki");
    ASSERT_FALSE(script.ok());
    EXPECT_NE(script.error().text.find("the main file has no component with a base class"), std::string::npos)
        << script.error().text;
}

// U32: the frames of a compiled library in a stack trace are named after the files of the library, also when the program
// runs again in the same VM (the hot reload of the GUI).
TEST(EmbedTests, theTraceNamesTheFilesOfALibraryWhenTheProgramRunsAgain)
{
    ::ikizama::core::common::MemoryLibraryLoader libraries(&::ikizama::core::stdlib::standardLibrary());
    TestVm t(Options{.libraries = &libraries});
    auto library = t.vm->compileLibrary(
        "export fun half(n : int) : int {\n    return 10 / n;\n}\n", "halves", "1.0.0", "halves.iki");
    ASSERT_TRUE(library.ok()) << library.error().text;
    libraries.add("halves", library.value());

    for (int run = 0; run < 2; ++run) {
        auto program =
            t.vm->compile("import halves;\nexport fun f() : int {\n    return halves::half(0);\n}\n", "app.iki");
        ASSERT_TRUE(program.ok()) << program.error().text;
        ASSERT_TRUE(t.vm->run(program.value()).ok());
        const auto failed = t.vm->call("f", {});
        ASSERT_FALSE(failed.ok());
        EXPECT_NE(failed.error().text.find("at half (halves.iki:2)"), std::string::npos) << "run " << run << ":\n"
                                                                                         << failed.error().text;
        EXPECT_NE(failed.error().text.find("at f (app.iki:3)"), std::string::npos) << failed.error().text;
    }
}
