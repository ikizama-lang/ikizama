// T41: the integer operators on limit values. For every operator and pair of operands the value computed by the
// compiler (constants, folded) and the one computed by the VM (variables) are the same, and so are the errors (with
// their codes); the new operators are also checked against a reference written here. The same agreement for the
// comparisons, the reals, the strings, the unary operators and the concatenation of a string with any basic value.

#include <ikizama/tests/global/runner.h>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using namespace ikizama::tests;

namespace {

constexpr std::int64_t MIN = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t MAX = std::numeric_limits<std::int64_t>::max();

// An int as an expression (the smallest one cannot be written as a literal).
std::string literal(std::int64_t value)
{
    return value == MIN ? "(-9223372036854775807 - 1)" : "(" + std::to_string(value) + ")";
}

struct Outcome
{
    std::string value;
    std::string code;

    bool operator==(const Outcome&) const = default;
};

std::ostream& operator<<(std::ostream& out, const Outcome& outcome)
{
    return out << (outcome.code.empty() ? outcome.value : "error " + outcome.code);
}

Outcome outcomeOf(const RunResult& result)
{
    if (result.error) {
        return Outcome{"", result.error->code};
    }

    return Outcome{result.value ? result.value->toString() : "<none>", ""};
}

// The reference of the operators of T41 (the others are checked by the consistency only).
std::optional<Outcome> reference(const std::string& op, std::int64_t a, std::int64_t b)
{
    if (op == "%") {
        if (b == 0) {
            return Outcome{"", "E0500"};
        }

        if (b == -1) {
            return Outcome{"0", ""};
        }

        // The sign of the dividend: |a| % |b| with the sign of a.
        const auto ua = a < 0 ? 0 - static_cast<std::uint64_t>(a) : static_cast<std::uint64_t>(a);
        const auto ub = b < 0 ? 0 - static_cast<std::uint64_t>(b) : static_cast<std::uint64_t>(b);
        const auto r = static_cast<std::int64_t>(ua % ub);
        return Outcome{std::to_string(a < 0 ? -r : r), ""};
    }

    if (op == "&") {
        return Outcome{std::to_string(a & b), ""};
    }

    if (op == "|") {
        return Outcome{std::to_string(a | b), ""};
    }

    if (op == "^") {
        return Outcome{std::to_string(a ^ b), ""};
    }

    if (op == "<<" || op == ">>") {
        if (b < 0 || b > 63) {
            return Outcome{"", "E0512"};
        }

        if (op == "<<") {
            return Outcome{std::to_string(static_cast<std::int64_t>(static_cast<std::uint64_t>(a) << b)), ""};
        }

        // Arithmetic: floor(a / 2^b), the sign kept. For a negative a, ~a = -a - 1 is not negative and
        // floor(a / 2^b) == ~(~a / 2^b).
        const auto divisor = std::uint64_t{1} << b;
        const auto value = a >= 0 ? static_cast<std::int64_t>(static_cast<std::uint64_t>(a) / divisor)
                                  : ~static_cast<std::int64_t>(static_cast<std::uint64_t>(~a) / divisor);
        return Outcome{std::to_string(value), ""};
    }

    return std::nullopt;
}

} // namespace

TEST(OperatorTests, ConstantAndRuntimeResultsAgree)
{
    const std::vector<std::int64_t> values{MIN, MIN + 1, -64, -7, -1, 0, 1, 2, 7, 63, 64, MAX};
    const std::vector<std::string> operators{
        "+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>", "==", "!=", "<", "<=", ">", ">="};
    for (const auto& op : operators) {
        for (const auto a : values) {
            for (const auto b : values) {
                const auto expression = literal(a) + " " + op + " " + literal(b);
                const auto folded = outcomeOf(runSource(expression + ";\n"));
                const auto computed =
                    outcomeOf(runSource("var a = " + literal(a) + ";\nvar b = " + literal(b) + ";\na " + op + " b;\n"));
                EXPECT_EQ(folded, computed) << expression;

                if (const auto expected = reference(op, a, b)) {
                    EXPECT_EQ(computed, *expected) << expression;
                }
            }
        }
    }
}

TEST(OperatorTests, BitwiseNotAndRealRemainder)
{
    for (const auto value : std::vector<std::int64_t>{MIN, -1, 0, 1, MAX}) {
        EXPECT_EQ(outcomeOf(runSource("~" + literal(value) + ";\n")), (Outcome{std::to_string(~value), ""}));
        EXPECT_EQ(outcomeOf(runSource("var v = " + literal(value) + ";\n~v;\n")),
                  (Outcome{std::to_string(~value), ""}));
    }

    EXPECT_EQ(outcomeOf(runSource(std::string("7.5 % 2.0;\n"))), (Outcome{"1.5", ""}));
    EXPECT_EQ(outcomeOf(runSource(std::string("var x = -7.5;\nx % 2.0;\n"))), (Outcome{"-1.5", ""}));
    EXPECT_EQ(outcomeOf(runSource(std::string("1.0 % 0.0;\n"))).code, "E0500");
    EXPECT_EQ(outcomeOf(runSource(std::string("var z = 0.0;\n1.0 % z;\n"))).code, "E0500");
}

namespace {

// The largest power of ten that a real holds (there is no exponent in the literals).
const std::string HUGE_REAL = "1" + std::string(308, '0') + ".0";

// The value of `a op b` computed by the compiler (folded) and by the VM (from variables).
void expectAgreement(const std::string& a, const std::string& op, const std::string& b)
{
    const auto expression = a + " " + op + " " + b;
    const auto folded = outcomeOf(runSource(expression + ";\n"));
    const auto computed = outcomeOf(runSource("var a = " + a + ";\nvar b = " + b + ";\na " + op + " b;\n"));
    EXPECT_EQ(folded, computed) << expression;
}

} // namespace

TEST(OperatorTests, RealResultsAgree)
{
    const std::vector<std::string> values{
        "(-" + HUGE_REAL + ")", "(-2.5)", "(-1.0)", "(-0.0)", "0.0", "0.1", "1.0", "2.5", "3.0", HUGE_REAL};
    const std::vector<std::string> operators{"+", "-", "*", "/", "%", "==", "!=", "<", "<=", ">", ">="};

    for (const auto& op : operators) {
        for (const auto& a : values) {
            for (const auto& b : values) {
                expectAgreement(a, op, b);
            }
        }
    }
}

TEST(OperatorTests, StringResultsAgree)
{
    const std::vector<std::string> values{
        R"("")", R"("a")", R"("A")", R"("b")", R"("ab")", R"("é")", R"("z")", R"("日本")", R"("\n")"};
    const std::vector<std::string> operators{"+", "==", "!=", "<", "<=", ">", ">="};

    for (const auto& op : operators) {
        for (const auto& a : values) {
            for (const auto& b : values) {
                expectAgreement(a, op, b);
            }
        }
    }
}

TEST(OperatorTests, ConcatenationResultsAgree)
{
    // A string joined with any basic value, on either side.
    const std::vector<std::string> values{
        literal(MIN), "(-1)", "0", literal(MAX), "(-0.0)", "0.1", "2.5", HUGE_REAL, "true", "false", "none"};
    for (const auto& value : values) {
        expectAgreement(R"("x")", "+", value);
        expectAgreement(value, "+", R"("x")");
    }
}

TEST(OperatorTests, UnaryResultsAgree)
{
    const auto agree = [](const std::string& op, const std::string& value) {
        const auto folded = outcomeOf(runSource(op + value + ";\n"));
        const auto computed = outcomeOf(runSource("var v = " + value + ";\n" + op + "v;\n"));
        EXPECT_EQ(folded, computed) << op << value;
    };

    for (const auto value : std::vector<std::int64_t>{MIN, MIN + 1, -1, 0, 1, MAX}) {
        agree("-", literal(value));
        agree("~", literal(value));
    }

    for (const auto& value : {std::string("(-2.5)"), std::string("(-0.0)"), std::string("0.0"), HUGE_REAL}) {
        agree("-", value);
    }

    agree("!", "true");
    agree("!", "false");
}

// T39: the typed instructions give the results of the general ones: BinaryInt / BinaryReal (two variables, above),
// BinaryIntConstant / BinaryRealConstant (a constant on the right), JumpIfNotInt / JumpIfNotReal (a comparison as the
// condition of an `if`) and IncrementLocal (`a += k`, `a -= k`), with the same errors.
namespace {

// The program, and whether its code has the instruction.
Outcome typedOutcome(const std::string& source, const std::string& instruction)
{
    const auto result = runSource(source, RunOptions{.disassemble = true});
    EXPECT_NE(result.disassembly.find(instruction), std::string::npos) << source << result.disassembly;
    return outcomeOf(result);
}

bool isComparisonOperator(const std::string& op)
{
    return op == "==" || op == "!=" || op == "<" || op == "<=" || op == ">" || op == ">=";
}

void expectTypedAgreement(const std::string& a, const std::string& op, const std::string& b, const std::string& type)
{
    const auto expression = a + " " + op + " " + b;
    const auto folded = outcomeOf(runSource(expression + ";\n"));
    EXPECT_EQ(folded, typedOutcome("var a = " + a + ";\na " + op + " " + b + ";\n", "Binary" + type + "Constant"))
        << expression;
    if (isComparisonOperator(op)) {
        const auto condition = typedOutcome(
            "var a = " + a + ";\nvar b = " + b + ";\nvar r = false;\nif (a " + op + " b) {\n    r = true;\n}\nr;\n",
            "JumpIfNot" + type);
        EXPECT_EQ(folded, condition) << expression;
    }
}

} // namespace

TEST(OperatorTests, TypedIntInstructionsAgree)
{
    const std::vector<std::int64_t> values{MIN, MIN + 1, -64, -1, 0, 1, 7, 63, 64, MAX};
    const std::vector<std::string> operators{
        "+", "-", "*", "/", "%", "&", "|", "^", "<<", ">>", "==", "!=", "<", "<=", ">", ">="};
    for (const auto& op : operators) {
        for (const auto a : values) {
            for (const auto b : values) {
                // A constant written as an expression is folded too.
                expectTypedAgreement(literal(a), op, literal(b), "Int");
            }
        }
    }
}

TEST(OperatorTests, TypedRealInstructionsAgree)
{
    const std::vector<std::string> values{
        "(-" + HUGE_REAL + ")", "(-2.5)", "(-0.0)", "0.0", "0.1", "1.0", "3.0", HUGE_REAL};
    const std::vector<std::string> operators{"+", "-", "*", "/", "%", "==", "!=", "<", "<=", ">", ">="};

    for (const auto& op : operators) {
        for (const auto& a : values) {
            for (const auto& b : values) {
                expectTypedAgreement(a, op, b, "Real");
            }
        }
    }
}

TEST(OperatorTests, IncrementLocalAgrees)
{
    const std::vector<std::int64_t> values{MIN, MIN + 1, -1, 0, 1, MAX - 1, MAX};
    const std::vector<std::int64_t> amounts{0, 1, 7, 2147483647};

    for (const auto a : values) {
        for (const auto k : amounts) {
            for (const std::string op : {"+", "-"}) {
                const auto expression = literal(a) + " " + op + " " + std::to_string(k);
                const auto folded = outcomeOf(runSource(expression + ";\n"));
                const auto compound = typedOutcome(
                    "var a = " + literal(a) + ";\na " + op + "= " + std::to_string(k) + ";\na;\n", "IncrementLocal");
                const auto assignment = typedOutcome(
                    "var a = " + literal(a) + ";\na = a " + op + " " + std::to_string(k) + ";\na;\n", "IncrementLocal");
                EXPECT_EQ(folded, compound) << expression;
                EXPECT_EQ(folded, assignment) << expression;

                // The same message as the operator on two variables (the code checked above).
                if (!folded.code.empty()) {
                    const auto general = runSource("var a = " + literal(a) + ";\nvar k = " + std::to_string(k) +
                                                   ";\na = a " + op + " k;\na;\n");
                    const auto fused =
                        runSource("var a = " + literal(a) + ";\na " + op + "= " + std::to_string(k) + ";\na;\n");
                    ASSERT_TRUE(general.error && fused.error);
                    EXPECT_EQ(general.error->message, fused.error->message) << expression;
                }
            }
        }
    }
}
