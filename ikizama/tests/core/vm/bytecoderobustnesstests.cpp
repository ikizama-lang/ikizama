// T19: the virtual machine loads untrusted .ikb files without crashing. Corrupted copies of compiled programs (random
// bytes, fixed seed) are always refused with a clean error or run to a clean end; the checks of the VM that the
// verifier cannot do (types of the conditions, captured slots) and the step limit. Run under ASan/UBSan by the CI.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/vm/virtualmachine.h>
#include <ikizama/core/vm/virtualmachineexception.h>
#include <ikizama/tests/global/runner.h>

#include <ikizama/core/stdlib/stdlib.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <map>
#include <random>
#include <span>
#include <sstream>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::vm;

namespace {

const char* const PROGRAMS[] = {
    R"(
import io;
fun counter() : () -> int {
    var n = 0;
    fun next() : int { n = n + 1; return n; }
    return next;
}
const c = counter();
var total = 0;
for (var i = 0; i < 5; i = i + 1) { total = total + c(); }
io::println("total " + total);
total;
)",
    R"(
import io;
fun fib(n : int) : int { if (n < 2) { return n; } return fib(n - 1) + fib(n - 2); }
const s = "fib";
io::println(s + " " + fib(10));
var ok = fib(5) == 5 and !(1 > 2) or false;
ok;
)",
    R"(
import io;
var x = 1.5;
var y = -x * 2.0 / 4.0;
while (x < 10.0) { x = x * 2.0; if (x > 5.0) { io::print("big "); } else { io::print("small "); } }
var z = 9223372036854775807;
z / 3;
)",
};

std::vector<std::byte> compile(const std::string& source)
{
    ::ikizama::tests::RunOptions options;
    options.roundTrip = true;
    options.execute = false;
    const auto result = ::ikizama::tests::runSource(source, options);
    EXPECT_FALSE(result.error.has_value()) << ::ikizama::tests::toString(*result.error);
    return result.bytecode;
}

void fixHeader(std::vector<std::byte>& file)
{
    const auto size = static_cast<std::uint32_t>(file.size() - 20);
    std::memcpy(file.data() + 12, &size, sizeof(size));
    const auto checksum = crc32(std::span(file).subspan(20));
    std::memcpy(file.data() + 16, &checksum, sizeof(checksum));
}

enum class Outcome {
    Refused,
    RuntimeError,
    Corrupted,
    Ran
};

// Loads and runs a file; every way of failing other than the expected exceptions is a test failure (a crash fails
// the whole test binary, ASan reports invalid accesses).
Outcome loadAndRun(const std::vector<std::byte>& file)
{
    BytecodeReader::Program program;

    try {
        program = BytecodeReader(&::ikizama::core::stdlib::standardLibrary()).read(file);
    } catch (const BytecodeFormatException&) {
        return Outcome::Refused;
    }

    std::ostringstream out;
    VirtualMachine vm(out);
    vm.setStepLimit(10000);
    vm.setMaxCallDepth(200);

    try {
        std::ignore = vm.interpret(program.script);
    } catch (const VirtualMachineException&) {
        return Outcome::RuntimeError;
    } catch (const VirtualMachineCorruptedBinaryException&) {
        return Outcome::Corrupted;
    }

    return Outcome::Ran;
}

// i32 operand of a hand-written instruction.
void emit(Chunk& chunk, OpCode op, ikisize_t operand)
{
    chunk.write(op, 0);
    chunk.write(operand, 0);
}

} // namespace

TEST(BytecodeRobustnessTests, theOriginalProgramsRun)
{
    for (const auto* source : PROGRAMS) {
        EXPECT_EQ(loadAndRun(compile(source)), Outcome::Ran) << source;
    }
}

TEST(BytecodeRobustnessTests, everyTruncationIsRefused)
{
    for (const auto* source : PROGRAMS) {
        const auto file = compile(source);

        for (std::size_t length = 0; length < file.size(); ++length) {
            std::vector<std::byte> truncated(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(length));
            EXPECT_EQ(loadAndRun(truncated), Outcome::Refused) << length;

            if (length > 20) {
                fixHeader(truncated);
                EXPECT_EQ(loadAndRun(truncated), Outcome::Refused) << length;
            }
        }
    }
}

TEST(BytecodeRobustnessTests, randomCorruptionsNeverCrash)
{
    constexpr int ITERATIONS = 3000;
    std::mt19937 random(20261114);
    std::map<Outcome, int> outcomes;

    for (const auto* source : PROGRAMS) {
        const auto original = compile(source);

        for (int i = 0; i < ITERATIONS; ++i) {
            auto file = original;
            // 1 to 3 random bytes of the payload; the checksum is updated, otherwise it catches them all.
            const auto changes = std::uniform_int_distribution<int>(1, 3)(random);

            for (int k = 0; k < changes; ++k) {
                const auto position = std::uniform_int_distribution<std::size_t>(20, file.size() - 1)(random);
                file[position] = static_cast<std::byte>(std::uniform_int_distribution<int>(0, 255)(random));
            }

            fixHeader(file);
            ++outcomes[loadAndRun(file)];

            // Without the checksum update: always refused.
            if (file != original && i % 10 == 0) {
                auto unchecked = file;
                std::memcpy(unchecked.data() + 16, original.data() + 16, 4);

                if (crc32(std::span(unchecked).subspan(20)) != crc32(std::span(original).subspan(20))) {
                    EXPECT_EQ(loadAndRun(unchecked), Outcome::Refused);
                }
            }
        }
    }

    // Both paths are exercised: refused files and corrupted programs that pass the verifier and run.
    EXPECT_GT(outcomes[Outcome::Refused], 0);
    EXPECT_GT(outcomes[Outcome::Ran] + outcomes[Outcome::RuntimeError] + outcomes[Outcome::Corrupted], 0);
}

TEST(BytecodeRobustnessTests, randomCodeNeverCrashes)
{
    // Code made of random bytes: almost always refused by the verifier, never run unchecked.
    std::mt19937 random(19);
    int accepted = 0;

    for (int i = 0; i < 20000; ++i) {
        auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
        auto& chunk = script->chunk();
        std::ignore = chunk.writeConstant(createConstant(static_cast<ikiint64_t>(1), chunk.constantObjects()));
        std::ignore = chunk.writeConstant(createConstant(true, chunk.constantObjects()));
        const auto size = std::uniform_int_distribution<int>(1, 24)(random);

        for (int k = 0; k < size; ++k) {
            // Small values: valid opcodes, operators, indexes and jump targets are frequent.
            chunk.write(static_cast<ikibyte_t>(std::uniform_int_distribution<int>(0, 20)(random)), 0);
        }

        chunk.write(OpCode::Return, 0);
        const auto file = BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script);

        if (loadAndRun(file) != Outcome::Refused) {
            ++accepted;
        }
    }

    EXPECT_GT(accepted, 0);
}

TEST(BytecodeRobustnessTests, aConditionThatIsNotABool)
{
    // The verifier does not check types: the VM refuses a condition of another type.
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& c = script->chunk();
    emit(c, OpCode::Constant, c.writeConstant(createConstant(static_cast<ikiint64_t>(2), c.constantObjects())));
    emit(c, OpCode::GotoIfFalse, 10);
    c.write(OpCode::Return, 0);

    const auto file = BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script);
    EXPECT_EQ(loadAndRun(file), Outcome::Corrupted);
}

TEST(BytecodeRobustnessTests, aNativeArgumentOfAnotherType)
{
    // T27: strings::length called with an int (the compiler never does): refused before the native function reads it
    // as a string.
    const auto* length = ::ikizama::core::stdlib::standardLibrary().find(
        "strings::length", Type::function({Type(VariableType::String)}, Type(VariableType::Int)));
    ASSERT_NE(length, nullptr);
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& c = script->chunk();
    emit(c, OpCode::Constant, c.writeConstant(createNativeFunctionConstant(length, c.constantObjects())));
    emit(c, OpCode::Constant, c.writeConstant(createConstant(static_cast<ikiint64_t>(2), c.constantObjects())));
    emit(c, OpCode::Call, 1);
    c.write(OpCode::Return, 0);

    const auto file = BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script);
    EXPECT_EQ(loadAndRun(file), Outcome::Corrupted);
}

TEST(BytecodeRobustnessTests, aNativeArgumentWithElementsOfAnotherType)
{
    // strings::format with a map<int, string> where a map<string, string> is declared (found by bytecodefuzzer): the
    // elements of a container are checked too, before the function reads an int key as a string.
    const auto stringType = Type(VariableType::String);
    const auto* format = ::ikizama::core::stdlib::standardLibrary().find(
        "strings::format", Type::function({stringType, Type::map(stringType, stringType)}, stringType));
    ASSERT_NE(format, nullptr);
    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& c = script->chunk();
    emit(c, OpCode::Constant, c.writeConstant(createNativeFunctionConstant(format, c.constantObjects())));
    emit(c,
         OpCode::Constant,
         c.writeConstant(createConstant(RawString("{a}"), c.constantObjects(), IkiObjectType::RawString)));
    emit(c, OpCode::Constant, c.writeConstant(createConstant(static_cast<ikiint64_t>(1), c.constantObjects())));
    emit(c,
         OpCode::Constant,
         c.writeConstant(createConstant(RawString("x"), c.constantObjects(), IkiObjectType::RawString)));
    emit(c, OpCode::NewMap, 1);
    emit(c, OpCode::Call, 2);
    c.write(OpCode::Return, 0);

    const auto file = BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script);
    EXPECT_EQ(loadAndRun(file), Outcome::Corrupted);
}

TEST(BytecodeRobustnessTests, aFunctionCalledByANativeThatReturnsAnotherType)
{
    // The function given to Regex.replace returns an int where it declares a string (found by bytecodefuzzer): the constant
    // "wxyz" (tag 4, its length, its 4 bytes) becomes an int (tag 2, 8 bytes) of the same size.
    auto file = compile(R"(
import regex;
const r = regex::Regex("a");
r.replace("cab", fun (m : regex::Match) : string { return "wxyz"; });
)");
    ASSERT_EQ(loadAndRun(file), Outcome::Ran);

    const std::string constant("\x04\x04\0\0\0wxyz", 9);
    const auto bytes = std::as_bytes(std::span(constant));
    const auto at = std::ranges::search(file, bytes).begin();
    ASSERT_NE(at, file.end());
    *at = std::byte{2};
    fixHeader(file);
    EXPECT_EQ(loadAndRun(file), Outcome::Corrupted);
}

TEST(BytecodeRobustnessTests, aFieldOfSomethingElse)
{
    // T34a: GetField on an int, and on an instance with an index out of its fields (the compiler never does).
    for (const bool instance : {false, true}) {
        auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
        auto& c = script->chunk();

        if (instance) {
            auto* klass = new ClassDescriptor("A", "A", {"x"});
            c.constantObjects().push_back(klass);
            Constant descriptor = createConstant();
            descriptor.p.data.type = ConstantType::IkiObject;
            descriptor.p.data.as.ikiObject = klass;
            // T34: the class object, then the instance.
            emit(c, OpCode::NewClass, c.writeConstant(descriptor));
            c.write(OpCode::NewInstance, 0);
        }
        else {
            emit(c, OpCode::Constant, c.writeConstant(createConstant(static_cast<ikiint64_t>(2), c.constantObjects())));
        }

        emit(c, OpCode::GetField, 1);
        c.write(OpCode::Return, 0);

        const auto file = BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script);
        EXPECT_EQ(loadAndRun(file), Outcome::Corrupted) << instance;
    }
}

TEST(BytecodeRobustnessTests, classesOfSomethingElse)
{
    // T34: an instance of an int, a method of an int, a method index out of the table (the compiler never does).
    const auto run = [](const std::function<void(Chunk&)>& code) {
        auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
        auto& c = script->chunk();
        code(c);
        c.write(OpCode::Return, 0);
        return loadAndRun(BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script));
    };
    const auto pushInt = [](Chunk& c) {
        emit(c, OpCode::Constant, c.writeConstant(createConstant(static_cast<ikiint64_t>(2), c.constantObjects())));
    };
    const auto pushInstance = [](Chunk& c) {
        auto* klass = new ClassDescriptor("A", "A", {"x"}, {}, {});
        c.constantObjects().push_back(klass);
        Constant descriptor = createConstant();
        descriptor.p.data.type = ConstantType::IkiObject;
        descriptor.p.data.as.ikiObject = klass;
        emit(c, OpCode::NewClass, c.writeConstant(descriptor));
        c.write(OpCode::NewInstance, 0);
    };
    EXPECT_EQ(run([&](Chunk& c) {
                  pushInt(c);
                  c.write(OpCode::NewInstance, 0);
              }),
              Outcome::Corrupted);
    EXPECT_EQ(run([&](Chunk& c) {
                  pushInt(c);
                  emit(c, OpCode::Method, 0);
                  c.write(OpCode::Pop, 0);
              }),
              Outcome::Corrupted);
    EXPECT_EQ(run([&](Chunk& c) {
                  pushInstance(c);
                  emit(c, OpCode::Method, 0);
                  c.write(OpCode::Pop, 0);
              }),
              Outcome::Corrupted);
}

TEST(BytecodeRobustnessTests, containerOperationsOnSomethingElse)
{
    // T35a: Length on an int, a map with a real key, an index that is not an int (the compiler never does).
    const auto run = [](const std::function<void(Chunk&)>& code) {
        auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
        auto& c = script->chunk();
        code(c);
        c.write(OpCode::Return, 0);
        return loadAndRun(BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script));
    };
    const auto constant = [](Chunk& c, Constant value) {
        emit(c, OpCode::Constant, c.writeConstant(value));
    };
    const auto container = [](Chunk& c, ContainerOperation operation) {
        c.write(OpCode::Container, 0);
        c.write(static_cast<ikibyte_t>(operation), 0);
    };
    EXPECT_EQ(run([&](Chunk& c) {
                  constant(c, createConstant(static_cast<ikiint64_t>(2), c.constantObjects()));
                  container(c, ContainerOperation::Length);
              }),
              Outcome::Corrupted);
    EXPECT_EQ(run([&](Chunk& c) {
                  constant(c, createConstant(1.5, c.constantObjects()));
                  constant(c, createConstant(static_cast<ikiint64_t>(2), c.constantObjects()));
                  emit(c, OpCode::NewMap, 1);
              }),
              Outcome::Corrupted);
    EXPECT_EQ(run([&](Chunk& c) {
                  emit(c, OpCode::NewList, 0);
                  constant(c, createConstant(true, c.constantObjects()));
                  container(c, ContainerOperation::Index);
              }),
              Outcome::Corrupted);
    // A valid program: the error is a runtime error, not a corrupted file.
    EXPECT_EQ(run([&](Chunk& c) {
                  emit(c, OpCode::NewList, 0);
                  container(c, ContainerOperation::Pop);
              }),
              Outcome::RuntimeError);
}

TEST(BytecodeRobustnessTests, everyContainerOperationOnEveryKindOfValue)
{
    // T82: whatever the operands, an operation ends with a value or with an error, never with a crash.
    using Push = std::function<void(Chunk&)>;
    const auto constant = [](Chunk& c, Constant value) {
        emit(c, OpCode::Constant, c.writeConstant(value));
    };
    const auto container = [](Chunk& c, ContainerOperation operation) {
        c.write(OpCode::Container, 0);
        c.write(static_cast<ikibyte_t>(operation), 0);
    };
    const Push integer = [&](Chunk& c) {
        constant(c, createConstant(static_cast<ikiint64_t>(1), c.constantObjects()));
    };
    const Push pair = [&](Chunk& c) {
        integer(c);
        integer(c);
        c.write(OpCode::Tuple, 0);
        c.write(static_cast<ikibyte_t>(TupleOperation::New), 0);
        const ikisize_t two = 2;
        const auto* bytes = reinterpret_cast<const ikibyte_t*>(&two);

        for (std::size_t i = 0; i < sizeof(two); ++i) {
            c.write(bytes[i], 0);
        }
    };
    const auto listOf = [&](const Push& element) -> Push {
        return [element](Chunk& c) {
            element(c);
            element(c);
            emit(c, OpCode::NewList, 2);
        };
    };
    const auto made = [&](ContainerOperation operation) -> Push {
        return [&, operation](Chunk& c) {
            listOf(integer)(c);
            container(c, operation);
        };
    };
    const std::vector<Push> values{
        [&](Chunk& c) { constant(c, createConstant()); },
        integer,
        [&](Chunk& c) { constant(c, createConstant(1.5, c.constantObjects())); },
        [&](Chunk& c) { constant(c, createConstant(RawString("a"), c.constantObjects(), IkiObjectType::RawString)); },
        pair,
        listOf(integer),
        listOf(pair),
        listOf(listOf(integer)),
        made(ContainerOperation::ToSet),
        made(ContainerOperation::ToDeque),
        made(ContainerOperation::ToHeap),
        made(ContainerOperation::Counts),
    };

    for (const auto operation : magic_enum::enum_values<ContainerOperation>()) {
        const auto [takes, leaves] = containerOperationEffect(operation);
        std::size_t combinations = 1;

        for (int i = 0; i < takes; ++i) {
            combinations *= values.size();
        }

        std::size_t valid = 0;

        for (std::size_t n = 0; n < combinations; ++n) {
            auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
            auto& c = script->chunk();

            for (std::size_t i = 0, rest = n; i < static_cast<std::size_t>(takes); ++i, rest /= values.size()) {
                values[rest % values.size()](c);
            }

            container(c, operation);

            if (leaves == 0) {
                constant(c, createConstant());
            }

            c.write(OpCode::Return, 0);
            const auto outcome = loadAndRun(BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script));
            valid += outcome == Outcome::Corrupted ? 0 : 1;
        }

        // The operands of the right kinds are among them (`sort(compare)` needs a function).
        if (operation != ContainerOperation::SortWith) {
            EXPECT_GT(valid, 0U) << magic_enum::enum_name(operation);
        }
    }
}

TEST(BytecodeRobustnessTests, anUpvalueOfARemovedSlot)
{
    // f captures slot 3, then the script pops it without closing the upvalue (the compiler never does): reading
    // the upvalue is refused instead of reading past the stack.
    auto f = std::make_shared<Function>(Function::Type::Function, "f", Type(), 0);
    std::ignore = f->addUpvalue(true, 3);
    emit(f->chunk(), OpCode::UpvalueVariable, 0);
    f->chunk().write(OpCode::Return, 0);

    auto script = std::make_shared<Function>(Function::Type::Script, "main", Type(), 0);
    auto& c = script->chunk();
    const auto one = c.writeConstant(createConstant(static_cast<ikiint64_t>(1), c.constantObjects()));

    for (int i = 0; i < 4; ++i) {
        emit(c, OpCode::Constant, one);
    }

    emit(c,
         OpCode::Closure,
         c.writeConstant(createConstant(std::shared_ptr<Function>(f), c.constantObjects(), IkiObjectType::Function)));
    emit(c, OpCode::LocalVariableSet, 0);

    for (int i = 0; i < 4; ++i) {
        c.write(OpCode::Pop, 0);
    }

    emit(c, OpCode::LocalVariable, 0);
    emit(c, OpCode::Call, 0);
    c.write(OpCode::Return, 0);

    const auto file = BytecodeWriter(BytecodeWriter::Options{false, ""}).write(*script);
    EXPECT_EQ(loadAndRun(file), Outcome::Corrupted);
}

TEST(BytecodeRobustnessTests, theStepLimitStopsEndlessPrograms)
{
    const auto loop = BytecodeReader(&::ikizama::core::stdlib::standardLibrary())
                          .read(compile("var i = 0; while (true) { i = i + 1; }"));
    const auto recursion =
        BytecodeReader(&::ikizama::core::stdlib::standardLibrary())
            .read(compile("fun f(n : int) : int { if (n < 0) { return f(n + 1); } return f(n - 1); } f(0);"));

    for (const auto& program : {loop, recursion}) {
        std::ostringstream out;
        VirtualMachine vm(out);
        vm.setStepLimit(1000);

        try {
            std::ignore = vm.interpret(program.script);
            ADD_FAILURE() << "no error";
        } catch (const VirtualMachineException& e) {
            EXPECT_EQ(e.code(), "E0504");
        }
    }

    // Without a limit, the recursion stops at the maximum call depth.
    std::ostringstream out;
    VirtualMachine vm(out);

    try {
        std::ignore = vm.interpret(recursion.script);
        ADD_FAILURE() << "no error";
    } catch (const VirtualMachineException& e) {
        EXPECT_EQ(e.code(), "E0502");
    }
}
