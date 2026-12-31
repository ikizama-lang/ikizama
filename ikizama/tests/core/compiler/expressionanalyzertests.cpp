#include <ikizama/core/compiler/compileexception.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/tests/global/printer.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

namespace {

// The expression of a one-statement program, plus the parsed statements that keep it alive.
struct Parsed
{
    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> statements;
    std::shared_ptr<Expr> expr;
};

Parsed parseExpression(const std::string& code)
{
    Scanner scanner(UnicodeString::fromUTF8(code));
    EXPECT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    Parser parser(scanner.tokens());
    parser.parse();
    const auto statements = parser.statements();
    return Parsed{statements, std::static_pointer_cast<ExpressionStmt>(statements->front())->expr()};
}

// An environment with `x : int` and `f : (int) -> bool`.
std::shared_ptr<Environment> environment()
{
    auto env = std::make_shared<Environment>();
    std::ignore = env->define(Symbol::Kind::Variable,
                              std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("x")),
                              Type(VariableType::Int),
                              0);
    std::ignore = env->define(Symbol::Kind::Function,
                              std::make_shared<Token>(Token::TokenType::IDENTIFIER, 0, 0, 0, RawString("f")),
                              Type::function({Type(VariableType::Int)}, Type(VariableType::Bool)),
                              1);
    return env;
}

struct Analyzed
{
    Parsed parsed;
    std::size_t visitedNodes;
    DiagnosticBag diagnostics;
};

Analyzed analyze(const std::string& code)
{
    auto parsed = parseExpression(code);
    DiagnosticBag diagnostics;
    ExpressionAnalyzer analyzer(environment(), std::make_shared<FunctionContext>(), diagnostics);
    std::ignore = analyzer.analyze(*parsed.expr);
    return Analyzed{parsed, analyzer.visitedNodes(), std::move(diagnostics)};
}

// The codes of all the errors, in order ("no error" when there are none).
std::string codesOfErrors(const std::string& code)
{
    const auto analyzed = analyze(code);
    std::string codes;

    for (const auto& diagnostic : analyzed.diagnostics.diagnostics()) {
        codes += (codes.empty() ? "" : " ") + diagnostic.code;
    }

    return codes.empty() ? "no error" : codes;
}

// The code of the first error.
std::string codeOfError(const std::string& code)
{
    const auto analyzed = analyze(code);
    return analyzed.diagnostics.hasErrors() ? analyzed.diagnostics.diagnostics().front().code : "no error";
}

} // namespace

TEST(ExpressionAnalyzerTests, constantsAreFolded)
{
    struct Case
    {
        std::string code;
        Type type;
        Variant value;
    };

    for (const auto& c : std::vector<Case>{
             {"1 + 2 * 3;", Type(VariableType::Int), Variant(ikiint64_t{7})},
             {"(10 - 4) / 2;", Type(VariableType::Int), Variant(ikiint64_t{3})},
             {"1.5 * 2.0;", Type(VariableType::Real), Variant(3.0)},
             {"'a' + 1 + true;", Type(VariableType::String), Variant(RawString("a1true"))},
             {"!(1 < 2);", Type(VariableType::Bool), Variant(false)},
             {"-(3);", Type(VariableType::Int), Variant(ikiint64_t{-3})},
             {"true and false or true;", Type(VariableType::Bool), Variant(true)},
             {"none == none;", Type(VariableType::Bool), Variant(true)},
         }) {
        const auto analyzed = analyze(c.code);
        const auto& expr = *analyzed.parsed.expr;
        ASSERT_TRUE(expr.analyzedType().has_value()) << c.code;
        EXPECT_EQ(*expr.analyzedType(), c.type) << c.code;
        ASSERT_TRUE(expr.constantValue().has_value()) << c.code;
        EXPECT_EQ(*expr.constantValue(), c.value) << c.code;
    }
}

TEST(ExpressionAnalyzerTests, nonConstantExpressionsKeepTheirConstantParts)
{
    const auto analyzed = analyze("x + (2 * 3);");
    const auto& sum = static_cast<const BinaryExpr&>(*analyzed.parsed.expr);

    EXPECT_EQ(*sum.analyzedType(), Type(VariableType::Int));
    EXPECT_FALSE(sum.constantValue().has_value());
    EXPECT_FALSE(sum.leftExpr()->constantValue().has_value());
    ASSERT_TRUE(sum.rightExpr()->constantValue().has_value());
    EXPECT_EQ(*sum.rightExpr()->constantValue(), Variant(ikiint64_t{6}));
}

TEST(ExpressionAnalyzerTests, typesOfNamesCallsAndAssignments)
{
    EXPECT_EQ(*analyze("x;").parsed.expr->analyzedType(), Type(VariableType::Int));
    EXPECT_EQ(*analyze("f(x);").parsed.expr->analyzedType(), Type(VariableType::Bool));
    EXPECT_EQ(*analyze("f;").parsed.expr->analyzedType(),
              Type::function({Type(VariableType::Int)}, Type(VariableType::Bool)));

    // An assignment is never a constant: it must run.
    const auto assignment = analyze("x = 1;");
    EXPECT_EQ(*assignment.parsed.expr->analyzedType(), Type(VariableType::Int));
    EXPECT_FALSE(assignment.parsed.expr->constantValue().has_value());
}

TEST(ExpressionAnalyzerTests, everyNodeIsVisitedOnce)
{
    // * ( + 1 x ) ( - 2 x ): 9 nodes, including the two groupings.
    EXPECT_EQ(analyze("(1 + x) * (2 - x);").visitedNodes, 9u);

    // A deep expression: linear, not quadratic, in the number of nodes.
    std::string code = "x";

    for (int i = 0; i < 90; ++i) {
        code = "(" + code + " + 1)";
    }

    EXPECT_EQ(analyze(code + ";").visitedNodes, 90u * 3 + 1);

    // A long chain of operators, walked with a loop (T16b): every node once.
    std::string chain = "x";

    for (int i = 1; i < 10000; ++i) {
        chain += i % 2 ? " + x" : " - 1";
    }

    EXPECT_EQ(analyze(chain + ";").visitedNodes, 2u * 10000 - 1);
}

TEST(ExpressionAnalyzerTests, chainsAreAnalyzedInSourceOrder)
{
    // The first error in source order, as with a recursive visit (T16b).
    EXPECT_EQ(codeOfError("y + 1 + true;"), "E0200");
    EXPECT_EQ(codeOfError("x + true + y;"), "E0302");
    EXPECT_EQ(codeOfError("1 > 0 and x or y;"), "E0302"); // `x` is not bool, before `y` is resolved
    EXPECT_EQ(codeOfError("1 > 0 and true or y;"), "E0200");
    EXPECT_EQ(codeOfError("x + 1 / 0 + y;"), "E0500");

    // Constant folding along the chain, also below a non-constant node.
    const auto folded = analyze("1 + 2 + 3 + 4;");
    EXPECT_EQ(folded.parsed.expr->constantValue()->toIkiInt64(), 10);
    const auto partial = analyze("1 + 2 + x + 4;");
    EXPECT_FALSE(partial.parsed.expr->constantValue().has_value());
    const auto& inner = chainLeft(*chainLeft(*partial.parsed.expr));
    EXPECT_EQ(inner->constantValue()->toIkiInt64(), 3);
}

TEST(ExpressionAnalyzerTests, errors)
{
    EXPECT_EQ(codeOfError("y + 1;"), "E0200");
    EXPECT_EQ(codeOfError("1 + true;"), "E0302");
    EXPECT_EQ(codeOfError("x(1);"), "E0303");
    EXPECT_EQ(codeOfError("f(1, 2);"), "E0304");
    EXPECT_EQ(codeOfError("f(true);"), "E0300");
    EXPECT_EQ(codeOfError("f = f;"), "E0202");
    // Constant expressions that fail are compile errors (T16a).
    EXPECT_EQ(codeOfError("1 / (2 - 2);"), "E0500");
    EXPECT_EQ(codeOfError("9223372036854775807 + 1;"), "E0501");
    EXPECT_EQ(codeOfError("-(-9223372036854775807 - 1);"), "E0501");
    // With a variable the same operation is checked at run time.
    EXPECT_EQ(codeOfError("1 / (x - x);"), "no error");
}

TEST(ExpressionAnalyzerTests, errorTypeDoesNotCascade)
{
    // T16c: an expression with an error has the Error type, compatible with everything: one error per problem.
    EXPECT_EQ(codesOfErrors("y + 1 + true;"), "E0200");
    EXPECT_EQ(codesOfErrors("-y * 2 == 3 and true;"), "E0200");
    EXPECT_EQ(codesOfErrors("f(y);"), "E0200");
    EXPECT_EQ(codesOfErrors("g(1, true + 1) + 2;"), "E0200 E0302");
    EXPECT_EQ(codesOfErrors("x(y);"), "E0303 E0200");
    EXPECT_EQ(codesOfErrors("y = z;"), "E0200 E0200");
    EXPECT_EQ(codesOfErrors("f = 1 + true;"), "E0202 E0302");

    // Independent errors in the same expression are all reported, in source order.
    EXPECT_EQ(codesOfErrors("(1 + true) * (y - 1) + f(2.0);"), "E0302 E0200 E0300");
    EXPECT_EQ(codesOfErrors("f(1, 2) == f(true);"), "E0304 E0300");
    EXPECT_EQ(codesOfErrors("1 and 2;"), "E0302 E0302");
    EXPECT_EQ(codesOfErrors("1 / 0 + 2 / 0;"), "E0500 E0500");

    // The type is still known when only a part is wrong: a call has its return type, `and`/`or` are bool.
    const auto call = analyze("f(true);");
    EXPECT_EQ(*call.parsed.expr->analyzedType(), Type(VariableType::Bool));
    const auto logical = analyze("1 and true;");
    EXPECT_EQ(*logical.parsed.expr->analyzedType(), Type(VariableType::Bool));
    EXPECT_FALSE(logical.parsed.expr->constantValue().has_value());

    // Error type: analyzed, without a type and without a value.
    const auto wrong = analyze("(y + 1);");
    EXPECT_TRUE(wrong.parsed.expr->hasErrorType());
    EXPECT_FALSE(wrong.parsed.expr->analyzedType().has_value());
    EXPECT_FALSE(wrong.parsed.expr->constantValue().has_value());
    EXPECT_FALSE(analyze("x + 1;").parsed.expr->hasErrorType());

    // A failing constant keeps its type, without a value.
    const auto failing = analyze("1 / 0;");
    EXPECT_FALSE(failing.parsed.expr->hasErrorType());
    EXPECT_FALSE(failing.parsed.expr->constantValue().has_value());
}

TEST(ExpressionAnalyzerTests, diagnosticsHaveLabelsAndSuggestions)
{
    // T16d: did you mean, labels on the operands.
    const auto undefined = analyze("xx + 1;");
    ASSERT_EQ(undefined.diagnostics.diagnostics().size(), 1u);
    const auto& name = undefined.diagnostics.diagnostics().front();
    EXPECT_EQ(name.message, "undefined variable `xx`");
    ASSERT_EQ(name.help.size(), 1u);
    EXPECT_EQ(name.help.front(), "did you mean `x`?");

    const auto noSuggestion = analyze("unrelated;");
    EXPECT_TRUE(noSuggestion.diagnostics.diagnostics().front().help.empty());

    const auto binary = analyze("x + true;");
    const auto& op = binary.diagnostics.diagnostics().front();
    EXPECT_EQ(op.message, "cannot add `bool` to `int`");
    ASSERT_EQ(op.secondary.size(), 2u);
    EXPECT_EQ(op.secondary[0].message, "int");
    EXPECT_EQ(op.secondary[1].message, "bool");

    const auto arity = analyze("f(1, 2);");
    EXPECT_EQ(arity.diagnostics.diagnostics().front().message,
              "function `f` takes 1 argument but 2 arguments were supplied");
}
