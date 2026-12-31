// T79: values of the scripts held by the data of the host: traced (alive while the instance that holds them is, so a
// cycle host ↔ script is collected) and weak (emptied when collected); the finalizers of the host and the VM.

#include <ikizama/embed.h>

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace ::ikizama::embed;

namespace {

int g_buttons = 0;

// The data of `ui::Button`: a handler and a list of listeners, traced; a watched value, weak.
struct Button
{
    Button()
    {
        ++g_buttons;
    }
    Button(const Button& other) : onClick(other.onClick), listeners(other.listeners), watched(other.watched)
    {
        ++g_buttons;
    }
    Button& operator=(const Button&) = default;
    virtual ~Button()
    {
        --g_buttons;

        if (onFinalize) {
            onFinalize(*this);
        }
    }

    std::int64_t clicks = 0;
    Traced onClick;
    std::vector<Traced> listeners;
    Weak watched;
    std::function<void(const Button&)> onFinalize;
};

// `ui::Toggle : ui::Button`, with a handler of its own (its trace function and the one of Button both run).
struct Toggle : Button
{
    Traced onToggle;
};

// `ui::Holder`: holds a handler without listing it in a trace function (a bug of the host): the handler is not kept.
struct Holder
{
    Traced handler;
};

const Type NONE{VariableType::None};
const Type HANDLER = Type::function({}, NONE);

struct Fixture
{
    Fixture()
    {
        ::ikizama::core::stdlib::addStandardLibrary(registry, {"io"});
        Library ui(registry, "ui");
        auto button = ui.klass<Button>("Button")
                          .constructor([] { return Button(); })
                          .method("clicks", [](const Button& b) { return b.clicks; })
                          .trace([](const Button& b, Tracer& tracer) {
                              tracer(b.onClick);

                              for (const auto& listener : b.listeners) {
                                  tracer(listener);
                              }
                          });
        auto& native = button.native();
        native.method("onClick", Type::function({HANDLER}, NONE), [](NativeContext& context, auto args) {
            hostData<Button>(args[0])->onClick.set(context, args[1], HANDLER);
            return createConstant();
        });
        native.method("listen", Type::function({HANDLER}, NONE), [](NativeContext& context, auto args) {
            hostData<Button>(args[0])->listeners.emplace_back().set(context, args[1], HANDLER);
            return createConstant();
        });
        native.method("watch", Type::function({button.type()}, NONE), [this](NativeContext& context, auto args) {
            hostData<Button>(args[0])->watched.set(context, args[1], buttonType);
            return createConstant();
        });
        // Its listeners become the ones of this button: no handle is written, only the vector that holds them moves.
        native.method("takeListeners", Type::function({button.type()}, NONE), [](NativeContext&, auto args) {
            hostData<Button>(args[0])->listeners = std::move(hostData<Button>(args[1])->listeners);
            return createConstant();
        });
        // Calls the handler and the listeners, as the host does on a click (through the VM: also while the
        // top-level code runs).
        native.method("click", Type::function({}, NONE), [this](NativeContext&, auto args) {
            auto* data = hostData<Button>(args[0]);
            ++data->clicks;
            std::vector<Constant> handlers;

            if (!data->onClick.empty()) {
                handlers.push_back(data->onClick.get());
            }

            for (const auto& listener : data->listeners) {
                handlers.push_back(listener.get());
            }

            for (const auto& handler : handlers) {
                std::ignore = vm->machine().call(handler, {});
            }

            return createConstant();
        });
        buttonType = button.type();

        ui.klass<Toggle>("Toggle")
            .base(button)
            .constructor([] { return Toggle(); })
            .trace([](const Toggle& t, Tracer& tracer) { tracer(t.onToggle); })
            .native()
            .method("onToggle",
                    Type::function({HANDLER}, NONE),
                    [](NativeContext& context, auto args) {
                        hostData<Toggle>(args[0])->onToggle.set(context, args[1], HANDLER);
                        return createConstant();
                    })
            .method("toggle", Type::function({}, NONE), [this](NativeContext&, auto args) {
                const auto handler = hostData<Toggle>(args[0])->onToggle.get(*vm);

                if (const auto result = vm->invoke(handler); !result.ok()) {
                    throw HostError(result.error().message);
                }

                return createConstant();
            });

        auto holder = ui.klass<Holder>("Holder").constructor([] { return Holder(); });
        holder.native()
            .method("hold",
                    Type::function({HANDLER}, NONE),
                    [](NativeContext& context, auto args) {
                        hostData<Holder>(args[0])->handler.set(context, args[1], HANDLER);
                        return createConstant();
                    })
            .method("holds", Type::function({}, Type(VariableType::Bool)), [](NativeContext& context, auto args) {
                return TypeOf<bool>::to(context, !hostData<Holder>(args[0])->handler.empty());
            });

        Options options;
        options.natives = &registry;
        options.onOutput = [this](std::string_view text) {
            output += text;
        };
        vm = std::make_unique<Vm>(std::move(options));
    }

    void run(const std::string& source)
    {
        auto program = vm->compile(source, "test.iki");
        ASSERT_TRUE(program.ok()) << program.error().text;
        auto result = vm->run(program.value());
        ASSERT_TRUE(result.ok()) << result.error().text;
    }

    void call(const std::string& name, std::vector<Value> arguments = {})
    {
        const auto result = vm->call(name, std::move(arguments));
        ASSERT_TRUE(result.ok()) << result.error().text;
    }

    NativeRegistry registry;
    Type buttonType;
    std::string output;
    std::unique_ptr<Vm> vm;
};

} // namespace

TEST(HostReferenceTests, cyclesThroughTheHostAreCollected)
{
    g_buttons = 0;
    {
        Fixture f;
        f.run(R"src(
import io;
import ui;

export var clicks = 0;

// Each button holds a handler that captures the button: a cycle through the data of the host.
export fun make(count : int) {
    for (var i = 0; i < count; i += 1) {
        const button = ui::Button();
        button.onClick(fun () { clicks += button.clicks(); });
        button.listen(fun () { io::println($"listened {button.clicks()}"); });
    }
}

export fun keep() : ui::Button {
    const button = ui::Button();
    button.onClick(fun () { clicks += 10 * button.clicks(); });
    return button;
}
)src");
        f.call("make", {100});
        const auto kept = f.vm->call("keep");
        ASSERT_TRUE(kept.ok()) << kept.error().text;
        f.vm->collectGarbage();
        EXPECT_EQ(g_buttons, 1);
        // The button the host holds keeps its handler, which keeps the button.
        ASSERT_TRUE(f.vm->callMethod(kept.value(), "click").ok());
        ASSERT_TRUE(f.vm->callMethod(kept.value(), "click").ok());
        EXPECT_EQ(f.vm->get("clicks").value().asInt(), 30);
        EXPECT_EQ(f.vm->machine().hostReferences().size(), 1U);
        f.vm->collectGarbage();
        EXPECT_EQ(g_buttons, 1);
        // Dropped by the host: the cycle goes.
        const_cast<Value&>(kept.value()) = Value();
        f.vm->collectGarbage();
        EXPECT_EQ(g_buttons, 0);
        EXPECT_EQ(f.vm->machine().hostReferences().size(), 0U);
    }
    EXPECT_EQ(g_buttons, 0);
}

TEST(HostReferenceTests, cyclesAreCollectedDuringTheRun)
{
    g_buttons = 0;
    Fixture f;
    // T47: a whole collection after every allocation (the incremental steps leave the garbage made during a cycle to
    // the next one).
    f.vm->machine().setGcStressMode(::ikizama::core::vm::Heap::Stress::Full);
    f.run(R"src(
import io;
import ui;

fun make() : int {
    const button = ui::Button();
    button.onClick(fun () { io::println($"click {button.clicks()}"); });
    button.click();
    return button.clicks();
}

var total = 0;
for (var i = 0; i < 50; i += 1) {
    total += make();
}
io::println($"{total}");
)src");
    EXPECT_LE(g_buttons, 1);
    EXPECT_EQ(f.output.substr(f.output.size() - 3), "50\n");
}

// T47: a long-lived instance of the host (black early in a cycle) gets new handlers while the collector marks: the handle
// shades them (its write barrier), checked by the stress mode Incremental.
TEST(HostReferenceTests, handlesWrittenWhileMarkingKeepTheirValues)
{
    g_buttons = 0;
    Fixture f;
    f.vm->machine().setGcStressMode(true);
    f.run(R"src(
import io;
import ui;

// Traced after the button (the roots are traced from the top of the stack): the button is black while the collector
// traces these.
const ballast = [ui::Button(), ui::Button(), ui::Button(), ui::Button(), ui::Button(), ui::Button(), ui::Button()];
const button = ui::Button();
var total = 0;
for (var i = 0; i < 200; i += 1) {
    const text = $"handler {i}";
    button.onClick(fun () {
        if (text == $"handler {i}") {
            total += 1;
        }
    });
    const _garbage = [$"g{i}", $"h{i}"];
    button.click();
}
io::println($"{total}");
)src");
    EXPECT_EQ(f.output, "200\n");
}

// T91: what an instance lists in its trace function also changes without writing a handle (the data that holds them moves
// from an instance to another, a child enters a tree of items): the marking may already have traced the instance.
TEST(HostReferenceTests, dataMovedWhileMarkingKeepsItsValues)
{
    Fixture f;
    f.vm->machine().setGcStressMode(true);
    f.run(R"src(
import io;
import ui;

var total = 0;
// Marked after the buttons (the roots are traced from the top of the stack), one step at a time.
const others : list<ui::Button> = [];
for (i in range(0, 200)) {
    const other = ui::Button();
    other.listen(fun () { total += i; });
    others.push(other);
}
const buttons = range(0, 200).map((_i) => ui::Button());
for (i, other in others) {
    buttons[i].takeListeners(other);
    for (j in range(0, i % 5)) {
        const _garbage = [$"g{j}", $"h{j}"];
    }
}
for (i in range(0, 5000)) {
    const _garbage = [$"g{i}"];
}
for (button in buttons) {
    button.click();
}
io::println($"{total}");
)src");
    EXPECT_EQ(f.output, "19900\n");
}

TEST(HostReferenceTests, theTraceFunctionsOfTheBasesRunToo)
{
    g_buttons = 0;
    Fixture f;
    f.run(R"src(
import io;
import ui;

export fun make() : ui::Toggle {
    const toggle = ui::Toggle();
    var log = "";
    toggle.onClick(fun () { io::println($"click {toggle.clicks()}"); });
    toggle.onToggle(fun () { io::println($"toggle {toggle.clicks()}"); });
    return toggle;
}
)src");
    auto toggle = f.vm->call("make");
    ASSERT_TRUE(toggle.ok()) << toggle.error().text;
    f.vm->collectGarbage();
    ASSERT_TRUE(f.vm->callMethod(toggle.value(), "click").ok());
    ASSERT_TRUE(f.vm->callMethod(toggle.value(), "toggle").ok());
    EXPECT_EQ(f.output, "click 1\ntoggle 1\n");
    toggle = Value();
    f.vm->collectGarbage();
    EXPECT_EQ(g_buttons, 0);
}

TEST(HostReferenceTests, scriptSubclassesHoldTheirOwnHandlers)
{
    g_buttons = 0;
    Fixture f;
    f.run(R"src(
import io;
import ui;

class Counter : ui::Button {
    public var count : int = 0;
    fun init() {
        super.init();
        this.onClick(fun () { this.count += 1; });
    }
}

export fun make(n : int) : int {
    var total = 0;
    for (var i = 0; i < n; i += 1) {
        const counter = Counter();
        counter.click();
        counter.click();
        total += counter.count;
    }
    return total;
}
)src");
    const auto total = f.vm->call("make", {20});
    ASSERT_TRUE(total.ok()) << total.error().text;
    EXPECT_EQ(total.value().asInt(), 40);
    f.vm->collectGarbage();
    EXPECT_EQ(g_buttons, 0);
}

TEST(HostReferenceTests, anUntracedValueIsNotKept)
{
    Fixture f;
    f.run(R"src(
import ui;

export fun make() : ui::Holder {
    const holder = ui::Holder();
    var count = 0;
    holder.hold(fun () { count += 1; });
    return holder;
}
)src");
    const auto holder = f.vm->call("make");
    ASSERT_TRUE(holder.ok()) << holder.error().text;
    EXPECT_TRUE(f.vm->callMethod(holder.value(), "holds").value().asBool());
    // Not listed by a trace function: emptied by the collection rather than left dangling.
    f.vm->collectGarbage();
    EXPECT_FALSE(f.vm->callMethod(holder.value(), "holds").value().asBool());
    EXPECT_TRUE(holder.value().hostData<Holder>()->handler.get(*f.vm).isNone());
}

TEST(HostReferenceTests, weakValuesAreEmptiedWhenCollected)
{
    g_buttons = 0;
    Fixture f;
    f.run(R"src(
import ui;

export var watched : ui::Button? = none;
export const watcher = ui::Button();

fun setup() {
    const button = ui::Button();
    watched = button;
    watcher.watch(button);
}

setup();
)src");
    const auto watcher = f.vm->get("watcher");
    ASSERT_TRUE(watcher.ok()) << watcher.error().text;
    auto& weak = watcher.value().hostData<Button>()->watched;
    f.vm->collectGarbage();
    ASSERT_FALSE(weak.empty());
    {
        const auto watched = weak.get(*f.vm);
        EXPECT_EQ(watched.hostData<Button>(), f.vm->get("watched").value().hostData<Button>());
    }
    EXPECT_EQ(g_buttons, 2);
    ASSERT_FALSE(f.vm->set("watched", Value()).has_value());
    f.vm->collectGarbage();
    EXPECT_TRUE(weak.empty());
    EXPECT_TRUE(weak.get(*f.vm).isNone());
    EXPECT_EQ(g_buttons, 1);

    // Values that are not objects are never collected.
    Weak number(*f.vm, Value(42));
    Traced text(*f.vm, Value("text"));
    f.vm->collectGarbage();
    EXPECT_EQ(number.get(*f.vm).asInt(), 42);
    EXPECT_EQ(text.get(*f.vm).asString(), "text");
}

TEST(HostReferenceTests, finalizersSeeTheirCycleEmptyAndCannotUseTheVm)
{
    g_buttons = 0;
    Fixture f;
    f.run(R"src(
import ui;

export fun noop() {
}

export fun make() : ui::Button {
    const button = ui::Button();
    button.onClick(fun () { button.click(); });
    return button;
}
)src");
    auto button = f.vm->call("make");
    ASSERT_TRUE(button.ok()) << button.error().text;
    bool finalized = false;
    bool handlerEmpty = false;
    std::string callError;
    Vm* vm = f.vm.get();
    button.value().hostData<Button>()->onFinalize = [&](const Button& b) {
        finalized = true;
        // The handler went with the button: emptied before any finalizer runs (nothing collected is reachable).
        handlerEmpty = b.onClick.empty() && b.onClick.get(*vm).isNone();
        const auto called = vm->call("noop");
        callError = called.ok() ? "called" : called.error().message;
        EXPECT_TRUE(vm->newInstance(*f.registry.findClass("ui::Button"), std::make_shared<Button>()).isNone());
        EXPECT_EQ(vm->collectGarbage(), 0U);
    };
    button = Value();
    f.vm->collectGarbage();
    EXPECT_TRUE(finalized);
    EXPECT_TRUE(handlerEmpty);
    EXPECT_NE(callError.find("garbage collection"), std::string::npos) << callError;
    // The VM works again after the collection.
    f.call("noop");
}

TEST(HostReferenceTests, dataThatOutlivesItsVm)
{
    g_buttons = 0;
    std::shared_ptr<Button> kept;
    {
        Fixture f;
        Fixture other;
        f.run(R"src(
import ui;
export fun make() : ui::Button {
    const button = ui::Button();
    button.onClick(fun () { button.click(); });
    return button;
}
)src");
        other.run(R"src(
import ui;
export const button = ui::Button();
button.onClick(fun () { button.click(); });
)src");
        // The host keeps the data of an instance (a shared_ptr of its own, as a tree of items does).
        const auto made = f.vm->call("make");
        ASSERT_TRUE(made.ok()) << made.error().text;
        kept = std::make_shared<Button>(*made.value().hostData<Button>());
        EXPECT_FALSE(kept->onClick.empty());
        const auto otherButton = other.vm->get("button");
        ASSERT_TRUE(otherButton.ok());
        // The handles of two VMs are told apart.
        EXPECT_EQ(other.vm->machine().hostReferences().size(), 1U);
        EXPECT_EQ(f.vm->machine().hostReferences().size(), 2U);
    }
    // The VMs are gone: the handles are empty, their destruction is safe.
    EXPECT_TRUE(kept->onClick.empty());
    kept.reset();
    EXPECT_EQ(g_buttons, 0);
}

TEST(HostReferenceTests, handlesBelongToTheThreadOfTheirVm)
{
    Fixture f;
    f.run(R"src(
import ui;
export const button = ui::Button();
button.onClick(fun () { button.click(); });
)src");
    const auto button = f.vm->get("button");
    ASSERT_TRUE(button.ok());
    const auto& handler = button.value().hostData<Button>()->onClick;
    EXPECT_FALSE(handler.empty());
    EXPECT_DEBUG_DEATH(
        {
            std::thread other([&handler] { std::ignore = handler.get(); });
            other.join();
        },
        "outside the thread of its VM");
}
