// U17: the syntax tree of the components (`.ikui` files): the nodes, their source ranges (the visual editor changes the
// text of a node, DU15) and the files being typed. The syntax errors are in tests/programs/components.
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/astprinter.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/compiler/scanner.h>

#include <gtest/gtest.h>

using namespace ::ikizama::core::common;
using namespace ::ikizama::core::compiler;

namespace {

// Every construct.
constexpr const char* WHOLE = R"(import ui;

// Counts the clicks.
#[deprecated("use Stepper")]
export component Counter : ui::Item {
    /// The number shown.
    property count : int = 0;
    private property label : string;
    signal moved(x : int, y : real);
    signal reset();
    var timer : int? = none;
    const step : int = 2;

    fun add(n : int = 1) { const self = n; this.count = this.count + self; }
    private static fun zero() : int { return 0; }

    width: 100.0;
    anchors.fill: none;
    onReset { this.count = 0; }

    ui::Column {
        id: column;
        spacing: -8.0;
        ui::Text { text: $"{count}"; visible: parent.width > self.width; }
        for (i, name in ["a", "b"]) ui::Text { text: name; }
        if (count > 3) Text { text: "many"; }
        elif (count == 0) {
            ui::Text { }
            for (n in range(0, 3)) { ui::Text { } ui::Text { } }
        }
        else ui::Text { text: "some"; }
        ui::Button {
            id: plus;
            data: {"a": 1};
            onClicked { count += step; }
            onMoved(x, y : real) { moved(x, y); }
        }
    }
}

component Settings {
    property dark : bool = false;
}
)";

struct Parsed
{
    SourceFile source;
    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> statements;
    std::map<const Token*, std::string> documentation;
    std::size_t errors = 0;
};

Parsed parse(const std::string& code, Parser::Source kind = Parser::Source::Components)
{
    Parsed parsed{SourceFile::fromUtf8("test.ikui", code), nullptr, {}};
    Scanner scanner(parsed.source.text());
    EXPECT_EQ(scanner.scanTokens().first, Scanner::StatusType::OK);
    Parser parser(scanner.tokens(), kind);

    try {
        parser.parse();
    } catch (const ParserException&) {
    }

    parsed.statements = parser.statements();
    parsed.documentation = parser.documentation();
    parsed.errors = parser.errors().size();
    return parsed;
}

std::string textOf(const Parsed& parsed, const Span& span)
{
    std::string result;
    parsed.source.text(span).toUTF8String(result);
    return result;
}

const ComponentStmt& component(const Parsed& parsed, std::size_t index)
{
    const auto& stmt = *parsed.statements->at(index);
    EXPECT_EQ(stmt.type(), Stmt::Type::Component);
    return static_cast<const ComponentStmt&>(stmt);
}

template <typename T>
const T& member(const ObjectNode& object, std::size_t index)
{
    return dynamic_cast<const T&>(*object.members.at(index));
}

} // namespace

TEST(ComponentTests, Tree)
{
    const auto parsed = parse(WHOLE);
    ASSERT_EQ(parsed.errors, 0u);
    ASSERT_EQ(parsed.statements->size(), 3u);
    EXPECT_EQ(
        AstPrinter().print(parsed.statements),
        "import ui; #[deprecated(\"use Stepper\")] export component Counter : ui::Item { property count : int = 0; "
        "private property label : string; signal moved(x : int, y : real); signal reset(); var timer : int|none = none; "
        "const step : int = 2; add(n : int = 1) : none{const self : none = (var n); (set (var this) count (+ (get (var "
        "this) count) (var self)));}; static zero() : int{return 0;}; width: 100; anchors.fill: none; onReset (fun () : "
        "? {(set (var this) count 0);}) ui::Column { id: column; spacing: (- 8); ui::Text { text: (interpolation \"\" "
        "(var count) \"\"); visible: (> (get (var parent) width) (get (var self) width)); } for (i, name in (list 'a' "
        "'b')) ui::Text { text: (var name); } if ((> (var count) 3)) Text { text: 'many'; } elif ((== (var count) 0)) { "
        "ui::Text { } for (n in ((var range) 0 3)) { ui::Text { } ui::Text { } } } else ui::Text { text: 'some'; } "
        "ui::Button { id: plus; data: (map 'a':1); onClicked (fun () : ? {(= count (+ (var count) (var step)));}) onMoved "
        "(fun (x : ?, y : real) : ? {((var moved) (var x) (var y));}) } } } component Settings { property dark : bool = "
        "false; }");
    EXPECT_EQ(*parsed.statements->at(1), *parse(WHOLE).statements->at(1));
    EXPECT_NE(*parsed.statements->at(1), *parsed.statements->at(2));
}

TEST(ComponentTests, SpansAndDocumentation)
{
    const auto parsed = parse(WHOLE);
    const auto& counter = component(parsed, 1);
    EXPECT_EQ(parsed.documentation.at(counter.name().get()), "Counts the clicks.");
    EXPECT_EQ(parsed.documentation.at(counter.properties.at(0).name.get()), "The number shown.");
    EXPECT_EQ(textOf(parsed, counter.properties.at(0).span), "property count : int = 0;");
    EXPECT_EQ(textOf(parsed, counter.properties.at(1).typeSpan), "string");
    EXPECT_EQ(textOf(parsed, counter.signals.at(0).span), "signal moved(x : int, y : real);");

    const auto& root = *counter.root;
    EXPECT_TRUE(root.isRoot());
    EXPECT_EQ(root.variable(), "this");
    const auto& anchors = member<PropertyAssignment>(root, 1);
    EXPECT_EQ(textOf(parsed, anchors.span), "anchors.fill: none;");
    EXPECT_EQ(textOf(parsed, anchors.value->span()), "none");
    EXPECT_EQ(anchors.name(), "anchors.fill");
    EXPECT_EQ(textOf(parsed, member<HandlerMember>(root, 2).span), "onReset { this.count = 0; }");

    const auto& column = member<ObjectNode>(root, 3);
    EXPECT_EQ(column.variable(), "column");
    EXPECT_EQ(textOf(parsed, column.id()->span), "id: column;");
    const auto& spacing = member<PropertyAssignment>(column, 1);
    EXPECT_TRUE(spacing.isLiteral());
    const auto& text = member<ObjectNode>(column, 2);
    EXPECT_EQ(textOf(parsed, text.span), R"(ui::Text { text: $"{count}"; visible: parent.width > self.width; })");
    EXPECT_EQ(text.variable(), "$2");
    EXPECT_EQ(text.parent, &column);
    EXPECT_FALSE(member<PropertyAssignment>(text, 0).isLiteral());

    // `self` and `parent` know their objects, through the repeaters too.
    const auto& visible = static_cast<const BinaryExpr&>(*member<PropertyAssignment>(text, 1).value);
    const auto objectOf = [](const Expr& get) {
        return static_cast<const VariableExpr&>(*static_cast<const GetExpr&>(get).object()).object();
    };
    EXPECT_EQ(objectOf(*visible.leftExpr()), &column);
    EXPECT_EQ(objectOf(*visible.rightExpr()), &text);
    const auto& repeat = member<RepeatMember>(column, 3);
    EXPECT_EQ(textOf(parsed, repeat.span), R"(for (i, name in ["a", "b"]) ui::Text { text: name; })");
    EXPECT_EQ(dynamic_cast<const ObjectNode&>(*repeat.body.members.at(0)).parent, &column);
    const auto& condition = member<ConditionMember>(column, 4);
    ASSERT_EQ(condition.branches.size(), 2u);
    EXPECT_FALSE(condition.branches[0].body.openBrace);
    EXPECT_TRUE(condition.branches[1].body.openBrace);
    EXPECT_TRUE(condition.elseKeyword);

    int expressions = 0;
    forEachObjectExpression(root.members, [&](const auto&) { ++expressions; });
    EXPECT_EQ(expressions, 16);
}

// The words of the components are names in the programs.
TEST(ComponentTests, WordsAreNamesInPrograms)
{
    const std::string program =
        "var component = 1; var property = component; fun signal(id : int) : int { return id; } "
        "const self = signal(property); const parent = self; const states = {1}; const behavior = 2;";
    EXPECT_EQ(parse(program, Parser::Source::Program).errors, 0u);
    EXPECT_EQ(parse(program).errors, 0u);
}

// A file being typed: the tree keeps what is whole, whatever the prefix.
TEST(ComponentTests, EveryPrefix)
{
    const std::string whole = WHOLE;
    CompilationOptions options;
    options.semanticModel = true;
    const MemoryModuleLoader loader;

    for (std::size_t length = 0; length <= whole.size(); ++length) {
        const auto compilation =
            compileProgram("counter.ikui", "counter.ikui", whole.substr(0, length), loader, options);
        ASSERT_NE(compilation.failedStage, Compilation::Stage::Internal) << length;
        ASSERT_TRUE(compilation.model) << length;
        ASSERT_EQ(compilation.model->internalError(), "") << length;
    }

    const auto parsed = parse("component A : ui::Item {\n    ui::Text {\n        text: \"a\";\n        width: \n");
    const auto& text = member<ObjectNode>(*component(parsed, 0).root, 0);
    EXPECT_EQ(textOf(parsed, member<PropertyAssignment>(text, 0).span), "text: \"a\";");
    EXPECT_EQ(member<PropertyAssignment>(text, 1).value->type(), Expr::Type::ERROR);
    EXPECT_FALSE(text.closingBrace);
}
