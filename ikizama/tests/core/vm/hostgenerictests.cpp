// T78b: generic classes of the host: type parameters of a class of the host (`ui::Property<T>`), inferred from the
// constructor or written, members typed with them, generic bases between classes of the host, runtime tags (unions and
// `match` of instances with different type arguments), type parameters that are functions or tuples (`ui::Signal<T>`).

#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/compiler/semanticmodel.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/tests/global/runner.h>

#include <ikizama/core/common/bytecode.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;
using namespace ::ikizama::tests;

namespace {

const Type INT{VariableType::Int};
const Type STRING{VariableType::String};
const Type NONE{VariableType::None};

// The values held by the host are scalars or strings (a value of a script held by the host is not a root of the GC
// before T79): kept as Variants.
Constant toConstant(NativeContext& context, const Variant& value)
{
    if (value.variableType() == VariableType::String) {
        return context.makeString(value.toString());
    }

    GarbageObjectsListType unused;
    return value.toConstant(unused);
}

Constant integer(ikiint64_t value)
{
    GarbageObjectsListType unused;
    return createConstant(value, unused);
}

struct PropertyData
{
    Variant value;
    ikiint64_t changes = 0;
};

struct ModelData
{
    std::vector<Variant> items;
};

struct SignalData
{
    ikiint64_t handlers = 0;
};

// The module `ui`:
// - `Property<T>`: constructor `(T)`, `get() : T`, `set(T)`, the property `value : T`, `changes : int` (read-only),
//   the generic method `describeWith<U : printable>(other : Property<U>) : string`;
// - `Model` (abstract): `count() : int`; `ListModel<T> : Model`: constructor `()`, `append(T)`, `at(int) : T`, the
//   property `first : T` (read-only); `IntModel : ListModel<int>`: constructor `()`, `sum() : int`;
// - `Sorted<T : ordered> : ListModel<T>`: constructor `(list<T>)`;
// - `Signal<T>`: constructor `()`, `connect(handler : (T) -> none) : int` (counts the handlers), `handlers : int`;
// - `ui::makeInts() : ListModel<int>` (an instance made by the host).
const NativeRegistry& uiRegistry()
{
    static NativeRegistry registry;
    static const bool initialized = [] {
        ::ikizama::core::stdlib::addStandardLibrary(registry);
        auto& ui = registry.module("ui");

        const auto T = Type::typeParameter("T", "T");
        const auto U = Type::typeParameter("U", "U", TypeConstraint::Printable);

        auto& property = ui.addClass("Property");
        property.typeParameters({T});
        const auto propertyOf = [&property](const Type& argument) {
            return property.type().withTypeArguments({argument});
        };
        property
            .constructor({T},
                         [&property](NativeContext& context, std::span<const Constant> args) {
                             auto data = std::make_shared<PropertyData>();
                             data->value = Variant::fromConstant(args[0]);
                             return context.makeInstance(property, data);
                         })
            .method("get",
                    Type::function({}, T),
                    [](NativeContext& context, std::span<const Constant> args) {
                        return toConstant(context, hostData<PropertyData>(args[0])->value);
                    })
            .method("set",
                    Type::function({T}, NONE),
                    [](NativeContext&, std::span<const Constant> args) {
                        auto* data = hostData<PropertyData>(args[0]);
                        data->value = Variant::fromConstant(args[1]);
                        ++data->changes;
                        return createConstant();
                    })
            .property(
                "value",
                T,
                [](NativeContext& context, std::span<const Constant> args) {
                    return toConstant(context, hostData<PropertyData>(args[0])->value);
                },
                [](NativeContext&, std::span<const Constant> args) {
                    auto* data = hostData<PropertyData>(args[0]);
                    data->value = Variant::fromConstant(args[1]);
                    ++data->changes;
                    return createConstant();
                },
                "The value.")
            .property("changes",
                      INT,
                      [](NativeContext&, std::span<const Constant> args) {
                          return integer(hostData<PropertyData>(args[0])->changes);
                      })
            .method("describeWith",
                    Type::genericFunction({U}, {propertyOf(U)}, STRING),
                    [](NativeContext& context, std::span<const Constant> args) {
                        return context.makeString(hostData<PropertyData>(args[0])->value.toString() + " & " +
                                                  hostData<PropertyData>(args[1])->value.toString());
                    });

        auto& model = ui.addClass("Model");
        model.method("count", Type::function({}, INT), [](NativeContext&, std::span<const Constant> args) {
            return integer(static_cast<ikiint64_t>(hostData<ModelData>(args[0])->items.size()));
        });

        auto& listModel = ui.addClass("ListModel");
        listModel.typeParameters({T}).base(model);
        listModel
            .constructor({},
                         [&listModel](NativeContext& context, std::span<const Constant>) {
                             return context.makeInstance(listModel, std::make_shared<ModelData>());
                         })
            .method("append",
                    Type::function({T}, NONE),
                    [](NativeContext&, std::span<const Constant> args) {
                        hostData<ModelData>(args[0])->items.push_back(Variant::fromConstant(args[1]));
                        return createConstant();
                    })
            .method("at",
                    Type::function({INT}, T),
                    [](NativeContext& context, std::span<const Constant> args) {
                        const auto& items = hostData<ModelData>(args[0])->items;
                        const auto index = args[1].p.data.as.ikiInt64;

                        if (index < 0 || static_cast<std::size_t>(index) >= items.size()) {
                            throw NativeError("E0505", "index out of range");
                        }

                        return toConstant(context, items[static_cast<std::size_t>(index)]);
                    })
            .property("first", T, [](NativeContext& context, std::span<const Constant> args) {
                const auto& items = hostData<ModelData>(args[0])->items;

                if (items.empty()) {
                    throw NativeError("E0505", "the model is empty");
                }

                return toConstant(context, items.front());
            });

        auto& intModel = ui.addClass("IntModel");
        intModel.base(listModel, {INT})
            .constructor({},
                         [&intModel](NativeContext& context, std::span<const Constant>) {
                             return context.makeInstance(intModel, std::make_shared<ModelData>());
                         })
            .method("sum", Type::function({}, INT), [](NativeContext&, std::span<const Constant> args) {
                ikiint64_t sum = 0;

                for (const auto& item : hostData<ModelData>(args[0])->items) {
                    sum += item.toIkiInt64();
                }

                return integer(sum);
            });

        const auto ordered = Type::typeParameter("T", "T", TypeConstraint::Ordered);
        auto& sorted = ui.addClass("Sorted");
        sorted.typeParameters({ordered}).base(listModel, {ordered});
        sorted.constructor({Type::list(ordered)}, [&sorted](NativeContext& context, std::span<const Constant> args) {
            auto data = std::make_shared<ModelData>();

            for (const auto& item : static_cast<const ListObject*>(args[0].p.data.as.ikiObject)->items()) {
                data->items.push_back(Variant::fromConstant(item));
            }

            std::sort(data->items.begin(), data->items.end(), [](const Variant& a, const Variant& b) {
                return a.variableType() == VariableType::String ? a.toString() < b.toString()
                                                                : a.toIkiReal64() < b.toIkiReal64();
            });
            return context.makeInstance(sorted, data);
        });

        auto& signal = ui.addClass("Signal");
        signal.typeParameters({T})
            .constructor({},
                         [&signal](NativeContext& context, std::span<const Constant>) {
                             return context.makeInstance(signal, std::make_shared<SignalData>());
                         })
            .method("connect",
                    Type::function({Type::function({T}, NONE)}, INT),
                    [](NativeContext&, std::span<const Constant> args) {
                        return integer(++hostData<SignalData>(args[0])->handlers);
                    })
            .property("handlers", INT, [](NativeContext&, std::span<const Constant> args) {
                return integer(hostData<SignalData>(args[0])->handlers);
            });

        ui.add("makeInts",
               Type::function({}, listModel.type().withTypeArguments({INT})),
               [&listModel](NativeContext& context, std::span<const Constant>) {
                   auto data = std::make_shared<ModelData>();
                   data->items = {Variant(ikiint64_t{4}), Variant(ikiint64_t{5})};
                   return context.makeInstance(listModel, data);
               });
        // A native function generic over the type argument of a class of the host.
        ui.add("firstOf",
               Type::genericFunction({T}, {listModel.type()}, T),
               [](NativeContext& context, std::span<const Constant> args) {
                   return toConstant(context, hostData<ModelData>(args[0])->items.at(0));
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

void expectOutput(const std::string& source, const std::string& expected)
{
    for (const bool gcStress : {false, true}) {
        const auto result = run(source, gcStress);
        ASSERT_FALSE(result.error) << result.diagnostics << result.disassembly;
        EXPECT_EQ(result.output, expected) << "gcStress " << gcStress;
    }
}

void expectError(const std::string& source, const std::string& code, const std::string& message)
{
    const auto result = run(source);
    ASSERT_TRUE(result.error) << result.output;
    EXPECT_EQ(result.error->code, code) << result.diagnostics;
    EXPECT_NE(result.diagnostics.find(message), std::string::npos) << result.diagnostics;
}

} // namespace

TEST(HostGenericTests, typeInferredFromTheConstructor)
{
    expectOutput(R"(
import io;
import ui;
const count = ui::Property(1);
count.set(count.get() + 41);
io::println(count.get());
const name = ui::Property("mio");
name.value = name.value + "!";
io::println($"{name.value} {name.changes}");
io::println($"{typeof(count)} {typeof(name)}");
)",
                 "42\nmio! 1\nui::Property<int> ui::Property<string>\n");
}

TEST(HostGenericTests, typeArgumentsWritten)
{
    expectOutput(R"(
import io;
import ui;
const maybe = ui::Property<int?>(none);
io::println(maybe.get() ?? 7);
maybe.value = 3;
io::println(maybe.value ?? 7);
var p : ui::Property<real> = ui::Property(1.5);
p.value += 1.0;
io::println(p.value);
fun twice(q : ui::Property<int>) : int {
    return q.get() * 2;
}
io::println(twice(ui::Property(21)));
)",
                 "7\n3\n2.5\n42\n");
}

TEST(HostGenericTests, membersAreTypedWithTheTypeArguments)
{
    expectError(R"(
import ui;
const p = ui::Property(1);
p.set("one");
)",
                "E0300",
                "expected `int`");
    expectError(R"(
import ui;
const p = ui::Property("one");
p.value = 2;
)",
                "E0300",
                "expected `string`");
    expectError(R"(
import ui;
const p = ui::Property(1);
const s : string = p.get();
)",
                "E0300",
                "");
    // The type of a generic class of the host without its type arguments.
    expectError(R"(
import ui;
var p : ui::Property = ui::Property(1);
)",
                "E0325",
                "takes 1 type argument but 0 type arguments were supplied");
    expectError(R"(
import ui;
var p : ui::Model<int> = ui::IntModel();
)",
                "E0325",
                "takes no type arguments");
}

TEST(HostGenericTests, genericMethods)
{
    expectOutput(R"(
import io;
import ui;
const a = ui::Property(1);
io::println(a.describeWith(ui::Property("two")));
io::println(a.describeWith(ui::Property(3.5)));
)",
                 "1 & two\n1 & 3.5\n");
    // `U : printable`.
    expectError(R"(
import ui;
fun f(x : int) : int { return x; }
const a = ui::Property(1);
const s = a.describeWith(ui::Property(f));
)",
                "E0324",
                "");
}

TEST(HostGenericTests, genericBases)
{
    expectOutput(R"(
import io;
import ui;
const names = ui::ListModel<string>();
names.append("hana");
names.append("mio");
io::println($"{names.at(1)} {names.first} {names.count()}");
const numbers = ui::IntModel();
numbers.append(20);
numbers.append(22);
io::println($"{numbers.sum()} {numbers.at(0) + 1} {numbers.first}");
// A subclass is its generic base with the type arguments it gives it.
const asList : ui::ListModel<int> = numbers;
const asModel : ui::Model = numbers;
io::println($"{asList.at(1)} {asModel.count()}");
const sorted = ui::Sorted(["c", "a", "b"]);
io::println(sorted.at(0) + sorted.at(1) + sorted.at(2));
const inferred : ui::ListModel<string> = sorted;
io::println(inferred.first);
io::println(ui::firstOf(ui::makeInts()) + ui::firstOf(numbers));
)",
                 "mio hana 2\n42 21 20\n22 2\nabc\na\n24\n");
    // `ui::IntModel` is a `ui::ListModel<int>`, not a `ui::ListModel<string>`.
    expectError(R"(
import ui;
const names : ui::ListModel<string> = ui::IntModel();
)",
                "E0300",
                "");
}

TEST(HostGenericTests, constraintsOfTheTypeParameters)
{
    expectError(R"(
import ui;
fun count(s : ui::Sorted<(int) -> int>) : int { return s.count(); }
)",
                "E0324",
                "is not ordered");
    expectError(R"(
import ui;
fun f(x : int) : int { return x; }
const s = ui::Sorted([f]);
)",
                "E0324",
                "");
}

TEST(HostGenericTests, testsThatTheBaseDoesNotDetermine)
{
    // A `ui::Model` does not tell the type argument of a `ui::ListModel<T>`.
    expectError(R"(
import ui;
fun f(m : ui::Model) : bool { return m is ui::ListModel<int>; }
)",
                "E0350",
                "");
    // Without type arguments it can be tested.
    expectOutput(R"(
import io;
import ui;
fun f(m : ui::Model) : bool { return m is ui::IntModel; }
io::println($"{f(ui::IntModel())} {f(ui::ListModel<int>())}");
)",
                 "true false\n");
}

TEST(HostGenericTests, unionsAndMatch)
{
    expectOutput(R"(
import io;
import ui;
fun show(p : ui::Property<int> | ui::Property<string>) : string {
    return match (p) {
        n : ui::Property<int> => $"int {n.get() + 1}",
        s : ui::Property<string> => $"string {s.get()}",
    };
}
io::println(show(ui::Property(41)));
io::println(show(ui::Property("hana")));
var either : ui::Property<int> | ui::Property<string> = ui::Property("x");
io::println($"{either is ui::Property<string>} {either is ui::Property<int>}");
either = ui::Property(1);
if (either is ui::Property<int>) {
    io::println(either.get() + 1);
}
// A subclass with the type arguments it gives to its base.
fun kind(m : ui::ListModel<int> | ui::ListModel<string>) : string {
    return match (m) {
        ui::ListModel<int> => "ints",
        ui::ListModel<string> => "strings",
    };
}
const strings = ui::Sorted(["b"]);
io::println($"{kind(ui::IntModel())} {kind(ui::ListModel<string>())} {kind(strings)}");
)",
                 "int 42\nstring hana\ntrue false\n2\nints strings strings\n");
}

TEST(HostGenericTests, functionAndTupleTypeArguments)
{
    expectOutput(R"(
import io;
import ui;
const clicked = ui::Signal<int>();
clicked.connect((x) => io::println(x + 1));
clicked.connect(fun (x : int) { io::println(x); });
io::println(clicked.handlers);
// A signal with several arguments: a tuple.
const moved = ui::Signal<(int, string)>();
moved.connect((p) => io::println($"{p.0}{p.1}"));
io::println(moved.handlers);
// A type argument that is a function.
const callback = ui::Property<(int) -> int>((x) => x * 2);
io::println(typeof(callback));
)",
                 "2\n1\nui::Property<(int) -> int>\n");
    expectError(R"(
import ui;
const clicked = ui::Signal<int>();
clicked.connect(fun (x : string) {});
)",
                "E0300",
                "");
}

TEST(HostGenericTests, insideGenericFunctions)
{
    expectOutput(R"(
import io;
import ui;
fun keep<T>(value : T) : ui::Property<T> {
    return ui::Property(value);
}
fun read<T>(p : ui::Property<T>) : T {
    return p.value;
}
const a = keep("a");
io::println($"{read(keep(5)) + 1} {read(a)}");
)",
                 "6 a\n");
}

TEST(HostGenericTests, semanticModel)
{
    const std::string text = R"(import ui;
const p = ui::Property(1);
const v = p.get();
const m = ui::IntModel();
const a = m.at(0);
)";
    ::ikizama::core::compiler::CompilationOptions options;
    options.natives = &uiRegistry();
    options.semanticModel = true;
    const auto compilation = ::ikizama::core::compiler::compileSource(UnicodeString::fromUTF8(text), options);
    ASSERT_TRUE(compilation.model);
    const auto& model = *compilation.model;
    const auto offset = [&text](const std::string& needle, int32_t delta = 0) {
        return static_cast<int32_t>(text.find(needle)) + delta;
    };
    const auto typeAt = [&](const std::string& needle, int32_t delta = 0) {
        const auto type = model.typeAt(0, offset(needle, delta));
        return type ? type->toString() : std::string("<none>");
    };
    EXPECT_EQ(typeAt("p.get"), "ui::Property<int>");
    EXPECT_EQ(typeAt("get()"), "() -> int");
    EXPECT_EQ(typeAt("m.at"), "ui::IntModel");
    EXPECT_EQ(typeAt("at(0)"), "(int) -> int");
    // The members after `m.`: the inherited ones with the type arguments the class gives its base.
    const auto members = model.membersAt(0, offset("m.at", 2));
    ASSERT_TRUE(members.has_value());
    const auto at = std::find_if(members->begin(), members->end(), [](const auto& m) { return m.name == "at"; });
    ASSERT_NE(at, members->end());
    ASSERT_TRUE(at->type);
    EXPECT_EQ(at->type->toString(), "(int) -> int");
    const auto first = model.memberAt(0, offset("m.at", 3));
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->type->toString(), "(int) -> int");
}

TEST(HostGenericTests, bytecodeRefusedWhenTheClassChanges)
{
    // The program assumes `ui::ListModel<T> : ui::Model` and `ui::IntModel : ui::ListModel<int>`.
    ::ikizama::core::compiler::CompilationOptions options;
    options.natives = &uiRegistry();
    const auto compilation = ::ikizama::core::compiler::compileSource(UnicodeString::fromUTF8(R"(
import ui;
const m = ui::IntModel();
m.append(1);
return m.at(0);
)"),
                                                                      options);
    ASSERT_TRUE(compilation.script);
    const auto& host = compilation.script->hostTypes();
    ASSERT_EQ(host.classes.size(), 5u);
    const auto bytes = BytecodeWriter({}).write(*compilation.script);
    EXPECT_NO_THROW(std::ignore = BytecodeReader(&uiRegistry()).read(bytes));

    // Another registry where `ui::IntModel` is a `ui::ListModel<string>`, and `ui::Property<T : ordered>`.
    NativeRegistry other;
    ::ikizama::core::stdlib::addStandardLibrary(other);
    auto& ui = other.module("ui");
    const auto T = Type::typeParameter("T", "T");
    auto& model = ui.addClass("Model");
    auto& listModel = ui.addClass("ListModel");
    listModel.typeParameters({T}).base(model);
    auto& intModel = ui.addClass("IntModel");
    intModel.base(listModel, {STRING});
    ui.addClass("Property").typeParameters({Type::typeParameter("T", "T", TypeConstraint::Ordered)});

    try {
        std::ignore = BytecodeReader(&other).read(bytes);
        FAIL() << "read with another class of the host";
    } catch (const BytecodeFormatException& e) {
        EXPECT_NE(std::string(e.what()).find("ui::"), std::string::npos) << e.what();
    }
}
