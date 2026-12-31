// T53: the debug information that the compiler gives each function (Function::DebugInfo): the ids, the locals with
// their slots and ranges, the names of the upvalues and the statements where a debugger stops.

#include <ikizama/core/compiler/pipeline.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

namespace {

// Every function of a program by its id (the script: "").
std::map<std::string, std::shared_ptr<Function>> compileFunctions(const std::string& source)
{
    const auto compilation = compileSource(UnicodeString::fromUTF8(source));
    EXPECT_TRUE(compilation.succeeded());

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        ADD_FAILURE() << diagnostic.code << " " << diagnostic.message;
    }

    std::map<std::string, std::shared_ptr<Function>> functions;

    if (!compilation.script) {
        return functions;
    }

    const auto add = [&](const auto& self, const std::shared_ptr<Function>& function) -> void {
        EXPECT_FALSE(functions.contains(function->debugInfo().id)) << function->debugInfo().id;
        functions[function->debugInfo().id] = function;

        for (const auto& nested : function->chunk().functions()) {
            self(self, nested);
        }
    };
    add(add, compilation.script);
    return functions;
}

// The 1-based lines of the statements.
std::vector<ikisize_t> statementLines(const Function& function)
{
    std::vector<ikisize_t> lines;

    for (const auto& statement : function.debugInfo().statements) {
        lines.push_back(statement.line + 1);
    }

    return lines;
}

// "name:slot" of the locals, in the order of their start.
std::vector<std::string> locals(const Function& function)
{
    std::vector<std::string> names;

    for (const auto& local : function.debugInfo().locals) {
        names.push_back(local.name + ":" + std::to_string(local.slot));
    }

    return names;
}

// The names of the locals alive at an offset.
std::vector<std::string> aliveAt(const Function& function, ikisize_t offset)
{
    std::vector<std::string> names;

    for (const auto& local : function.debugInfo().locals) {
        if (local.start <= offset && offset < local.end) {
            names.push_back(local.name);
        }
    }

    return names;
}

// The offset of the statement on a 1-based line.
ikisize_t statementOn(const Function& function, ikisize_t line)
{
    for (const auto& statement : function.debugInfo().statements) {
        if (statement.line + 1 == line) {
            return statement.offset;
        }
    }

    ADD_FAILURE() << "no statement on line " << line;
    return 0;
}

} // namespace

TEST(DebugInfoTests, statementsOfAFunction)
{
    auto functions = compileFunctions(R"(var total = 0;
fun add(a : int, b : int) : int {
    const c = a + b;
    if (c > 3) {
        const d = c * 2;
        total += d;
    }
    return c;
}
for (var i = 0; i < 3; i += 1) {
    total += add(i, 2);
}
total;
)");
    ASSERT_TRUE(functions.contains("add"));
    const auto& add = *functions.at("add");
    EXPECT_EQ(statementLines(add), (std::vector<ikisize_t>{3, 4, 5, 6, 8}));
    EXPECT_EQ(locals(add), (std::vector<std::string>{"a:0", "b:1", "c:2", "d:3"}));
    EXPECT_EQ(add.debugInfo().upvalueNames, (std::vector<RawString>{"total"}));
    // `d` lives in its block only.
    EXPECT_EQ(aliveAt(add, statementOn(add, 6)), (std::vector<std::string>{"a", "b", "c", "d"}));
    EXPECT_EQ(aliveAt(add, statementOn(add, 8)), (std::vector<std::string>{"a", "b", "c"}));
    // The value of the script is a statement too.
    const auto& script = *functions.at("");
    EXPECT_EQ(statementLines(script), (std::vector<ikisize_t>{1, 10, 11, 13}));
    EXPECT_EQ(aliveAt(script, statementOn(script, 11)), (std::vector<std::string>{"total", "i"}));
    EXPECT_EQ(aliveAt(script, statementOn(script, 13)), (std::vector<std::string>{"total"}));

    // Every local has a type and a range in the code.
    for (const auto& [id, function] : functions) {
        for (const auto& local : function->debugInfo().locals) {
            EXPECT_LE(local.start, local.end) << local.name;
            EXPECT_LE(local.end, function->chunk().codeSize()) << local.name;
        }
    }
}

TEST(DebugInfoTests, idsOfTheFunctions)
{
    const auto functions = compileFunctions(R"(namespace geo {
    fun area(w : int) : int { return w * w; }
}
class Point {
    var x : int;
    fun init(x : int) { this.x = x; }
    fun twice() : int { return this.x * 2; }
}
fun outer() : int {
    fun inner() : int { return 1; }
    const f = (x : int) => x + inner();
    const g = (x : int) => x * 2;
    return f(1) + g(2);
}
fun pick(b : bool) : int {
    if (b) {
        fun h() : int { return 1; }
        return h();
    }
    fun h() : int { return 2; }
    return h();
}
geo::area(2) + Point(1).twice() + outer() + pick(true);
)");
    std::vector<std::string> ids;

    for (const auto& [id, function] : functions) {
        ids.push_back(id);
    }

    for (const auto* expected : {"",
                                 "geo::area",
                                 "outer",
                                 "outer/inner",
                                 "outer/<lambda>",
                                 "outer/<lambda>#2",
                                 "pick",
                                 "pick/h",
                                 "pick/h#2"}) {
        EXPECT_NE(std::find(ids.begin(), ids.end(), expected), ids.end()) << expected;
    }

    // The methods by their class.
    EXPECT_NE(std::find_if(ids.begin(), ids.end(), [](const auto& id) { return id.ends_with("Point::twice"); }),
              ids.end());
}

TEST(DebugInfoTests, shortAnonymousFunctionsAndLoops)
{
    const auto functions = compileFunctions(R"(import io;
const xs = [1, 2, 3];
for (x in xs) {
    io::println(x);
}
const double = (v : int) => v * 2;
var n = 0;
while (n < 2) { n += 1; }
double(n);
)");
    const auto& script = *functions.at("");
    // `while` and the statement of its body on line 8.
    EXPECT_EQ(statementLines(script), (std::vector<ikisize_t>{2, 3, 4, 6, 7, 8, 8, 9}));
    EXPECT_EQ(aliveAt(script, statementOn(script, 4)), (std::vector<std::string>{"xs", "x"}));
    const auto& lambda = *functions.at("<lambda>");
    EXPECT_EQ(statementLines(lambda), (std::vector<ikisize_t>{6}));
    EXPECT_EQ(locals(lambda), (std::vector<std::string>{"v:0"}));
}

TEST(DebugInfoTests, matchTryAndPatterns)
{
    const auto functions = compileFunctions(R"(enum Shape { Circle(real), Square(real) }
fun area(s : Shape) : real {
    match (s) {
        Shape::Circle(r) => { return r * r * 3.0; }
        Shape::Square(side) => { return side * side; }
    }
}
fun safe() : int {
    try {
        const (a, b) = (1, 2);
        return a + b;
    } catch (_e) {
        return 0;
    }
}
area(Shape::Circle(1.0)) + safe().toReal();
)");
    const auto& area = *functions.at("area");
    EXPECT_EQ(aliveAt(area, statementOn(area, 4)), (std::vector<std::string>{"s", "r"}));
    EXPECT_EQ(aliveAt(area, statementOn(area, 5)), (std::vector<std::string>{"s", "side"}));
    const auto& safe = *functions.at("safe");
    EXPECT_EQ(aliveAt(safe, statementOn(safe, 11)), (std::vector<std::string>{"a", "b"}));
    EXPECT_EQ(aliveAt(safe, statementOn(safe, 13)), (std::vector<std::string>{"_e"}));
}
