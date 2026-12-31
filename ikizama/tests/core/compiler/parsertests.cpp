#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/astprinter.h>
#include <ikizama/core/compiler/diagnostics.h>
#include <ikizama/core/compiler/internalerror.h>
#include <ikizama/tests/global/printer.h>

#include <utility>

#include <gtest/gtest.h>

using namespace ::testing;
using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

class ParserTests : public TestWithParam<std::tuple<int, UnicodeString, UnicodeString>>
{
};

TEST_P(ParserTests, parseTest)
{
    const auto errorsCount = std::get<0>(GetParam());
    const auto& code = std::get<1>(GetParam());
    const auto& stmt = std::get<2>(GetParam());

    Scanner s(code);
    auto ret = s.scanTokens();

    ASSERT_EQ(ret.first, Scanner::StatusType::OK);

    Parser p(s.tokens());

    try {
        p.parse();

        const auto& statements = p.statements();
        const auto& errors = p.errors();

        if (errorsCount != 0) {
            ASSERT_TRUE(false);
        }
        else {
            ASSERT_TRUE(errors.empty());
            ASSERT_TRUE(!!statements);

            AstPrinter astPrinter;
            auto out = UnicodeString::fromUTF8(astPrinter.print(statements));

            if (out != stmt) {
                std::cout << out << std::endl;
                std::cout << stmt << std::endl;
            }

            EXPECT_EQ(out, stmt);
        }
    } catch (...) {
        const auto& errors = p.errors();

        EXPECT_EQ(errors.size(), errorsCount);
    }
}

INSTANTIATE_TEST_SUITE_P(CodeSuiteExpressionsStatement,
                         ParserTests,
                         Values(std::make_tuple(0, "41 - 1;", "(- 41 1);"),
                                std::make_tuple(0, "'ab' + 'c';", "(+ 'ab' 'c');"),
                                std::make_tuple(0, "'ab' + 'c'; 41 * 1;", "(+ 'ab' 'c'); (* 41 1);"),
                                std::make_tuple(0, "0 + false;", "(+ 0 false);"),
                                std::make_tuple(0, "a = 0;", "(= a 0);"),
                                std::make_tuple(0, "a = b = 42;", "(= a (= b 42));"),
                                std::make_tuple(1, "'a' = 0;", ""),
                                std::make_tuple(0, "0;", "0;"),
                                std::make_tuple(1, "0 = 0;", ""),
                                std::make_tuple(2, "0; 0 0; 0", ""),
                                std::make_tuple(1, ";", ""),
                                std::make_tuple(1, "0 0", ""),
                                std::make_tuple(1, "0", "")));

INSTANTIATE_TEST_SUITE_P(CodeSuiteLibrariesAndUse,
                         ParserTests,
                         Values(std::make_tuple(0, "import io;", "import io;"),
                                std::make_tuple(0, "import io as out;", "import io as out;"),
                                std::make_tuple(0, "use io::println;", "use io::println;"),
                                std::make_tuple(0, "use a::b::c as d;", "use a::b::c as d;"),
                                std::make_tuple(1, "use io;", ""),
                                std::make_tuple(1, "use io::println as;", ""),
                                // T27: print and println are names, not keywords.
                                std::make_tuple(0, "println('a');", "((var println) 'a');")));

// T35a: lists, maps, indexing, `for (... in ...)`.
INSTANTIATE_TEST_SUITE_P(CodeSuiteContainers,
                         ParserTests,
                         Values(std::make_tuple(0, "[1, 2];", "(list 1 2);"),
                                std::make_tuple(0, "x = [];", "(= x (list));"),
                                std::make_tuple(0, "x = {'a': 1, 'b': 2};", "(= x (map 'a':1 'b':2));"),
                                std::make_tuple(0, "l[0];", "(index (var l) 0);"),
                                std::make_tuple(0, "m['k'] = 1;", "(index (var m) 'k' = 1);"),
                                std::make_tuple(0, "for (x in l) {}", "for (x in (var l)) {}"),
                                std::make_tuple(0, "for (i, x in l) {}", "for (i, x in (var l)) {}"),
                                std::make_tuple(0, "var m : map<string, list<int>>;", "m : map<string,list<int>>;"),
                                std::make_tuple(1, "[1, 2;", ""),
                                // T35: a set; a set and a map are not mixed.
                                std::make_tuple(0, "x = {1, 2};", "(= x (set 1 2));"),
                                std::make_tuple(0, "var s : set<deque<heap<int>>>;", "s : set<deque<heap<int>>>;"),
                                std::make_tuple(1, "x = {1, 2: 3};", ""),
                                std::make_tuple(1, "x = {1: 2, 3};", ""),
                                std::make_tuple(1, "for (x in) {}", ""),
                                std::make_tuple(1, "var l : list<int;", "")));

// T34a: members and `this`.
INSTANTIATE_TEST_SUITE_P(CodeSuiteMembers,
                         ParserTests,
                         Values(std::make_tuple(0, "p.x;", "(get (var p) x);"),
                                std::make_tuple(0, "p.x = 1;", "(set (var p) x 1);"),
                                std::make_tuple(0, "a.b.c(1).d;", "(get ((get (get (var a) b) c) 1) d);"),
                                std::make_tuple(0, "this.x;", "(get (var this) x);"),
                                std::make_tuple(1, "this = 1;", ""),
                                std::make_tuple(1, "p.;", ""),
                                std::make_tuple(1, "p.\"x\";", ""),
                                // T62: the elements of a tuple; `t.0.1` is two accesses (not the real 0.1).
                                std::make_tuple(0, "t.1;", "(get (var t) 1);"),
                                std::make_tuple(0, "t.0.1;", "(get (get (var t) 0) 1);")));

// T62: tuples, their types, the destructuring.
INSTANTIATE_TEST_SUITE_P(
    CodeSuiteTuples,
    ParserTests,
    Values(std::make_tuple(0, "(1, \"a\");", "(tuple 1 'a');"),
           std::make_tuple(0, "(1);", "(group 1);"),
           std::make_tuple(0, "var t : (int, string) = (1, \"a\");", "t : (int,string) = (tuple 1 'a');"),
           std::make_tuple(0, "var f : (int, string) -> bool;", "f : (int,string)->bool;"),
           std::make_tuple(0, "const (a, (b, _)) = x;", "const (a, (b, _)) : none = (var x);"),
           std::make_tuple(0, "(a, b) = (b, a);", "(= (a, b) (tuple (var b) (var a)));"),
           std::make_tuple(0, "for ((k, v) in m) {}", "for ((k, v) in (var m)) {}"),
           std::make_tuple(0, "for (i, (a, b) in m) {}", "for (i, (a, b) in (var m)) {}"),
           std::make_tuple(0, "const f = (a, b) => a;", "const f : none = (=> (a : ?, b : ?) (var a));"),
           std::make_tuple(1, "(1,);", ""),
           std::make_tuple(1, "const (a) = 1;", ""),
           std::make_tuple(1, "(a.b, c) = (1, 2);", ""),
           std::make_tuple(1, "var (a, b);", "")));

// T64: enums with data, their variants by position and by name.
INSTANTIATE_TEST_SUITE_P(CodeSuiteEnumsWithData,
                         ParserTests,
                         Values(std::make_tuple(0,
                                                "enum S { A, B(int), C { x : real, y : Point } }",
                                                "enum S { A, B(int), C { x : real, y : Point } }"),
                                std::make_tuple(0, "enum S { B(int, list<int>,), }", "enum S { B(int, list<int>) }"),
                                std::make_tuple(1, "enum S { B() }", ""),
                                std::make_tuple(1, "enum S { B {} }", ""),
                                std::make_tuple(1, "enum S { B { x } }", ""),
                                std::make_tuple(1, "enum S { B(int }", "")));

// T32a: `match` as a statement and as an expression; patterns, guards, arms with errors (dropped, the next ones read).
INSTANTIATE_TEST_SUITE_P(
    CodeSuiteMatch,
    ParserTests,
    Values(
        std::make_tuple(0,
                        "match (x) { 0 => f(), _ => { g(); } }",
                        "match (var x) { 0 => ((var f)); _ => {((var g));} }"),
        std::make_tuple(0, "match (x) { a => {} b => {}, }", "match (var x) { a => {} b => {} }"),
        std::make_tuple(0,
                        "var y = match (x) { n : int if n > 0 => n, _ => 0 };",
                        "y : none = (match (var x) (n : int if (> (var n) 0) => (var n)) (_ => 0));"),
        std::make_tuple(
            0,
            "var y = match (s) { S::C(r) | S::D(r) => r, S::R { w, h: (1, _) } => w, -1 | \"a\" | true => 0, };",
            "y : none = (match (var s) (S::C(r) | S::D(r) => (var r)) (S::R { w, h: (1, _) } => (var w)) (-1 | \"a\" | true => 0));"),
        std::make_tuple(0,
                        "var y = match (x) { int? => 1, list<int> | none => 2, (a, (b)) => 3 };",
                        "y : none = (match (var x) (int? => 1) (list<int> | none => 2) ((a, b) => 3));"),
        std::make_tuple(0, "var y = match (x) {};", "y : none = (match (var x));"),
        std::make_tuple(1, "match (x) { 0 => return 1, _ => {} }", "match (var x) { _ => {} }"),
        std::make_tuple(1, "var y = match (x) { 0 -> 1, _ => 2 };", "y : none = (match (var x) (_ => 2));"),
        std::make_tuple(1, "var y = match (x) { 0 => 1 _ => 2 };", "y : none = (match (var x));"),
        std::make_tuple(1, "var y = match (x) { () => 1 };", "y : none = (match (var x));"),
        std::make_tuple(1, "match x { _ => {} }", ""),
        std::make_tuple(1, "var match = 1;", "")));

INSTANTIATE_TEST_SUITE_P(CodeSuiteVariables,
                         ParserTests,
                         Values(std::make_tuple(0, "var a : int = 0;", "a : int = 0;"),
                                std::make_tuple(0, "var test : int = 0; test;", "test : int = 0; (var test);"),
                                std::make_tuple(0, "test;", "(var test);"),
                                std::make_tuple(0, "var test42 : int;", "test42 : int;"),
                                std::make_tuple(0, "var test42 : int = a34;", "test42 : int = (var a34);"),
                                std::make_tuple(1, "var a;", ""),
                                std::make_tuple(0, "var a = 5;", "a : none = 5;"),
                                std::make_tuple(1, "var a;", ""),
                                std::make_tuple(1, "var;", ""),
                                std::make_tuple(1, "var 42 : int;", ""),
                                std::make_tuple(0, "var abc_d : real;", "abc_d : real;"),
                                std::make_tuple(1, "var 42 : int  = 5;", ""),
                                std::make_tuple(1, "var 42test : int = 5;", ""),
                                std::make_tuple(0, "{ var a : int = 0; a = 56;  }", "{a : int = 0; (= a 56);}"),
                                std::make_tuple(1, "test", "")));

INSTANTIATE_TEST_SUITE_P(
    CodeSuiteIfStatement,
    ParserTests,
    Values(std::make_tuple(0, "if (test) 42;", "if (var test) 42;"),
           std::make_tuple(0, "if (test) test = 42;", "if (var test) (= test 42);"),
           std::make_tuple(0, "if (true) 42; else 43;", "if true 42; else 43;"),
           std::make_tuple(1, "if (true) 42 else 43;", ""),
           std::make_tuple(1, "if (true) else 43;", ""),
           std::make_tuple(1, "if true 43;", ""),
           std::make_tuple(1, "else 43;", ""),
           std::make_tuple(2, "if (true) { 42 } else { 43 }", ""),
           std::make_tuple(3, "if (true) { 42 } elif (false) { 43 } else { 44 }", ""),
           std::make_tuple(0,
                           "if (true) { test = 42; test = 43; } elif (1 + 1) { test = 43; } else { test = 44; }",
                           "if true {(= test 42); (= test 43);} elif (+ 1 1) {(= test 43);} else {(= test 44);}"),
           std::make_tuple(0, "if (true) 42; elif (false) 43; else 44;", "if true 42; elif false 43; else 44;")));

INSTANTIATE_TEST_SUITE_P(CodeSuiteWhileStatement,
                         ParserTests,
                         Values(std::make_tuple(0, "while (test) 42;", "while (var test) 42;"),
                                std::make_tuple(0, "while (test) test = 42;", "while (var test) (= test 42);"),
                                std::make_tuple(0, "while (true) 42; else 43;", "while true 42; else 43;"),
                                std::make_tuple(1, "while (true) 42 else 43;", ""),
                                std::make_tuple(1, "while (true) else 43;", ""),
                                std::make_tuple(1, "while true 43;", ""),
                                std::make_tuple(2, "while (true) { 42 } else { 43 }", ""),
                                std::make_tuple(2, "while (true) { 42 } else { 44 }", ""),
                                std::make_tuple(0,
                                                "while (true) { test = 42; test = 43; } else { test = 44; }",
                                                "while true {(= test 42); (= test 43);} else {(= test 44);}"),
                                std::make_tuple(0, "while (true) 42; else 44;", "while true 42; else 44;")));

INSTANTIATE_TEST_SUITE_P(CodeSuiteForStatement,
                         ParserTests,
                         Values(std::make_tuple(0, "for ( ; ; ) 42;", "for ( ; ; ) 42;")));

INSTANTIATE_TEST_SUITE_P(
    CodeSuiteFunctionDeclaration,
    ParserTests,
    Values(std::make_tuple(0, "fun foo() : int { 42; }", "foo() : int{42;};"),
           std::make_tuple(0, "fun foo(x : int) : int { x; }", "foo(x : int) : int{(var x);};"),
           std::make_tuple(0,
                           "fun foo(x : int, y : int) : int { x + y; }",
                           "foo(x : int, y : int) : int{(+ (var x) (var y));};"),
           std::make_tuple(0, "fun greet(s : string) : string { s; }", "greet(s : string) : string{(var s);};"),
           std::make_tuple(0, "fun neg(x : bool) : bool { !x; }", "neg(x : bool) : bool{(! (var x));};"),
           std::make_tuple(0, "fun f(x : real) : real { x; }", "f(x : real) : real{(var x);};"),
           std::make_tuple(1, "fun foo() : 42;", ""),
           std::make_tuple(1, "fun foo(x) : int;", "")));

INSTANTIATE_TEST_SUITE_P(
    CodeSuiteFunctionCall,
    ParserTests,
    Values(std::make_tuple(0, "foo();", "((var foo));"),
           std::make_tuple(0, "foo(1, 2);", "((var foo) 1 2);"),
           std::make_tuple(0, "foo(a, b);", "((var foo) (var a) (var b));"),
           std::make_tuple(0, "foo(1 + 2);", "((var foo) (+ 1 2));"),
           std::make_tuple(0, "fun foo() : int { 42; } foo();", "foo() : int{42;}; ((var foo));")));

INSTANTIATE_TEST_SUITE_P(CodeSuiteLogicalOperators,
                         ParserTests,
                         Values(std::make_tuple(0, "a or b;", "(|| (var a) (var b));"),
                                std::make_tuple(0, "a || b;", "(|| (var a) (var b));"),
                                std::make_tuple(0, "a and b;", "(&& (var a) (var b));"),
                                std::make_tuple(0, "a && b;", "(&& (var a) (var b));")));

INSTANTIATE_TEST_SUITE_P(CodeSuiteLiterals,
                         ParserTests,
                         Values(std::make_tuple(0, "42;", "42;"),
                                std::make_tuple(0, "42.5;", "42.5;"),
                                std::make_tuple(0, "true;", "true;"),
                                std::make_tuple(0, "false;", "false;"),
                                std::make_tuple(0, "none;", "none;"),
                                std::make_tuple(0, "'a';", "'a';"),
                                std::make_tuple(0, "\"a\";", "'a';")));

INSTANTIATE_TEST_SUITE_P(CodeSuiteUnaryAndPrecedence,
                         ParserTests,
                         Values(std::make_tuple(0, "-1;", "(- 1);"),
                                std::make_tuple(0, "!true;", "(! true);"),
                                std::make_tuple(0, "!!a;", "(! (! (var a)));"),
                                std::make_tuple(0, "-(1 + 2);", "(- (group (+ 1 2)));"),
                                std::make_tuple(0, "1 + 2 * 3;", "(+ 1 (* 2 3));"),
                                std::make_tuple(0, "(1 + 2) * 3;", "(* (group (+ 1 2)) 3);"),
                                std::make_tuple(0, "1 - 2 - 3;", "(- (- 1 2) 3);"),
                                std::make_tuple(0, "8 / 4 / 2;", "(/ (/ 8 4) 2);"),
                                std::make_tuple(0, "1 < 2 == true;", "(== (< 1 2) true);"),
                                std::make_tuple(0, "1 <= 2;", "(<= 1 2);"),
                                std::make_tuple(0, "1 > 2;", "(> 1 2);"),
                                std::make_tuple(0, "1 >= 2;", "(>= 1 2);"),
                                std::make_tuple(0, "1 != 2;", "(!= 1 2);"),
                                std::make_tuple(0, "a or b and c;", "(|| (var a) (&& (var b) (var c)));"),
                                std::make_tuple(0, "a = b or c;", "(= a (|| (var b) (var c)));"),
                                std::make_tuple(1, "-;", ""),
                                std::make_tuple(1, "(1 + 2;", ""),
                                std::make_tuple(1, "1 +;", "")));

INSTANTIATE_TEST_SUITE_P(CodeSuiteReturnStatement,
                         ParserTests,
                         Values(std::make_tuple(0, "return;", "return;"),
                                std::make_tuple(0, "return 42;", "return 42;"),
                                std::make_tuple(0, "fun f() : int { return 1 + 2; }", "f() : int{return (+ 1 2);};"),
                                std::make_tuple(1, "return 42", "")));

INSTANTIATE_TEST_SUITE_P(
    CodeSuiteForStatementVariants,
    ParserTests,
    Values(std::make_tuple(0,
                           "for (var i : int = 0; i < 10; i = i + 1) 42;",
                           "for (i : int = 0; (< (var i) 10); (= i (+ (var i) 1))) 42;"),
           std::make_tuple(0, "for (i = 0; i < 10; ) { 42; }", "for ((= i 0); (< (var i) 10); ) {42;}"),
           std::make_tuple(0, "for ( ; true; ) 42;", "for ( ; true; ) 42;"),
           std::make_tuple(1, "for (;;", ""),
           std::make_tuple(1, "for 42;", "")));

INSTANTIATE_TEST_SUITE_P(
    CodeSuiteFunctionTypes,
    ParserTests,
    Values(std::make_tuple(0, "var f : (int) -> bool;", "f : (int)->bool;"),
           std::make_tuple(0, "var f : (int, real) -> string;", "f : (int,real)->string;"),
           std::make_tuple(0, "var f : () -> none;", "f : ()->none;"),
           std::make_tuple(0,
                           "fun g(f : (int) -> bool) : bool { return f(1); }",
                           "g(f : (int)->bool) : bool{return ((var f) 1);};"),
           std::make_tuple(0, "fun g() : (real) -> bool { return h; }", "g() : (real)->bool{return (var h);};")));

// T23: loops have an else branch (run when the loop ends without `break`).
INSTANTIATE_TEST_SUITE_P(CodeSuiteLoopElse,
                         ParserTests,
                         Values(std::make_tuple(0, "for (;;) 42; else 43;", "for ( ; ; ) 42; else 43;"),
                                std::make_tuple(0,
                                                "for (var i : int = 0; i < 1; i = i + 1) 42; else 43;",
                                                "for (i : int = 0; (< (var i) 1); (= i (+ (var i) 1))) 42; else 43;"),
                                std::make_tuple(0, "while (false) 42; else 43;", "while false 42; else 43;")));

// T23: break and continue, only inside a loop of the same function (E0106).
INSTANTIATE_TEST_SUITE_P(
    CodeSuiteBreakContinue,
    ParserTests,
    Values(std::make_tuple(0, "while (x) { break; continue; }", "while (var x) {break; continue;}"),
           std::make_tuple(0, "for (;;) break;", "for ( ; ; ) break;"),
           std::make_tuple(0,
                           "while (x) { while (y) {} else { break; } }",
                           "while (var x) {while (var y) {} else {break;}}"),
           std::make_tuple(1, "break;", ""),
           std::make_tuple(1, "continue;", ""),
           std::make_tuple(1, "fun f() { break; }", ""),
           std::make_tuple(1, "while (x) { fun f() { continue; } }", ""),
           std::make_tuple(1, "while (x) {} else { break; }", ""),
           std::make_tuple(1, "while (x) break", "")));

// T25: namespaces and qualified names (`a::b::c` is one name).
INSTANTIATE_TEST_SUITE_P(CodeSuiteNamespaces,
                         ParserTests,
                         Values(std::make_tuple(0,
                                                "namespace geo { var x = 1; fun f() {} namespace inner {} }",
                                                "namespace geo {x : none = 1; f() : none{}; namespace inner {}}"),
                                std::make_tuple(0, "geo::inner::f(geo::x);", "((var geo::inner::f) (var geo::x));"),
                                std::make_tuple(0, "geo::x = 2;", "(= geo::x 2);"),
                                std::make_tuple(1, "geo::;", ""),
                                std::make_tuple(1, "geo : : x;", ""),
                                std::make_tuple(1, "namespace {}", ""),
                                std::make_tuple(1, "namespace geo { 1 + 2; }", ""),
                                std::make_tuple(1, "{ namespace geo {} }", ""),
                                std::make_tuple(1, "fun f() { namespace geo {} }", ""),
                                std::make_tuple(1, "while (true) { namespace geo {} }", "")));

// T37: labels of loops (`@name:`), break/continue to an enclosing loop.
INSTANTIATE_TEST_SUITE_P(
    CodeSuiteLabels,
    ParserTests,
    Values(std::make_tuple(0,
                           "@outer: while (x) { while (y) { break @outer; continue @outer; } }",
                           "@outer: while (var x) {while (var y) {break @outer; continue @outer;}}"),
           std::make_tuple(0, "@l: for (;;) { break @l; } else 1;", "@l: for ( ; ; ) {break @l;} else 1;"),
           std::make_tuple(0,
                           "@a: while (x) { @b: while (y) { break @a; } }",
                           "@a: while (var x) {@b: while (var y) {break @a;}}"),
           std::make_tuple(1, "@a: for (;;) { break @b; }", ""),
           std::make_tuple(1, "@a: for (;;) { @a: while (x) { break @a; } }", ""),
           std::make_tuple(1, "@outer: { }", ""),
           std::make_tuple(1, "@outer while (x) {}", ""),
           std::make_tuple(1, "@a: while (x) {} else { break @a; }", ""),
           std::make_tuple(1, "@a: while (x) { fun f() { while (y) { break @a; } } }", ""),
           std::make_tuple(1, "break @x;", "")));

// T08: chained calls, arrow token in types, block-only function bodies.
INSTANTIATE_TEST_SUITE_P(
    CodeSuiteFunctionSyntax,
    ParserTests,
    Values(std::make_tuple(0, "f(1)(2);", "(((var f) 1) 2);"),
           std::make_tuple(0, "f()()();", "((((var f))));"),
           std::make_tuple(0, "(g)(1);", "((group (var g)) 1);"),
           std::make_tuple(0, "var f : (int) -> (int) -> int;", "f : (int)->(int)->int;"),
           std::make_tuple(0, "var f : ((int) -> int) -> (int) -> int;", "f : ((int)->int)->(int)->int;"),
           std::make_tuple(0, "fun f() : none {}", "f() : none{};"),
           std::make_tuple(1, "var f : (int) - > bool;", ""),
           std::make_tuple(1, "fun f() return 1;", ""),
           std::make_tuple(1, "fun f() : int 42;", "")));

// T33: type parameters after the name of a function, type arguments after a name; `<` starts type arguments only when
// a list of types closed by `>` is followed by `(`, `)`, `,`, `;`, `]` or `}`.
INSTANTIATE_TEST_SUITE_P(
    CodeSuiteGenerics,
    ParserTests,
    Values(std::make_tuple(0, "fun f<T>(x : T) : T { x; }", "f<T>(x : T) : T{(var x);};"),
           std::make_tuple(0, "fun f<K : key, V>() {}", "f<K : key, V>() : none{};"),
           std::make_tuple(0, "f<int>(1);", "((var f<int>) 1);"),
           std::make_tuple(0, "x = f<list<int>>;", "(= x (var f<list<int>>));"),
           std::make_tuple(0, "g(f<int?, (int) -> string>);", "((var g) (var f<int|none, (int)->string>));"),
           std::make_tuple(0, "a < b;", "(< (var a) (var b));"),
           std::make_tuple(0, "g(a < b, c > d);", "((var g) (< (var a) (var b)) (> (var c) (var d)));"),
           std::make_tuple(0, "a < b == c > d;", "(== (< (var a) (var b)) (> (var c) (var d)));"),
           std::make_tuple(0, "a < b >> c;", "(< (var a) (>> (var b) (var c)));"),
           std::make_tuple(0, "g(a < b, c > (d));", "((var g) ((var a<b, c>) (var d)));"),
           std::make_tuple(0, "f(a < b) > (c);", "(> ((var f) (< (var a) (var b))) (group (var c)));"),
           std::make_tuple(0, "f<(int) -> int>(g);", "((var f<(int)->int>) (var g));"),
           std::make_tuple(1, "fun f<>() {}", ""),
           std::make_tuple(1, "fun f<T() {}", ""),
           std::make_tuple(1, "fun f<T : >() {}", ""),
           // T35: generic classes, their types, generic methods with type arguments.
           std::make_tuple(0, "class Box<T, K : key> : Base<T> {}", "class Box<T, K : key> : Base<T> { }"),
           std::make_tuple(0, "var b : Box<int, list<Box<string>>>;", "b : Box<int,list<Box<string>>>;"),
           std::make_tuple(0, "b.map<int>(f);", "((get (var b) map<int>) (var f));"),
           std::make_tuple(0, "a.b < c;", "(< (get (var a) b) (var c));"),
           std::make_tuple(1, "class Box<> {}", ""),
           std::make_tuple(1, "var b : Box<int;", "")));

// T15: every syntax error is reported (with its message and position), not only the first one.
struct ParserErrorCase
{
    std::string code;
    // Per error: "line:column message" (1-based, position of the primary label).
    std::vector<std::string> errors;
};

void PrintTo(const ParserErrorCase& c, std::ostream* os)
{
    *os << "'" << c.code << "'";
}

class ParserErrorTests : public TestWithParam<ParserErrorCase>
{
};

TEST_P(ParserErrorTests, reportsEveryError)
{
    const auto& expected = GetParam();
    const auto source = SourceFile::fromUtf8("test.iki", expected.code);

    Scanner scanner(source.text());
    ASSERT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);

    Parser parser(scanner.tokens());
    EXPECT_THROW(parser.parse(), ParserException);

    std::vector<std::string> actual;

    for (const auto& error : parser.errors()) {
        const auto& diagnostic = error.diagnostic();
        ASSERT_TRUE(diagnostic.primary.has_value() && diagnostic.primary->span.has_value());
        const auto position = source.position(diagnostic.primary->span->start);
        actual.push_back(std::to_string(position.line + 1) + ":" + std::to_string(position.column + 1) + " " +
                         diagnostic.message);
    }

    EXPECT_EQ(actual, expected.errors);
}

INSTANTIATE_TEST_SUITE_P(
    SyntaxErrors,
    ParserErrorTests,
    Values(ParserErrorCase{"var a : int = ;", {"1:15 expected expression, found `;`"}},
           ParserErrorCase{"var a : int = 1\nvar b : int = 2;",
                           {"1:16 expected `;` after the variable declaration, found keyword `var`"}},
           ParserErrorCase{"x = (1 + 2;", {"1:11 expected `)` to close the parenthesis, found `;`"}},
           ParserErrorCase{"fun f() { return 1 }\nvar x = ;\n{ var y : bool = (; }",
                           {"1:20 expected `;` after the return value, found `}`",
                            "2:9 expected expression, found `;`",
                            "3:19 expected expression, found `;`"}},
           ParserErrorCase{"while (true) { } else { break; }", {"1:25 `break` outside of a loop"}},
           ParserErrorCase{"var while = 1;", {"1:5 expected variable name, found keyword `while`"}},
           ParserErrorCase{"1 = 2;", {"1:3 invalid left-hand side of assignment"}},
           ParserErrorCase{"}\nvar a : int = ;",
                           {"1:1 expected expression, found `}`", "2:15 expected expression, found `;`"}},
           ParserErrorCase{
               "class A { public var x : int; 42; public fun f() {} }\nvar a : int = ;",
               {"1:31 only fields and methods are allowed in a class", "2:15 expected expression, found `;`"}}));

TEST(ParserInternalErrorTests, tokenListWithoutEndOfFile)
{
    // T16e: a token list that does not end with END_OF_FILE is a bug of the caller, not a syntax error.
    auto tokens = std::make_shared<std::vector<std::shared_ptr<Token>>>();
    tokens->push_back(std::make_shared<Token>(Token::TokenType::NUMBER, 0, 0, 0, RawString("1")));

    Parser parser(tokens);

    try {
        parser.parse();
        FAIL() << "no error";
    } catch (const InternalCompilerError& e) {
        EXPECT_EQ(e.phase(), "parser");
        EXPECT_STREQ(e.what(), "internal compiler error: the token list does not end with END_OF_FILE");
        const auto diagnostic = toDiagnostic(e);
        EXPECT_EQ(diagnostic.code, "");
        EXPECT_EQ(diagnostic.notes.back(), "phase: parser");
    }
}

// T34b: the attributes are on the nodes of the declarations, of the members and of the enum values, with their spans.
TEST(ParserAttributeTests, attributesOfDeclarationsAndMembers)
{
    const auto source = SourceFile::fromUtf8("test.iki",
                                             "#[deprecated(\"old\", since = \"1.2\")] #[other]\n"
                                             "fun f() {}\n"
                                             "class P { #[a(x, 1, true)] public var y : int = 0; #[b] fun m() {} }\n"
                                             "enum C { A, #[c] B }\n");
    Scanner scanner(source.text());
    ASSERT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    Parser parser(scanner.tokens());
    parser.parse();
    ASSERT_TRUE(parser.errors().empty());
    const auto& statements = *parser.statements();
    ASSERT_EQ(statements.size(), 3u);

    const auto& function = *statements[0];
    ASSERT_EQ(function.attributes().size(), 2u);
    const auto& deprecated = function.attributes()[0];
    EXPECT_EQ(deprecated.name->lexeme().toString(), "deprecated");
    EXPECT_TRUE(deprecated.parentheses);
    ASSERT_EQ(deprecated.arguments.size(), 2u);
    EXPECT_EQ(deprecated.arguments[0].name, nullptr);
    EXPECT_EQ(deprecated.arguments[0].value->lexeme().toString(), "old");
    EXPECT_EQ(deprecated.arguments[1].name->lexeme().toString(), "since");
    EXPECT_EQ(deprecated.arguments[1].value->lexeme().toString(), "1.2");
    EXPECT_EQ(deprecated.span.start, 0);
    EXPECT_EQ(deprecated.span.end, 35);
    EXPECT_FALSE(function.attributes()[1].parentheses);
    // The span of the declaration starts at its first attribute.
    EXPECT_EQ(function.span().start, 0);

    const auto& klass = static_cast<const ClassStmt&>(*statements[1]);
    ASSERT_EQ(klass.fields().size(), 1u);
    ASSERT_EQ(klass.fields()[0].attributes.size(), 1u);
    EXPECT_EQ(klass.fields()[0].attributes[0].arguments.size(), 3u);
    ASSERT_EQ(klass.methods().size(), 1u);
    EXPECT_EQ(klass.methods()[0]->attributes()[0].name->lexeme().toString(), "b");

    const auto& enumeration = static_cast<const EnumStmt&>(*statements[2]);
    EXPECT_TRUE(enumeration.members()[0].attributes.empty());
    EXPECT_EQ(enumeration.members()[1].attributes[0].name->lexeme().toString(), "c");
}

INSTANTIATE_TEST_SUITE_P(
    AttributeErrors,
    ParserErrorTests,
    Values(ParserErrorCase{"#[]\nfun f() {}", {"1:3 expected attribute name after `#[`, found `]`"}},
           ParserErrorCase{"#[a(1 + 2)] fun f() {}\nvar x = ;",
                           {"1:7 expected `)` to close the arguments of the attribute, found `+`",
                            "2:9 expected expression, found `;`"}},
           ParserErrorCase{"{ #[a] }", {"1:8 expected declaration after the attribute, found `}`"}}));

// T56: anonymous functions and `if` as an expression.
INSTANTIATE_TEST_SUITE_P(
    CodeSuiteAnonymousFunctions,
    ParserTests,
    Values(std::make_tuple(0, "f((x) => x);", "((var f) (=> (x : ?) (var x)));"),
           std::make_tuple(0, "f((x : int, y) => x + y);", "((var f) (=> (x : int, y : ?) (+ (var x) (var y))));"),
           std::make_tuple(0, "f(() => 1);", "((var f) (=> () 1));"),
           std::make_tuple(0, "f(fun (x) { return x; });", "((var f) (fun (x : ?) : ? {return (var x);}));"),
           std::make_tuple(0, "fun (x : int) : int { return x; }(1);", "((fun (x : int) : int {return (var x);}) 1);"),
           std::make_tuple(0, "(x);", "(group (var x));"),
           std::make_tuple(0, "a = if (b) 1 elif (c) 2 else 3;", "(= a (if (var b) 1 elif (var c) 2 else 3));"),
           std::make_tuple(0, "a = if (b) 1 else 2 + 3;", "(= a (if (var b) 1 else (+ 2 3)));"),
           std::make_tuple(0, "f((x) => (y) => x);", "((var f) (=> (x : ?) (=> (y : ?) (var x))));")));

INSTANTIATE_TEST_SUITE_P(
    AnonymousFunctionErrors,
    ParserErrorTests,
    Values(ParserErrorCase{"const f = (x) => { return x; };", {"1:18 expected expression after `=>`, found `{`"}},
           ParserErrorCase{
               "const f = fun (x) => x;\nvar y = ;",
               {"1:19 expected `{` before the body of the function, found `=>`", "2:9 expected expression, found `;`"}},
           ParserErrorCase{"const v = if (a) 1;", {"1:19 expected `else` after the value of the `if`, found `;`"}},
           ParserErrorCase{
               "f(fun (x { return x; }));\nvar y = ;",
               {"1:10 expected `)` to close the parameter list, found `{`", "2:9 expected expression, found `;`"}}));

// T57: `??` (between the comparisons and the bitwise operators, from the left) and `?.`: a chain with a `?` before a
// `.` is an OptionalChainExpr; an assignment at the end of the chain is in it.
INSTANTIATE_TEST_SUITE_P(CodeSuiteOptionalValues,
                         ParserTests,
                         Values(std::make_tuple(0, "a ?? b;", "(?? (var a) (var b));"),
                                std::make_tuple(0, "a ?? b ?? c;", "(?? (?? (var a) (var b)) (var c));"),
                                std::make_tuple(0, "a ?? b < c;", "(< (?? (var a) (var b)) (var c));"),
                                std::make_tuple(0, "a ?? b + c;", "(?? (var a) (+ (var b) (var c)));"),
                                std::make_tuple(0, "a ?? b | c;", "(?? (var a) (| (var b) (var c)));"),
                                std::make_tuple(0, "a == b ?? c;", "(== (var a) (?? (var b) (var c)));"),
                                std::make_tuple(0, "x?.y;", "(?. (get (? (var x)) y));"),
                                std::make_tuple(0, "x?.y?.z();", "(?. ((get (? (get (? (var x)) y)) z)));"),
                                std::make_tuple(0, "(x?)?.y;", "(?. (get (? (group (? (var x)))) y));"),
                                std::make_tuple(0, "x?.y ?? 0;", "(?? (?. (get (? (var x)) y)) 0);"),
                                std::make_tuple(0, "f()?;", "(? ((var f)));"),
                                std::make_tuple(0, "x?.y = 1;", "(?. (set (? (var x)) y 1));")));

// T63: default values of the parameters and named arguments.
TEST(ParserTests, defaultValuesAndNamedArguments)
{
    Scanner scanner(UnicodeString::fromUTF8("fun f(a : int, b : int = a + 1) { }\nf(1, b: 2);\n"));
    ASSERT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    Parser parser(scanner.tokens());
    parser.parse();
    ASSERT_TRUE(parser.errors().empty());
    const auto out = AstPrinter().print(parser.statements());
    EXPECT_EQ(out, "f(a : int, b : int = (+ (var a) 1)) : none{}; ((var f) 1 b: 2);");
}
