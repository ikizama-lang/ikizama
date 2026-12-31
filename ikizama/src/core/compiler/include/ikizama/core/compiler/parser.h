#pragma once

#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/token.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/parserexception.h>

#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace compiler {

class Expr;
class VariableExpr;

// Recursive descent parser. Syntax errors do not stop the parsing: the parser records the error, skips to the
// next statement (synchronize()) and goes on, so that one run reports every independent syntax error.
// T50: some errors are recovered in place, so that the tree keeps the statement (the tools work on code being typed):
// a missing `;` at the end of a statement, a missing closing `)` or `]`, a missing expression (ErrorExpr) and a
// missing member name after `.` (an empty name, Token::isMissing()). After the first error of a statement, the
// errors that follow in the same statement are not reported (they are usually consequences of the first).
class Parser
{
public:
    // Nesting of expressions, statements and types (parentheses, unary operators, call arguments, blocks): the
    // parser and the compiler are recursive, deeper programs would exhaust the native stack (1 MB on Windows;
    // measured limits in docs/PLAN.md, T15).
    static constexpr int MAX_NESTING = 100;
    // Recursion depth of an expression (Expr::depth()): chains of binary operators (`a + b + c ...`) are walked
    // with a loop and do not count (T16b), but right-nested trees do, e.g. `a = b = c ...`.
    static constexpr int MAX_EXPRESSION_DEPTH = 256;
    // After this many errors the parser stops.
    static constexpr std::size_t MAX_ERRORS = 100;

    // U17: what a file holds: a program or a module (`.iki`), or components (`.ikui`), where `component` declares one and
    // the top level has only declarations. The words of the components (`component`, `property`, `signal`, `id`, ...) are
    // recognized by their place: they are names everywhere else, and in a program always.
    enum class Source {
        Program,
        Components
    };

    Parser(const std::shared_ptr<std::vector<std::shared_ptr<Token>>>& tokens, Source source = Source::Program);
    virtual ~Parser() = default;

    // Parses the tokens. All the syntax errors are in errors(); when there is at least one, the first is also
    // thrown at the end (the statements are then incomplete).
    void parse();

    const std::shared_ptr<std::vector<std::shared_ptr<Stmt>>>& statements() const;
    const std::vector<ParserException> errors() const;

    // T50: the documentation of the declarations, by their name token: the `//` (or `///`) comments on the lines right
    // before the declaration, or else a comment after it on its last line; without the slashes and one space.
    [[nodiscard]] const std::map<const Token*, std::string>& documentation() const
    {
        return m_documentation;
    }
    // T70: the comments that make it, a line each, in order (examples.h finds the examples in them).
    [[nodiscard]] const std::map<const Token*, std::vector<::ikizama::core::common::Span>>& documentationLines() const
    {
        return m_documentationLines;
    }

private:
    class NestingGuard;
    class ArmHeadGuard;

    [[nodiscard]] std::shared_ptr<Stmt> declaration();
    // The declaration or statement after its attributes (T34b), with the span from start.
    [[nodiscard]] std::shared_ptr<Stmt> declarationAfterAttributes(int32_t start);
    // T34b: the attributes before a declaration or a member (none: empty).
    [[nodiscard]] Attributes attributes();
    [[nodiscard]] std::shared_ptr<Stmt> statement();
    [[nodiscard]] std::shared_ptr<Stmt> statementWithoutSpan();
    // T55: a statement that starts with a reserved word (`match (x) { ... }`): reported and skipped whole.
    [[nodiscard]] std::shared_ptr<Stmt> reservedWordStatement();

    // Sets the span of a node from `start` to the end of the last consumed token.
    template <typename T>
    std::shared_ptr<T> spanned(std::shared_ptr<T> node, int32_t start) const
    {
        if (node) {
            node->setSpan(::ikizama::core::common::Span{start, previous()->span().end, previous()->span().fileId});
        }

        return node;
    }

    // Sets the span and the depth of an expression node from its children; throws when it is too deep.
    std::shared_ptr<Expr> finish(std::shared_ptr<Expr> node,
                                 int32_t start,
                                 std::initializer_list<const Expr*> children);
    std::shared_ptr<Expr> finish(std::shared_ptr<Expr> node, int32_t start, int childrenDepth);
    // finish() for a binary or logical operator node, whose left spine does not count in the depth.
    std::shared_ptr<Expr> finishChain(std::shared_ptr<Expr> node, int32_t start);

    // T34: abstractMethod: a method declared `abstract`, without a body (`fun area() : real;`).
    [[nodiscard]] std::shared_ptr<Stmt> funDeclarationStatement(bool abstractMethod = false);
    // `var` or, with isConstant, `const` (T36).
    // T61: valueOptional for the `const` fields of a class (assigned by `init`).
    [[nodiscard]] std::shared_ptr<Stmt> varDeclarationStatement(bool isConstant, bool valueOptional = false);
    [[nodiscard]] std::shared_ptr<Stmt> expressionStatement();
    [[nodiscard]] std::shared_ptr<Stmt> ifStatement();
    // label: `@name` before the loop (T37), nullptr without one.
    [[nodiscard]] std::shared_ptr<Stmt> whileStatement(const std::shared_ptr<Token>& label = nullptr);
    [[nodiscard]] std::shared_ptr<Stmt> forStatement(const std::shared_ptr<Token>& label = nullptr);
    // `import "path" (as name)?;` (T26), the keyword consumed; E0111 after other declarations.
    [[nodiscard]] std::shared_ptr<Stmt> importStatement();
    // `export` followed by fun/var/const/namespace (T26), the keyword consumed; E0112 when not at the top level.
    [[nodiscard]] std::shared_ptr<Stmt> exportedDeclaration();
    // `use a::b (as c)?;` (T27).
    [[nodiscard]] std::shared_ptr<Stmt> useDeclaration();
    // T31: `enum Name { A, B = 5 }`, after `enum`.
    [[nodiscard]] std::shared_ptr<Stmt> enumDeclaration();
    // T30: `typename Name = type;`, after `typename`.
    [[nodiscard]] std::shared_ptr<Stmt> typeAliasDeclaration();
    // `class Name { fields and methods }` (T34a), the keyword consumed; E0114 when not at the top level.
    // T34: abstractKeyword: `abstract class` (nullptr otherwise).
    [[nodiscard]] std::shared_ptr<Stmt> classDeclaration(const std::shared_ptr<Token>& abstractKeyword = nullptr);
    // A field or a method (the attributes and the modifiers read here). U17: component: the declarations of a component,
    // also its properties and signals (nullptr for a class).
    void classMember(std::vector<ClassStmt::Field>& fields,
                     std::vector<std::shared_ptr<FunDeclarationStmt>>& methods,
                     ComponentStmt* component);
    // U17: `component Name : Base { ... }`, the word consumed.
    [[nodiscard]] std::shared_ptr<Stmt> componentDeclaration();
    // `property name : type = value;`, `signal name(parameters);`, the word consumed.
    [[nodiscard]] ComponentStmt::Property propertyDeclaration(int32_t start);
    [[nodiscard]] ComponentStmt::Signal signalDeclaration(int32_t start);
    // The members of an object up to its `}`; component: the root object, which also has the declarations.
    void objectMembers(ObjectNode& object, ComponentStmt* component);
    [[nodiscard]] std::shared_ptr<ObjectMember> objectMember(ObjectNode& object);
    [[nodiscard]] std::shared_ptr<ObjectMember> objectId(const ObjectNode& object);
    [[nodiscard]] std::shared_ptr<ObjectMember> propertyAssignment();
    [[nodiscard]] std::shared_ptr<ObjectMember> handlerMember();
    // U15.
    [[nodiscard]] std::shared_ptr<ObjectMember> behaviorMember();
    [[nodiscard]] std::shared_ptr<ObjectMember> objectNode(ObjectNode& parent);
    [[nodiscard]] std::shared_ptr<ObjectMember> repeatMember(ObjectNode& parent);
    [[nodiscard]] std::shared_ptr<ObjectMember> conditionMember(ObjectNode& parent);
    // What a repeater or a branch makes (after: for the message).
    [[nodiscard]] ObjectBlock objectBlock(ObjectNode& parent, const std::string& after);
    // An object, a repeater or a condition; nullptr (nothing consumed) when the next token starts none of them.
    [[nodiscard]] std::shared_ptr<ObjectMember> treeMember(ObjectNode& parent);
    // The current token is this word, a name for the scanner, and the next one is of one of the types.
    [[nodiscard]] bool checkWord(const char* word, std::initializer_list<Token::TokenType> next) const;
    [[nodiscard]] Token::TokenType typeAt(int32_t offset) const;
    // A qualified name followed by `{`: an object.
    [[nodiscard]] bool objectFollows() const;
    // U16: `states { ... }`, `transitions { ... }`.
    [[nodiscard]] std::shared_ptr<ObjectMember> statesMember(const ObjectNode& object);
    [[nodiscard]] std::shared_ptr<ObjectMember> transitionsMember(const ObjectNode& object);
    // The braces of a state or of a transition: only `name: value;`; the closing one, nullptr when missing.
    [[nodiscard]] std::shared_ptr<Token> valuesBlock(ObjectMembers& values,
                                                     const std::shared_ptr<Token>& openBrace,
                                                     const char* what);
    // The entries of `states` or of `transitions` up to the `}` (returned).
    template <typename Entry>
    [[nodiscard]] std::shared_ptr<Token> entries(const std::shared_ptr<Token>& openBrace,
                                                 const char* what,
                                                 const Entry& entry);
    // T34: `abstract` before a declaration (already matched): the class that follows.
    [[nodiscard]] std::shared_ptr<Stmt> abstractDeclaration();
    // T34: a visibility or `override` outside a class (already matched): reported, the declaration that follows.
    [[nodiscard]] std::shared_ptr<Stmt> misplacedModifier();
    // `namespace name { declarations }` (T25), the keyword consumed.
    [[nodiscard]] std::shared_ptr<Stmt> namespaceDeclaration();
    // first, or `first::b::c` as one identifier token when `::` follows (T25).
    [[nodiscard]] std::shared_ptr<Token> qualifiedName(const std::shared_ptr<Token>& first);
    // `@name: while ...` or `@name: for ...` (the scanner on the label).
    [[nodiscard]] std::shared_ptr<Stmt> labeledLoop();
    // E0108 when an enclosing loop of the same function has the same label.
    void declareLabel(const std::shared_ptr<Token>& label);
    // E0107 when no enclosing loop of the same function has the label.
    void checkLabelUse(const std::shared_ptr<Token>& label);
    [[nodiscard]] std::shared_ptr<Stmt> returnStatement();
    // T42.
    [[nodiscard]] std::shared_ptr<Stmt> tryStatement();
    [[nodiscard]] std::shared_ptr<Stmt> panicStatement();
    // T43.
    [[nodiscard]] std::shared_ptr<Stmt> yieldStatement();
    [[nodiscard]] std::shared_ptr<Stmt> blockStatement();
    [[nodiscard]] std::shared_ptr<Stmt> declarationOrExpression();

    [[nodiscard]] std::shared_ptr<Expr> expression();
    [[nodiscard]] std::shared_ptr<Expr> assignment();
    [[nodiscard]] std::shared_ptr<Expr> equality();
    [[nodiscard]] std::shared_ptr<Expr> comparison();
    // T41: `|`, `^`, `&` and the shifts, between the comparisons and `+`/`-` (above the comparisons, unlike C).
    // T57: `a ?? b`.
    [[nodiscard]] std::shared_ptr<Expr> coalesce();
    [[nodiscard]] std::shared_ptr<Expr> bitOr();
    [[nodiscard]] std::shared_ptr<Expr> bitXor();
    [[nodiscard]] std::shared_ptr<Expr> bitAnd();
    [[nodiscard]] std::shared_ptr<Expr> shift();
    [[nodiscard]] std::shared_ptr<Expr> term();
    [[nodiscard]] std::shared_ptr<Expr> factor();
    [[nodiscard]] std::shared_ptr<Expr> unary();
    [[nodiscard]] std::shared_ptr<Expr> call();
    // The calls, the members and the elements of a value already read.
    [[nodiscard]] std::shared_ptr<Expr> callOf(std::shared_ptr<Expr> callee);
    [[nodiscard]] std::shared_ptr<Expr> primary();
    // T44a: `$"...{x}..."`, after its INTERPOLATION_START.
    [[nodiscard]] std::shared_ptr<Expr> interpolation();
    [[nodiscard]] std::shared_ptr<Expr> operatorOr();
    [[nodiscard]] std::shared_ptr<Expr> operatorAnd();

    [[nodiscard]] bool match(std::initializer_list<Token::TokenType> types);
    [[nodiscard]] bool check(Token::TokenType type);
    [[nodiscard]] std::shared_ptr<Token> advance();
    [[nodiscard]] bool isAtEnd() const;
    [[nodiscard]] std::shared_ptr<Token> peek() const;
    [[nodiscard]] std::shared_ptr<Token> previous() const;

    // The body of a while/for loop (where `break` and `continue` are allowed, and the label of the loop).
    [[nodiscard]] std::shared_ptr<Stmt> loopBody(const std::shared_ptr<Token>& label);
    // `break;` or `continue;` (the keyword already consumed); E0106 outside of a loop.
    [[nodiscard]] std::shared_ptr<Stmt> loopControlStatement();

    // Consumes a token of the given type or throws "expected `x` <context>, found ...". opening is the
    // delimiter that the expected token closes (shown as "unclosed delimiter").
    std::shared_ptr<Token> expect(Token::TokenType type,
                                  const std::string& context,
                                  const std::shared_ptr<Token>& opening = nullptr);
    // T50: the name after `.` is missing: the error is recovered with an empty name (Token::missing()).
    std::shared_ptr<Token> missingMember();
    // A name (variable, function, parameter): "expected <what>, found ...", with a hint for keywords.
    std::shared_ptr<Token> expectName(const std::string& what);

    // "expected <what>[ <context>], found <current token>", positioned after the previous token when the
    // current one is on a later line (a missing `;` at the end of a line).
    [[nodiscard]] ::ikizama::core::common::Diagnostic expected(const std::string& what,
                                                               const std::string& context = {},
                                                               const std::shared_ptr<Token>& opening = nullptr) const;
    // T66: the fix that writes the token expected and not found after the last one (`;`, `)`, `]`), where that is likely
    // to be all that is wrong.
    void addMissingToken(::ikizama::core::common::Diagnostic& diagnostic, Token::TokenType type) const;
    // T88: whether the comma just read is followed by the `)`, which is reported.
    [[nodiscard]] bool lastComma(const std::string& what, const std::string& things);
    [[nodiscard]] ParserException error(::ikizama::core::common::Diagnostic diagnostic) const;

    void report(const ParserException& error);
    void synchronize();
    // U19: the same in an object of a component, for the member that starts at a token: before the next one.
    void synchronizeMember(int32_t start);
    // T55: skips a `{ ... }` block, its nested blocks too.
    void skipBlock();

    // T50: reports an error recovered in place (see the class comment), unless the statement has one already.
    // at: the token of the error (by default the current one).
    void recover(::ikizama::core::common::Diagnostic diagnostic, const std::shared_ptr<Token>& at = nullptr);
    // The `;` that ends a statement: when it is missing the error is recovered (only outside of the header of a
    // `for`), and the parser skips to the next statement unless the next token is on a later line.
    void endOfStatement(const std::string& context);
    void endOfStatement(::ikizama::core::common::Diagnostic missing);
    // A closing `)` or `]`: when it is missing the error is recovered; returns the token or, when missing, the last one.
    std::shared_ptr<Token> expectClosing(Token::TokenType type,
                                         const std::string& context,
                                         const std::shared_ptr<Token>& opening);
    // The errors of a statement (see recover()): a new statement starts without error, the enclosing one is restored.
    class StatementGuard;
    // Records the documentation of a declaration (name token) that starts with token first.
    void document(const Token& first, const std::shared_ptr<Token>& name);
    void document(const Token& first, const Stmt& declaration);

    ::ikizama::core::common::Type parseTypeSignature();
    // One member of a union type (T32).
    ::ikizama::core::common::Type parseTypeAtom();
    // T41: the `>` that closes type arguments; `>>`, `>=` and `>>=` are split (`list<list<int>>`).
    void closeTypeArguments(const std::string& context, const std::shared_ptr<Token>& opening);
    // T33: `<T, U : ordered>` after the name of a function.
    [[nodiscard]] std::vector<FunDeclarationStmt::TypeParameter> typeParameterList();
    // T33: whether the `<` at the current token opens type arguments (`first<int>(x)`) rather than a comparison: a list
    // of types closed by `>` and followed by `(`, `)`, `,`, `;`, `]` or `}` (a comparison chain `a < b > c` is never
    // well typed). Only looks at the tokens.
    [[nodiscard]] bool typeArgumentsFollow() const;
    // T33: `<int, string>` after a name in an expression; T35: also after the name of a method.
    template <typename Node>
    void typeArguments(Node& variable);
    // T56: whether the `(` at the current token starts the parameters of a short anonymous function (`(x) => x * 2`,
    // `(a, b) => a + b`, `(x : int) => x`, `() => 1`) rather than a parenthesized expression. Only looks at the tokens.
    [[nodiscard]] bool shortFunctionFollows() const;
    // T62: `(a, (b, _))` in a declaration or a `for`; the pattern of the tuple expression on the left of `=`; a hidden
    // name for the value of a pattern.
    Pattern parsePattern();
    Pattern patternOf(const Expr& expr);
    [[nodiscard]] std::shared_ptr<Token> hiddenName(const char* name, const ::ikizama::core::common::Span& span) const;
    // T56: an anonymous function, after `fun` or at the `(` of the short form.
    std::shared_ptr<Expr> functionExpression(const std::shared_ptr<Token>& start, bool isShort);
    // The rest of it, from its body (block: `{ ... }`, else a value).
    std::shared_ptr<Expr> functionBody(const std::shared_ptr<Token>& start,
                                       const FunDeclarationStmt::ParametersListPtrType& parameters,
                                       std::vector<bool> typedParameters,
                                       const ::ikizama::core::common::Type& returnType,
                                       const std::optional<::ikizama::core::common::Span>& returnTypeSpan,
                                       const std::shared_ptr<Token>& arrow,
                                       const ::ikizama::core::common::Span& signatureSpan,
                                       std::vector<std::shared_ptr<Token>> typeNames,
                                       bool block);
    // T56: `if (c) a elif (d) b else e`, after the `if`.
    std::shared_ptr<Expr> ifExpression();
    // T32a: `match (x) { pattern => value, ... }`, after the `match`: an expression (statement false, the arms are
    // values) or a statement (the arms are blocks or expression statements).
    std::shared_ptr<Expr> matchExpression();
    [[nodiscard]] std::shared_ptr<Stmt> matchStatement();
    struct MatchParts
    {
        std::shared_ptr<Token> keyword;
        std::shared_ptr<Expr> subject;
        std::vector<MatchArm> arms;
        std::shared_ptr<Token> closingBrace;
        int depth = 0;
    };
    MatchParts matchParts(bool statement);
    // T32a: one arm, its comma included; depth: the deepest expression so far.
    MatchArm matchArm(bool statement, int& depth);
    // T32a: a pattern of a `match` arm (`a | b`), and one of its alternatives.
    MatchPattern matchPattern();
    MatchPattern matchPatternAlternative();

    // T84 (foreignparser.cpp): the constructs of other languages. A function that recognizes one reports it, with the
    // fix, and gives what it means in Ikizama; else it consumes nothing. The offsets are from the current token.
    struct ForeignType
    {
        std::string text;
        // The offset after it.
        int32_t end = 0;
        // Surely a type: a keyword, a name of another language or a capitalized one.
        bool known = false;
    };
    enum class ForeignMember {
        None,
        Variable,
        Constant,
        // The type before the name.
        Typed,
        Function
    };
    [[nodiscard]] const std::shared_ptr<Token>& tokenAt(int32_t offset) const;
    // The text of a name or of a reserved word, else empty.
    [[nodiscard]] std::string wordAt(int32_t offset) const;
    [[nodiscard]] bool isWordAt(int32_t offset, std::string_view word) const;
    // Nothing between the token and the one before it; both on the same line.
    [[nodiscard]] bool adjacentAt(int32_t offset) const;
    [[nodiscard]] bool sameLineAt(int32_t offset) const;
    // The token that closes the bracket at offset; -1: not closed.
    [[nodiscard]] int32_t closingAt(int32_t offset) const;
    // Reported unless the statement has already an error; more than one in a statement are reported.
    void reportForeign(::ikizama::core::common::Diagnostic diagnostic, const std::shared_ptr<Token>& at);
    [[nodiscard]] std::shared_ptr<Stmt> emptyStatement() const;
    [[nodiscard]] std::optional<ForeignType> foreignTypeAt(int32_t offset) const;
    [[nodiscard]] std::optional<ForeignType> foreignTypeAt(int32_t offset, int depth, int& splitClosings) const;
    [[nodiscard]] bool typeBeforeNameAt(int32_t offset, ForeignType& type) const;
    // Statements and declarations.
    [[nodiscard]] std::shared_ptr<Stmt> foreignStatement();
    [[nodiscard]] std::shared_ptr<Stmt> foreignVariable();
    [[nodiscard]] std::shared_ptr<Stmt> foreignTypeDeclaration();
    [[nodiscard]] std::shared_ptr<Stmt> foreignImport();
    [[nodiscard]] std::shared_ptr<Stmt> foreignBlock();
    [[nodiscard]] std::shared_ptr<Stmt> foreignExported();
    // keyword: the one already written, `const int x = 1;`.
    [[nodiscard]] std::shared_ptr<Stmt> typedDeclaration(const ForeignType& type, const char* keyword = nullptr);
    void typedFunction(const ForeignType& type);
    [[nodiscard]] const char* foreignKeyword();
    void foreignNames(const std::string& keyword);
    void moreVariables(const std::string& keyword);
    [[nodiscard]] bool foreignVariableType(const std::shared_ptr<Token>& name, const std::string& keyword);
    [[nodiscard]] std::shared_ptr<Stmt> severalVariables();
    [[nodiscard]] ::ikizama::core::common::Diagnostic foreignImportDiagnostic(
        const ::ikizama::core::common::Span& at) const;
    [[nodiscard]] bool foreignImportPath();
    void foreignEnumClass();
    [[nodiscard]] std::shared_ptr<Token> foreignMatch();
    [[nodiscard]] std::shared_ptr<Stmt> switchStatement();
    [[nodiscard]] std::shared_ptr<Stmt> doWhileStatement();
    // The condition after `if`, `elif`, `while` and the value after `match`, with their parentheses.
    [[nodiscard]] std::shared_ptr<Expr> parenthesizedCondition(const std::string& keyword);
    // A `:` and lines with more indentation: Python.
    [[nodiscard]] bool indentedBlockFollows() const;
    [[nodiscard]] std::shared_ptr<Stmt> indentedBlock();
    // The body of `if`, `while` and `for`.
    [[nodiscard]] std::shared_ptr<Stmt> bodyStatement();
    [[nodiscard]] bool foreignElif();
    // True: a header without parentheses; loop: set when the whole loop is read here.
    [[nodiscard]] bool foreignForHeader(std::shared_ptr<Stmt>& loop);
    void bareForHeader(const std::shared_ptr<Token>& first);
    [[nodiscard]] std::shared_ptr<Token> foreignCatch();
    void panicMacro();
    void foreignLabel();
    [[nodiscard]] bool foreignSelf();
    [[nodiscard]] std::optional<FunDeclarationStmt::ParameterType> foreignParameter();
    [[nodiscard]] bool foreignResult();
    [[nodiscard]] std::shared_ptr<Stmt> expressionBody(bool hasResult);
    [[nodiscard]] bool foreignBase();
    void otherBases();
    [[nodiscard]] ForeignMember foreignMember(ForeignType& type);
    void constructorName(const std::string& written, const std::string& replacement);
    [[nodiscard]] bool foreignArm();
    void foreignArmArrow();
    // Types.
    [[nodiscard]] bool foreignListType(::ikizama::core::common::Type& type);
    [[nodiscard]] bool foreignTypeArguments(const std::shared_ptr<Token>& name, ::ikizama::core::common::Type& type);
    void referenceType();
    void foreignListSuffix(::ikizama::core::common::Type& type, const std::shared_ptr<Token>& first);
    [[nodiscard]] bool foreignFunctionArrow();
    void foreignFunctionType();
    void namedTypeParameter();
    // Expressions: before an operand, after it, and after a whole expression.
    [[nodiscard]] std::shared_ptr<Expr> foreignPrefix();
    [[nodiscard]] std::shared_ptr<Expr> foreignWord();
    [[nodiscard]] std::shared_ptr<Expr> structLiteral();
    [[nodiscard]] std::shared_ptr<Expr> pipeFunction();
    [[nodiscard]] std::shared_ptr<Expr> shortFunction(const std::shared_ptr<Token>& start,
                                                      const std::vector<std::shared_ptr<Token>>& names,
                                                      const std::shared_ptr<Token>& arrow);
    void shortFunctionResult();
    // The `{` at the current token starts a block of statements, not a map.
    [[nodiscard]] bool blockFollows() const;
    [[nodiscard]] int32_t returnOnlyBlock() const;
    [[nodiscard]] std::shared_ptr<Expr> typeConversion();
    [[nodiscard]] std::shared_ptr<Expr> asConversion(std::shared_ptr<Expr> value);
    void conversionDiagnostic(const Expr& value,
                              Token::TokenType type,
                              const std::shared_ptr<Token>& at,
                              const ::ikizama::core::common::Span& span,
                              std::vector<::ikizama::core::common::FixEdit> edits);
    [[nodiscard]] std::shared_ptr<Expr> bareTypeof(const std::shared_ptr<Token>& keyword);
    [[nodiscard]] bool ternaryFollows() const;
    [[nodiscard]] bool elvisFollows() const;
    [[nodiscard]] std::shared_ptr<Token> elvis();
    [[nodiscard]] bool dottedRangeFollows() const;
    [[nodiscard]] bool conditionalFollows() const;
    [[nodiscard]] bool foreignOperatorFollows() const;
    [[nodiscard]] std::shared_ptr<Expr> foreignOperator(std::shared_ptr<Expr> left);
    [[nodiscard]] bool incrementFollows() const;
    [[nodiscard]] std::shared_ptr<Expr> increment(std::shared_ptr<Expr> target);
    void incrementDiagnostic(const Expr& target,
                             const std::shared_ptr<Token>& first,
                             const std::shared_ptr<Token>& second,
                             const ::ikizama::core::common::Span& replaced);
    [[nodiscard]] bool assertionFollows() const;
    void noneAssertion();
    [[nodiscard]] bool instanceofFollows() const;
    [[nodiscard]] std::shared_ptr<Token> instanceofKeyword();
    [[nodiscard]] bool membershipFollows() const;
    [[nodiscard]] std::shared_ptr<Expr> membership(std::shared_ptr<Expr> value);
    [[nodiscard]] std::shared_ptr<Expr> powerOperand(const std::shared_ptr<Token>& star);
    [[nodiscard]] std::shared_ptr<Expr> foreignSlice(const std::shared_ptr<Expr>& object,
                                                     const std::shared_ptr<Token>& bracket);

    std::shared_ptr<std::vector<std::shared_ptr<Stmt>>> m_statements;
    std::shared_ptr<std::vector<std::shared_ptr<Token>>> m_tokens;
    int32_t m_current;
    int m_nesting = 0;
    int m_blockDepth = 0;
    // Loops around the statement being parsed, in the current function.
    int m_loopDepth = 0;
    // Function declarations around the statement being parsed.
    int m_functionDepth = 0;
    // T43: a `yield` in the body of the function being parsed.
    bool m_sawYield = false;
    // T34: inside the body of a class (for the methods without a body).
    int m_classDepth = 0;
    // Labels of the loops around the statement being parsed; the ones of the current function start at
    // m_labelsStart (the others are kept for the notes of E0107).
    std::vector<std::shared_ptr<Token>> m_labels;
    std::size_t m_labelsStart = 0;
    // U17.
    Source m_source = Source::Program;
    // The objects around the code being parsed, the component first; empty outside of a tree and in the functions of a
    // component, where `self` and `parent` are ordinary names.
    std::vector<const ObjectNode*> m_objects;
    // The objects of the component being parsed, so far.
    int m_objectCount = 0;
    // Namespace bodies around the statement being parsed (counted also in m_blockDepth).
    int m_namespaceDepth = 0;
    // True until the first top-level statement that is not an import (T26).
    bool m_importsAllowed = true;

    std::vector<ParserException> m_errors;
    // T50: the statement being parsed already has an error; the header of a `for` is being parsed.
    bool m_statementFailed = false;
    int m_forHeader = 0;
    // T84: where the expression of an expression statement starts (`i++;`); in a condition without parentheses, where a
    // `{` starts the body; in the pattern or the guard of an arm; in the type after `is`; in the key of a map.
    int32_t m_expressionStart = -1;
    bool m_inHeader = false;
    bool m_inArmHead = false;
    bool m_inTypeTest = false;
    bool m_readingKey = false;
    std::map<const Token*, std::string> m_documentation;
    std::map<const Token*, std::vector<::ikizama::core::common::Span>> m_documentationLines;
    // T51: the names of classes met by parseTypeSignature(), taken by the declarations (see typeNamesSince()).
    std::vector<std::shared_ptr<Token>> m_typeNames;
    // T35b: the name of the variant of the last `Option<int>::Some` parsed by parseTypeAtom(): its whole name
    // (`Option::Some`) at the span of `Some`.
    std::shared_ptr<Token> m_variantName;
    // The type names met since mark (a size of m_typeNames), removed from the list.
    std::vector<std::shared_ptr<Token>> typeNamesSince(std::size_t mark);
};

} // namespace compiler
} // namespace core
} // namespace ikizama
