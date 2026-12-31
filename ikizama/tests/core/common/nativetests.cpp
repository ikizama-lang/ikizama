// T27: native functions, their registry and their constants in the .ikb format.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/opwriter.h>

#include <gtest/gtest.h>

#include <sstream>

using namespace ::ikizama::core::common;

namespace {

const Type INT{VariableType::Int};
const Type REAL{VariableType::Real};

Constant identity(NativeContext&, std::span<const Constant> args)
{
    return args[0];
}

// A registry with `m::f(int) -> int` and `m::f(real) -> real`.
void addSample(NativeRegistry& registry)
{
    registry.module("m")
        .add("f", Type::function({INT}, INT), identity)
        .add("f", Type::function({REAL}, REAL), identity);
}

// A script that pushes `m::f(int) -> int`, calls it with 4 and returns the result.
std::shared_ptr<Function> scriptCalling(const NativeFunction* native)
{
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& chunk = script->chunk();
    OpConstantWriter(chunk, 0, createNativeFunctionConstant(native, chunk.constantObjects())).write();
    OpConstantWriter(chunk, 0, createConstant(4, chunk.constantObjects())).write();
    OpCallWriter(chunk, 0, 1).withSpan(Span{0, 7, 0}).write();
    OpReturnWriter(chunk, 0).write();
    return script;
}

} // namespace

TEST(NativeTests, registryAndOverloads)
{
    NativeRegistry registry;
    addSample(registry);
    registry.module("a");

    EXPECT_EQ(registry.moduleNames(), (std::vector<RawString>{"a", "m"}));
    ASSERT_NE(registry.findModule("m"), nullptr);
    EXPECT_EQ(registry.findModule("x"), nullptr);

    const auto& module = *registry.findModule("m");
    EXPECT_EQ(module.names(), (std::vector<RawString>{"f"}));
    const auto overloads = module.overloads("f");
    ASSERT_EQ(overloads.size(), 2u);
    EXPECT_EQ(overloads[0]->type, Type::function({INT}, INT));
    EXPECT_EQ(overloads[1]->qualifiedName(), "m::f");
    EXPECT_TRUE(module.overloads("g").empty());

    EXPECT_EQ(registry.find("m::f", Type::function({REAL}, REAL)), overloads[1]);
    EXPECT_EQ(registry.find("m::f", Type::function({INT}, REAL)), nullptr);
    EXPECT_EQ(registry.find("f", Type::function({INT}, INT)), nullptr);
    // module() returns the existing module.
    EXPECT_EQ(&registry.module("m"), registry.findModule("m"));
}

TEST(NativeTests, constants)
{
    NativeRegistry registry;
    addSample(registry);
    const auto* native = registry.find("m::f", Type::function({INT}, INT));

    GarbageObjectsListType objects;
    const auto constant = createNativeFunctionConstant(native, objects);
    EXPECT_EQ(objects.size(), 1u);
    EXPECT_EQ(nativeFunctionOf(constant), native);
    EXPECT_EQ(nativeFunctionOf(createConstant(1, objects)), nullptr);
    EXPECT_EQ(nativeFunctionOf(createConstant()), nullptr);

    std::ostringstream text;
    text << constant;
    EXPECT_EQ(text.str(), "object@native@m::f(int)->int");
}

// In a .ikb file a native function is its qualified name and type, found again in the registry of the reader.
TEST(NativeTests, bytecodeRoundTrip)
{
    NativeRegistry registry;
    addSample(registry);
    const auto* native = registry.find("m::f", Type::function({INT}, INT));
    const auto bytes = BytecodeWriter(BytecodeWriter::Options{true, "native.iki"}).write(*scriptCalling(native));

    const auto program = BytecodeReader(&registry).read(bytes);
    ASSERT_EQ(program.script->chunk().constantsSize(), 2);
    EXPECT_EQ(nativeFunctionOf(program.script->chunk().constants()[0]), native);
}

TEST(NativeTests, bytecodeWithAnUnknownNativeFunctionIsRefused)
{
    NativeRegistry registry;
    addSample(registry);
    const auto bytes = BytecodeWriter(BytecodeWriter::Options{true, "native.iki"})
                           .write(*scriptCalling(registry.find("m::f", Type::function({INT}, INT))));

    NativeRegistry other;
    other.module("m").add("f", Type::function({REAL}, REAL), identity);

    for (const auto* natives : std::vector<const NativeRegistry*>{nullptr, &other}) {
        try {
            std::ignore = BytecodeReader(natives).read(bytes);
            FAIL() << "the file was read";
        } catch (const BytecodeFormatException& e) {
            EXPECT_EQ(e.message(), "unknown native function 'm::f' of type '(int) -> int'");
        }
    }
}
