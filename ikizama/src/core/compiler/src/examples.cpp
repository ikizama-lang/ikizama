// T70: the examples of the documentation comments (examples.h).

#include <ikizama/core/compiler/examples.h>

#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/stmt.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

using Tokens = std::vector<std::shared_ptr<Token>>;
using Statements = std::vector<std::shared_ptr<Stmt>>;

const std::string FENCE = "```";

std::string utf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

std::string trimmed(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r");

    if (first == std::string::npos) {
        return {};
    }

    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

// How an opening line asks for its block: nullopt when it is not an example.
struct Opening
{
    bool run = true;
};

std::optional<Opening> openingOf(const std::string& line)
{
    const auto text = trimmed(line);

    if (!text.starts_with(FENCE)) {
        return std::nullopt;
    }

    std::istringstream words(text.substr(FENCE.size()));
    std::string word;
    Opening result;
    bool first = true;

    while (words >> word) {
        if (word == "no-run") {
            result.run = false;
        }
        else if (!first || word != "ikizama") {
            return std::nullopt;
        }

        first = false;
    }

    return result;
}

bool isFence(const std::string& line)
{
    return trimmed(line).starts_with(FENCE);
}

struct Parsed
{
    std::shared_ptr<Tokens> tokens;
    std::shared_ptr<Statements> statements;
    std::map<const Token*, std::vector<Span>> documentation;
};

std::optional<Parsed> parse(const UnicodeString& text)
{
    Scanner scanner(text);

    if (scanner.scanTokens().first != Scanner::StatusType::OK) {
        return std::nullopt;
    }

    Parser parser(scanner.tokens());

    try {
        parser.parse();
    } catch (const ParserException&) {
        return std::nullopt;
    }

    return Parsed{scanner.tokens(), parser.statements(), parser.documentationLines()};
}

// The namespaces and classes around an offset: `geo::Point::`.
std::string namesAround(const Statements& statements, int32_t offset)
{
    for (const auto& stmt : statements) {
        if (!stmt || offset < stmt->span().start || offset >= stmt->span().end) {
            continue;
        }

        if (stmt->type() == Stmt::Type::Namespace) {
            const auto& space = static_cast<const NamespaceStmt&>(*stmt);

            if (space.name() && offset > space.name()->span().start) {
                return labelName(space.name()) +
                       "::" + (space.members() ? namesAround(*space.members(), offset) : std::string());
            }
        }
        else if (stmt->type() == Stmt::Type::Class) {
            const auto& klass = static_cast<const ClassStmt&>(*stmt);

            if (klass.name() && offset > klass.name()->span().start) {
                return labelName(klass.name()) + "::";
            }
        }
    }

    return {};
}

// Replaces the characters of a line, from start to end, with spaces.
void blank(UnicodeString& line, int32_t start, int32_t end)
{
    for (auto i = start; i < std::min(end, line.length()); ++i) {
        line.setCharAt(i, u' ');
    }
}

// The import of the documented file, with a name made from the one of the file when that cannot be a name.
std::string importOf(const std::string& fileName)
{
    const auto stem = fileName.substr(0, fileName.rfind('.'));
    std::string name;

    for (const char c : stem) {
        const bool isAscii = static_cast<unsigned char>(c) < 0x80;
        const bool isLetter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || !isAscii;
        const bool isDigit = c >= '0' && c <= '9';

        if (isDigit && name.empty()) {
            name += '_';
        }

        name += isLetter || isDigit ? c : '_';
    }

    if (Scanner::isKeyword(UnicodeString::fromUTF8(name))) {
        name += '_';
    }

    return "import \"" + fileName + "\"" + (name == stem ? std::string() : " as " + name) + "; ";
}

// Makes the program of an example from its lines.
class ExampleBuilder
{
public:
    // lines: the ones of the file up to the end of the block, blank out of it; first: the one after the opening.
    ExampleBuilder(const SourceFile& source, std::vector<UnicodeString> lines, std::size_t first)
        : m_source(source)
        , m_lines(std::move(lines))
        , m_first(first)
    {
    }

    void build(DocumentationExample& example, const std::string& fileName)
    {
        const auto code = joined();
        const auto parsed = parse(code);
        bool imported = false;

        // An example with a syntax error is left as it is: its compilation reports it.
        if (parsed) {
            for (const auto& stmt : *parsed->statements) {
                if (stmt && stmt->type() == Stmt::Type::Import) {
                    const auto& import = static_cast<const ImportStmt&>(*stmt);
                    const auto path = labelName(import.path());
                    imported = imported || (!import.isLibrary() && (path == fileName || path == "./" + fileName));
                }
            }

            const SourceFile file("", code);
            readComments(example, *parsed, file);
        }

        if (!imported) {
            m_lines[m_first - 1].insert(0, UnicodeString::fromUTF8(importOf(fileName)));
        }

        example.program = joined();
        const SourceFile program("", example.program);

        for (std::size_t i = 0; i < example.checks.size(); ++i) {
            const auto [line, column] = m_assertions[i];
            example.checks[i].start =
                program.lineStart(static_cast<ikisize_t>(line)) + column +
                (line + 1 == m_first && !imported ? UnicodeString::fromUTF8(importOf(fileName)).length() : 0);
        }
    }

private:
    [[nodiscard]] UnicodeString joined() const
    {
        UnicodeString result;

        for (std::size_t i = 0; i < m_lines.size(); ++i) {
            if (i > 0) {
                result.append(u'\n');
            }

            result.append(m_lines[i]);
        }

        return result;
    }

    // The place in the source of a span of the code (same lines, same columns).
    [[nodiscard]] Span inSource(const Span& span, const SourceFile& code) const
    {
        const auto place = [&](int32_t offset) {
            const auto line = code.position(offset).line;
            return offset - code.lineStart(line) + m_source.lineStart(line);
        };

        return {place(span.start), place(span.end)};
    }

    void readComments(DocumentationExample& example, const Parsed& parsed, const SourceFile& code)
    {
        struct Expected
        {
            const Token* semicolon;
            Token::Comment comment;
        };

        std::vector<Expected> expected;

        for (std::size_t i = 0; i < parsed.tokens->size(); ++i) {
            const auto& comments = (*parsed.tokens)[i]->comments();

            for (std::size_t k = 0; k < comments.size(); ++k) {
                const auto& comment = comments[k];
                const auto text = trimmed(utf8(comment.text));

                if (!comment.block && text.starts_with("=>")) {
                    const auto* previous = i > 0 && k == 0 ? (*parsed.tokens)[i - 1].get() : nullptr;
                    expected.push_back(
                        {previous && previous->type() == Token::TokenType::SEMICOLON ? previous : nullptr, comment});
                    continue;
                }

                if (const std::string prints = "prints:"; !comment.block && text.starts_with(prints)) {
                    auto line = text.substr(prints.size());

                    if (line.starts_with(" ")) {
                        line.erase(0, 1);
                    }

                    example.output.push_back({line, inSource(comment.span, code)});
                }

                erase(comment, code);
            }
        }

        for (const auto& one : expected) {
            addCheck(example, one.semicolon, one.comment, parsed, code);
        }
    }

    // The comments leave their place to the assertions of the next lines.
    void erase(const Token::Comment& comment, const SourceFile& code)
    {
        const auto last = code.position(comment.span.end).line;

        for (auto line = code.position(comment.span.start).line; line <= last; ++line) {
            const auto start = code.lineStart(line);
            blank(m_lines[line], std::max(comment.span.start - start, 0), comment.span.end - start);
        }
    }

    void fail(DocumentationExample& example, const Span& span, const std::string& message, const std::string& help)
    {
        if (example.error) {
            return;
        }

        example.error = Diagnostic::error("", message);
        example.error->withPrimary(Label::at(span)).withHelp(help);
    }

    // `value; // => 42` becomes `value) ==  ( 42));`, after an `assert((` at the end of the line before: every character
    // of the example keeps its place.
    void addCheck(DocumentationExample& example,
                  const Token* semicolon,
                  const Token::Comment& comment,
                  const Parsed& parsed,
                  const SourceFile& code)
    {
        const auto commentSpan = inSource(comment.span, code);
        const std::string help = "write it after the expression that gives it: `area(2.0, 3.0); // => 6.0`";
        const Stmt* statement = nullptr;

        for (const auto& stmt : *parsed.statements) {
            if (semicolon && stmt && stmt->type() == Stmt::Type::Expression &&
                stmt->span().start < semicolon->span().start && semicolon->span().start < stmt->span().end) {
                statement = stmt.get();
            }
        }

        if (!statement) {
            erase(comment, code);
            fail(example, commentSpan, "this value has no expression to be compared with", help);
            return;
        }

        const auto startLine = static_cast<std::size_t>(code.position(statement->span().start).line);
        const auto startColumn = statement->span().start - code.lineStart(static_cast<ikisize_t>(startLine));

        if (!trimmed(utf8(m_lines[startLine].tempSubStringBetween(0, startColumn))).empty()) {
            erase(comment, code);
            fail(example,
                 commentSpan,
                 "the expression of this value does not start its line",
                 "write it on a line of its own");
            return;
        }

        const auto line = static_cast<std::size_t>(code.position(comment.span.start).line);
        const auto lineStart = code.lineStart(static_cast<ikisize_t>(line));
        const auto column = comment.span.start - lineStart;
        const auto arrow = m_lines[line].indexOf(u"=>", 2, column);
        UnicodeString value(m_lines[line], arrow + 2);

        // A comment after the value.
        Scanner scanner(value);

        if (scanner.scanTokens().first == Scanner::StatusType::OK) {
            for (const auto& token : *scanner.tokens()) {
                if (!token->comments().empty()) {
                    value.truncate(token->comments().front().span.start);
                    break;
                }
            }
        }

        value.trim();

        if (value.isEmpty()) {
            erase(comment, code);
            fail(example, commentSpan, "there is no value after `=>`", help);
            return;
        }

        const auto valueStart = m_lines[line].indexOf(value, arrow + 2);
        const auto valueEnd = valueStart + value.length();
        const auto semicolonLine = static_cast<std::size_t>(code.position(semicolon->span().start).line);
        m_lines[semicolonLine].setCharAt(
            semicolon->span().start - code.lineStart(static_cast<ikisize_t>(semicolonLine)), u')');
        auto& edited = m_lines[line];
        edited.truncate(valueEnd);
        blank(edited, column, valueStart);
        edited.setCharAt(column, u'=');
        edited.setCharAt(column + 1, u'=');
        edited.setCharAt(arrow, u'(');
        edited.append(u"));");

        auto& before = m_lines[startLine - 1];
        m_assertions.emplace_back(startLine - 1, before.length());
        before.append(u"assert((");
        example.checks.push_back({0, inSource(Span{statement->span().start, lineStart + valueEnd}, code)});
    }

    const SourceFile& m_source;
    std::vector<UnicodeString> m_lines;
    std::size_t m_first;
    // The line and the column of each assertion.
    std::vector<std::pair<std::size_t, int32_t>> m_assertions;
};

} // namespace

Span DocumentationExample::inSource(const Span& span, const SourceFile& source) const
{
    for (const auto& check : checks) {
        if (span.start == check.start) {
            return check.written;
        }
    }

    const SourceFile file("", program);
    const auto place = [&](int32_t offset) {
        const auto line = file.position(offset).line;
        const auto start = source.lineStart(line);
        return std::min(start + offset - file.lineStart(line), start + source.lineText(line).length());
    };

    return {place(span.start), place(span.end), span.fileId};
}

bool ikizama::core::compiler::opensExample(const std::string& line)
{
    return openingOf(line).has_value();
}

std::vector<DocumentationExample> ikizama::core::compiler::documentationExamples(const SourceFile& source,
                                                                                 const std::string& fileName)
{
    if (source.text().indexOf(u"```") < 0) {
        return {};
    }

    const auto parsed = parse(source.text());

    if (!parsed) {
        return {};
    }

    // The documented declarations in the order of the file (a comment may document several names: `var (a, b)`).
    std::map<int32_t, std::pair<const Token*, const std::vector<Span>*>> documented;

    for (const auto& [name, lines] : parsed->documentation) {
        const auto [it, added] = documented.try_emplace(lines.front().start, name, &lines);

        if (!added && name->span().start < it->second.first->span().start) {
            it->second.first = name;
        }
    }

    std::vector<DocumentationExample> result;
    std::map<std::string, int> numbers;

    for (const auto& [start, entry] : documented) {
        const auto& [name, comments] = entry;
        const auto declaration = namesAround(*parsed->statements, name->span().start) + utf8(source.text(name->span()));

        for (std::size_t i = 0; i < comments->size(); ++i) {
            // The column of the text of a comment in its line, after `//` or `///`.
            const auto textColumn = [&](const Span& comment) {
                const auto line = source.position(comment.start).line;
                const auto text = source.text(comment);
                return comment.start - source.lineStart(line) + (text.startsWith(u"///") ? 3 : 2);
            };
            const auto textOf = [&](const Span& comment) {
                const auto line = source.position(comment.start).line;
                return UnicodeString(source.lineText(line), textColumn(comment));
            };
            const auto line = utf8(textOf((*comments)[i]));

            if (!isFence(line)) {
                continue;
            }

            const auto opening = openingOf(line);
            const auto openingIndex = i;
            const auto firstLine = static_cast<std::size_t>(source.position((*comments)[i].start).line) + 1;
            std::vector<UnicodeString> lines(firstLine);

            for (++i; i < comments->size() && !isFence(utf8(textOf((*comments)[i]))); ++i) {
                auto code = source.lineText(source.position((*comments)[i].start).line);
                blank(code, 0, textColumn((*comments)[i]));
                lines.push_back(std::move(code));
            }

            if (!opening) {
                continue;
            }

            DocumentationExample example;
            example.declaration = declaration;
            example.number = ++numbers[declaration];
            example.run = opening->run;
            example.opening = (*comments)[openingIndex];
            ExampleBuilder(source, std::move(lines), firstLine).build(example, fileName);
            result.push_back(std::move(example));
        }
    }

    return result;
}

std::string ikizama::core::compiler::documentationMarkdown(const std::string& documentation)
{
    if (documentation.find(FENCE) == std::string::npos) {
        return documentation;
    }

    std::string result;
    std::istringstream lines(documentation);
    std::string line;
    bool inside = false;

    while (std::getline(lines, line)) {
        if (isFence(line)) {
            if (!inside && opensExample(line)) {
                line = line.substr(0, line.find(FENCE)) + FENCE + "ikizama";
            }

            inside = !inside;
        }

        result += (result.empty() ? "" : "\n") + line;
    }

    return result;
}
