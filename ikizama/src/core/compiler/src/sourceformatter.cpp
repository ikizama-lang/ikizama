#include <ikizama/core/compiler/astprinter.h>
#include <ikizama/core/compiler/formatter.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/token.h>

#include "sourceformatter.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace ikizama::core::common;

namespace ikizama::core::compiler::format {

namespace {

int countLines(const std::string& text)
{
    return static_cast<int>(std::count(text.begin(), text.end(), '\n'));
}

bool isWhitespace(UChar c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0xFEFF;
}

// A value or a name: an operator after it is binary, `(` after it is a call.
bool endsOperand(TT type)
{
    switch (type) {
        case TT::IDENTIFIER:
        case TT::NUMBER:
        case TT::STRING:
        case TT::BYTES:
        case TT::INTERPOLATION_END:
        case TT::TRUE:
        case TT::FALSE:
        case TT::NONE:
        case TT::THIS:
        case TT::SUPER:
        case TT::TYPEOF:
        case TT::BOOL_TYPE:
        case TT::INT_TYPE:
        case TT::REAL_TYPE:
        case TT::STRING_TYPE:
        case TT::RESERVED:
        case TT::RIGHT_PAREN:
        case TT::RIGHT_SQUARE:
        case TT::RIGHT_BRACE:
        case TT::QUESTION:
            return true;
        default:
            return false;
    }
}

// Whether a space goes between two tokens written without a dedicated layout.
bool spaceBetween(TT previous, TT next, Context context)
{
    switch (next) {
        case TT::COMMA:
        case TT::SEMICOLON:
        case TT::RIGHT_PAREN:
        case TT::RIGHT_SQUARE:
        case TT::DOT:
        case TT::COLON_COLON:
        case TT::QUESTION:
        case TT::FORMAT_SPEC:
        case TT::INTERPOLATION_MIDDLE:
        case TT::INTERPOLATION_END:
            return false;
        default:
            break;
    }

    switch (previous) {
        case TT::LEFT_PAREN:
        case TT::LEFT_SQUARE:
        case TT::DOT:
        case TT::COLON_COLON:
        case TT::HASH_LEFT_SQUARE:
        case TT::INTERPOLATION_START:
        case TT::INTERPOLATION_MIDDLE:
            return false;
        default:
            break;
    }

    if (previous == TT::LEFT_BRACE && next == TT::RIGHT_BRACE) {
        return false;
    }

    if (context == Context::Type) {
        if (next == TT::LESS || next == TT::GREATER || next == TT::GREATER_GREATER || next == TT::GREATER_EQUAL ||
            next == TT::GREATER_GREATER_EQUAL || previous == TT::LESS) {
            return false;
        }

        if ((next == TT::LEFT_PAREN || next == TT::LEFT_SQUARE) &&
            (previous == TT::GREATER || previous == TT::GREATER_GREATER)) {
            return false;
        }
    }
    else if (next == TT::COLON) {
        return false;
    }

    if (next == TT::LEFT_PAREN || next == TT::LEFT_SQUARE) {
        return !endsOperand(previous);
    }

    return true;
}

} // namespace

std::string utf8(const UnicodeString& source, int32_t start, int32_t end)
{
    std::string text;
    source.tempSubStringBetween(start, end).toUTF8String(text);
    std::erase(text, '\r');
    return text;
}

Formatter::Formatter(const UnicodeString& source, std::vector<std::shared_ptr<Token>> tokens)
    : m_source(source)
    , m_tokens(std::move(tokens))
{
    prepare();
}

Doc Formatter::program(const std::vector<std::shared_ptr<Stmt>>& statements)
{
    std::vector<Doc> parts{statementList(statements)};
    const auto end = m_tokens.size() - 1;

    if (m_next != end) {
        fail("tokens left after the last statement");
    }

    if (!m_info[end].leading.empty()) {
        if (!statements.empty()) {
            parts.push_back(hardLine());
        }

        parts.push_back(leadingComments(end, true));
    }

    return concat(std::move(parts));
}

Doc Formatter::members(const ComponentStmt& component, const ObjectNode& object)
{
    while (m_next < m_tokens.size() && m_tokens[m_next] != object.openBrace) {
        ++m_next;
    }

    ++m_next;
    const auto written = object.isRoot() ? membersOf(component) : membersOf(object.members);
    std::vector<Doc> parts{membersList(written, false), leadingComments(m_next, true)};

    if (m_tokens[std::min(m_next, m_tokens.size() - 1)] != object.closingBrace) {
        fail("tokens left after the last member");
    }

    return concat(std::move(parts));
}

void Formatter::prepare()
{
    m_info.resize(m_tokens.size());

    for (std::size_t k = 0; k < m_tokens.size(); ++k) {
        const auto& token = *m_tokens[k];
        auto& info = m_info[k];
        const auto start = token.span().start;
        auto end = token.span().end;

        // Characters between this token and the next one that are not whitespace or comments belong to it.
        if (k + 1 < m_tokens.size()) {
            const auto& next = *m_tokens[k + 1];
            auto boundary = next.span().start;

            if (!next.comments().empty()) {
                boundary = std::min(boundary, next.comments().front().span.start);
            }

            auto last = boundary;

            while (last > end && isWhitespace(m_source.charAt(last - 1))) {
                --last;
            }

            end = std::max(end, last);
        }

        info.text = token.type() == TT::END_OF_FILE ? std::string() : utf8(m_source, start, end);
        info.line = static_cast<int>(token.line());
        info.endLine = info.line + countLines(info.text);
    }

    for (std::size_t k = 0; k < m_tokens.size(); ++k) {
        const auto& comments = m_tokens[k]->comments();
        std::vector<CommentRun> runs;

        for (const auto& comment : comments) {
            auto text = utf8(m_source, comment.span.start, comment.span.end);

            while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
                text.pop_back();
            }

            const auto line = static_cast<int>(comment.line);
            const auto endLine = line + countLines(text);

            if (!runs.empty() && runs.back().endLine == line) {
                runs.back().text += " " + text;
                runs.back().endLine = endLine;
                continue;
            }

            CommentRun run;
            run.text = std::move(text);
            run.line = line;
            run.endLine = endLine;
            run.ownLine = comment.ownLine;
            runs.push_back(std::move(run));
        }

        // Nothing is before the first token or comment of the file.
        auto previousEnd = k > 0 ? m_info[k - 1].endLine : -2;

        for (std::size_t r = 0; r < runs.size(); ++r) {
            runs[r].endsLine = (r + 1 < runs.size() ? runs[r + 1].line : m_info[k].line) > runs[r].endLine;
            runs[r].blankBefore = previousEnd >= -1 && runs[r].line - previousEnd >= 2;
            previousEnd = runs[r].endLine;
        }

        m_info[k].blankBefore = previousEnd >= -1 && m_info[k].line - previousEnd >= 2;
        // A comment after code that ends its line goes with the token before it.
        std::size_t moved = 0;

        if (k > 0 && !runs.empty() && !runs.front().ownLine && runs.front().endsLine) {
            m_info[k - 1].trailing.push_back(runs.front());
            moved = 1;
        }

        m_info[k].leading.assign(runs.begin() + static_cast<std::ptrdiff_t>(moved), runs.end());
    }
}

[[noreturn]] void Formatter::fail(const std::string& what) const
{
    const auto& token = *m_tokens[std::min(m_next, m_tokens.size() - 1)];
    throw FormatterError("the formatter " + what + " (line " + std::to_string(token.line() + 1) + ", at '" +
                         m_info[std::min(m_next, m_tokens.size() - 1)].text + "')");
}

const Token& Formatter::peek(std::size_t ahead) const
{
    return *m_tokens[std::min(m_next + ahead, m_tokens.size() - 1)];
}

TT Formatter::peekType(std::size_t ahead) const
{
    return peek(ahead).type();
}

int32_t Formatter::peekStart() const
{
    return peek().span().start;
}

bool Formatter::at(TT type) const
{
    return peekType() == type;
}

Doc Formatter::leadingComments(std::size_t index, bool dangling)
{
    auto& info = m_info[index];

    if (info.leadingWritten || info.leading.empty()) {
        info.leadingWritten = true;
        return nullptr;
    }

    info.leadingWritten = true;
    std::vector<Doc> parts;

    for (std::size_t r = 0; r < info.leading.size(); ++r) {
        const auto& run = info.leading[r];
        const bool last = r + 1 == info.leading.size();

        if (!run.ownLine && dangling) {
            parts.push_back(lineSuffix(run.text));
            parts.push_back(breakParent());
            continue;
        }

        if (run.ownLine) {
            parts.push_back(ensureLine(run.blankBefore));
        }

        parts.push_back(text(run.text));

        if (run.ownLine && run.endsLine) {
            if (!(dangling && last)) {
                parts.push_back(hardLine(last && info.blankBefore));
            }
        }
        else if (!dangling || !last) {
            parts.push_back(text(" "));
        }
    }

    return concat(std::move(parts));
}

Doc Formatter::tokenDoc(std::size_t index)
{
    const auto& info = m_info[index];
    const auto type = m_tokens[index]->type();
    const bool opener = type == TT::LEFT_BRACE || type == TT::LEFT_PAREN || type == TT::LEFT_SQUARE;
    std::vector<Doc> parts{leadingComments(index), text(info.text, opener)};

    for (const auto& run : info.trailing) {
        parts.push_back(lineSuffix(run.text));
        parts.push_back(breakParent());
    }

    return concat(std::move(parts));
}

Doc Formatter::takeAny()
{
    if (m_next + 1 >= m_tokens.size()) {
        fail("reached the end of the file");
    }

    m_lastType = peekType();
    return tokenDoc(m_next++);
}

Doc Formatter::take(TT type)
{
    if (!at(type)) {
        fail("expected another token");
    }

    return takeAny();
}

Doc Formatter::takeIf(TT type)
{
    return at(type) ? takeAny() : nullptr;
}

Doc Formatter::glue(int32_t end, Context context)
{
    std::vector<Doc> parts;

    while (m_next + 1 < m_tokens.size() && peekStart() < end) {
        parts.push_back(glueToken(parts.empty(), context));
    }

    return concat(std::move(parts));
}

Doc Formatter::glueUntil(std::initializer_list<TT> stops, Context context)
{
    std::vector<Doc> parts;
    int depth = 0;

    while (m_next + 1 < m_tokens.size()) {
        const auto type = peekType();

        if (depth <= 0 && std::find(stops.begin(), stops.end(), type) != stops.end()) {
            break;
        }

        switch (type) {
            case TT::LEFT_PAREN:
            case TT::LEFT_SQUARE:
            case TT::LEFT_BRACE:
            case TT::HASH_LEFT_SQUARE:
                ++depth;
                break;
            case TT::RIGHT_PAREN:
            case TT::RIGHT_SQUARE:
            case TT::RIGHT_BRACE:
                --depth;
                break;
            case TT::LESS:
                depth += context == Context::Type ? 1 : 0;
                break;
            case TT::GREATER:
                depth -= context == Context::Type ? 1 : 0;
                break;
            case TT::GREATER_GREATER:
                depth -= context == Context::Type ? 2 : 0;
                break;
            default:
                break;
        }

        if (depth < 0) {
            break;
        }

        parts.push_back(glueToken(parts.empty(), context));

        // `list<int>= []`: the `=` of the value is in the token that closes the type.
        if (context == Context::Type && (type == TT::GREATER_EQUAL || type == TT::GREATER_GREATER_EQUAL)) {
            break;
        }
    }

    return concat(std::move(parts));
}

bool Formatter::typeTookEquals() const
{
    return m_lastType == TT::GREATER_EQUAL || m_lastType == TT::GREATER_GREATER_EQUAL;
}

Doc Formatter::glueToken(bool first, Context context)
{
    const auto type = peekType();
    const bool space = !first && !m_unary && spaceBetween(m_lastType, type, context);
    // `-1`, `!x`: a prefix operator after something that is not a value.
    const bool unary =
        (type == TT::MINUS || type == TT::BANG || type == TT::TILDE) && (first || !endsOperand(m_lastType));
    auto doc = takeAny();
    m_unary = unary;
    return space ? concat({text(" "), doc}) : doc;
}

Doc Formatter::spaced(Doc words)
{
    return words->children.empty() ? nullptr : concat({words, text(" ")});
}

Doc Formatter::statementList(const std::vector<std::shared_ptr<Stmt>>& statements)
{
    std::vector<Doc> parts;

    for (std::size_t i = 0; i < statements.size(); ++i) {
        if (i > 0) {
            parts.push_back(nextLine(blankBeforeNext()));
        }

        parts.push_back(statement(*statements[i]));
    }

    return concat(std::move(parts));
}

bool Formatter::blankBeforeNext() const
{
    const auto& info = m_info[m_next];
    return info.leading.empty() ? info.blankBefore : info.leading.front().blankBefore;
}

Doc Formatter::nextLine(bool blank) const
{
    return m_oneLine ? line() : hardLine(blank);
}

Doc Formatter::braced(const std::function<Doc()>& items, bool empty)
{
    auto open = take(TT::LEFT_BRACE);

    if (m_oneLine) {
        auto body = empty ? nullptr : concat({line(), items()});
        return concat({open, indent(concat({body, line()})), take(TT::RIGHT_BRACE)});
    }

    if (empty && m_info[m_next].leading.empty() && at(TT::RIGHT_BRACE)) {
        return concat({open, take(TT::RIGHT_BRACE)});
    }

    auto body = items();
    auto dangling = leadingComments(m_next, true);

    if (!at(TT::RIGHT_BRACE)) {
        fail("expected `}` after the items of a block");
    }

    return barrier(concat({open, indent(concat({hardLine(), body, dangling})), hardLine(), take(TT::RIGHT_BRACE)}));
}

Doc Formatter::block(const Stmt& stmt)
{
    if (stmt.type() != Stmt::Type::Block) {
        fail("expected a block");
    }

    const auto& statements = *static_cast<const BlockStmt&>(stmt).statements();
    return braced([&]() { return statementList(statements); }, statements.empty());
}

Doc Formatter::body(const Stmt& stmt)
{
    if (stmt.type() == Stmt::Type::Block) {
        return concat({text(" "), block(stmt)});
    }

    if (stmt.type() == Stmt::Type::If) {
        return concat({text(" "), statement(stmt)});
    }

    return group(indent(concat({line(), statement(stmt)})));
}

Doc Formatter::attributes(const Attributes& list, bool sameLine)
{
    std::vector<Doc> parts;

    for (const auto& attribute : list) {
        if (peekStart() != attribute.span.start) {
            fail("lost the start of an attribute");
        }

        parts.push_back(glue(attribute.span.end, Context::Code));
        parts.push_back(sameLine ? text(" ") : hardLine());
    }

    return concat(std::move(parts));
}

Doc Formatter::statement(const Stmt& stmt)
{
    std::vector<Doc> parts{attributes(stmt.attributes())};

    if (at(TT::EXPORT)) {
        parts.push_back(takeAny());
        parts.push_back(text(" "));
    }

    parts.push_back(statementBody(stmt));
    return concat(std::move(parts));
}

Doc Formatter::statementBody(const Stmt& stmt)
{
    switch (stmt.type()) {
        case Stmt::Type::Expression:
            return concat({expression(*static_cast<const ExpressionStmt&>(stmt).expr()), take(TT::SEMICOLON)});
        case Stmt::Type::FunDeclaration:
            return function(static_cast<const FunDeclarationStmt&>(stmt));
        case Stmt::Type::VarDeclaration:
            return variable(static_cast<const VarDeclarationStmt&>(stmt));
        case Stmt::Type::Block:
            return block(stmt);
        case Stmt::Type::If:
            return ifStatement(static_cast<const IfStmt&>(stmt));
        case Stmt::Type::While: {
            const auto& loop = static_cast<const WhileStmt&>(stmt);
            return concat({label(),
                           take(TT::WHILE),
                           text(" "),
                           condition(*loop.condition()),
                           body(*loop.body()),
                           elseBranch(loop.elseBranch())});
        }
        case Stmt::Type::For:
            return forStatement(static_cast<const ForStmt&>(stmt));
        case Stmt::Type::Return: {
            const auto& ret = static_cast<const ReturnStmt&>(stmt);
            auto keyword = take(TT::RETURN);
            return concat({keyword, ret.value() ? assigned(*ret.value()) : nullptr, take(TT::SEMICOLON)});
        }
        case Stmt::Type::Break:
        case Stmt::Type::Continue:
        case Stmt::Type::Import:
        case Stmt::Type::Use:
            return concat({glueUntil({TT::SEMICOLON}, Context::Code), take(TT::SEMICOLON)});
        case Stmt::Type::TypeAlias:
            return concat({glueUntil({TT::SEMICOLON}, Context::Type), take(TT::SEMICOLON)});
        case Stmt::Type::Namespace: {
            const auto& members = *static_cast<const NamespaceStmt&>(stmt).members();
            auto head = glueUntil({TT::LEFT_BRACE}, Context::Code);
            return concat({head, text(" "), braced([&]() { return statementList(members); }, members.empty())});
        }
        case Stmt::Type::Class:
            return classDeclaration(static_cast<const ClassStmt&>(stmt));
        case Stmt::Type::Enum:
            return enumDeclaration(static_cast<const EnumStmt&>(stmt));
        case Stmt::Type::Try:
            return tryStatement(static_cast<const TryStmt&>(stmt));
        case Stmt::Type::Panic: {
            const auto& panic = static_cast<const PanicStmt&>(stmt);
            auto keyword = take(TT::PANIC);
            // `panic("message")` is written like a call.
            auto space = panic.value()->type() == Expr::Type::GROUPING ? nullptr : text(" ");
            return concat({keyword, space, expression(*panic.value()), take(TT::SEMICOLON)});
        }
        case Stmt::Type::Yield: {
            const auto& yield = static_cast<const YieldStmt&>(stmt);
            auto keyword = take(TT::YIELD);
            auto star = yield.isDelegation() ? take(TT::STAR) : nullptr;
            return concat({keyword, star, text(" "), expression(*yield.value()), take(TT::SEMICOLON)});
        }
        case Stmt::Type::Match: {
            const auto& match = static_cast<const MatchStmt&>(stmt);
            return matchDoc(*match.subject(), match.arms(), false);
        }
        case Stmt::Type::Component:
            return component(static_cast<const ComponentStmt&>(stmt));
    }

    fail("met an unknown statement");
}

Doc Formatter::label()
{
    if (!at(TT::LABEL)) {
        return nullptr;
    }

    auto name = takeAny();
    return concat({name, take(TT::COLON), text(" ")});
}

Doc Formatter::condition(const Expr& expr)
{
    auto open = take(TT::LEFT_PAREN);
    auto value = expression(expr);
    return concat({open, value, take(TT::RIGHT_PAREN)});
}

Doc Formatter::elseBranch(const std::shared_ptr<Stmt>& branch)
{
    if (!branch) {
        return nullptr;
    }

    auto keyword = concat({nextLine(), take(TT::ELSE)});
    return concat({keyword, body(*branch)});
}

Doc Formatter::ifStatement(const IfStmt& stmt)
{
    std::vector<Doc> parts;
    const auto& branches = *stmt.ifBranches();

    for (std::size_t i = 0; i < branches.size(); ++i) {
        if (i > 0) {
            parts.push_back(nextLine());
        }

        parts.push_back(i == 0 ? take(TT::IF) : take(TT::ELIF));
        parts.push_back(text(" "));
        parts.push_back(condition(*branches[i].first));
        parts.push_back(body(*branches[i].second));
    }

    parts.push_back(elseBranch(stmt.elseBranch()));
    return concat(std::move(parts));
}

Doc Formatter::forStatement(const ForStmt& stmt)
{
    std::vector<Doc> parts{label(), take(TT::FOR), text(" "), take(TT::LEFT_PAREN)};

    if (stmt.isForIn()) {
        parts.push_back(glueUntil({TT::IN}, Context::Code));
        parts.push_back(text(" "));
        parts.push_back(take(TT::IN));
        parts.push_back(text(" "));
        parts.push_back(expression(*stmt.iterable()));
    }
    else {
        if (stmt.initializer()) {
            parts.push_back(statement(*stmt.initializer()));
        }
        else {
            parts.push_back(take(TT::SEMICOLON));
        }

        if (stmt.condition()) {
            parts.push_back(text(" "));
            parts.push_back(expression(*stmt.condition()));
        }

        parts.push_back(take(TT::SEMICOLON));

        if (stmt.increment()) {
            parts.push_back(text(" "));
            parts.push_back(expression(*stmt.increment()));
        }
    }

    parts.push_back(take(TT::RIGHT_PAREN));
    parts.push_back(body(*stmt.body()));
    parts.push_back(elseBranch(stmt.elseBranch()));
    return concat(std::move(parts));
}

Doc Formatter::tryStatement(const TryStmt& stmt)
{
    std::vector<Doc> parts{take(TT::TRY), text(" "), block(*stmt.body())};

    if (stmt.catchBody()) {
        parts.push_back(nextLine());
        parts.push_back(take(TT::CATCH));
        parts.push_back(text(" "));

        if (at(TT::LEFT_PAREN)) {
            parts.push_back(glueUntil({TT::LEFT_BRACE}, Context::Code));
            parts.push_back(text(" "));
        }

        parts.push_back(block(*stmt.catchBody()));
    }

    if (stmt.finallyBody()) {
        parts.push_back(nextLine());
        parts.push_back(take(TT::FINALLY));
        parts.push_back(text(" "));
        parts.push_back(block(*stmt.finallyBody()));
    }

    return concat(std::move(parts));
}

} // namespace ikizama::core::compiler::format
