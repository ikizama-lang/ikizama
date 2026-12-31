#include <ikizama/core/compiler/formatter.h>

#include <ikizama/core/compiler/astprinter.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/diagnostics.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/stmt.h>
#include <ikizama/core/compiler/token.h>

#include "sourceformatter.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace ikizama::core::common;

namespace ikizama::core::compiler {

namespace {

using namespace format;
using TT = Token::TokenType;

struct Scanned
{
    std::vector<std::shared_ptr<Token>> tokens;
    std::vector<Diagnostic> errors;
};

Scanned scan(const UnicodeString& source)
{
    Scanned result;
    Scanner scanner(source);
    const auto [status, info] = scanner.scanTokens();

    if (status != Scanner::StatusType::OK) {
        result.errors.push_back(info ? toDiagnostic(*info) : Diagnostic::error("", "scanner error"));
        return result;
    }

    result.tokens = *scanner.tokens();
    return result;
}

// The comments of the tokens, without the spaces at their end.
std::vector<std::string> commentTexts(const UnicodeString& source, const std::vector<std::shared_ptr<Token>>& tokens)
{
    std::vector<std::string> texts;

    for (const auto& token : tokens) {
        for (const auto& comment : token->comments()) {
            auto text = utf8(source, comment.span.start, comment.span.end);

            while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
                text.pop_back();
            }

            texts.push_back(std::move(text));
        }
    }

    return texts;
}

// The formatted text must be the same program: the same tokens, with the same values, and the same comments.
void verify(const UnicodeString& source,
            const std::vector<std::shared_ptr<Token>>& tokens,
            const std::vector<std::shared_ptr<Stmt>>& statements,
            const std::string& formatted,
            Parser::Source kind)
{
    const auto output = UnicodeString::fromUTF8(formatted);
    const auto rescanned = scan(output);

    if (!rescanned.errors.empty()) {
        throw FormatterError("the formatted text does not scan: " + rescanned.errors.front().message);
    }

    if (rescanned.tokens.size() != tokens.size()) {
        throw FormatterError("the formatted text has " + std::to_string(rescanned.tokens.size()) +
                             " tokens instead of " + std::to_string(tokens.size()));
    }

    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const auto& before = *tokens[i];
        const auto& after = *rescanned.tokens[i];

        if (before.type() != after.type() || !(before.lexeme() == after.lexeme())) {
            throw FormatterError("the formatted text changes the token at line " + std::to_string(before.line() + 1) +
                                 " (line " + std::to_string(after.line() + 1) + " of the result)");
        }
    }

    if (commentTexts(source, tokens) != commentTexts(output, rescanned.tokens)) {
        throw FormatterError("the formatted text changes the comments");
    }
#ifndef NDEBUG
    // The same tokens make the same tree; checked anyway in the debug builds.
    Parser parser(std::make_shared<std::vector<std::shared_ptr<Token>>>(rescanned.tokens), kind);

    try {
        parser.parse();
    } catch (const ParserException&) {
        throw FormatterError("the formatted text does not parse");
    }

    if (AstPrinter().print(parser.statements()) !=
        AstPrinter().print(std::make_shared<std::vector<std::shared_ptr<Stmt>>>(statements))) {
        throw FormatterError("the formatted text has another syntax tree");
    }
#else
    (void)statements;
    (void)kind;
#endif
}

// A source scanned and parsed: without errors, or they are in the diagnostics of the result.
struct Parsed
{
    UnicodeString source;
    std::vector<std::shared_ptr<Token>> tokens;
    std::vector<std::shared_ptr<Stmt>> statements;
};

std::optional<Parsed> parse(const std::string& text, Parser::Source kind, DiagnosticBag& diagnostics)
{
    Parsed parsed;
    parsed.source = UnicodeString::fromUTF8(text);
    auto scanned = scan(parsed.source);

    if (!scanned.errors.empty()) {
        for (auto& error : scanned.errors) {
            diagnostics.add(std::move(error));
        }

        return std::nullopt;
    }

    // The parser replaces some tokens (the `>>` that closes two lists of type arguments): it works on a copy.
    Parser parser(std::make_shared<std::vector<std::shared_ptr<Token>>>(scanned.tokens), kind);

    try {
        parser.parse();
    } catch (const ParserException&) {
    } catch (const InternalCompilerError& error) {
        diagnostics.add(toDiagnostic(error));
        return std::nullopt;
    }

    if (!parser.errors().empty()) {
        for (const auto& error : parser.errors()) {
            diagnostics.add(toDiagnostic(error));
        }

        return std::nullopt;
    }

    parsed.tokens = std::move(scanned.tokens);

    if (parser.statements()) {
        parsed.statements = *parser.statements();
    }

    return parsed;
}

RenderOptions renderOptionsOf(const std::string& text, const FormatOptions& options)
{
    RenderOptions result;
    result.width = options.width;
    result.indent = options.indent;
    const auto newline = text.find('\n');
    result.newline = newline != std::string::npos && newline > 0 && text[newline - 1] == '\r' ? "\r\n" : "\n";
    return result;
}

} // namespace

FormatResult formatSource(const std::string& text, const FormatOptions& options)
{
    FormatResult result;
    const auto kind = options.components ? Parser::Source::Components : Parser::Source::Program;
    const auto parsed = parse(text, kind, result.diagnostics);

    if (!parsed) {
        return result;
    }

    const auto renderOptions = renderOptionsOf(text, options);
    Formatter formatter(parsed->source, parsed->tokens);
    auto formatted = render(formatter.program(parsed->statements), renderOptions);

    if (parsed->statements.empty() && formatted == renderOptions.newline) {
        formatted.clear();
    }

    verify(parsed->source, parsed->tokens, parsed->statements, formatted, kind);
    result.text = std::move(formatted);
    return result;
}

FormatResult formatMembers(const std::string& members, int column, const FormatOptions& options)
{
    // Read as the members of an object, where `parent` is known, else of the component itself, which has declarations.
    constexpr auto kind = Parser::Source::Components;
    FormatResult result;

    for (const bool ofComponent : {false, true}) {
        const std::string before =
            ofComponent ? "component Fragment : Object {\n" : "component Fragment : Object { Object {\n";
        const std::string after = ofComponent ? "\n}\n" : "\n}}\n";
        DiagnosticBag diagnostics;
        const auto parsed = parse(before + members + after, kind, diagnostics);
        const ObjectNode* object = nullptr;
        const ComponentStmt* component = nullptr;

        if (parsed && parsed->statements.size() == 1 && parsed->statements.front()->type() == Stmt::Type::Component) {
            component = static_cast<const ComponentStmt*>(parsed->statements.front().get());
            object = component->root.get();

            if (!ofComponent) {
                const auto& objects = object->members;
                object = objects.size() == 1 && objects.front()->kind == ObjectMember::Kind::Object
                             ? static_cast<const ObjectNode*>(objects.front().get())
                             : nullptr;
            }
        }

        if (object) {
            auto renderOptions = renderOptionsOf(members, options);
            renderOptions.start = std::max(0, column);
            Formatter formatter(parsed->source, parsed->tokens);
            auto formatted = render(formatter.members(*component, *object), renderOptions);

            if (formatted == renderOptions.newline) {
                formatted.clear();
            }

            verify(parsed->source, parsed->tokens, parsed->statements, before + formatted + after, kind);
            result.diagnostics = DiagnosticBag();
            result.text = std::move(formatted);
            return result;
        }

        if (parsed) {
            // `} component Other {`: it closes what is around it.
            auto diagnostic = Diagnostic::error("E0127", "not the members of an object");
            diagnostic.primary = Label::at(Span{0, 0, 0}, "its braces do not match");
            result.diagnostics.add(std::move(diagnostic));
            return result;
        }

        result.diagnostics = DiagnosticBag();
        const auto end = UnicodeString::fromUTF8(members).length();
        const auto moved = [&](std::optional<Span>& span) {
            if (span) {
                const auto shift = static_cast<int32_t>(before.size());
                span->start = std::clamp(span->start - shift, 0, end);
                span->end = std::clamp(span->end - shift, 0, end);
            }
        };

        for (auto diagnostic : diagnostics.diagnostics()) {
            if (diagnostic.primary) {
                moved(diagnostic.primary->span);
            }

            for (auto& label : diagnostic.secondary) {
                moved(label.span);
            }

            result.diagnostics.add(std::move(diagnostic));
        }
    }

    return result;
}

} // namespace ikizama::core::compiler
