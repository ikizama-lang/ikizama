// The formatter (sourceformatter.h): the declarations: variables, functions, classes, enums.
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/stmt.h>

#include "sourceformatter.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

using namespace ikizama::core::common;

namespace ikizama::core::compiler::format {

namespace {

// Statements whose value hugs the `=` (or `return`): they break inside, not before.
bool hugs(const Expr& expr)
{
    switch (expr.type()) {
        case Expr::Type::BINARY:
        case Expr::Type::LOGICAL:
        case Expr::Type::IF:
        case Expr::Type::IS:
        case Expr::Type::ASSIGNMENT:
        case Expr::Type::DESTRUCTURE:
            return false;
        default:
            return true;
    }
}

} // namespace

Doc Formatter::variable(const VarDeclarationStmt& stmt)
{
    std::vector<Doc> parts{glueUntil({TT::COLON, TT::EQUAL, TT::SEMICOLON}, Context::Code)};

    if (at(TT::COLON)) {
        parts.push_back(typeAnnotation());
    }

    if (typeTookEquals() && stmt.expr()) {
        parts.push_back(assigned(*stmt.expr()));
    }
    else if (at(TT::EQUAL) && stmt.expr()) {
        parts.push_back(text(" "));
        parts.push_back(takeAny());
        parts.push_back(assigned(*stmt.expr()));
    }

    parts.push_back(take(TT::SEMICOLON));
    return concat(std::move(parts));
}

Doc Formatter::typeAnnotation()
{
    auto colon = take(TT::COLON);
    auto type = glueUntil({TT::EQUAL, TT::SEMICOLON, TT::COMMA, TT::RIGHT_PAREN, TT::LEFT_BRACE, TT::EQUAL_GREATER},
                          Context::Type);
    return concat({text(" "), colon, text(" "), type});
}

Doc Formatter::assigned(const Expr& expr)
{
    if (hugs(expr)) {
        return concat({text(" "), expression(expr)});
    }

    auto value = expression(expr, false);

    if (value->breaks) {
        // Broken anyway (a comment inside): it starts on the line.
        return concat({text(" "), indent(value)});
    }

    return group(indent(concat({line(), value})));
}

Doc Formatter::function(const FunDeclarationStmt& stmt)
{
    // The modifiers of a method (`public`, `override`, `static`, `abstract`).
    std::vector<Doc> parts{spaced(glueUntil({TT::FUN}, Context::Code))};
    parts.push_back(take(TT::FUN));
    parts.push_back(text(" "));
    parts.push_back(glueUntil({TT::LEFT_PAREN}, Context::Type));
    parts.push_back(parameters(stmt));

    if (at(TT::COLON)) {
        parts.push_back(typeAnnotation());
    }

    if (stmt.body()) {
        parts.push_back(text(" "));
        parts.push_back(block(*stmt.body()));
    }
    else {
        parts.push_back(take(TT::SEMICOLON));
    }

    return concat(std::move(parts));
}

Doc Formatter::parameters(const FunDeclarationStmt& stmt)
{
    const auto& defaults = stmt.defaults();
    const auto count = stmt.parameters() ? stmt.parameters()->size() : 0;
    return list(TT::LEFT_PAREN, TT::RIGHT_PAREN, count, [&](std::size_t i) {
        std::vector<Doc> parts{take(TT::IDENTIFIER)};

        if (at(TT::COLON)) {
            parts.push_back(typeAnnotation());
        }

        const bool equals = typeTookEquals();

        if (equals || at(TT::EQUAL)) {
            if (i >= defaults.size() || !defaults[i]) {
                fail("found a default value that the tree does not have");
            }

            if (!equals) {
                parts.push_back(text(" "));
                parts.push_back(takeAny());
            }

            parts.push_back(text(" "));
            parts.push_back(expression(*defaults[i]));
        }

        return concat(std::move(parts));
    });
}

Doc Formatter::list(TT open, TT close, std::size_t count, const std::function<Doc(std::size_t)>& item)
{
    auto opening = take(open);
    std::vector<Doc> items{softLine()};
    bool trailingComma = false;

    for (std::size_t i = 0; i < count; ++i) {
        items.push_back(item(i));

        if (at(TT::COMMA)) {
            items.push_back(takeAny());

            if (i + 1 < count) {
                items.push_back(line());
            }
            else {
                trailingComma = true;
            }
        }
        else if (i + 1 < count) {
            fail("expected `,` between two items");
        }
    }

    items.push_back(leadingComments(m_next, true));

    if (!at(close)) {
        fail("expected the closing bracket of a list");
    }

    if (count == 0) {
        return concat({opening, concat(std::vector<Doc>(items.begin() + 1, items.end())), take(close)});
    }

    return bracketed(concat({opening, indent(concat(std::move(items))), softLine(), take(close)}), trailingComma);
}

Doc Formatter::bracketed(Doc content, bool trailingComma)
{
    const bool forced = trailingComma || content->breaks;
    return barrier(group(std::move(content), forced));
}

Doc Formatter::classDeclaration(const ClassStmt& stmt)
{
    auto head = glueUntil({TT::LEFT_BRACE}, Context::Type);
    // The fields and the methods, in the order of the source.
    struct Member
    {
        int32_t position;
        const ClassStmt::Field* field;
        const FunDeclarationStmt* method;
    };
    std::vector<Member> members;

    for (const auto& field : stmt.fields()) {
        members.push_back({field.name->span().start, &field, nullptr});
    }

    for (const auto& method : stmt.methods()) {
        members.push_back({method->name()->span().start, nullptr, method.get()});
    }

    std::sort(members.begin(), members.end(), [](const Member& a, const Member& b) { return a.position < b.position; });
    auto items = [&]() {
        std::vector<Doc> parts;

        for (std::size_t i = 0; i < members.size(); ++i) {
            if (i > 0) {
                parts.push_back(hardLine(blankBeforeNext()));
            }

            if (members[i].method) {
                parts.push_back(statement(*members[i].method));
            }
            else {
                parts.push_back(field(*members[i].field));
            }
        }

        return concat(std::move(parts));
    };
    return concat({head, text(" "), braced(items, members.empty())});
}

Doc Formatter::field(const ClassStmt::Field& field)
{
    std::vector<Doc> parts{attributes(field.attributes)};

    if (field.declaration) {
        parts.push_back(spaced(glueUntil({TT::VAR, TT::CONST}, Context::Code)));
        parts.push_back(variable(*field.declaration));
        return concat(std::move(parts));
    }

    parts.push_back(fieldWithValue(field.initializer));
    return concat(std::move(parts));
}

Doc Formatter::fieldWithValue(const std::shared_ptr<Expr>& value)
{
    std::vector<Doc> parts{glueUntil({TT::COLON, TT::EQUAL, TT::SEMICOLON}, Context::Code)};

    if (at(TT::COLON)) {
        parts.push_back(typeAnnotation());
    }

    const bool equals = typeTookEquals();

    if (equals || at(TT::EQUAL)) {
        if (!value) {
            fail("found the value of a field that the tree does not have");
        }

        if (!equals) {
            parts.push_back(text(" "));
            parts.push_back(takeAny());
        }

        parts.push_back(assigned(*value));
    }

    parts.push_back(take(TT::SEMICOLON));
    return concat(std::move(parts));
}

Doc Formatter::enumDeclaration(const EnumStmt& stmt)
{
    auto head = glueUntil({TT::LEFT_BRACE}, Context::Type);
    const auto& members = stmt.members();
    auto open = take(TT::LEFT_BRACE);
    std::vector<Doc> items{line()};

    for (std::size_t i = 0; i < members.size(); ++i) {
        if (i > 0) {
            const auto blank = blankBeforeNext();
            items.push_back(blank ? hardLine(true) : line());
        }

        items.push_back(attributes(members[i].attributes, true));
        items.push_back(take(TT::IDENTIFIER));

        if (at(TT::EQUAL)) {
            items.push_back(text(" "));
            items.push_back(takeAny());
            items.push_back(text(" "));
            items.push_back(glueUntil({TT::COMMA, TT::RIGHT_BRACE}, Context::Code));
        }
        else if (at(TT::LEFT_BRACE)) {
            items.push_back(text(" "));
            items.push_back(glueUntil({TT::COMMA, TT::RIGHT_BRACE}, Context::Type));
        }
        else {
            items.push_back(glueUntil({TT::COMMA, TT::RIGHT_BRACE}, Context::Type));
        }

        items.push_back(takeIf(TT::COMMA));
    }

    const bool trailingComma = !members.empty() && m_lastType == TT::COMMA;
    items.push_back(leadingComments(m_next, true));

    if (members.empty() && !items.back()) {
        return concat({head, text(" "), open, take(TT::RIGHT_BRACE)});
    }

    auto close = take(TT::RIGHT_BRACE);
    return concat(
        {head, text(" "), bracketed(concat({open, indent(concat(std::move(items))), line(), close}), trailingComma)});
}

} // namespace ikizama::core::compiler::format
