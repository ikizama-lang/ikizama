// T84 (see foreignparser.cpp): the types as other languages write them.
#include <ikizama/core/compiler/foreign.h>
#include <ikizama/core/compiler/parser.h>

#include "foreignsupport.h"

#include <algorithm>
#include <array>
#include <cctype>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;
using namespace ikizama::core::compiler::foreign;

// A type as another language writes it, `List<Integer>`, `int[]`, `geo::Point`: its Ikizama form and the offset after it.
std::optional<Parser::ForeignType> Parser::foreignTypeAt(int32_t offset) const
{
    int splitClosings = 0;
    return foreignTypeAt(offset, 0, splitClosings);
}

std::optional<Parser::ForeignType> Parser::foreignTypeAt(int32_t offset, int depth, int& splitClosings) const
{
    ForeignType result;

    if (depth > 8) {
        return std::nullopt;
    }

    if (const auto* keyword = typeKeyword(tokenAt(offset)->type())) {
        result.text = keyword;
        result.known = true;
        ++offset;
    }
    else if (tokenAt(offset)->type() == TT::IDENTIFIER) {
        result.text = wordAt(offset++);
        const auto translated = foreign::type(result.text);
        static constexpr std::array<const char*, 7> BUILT_IN{"list", "map", "set", "deque", "heap", "error", "bytes"};
        result.known = translated || std::isupper(static_cast<unsigned char>(result.text.front())) ||
                       std::find(BUILT_IN.begin(), BUILT_IN.end(), result.text) != BUILT_IN.end();

        if (translated && !translated->replacement.empty()) {
            result.text = translated->replacement;
        }

        while (tokenAt(offset)->type() == TT::COLON_COLON && tokenAt(offset + 1)->type() == TT::IDENTIFIER) {
            result.text += "::" + wordAt(offset + 1);
            result.known = true;
            offset += 2;
        }

        if (tokenAt(offset)->type() == TT::LESS) {
            result.text += "<";

            do {
                const auto argument = foreignTypeAt(offset + 1, depth + 1, splitClosings);

                if (!argument) {
                    return std::nullopt;
                }

                result.text += (result.text.back() == '<' ? "" : ", ") + argument->text;
                offset = argument->end;
            } while (splitClosings == 0 && tokenAt(offset)->type() == TT::COMMA);

            if (splitClosings > 0) {
                --splitClosings;
            }
            else if (tokenAt(offset)->type() == TT::GREATER) {
                ++offset;
            }
            else if (tokenAt(offset)->type() == TT::GREATER_GREATER) {
                ++offset;
                ++splitClosings;
            }
            else {
                return std::nullopt;
            }

            result.text += ">";
        }
    }
    else {
        return std::nullopt;
    }

    while (splitClosings == 0) {
        if (tokenAt(offset)->type() == TT::LEFT_SQUARE && tokenAt(offset + 1)->type() == TT::RIGHT_SQUARE) {
            result.text = "list<" + result.text + ">";
            offset += 2;
        }
        else if (tokenAt(offset)->type() == TT::QUESTION) {
            result.text += "?";
            ++offset;
        }
        else {
            break;
        }
    }

    result.end = offset;
    return result;
}

// `int[]`, `[int]`, `(x: int) => int` in the place of a type.
bool Parser::foreignListType(Type& type)
{
    if (!check(TT::LEFT_SQUARE)) {
        return false;
    }

    const auto open = advance();

    if (check(TT::RIGHT_SQUARE)) {
        // `[]int`.
        const auto close = advance();
        auto element = parseTypeAtom();
        const auto written = "list<" + element.toString() + ">";
        auto diagnostic = make(TYPE,
                               "the type of a list is " + quoted(written),
                               open->span().to(previous()->span()),
                               "a type of another language");
        diagnostic.fixes.push_back(
            Fix{"write " + quoted(written),
                {replace(open->span().to(close->span()), "list<"), replace(endOf(previous()->span()), ">")},
                Safety::Safe});
        reportForeign(std::move(diagnostic), open);
        type = Type::sequence(VariableType::List, element);
        return true;
    }

    auto element = parseTypeSignature();

    if (check(TT::COLON)) {
        // `[string: int]`.
        const auto colon = advance();
        auto value = parseTypeSignature();
        const auto close = expect(TT::RIGHT_SQUARE, "to close the type", open);
        const auto written = "map<" + element.toString() + ", " + value.toString() + ">";
        auto diagnostic = make(TYPE,
                               "the type of a map is " + quoted(written),
                               open->span().to(close->span()),
                               "a type of another language");
        diagnostic.fixes.push_back(
            Fix{"write " + quoted(written),
                {replace(open->span(), "map<"), replace(colon->span(), ","), replace(close->span(), ">")},
                Safety::Safe});
        reportForeign(std::move(diagnostic), open);
        type = Type::map(element, value);
        return true;
    }

    const auto close = expect(TT::RIGHT_SQUARE, "to close the type", open);
    const auto written = "list<" + element.toString() + ">";
    auto diagnostic = make(
        TYPE, "the type of a list is " + quoted(written), open->span().to(close->span()), "a type of another language");
    diagnostic.fixes.push_back(
        Fix{"write " + quoted(written), {replace(open->span(), "list<"), replace(close->span(), ">")}, Safety::Safe});
    reportForeign(std::move(diagnostic), open);
    type = Type::sequence(VariableType::List, element);
    return true;
}

void Parser::foreignListSuffix(Type& type, const std::shared_ptr<Token>& first)
{
    while (check(TT::LEFT_SQUARE) && tokenAt(1)->type() == TT::RIGHT_SQUARE) {
        const auto open = advance();
        const auto close = advance();
        const auto written = "list<" + type.toString() + ">";
        auto diagnostic = make(TYPE,
                               "the type of a list is " + quoted(written),
                               first->span().to(close->span()),
                               "a type of another language");
        diagnostic.fixes.push_back(
            Fix{"write " + quoted(written),
                {replace(startOf(first->span()), "list<"), replace(open->span().to(close->span()), ">")},
                Safety::Safe});
        reportForeign(std::move(diagnostic), open);
        type = Type::sequence(VariableType::List, type);
    }
}

// `list[int]`, `dict[str, int]`: the brackets become `<` and `>`; `map[string]int` is read here.
bool Parser::foreignTypeArguments(const std::shared_ptr<Token>& name, Type& type)
{
    const auto close = check(TT::LEFT_SQUARE) && adjacentAt(0) ? closingAt(0) : -1;

    if (close < 2 || tokenAt(1)->type() == TT::NUMBER) {
        return false;
    }

    const auto open = peek();

    if (name->lexeme().toString() == "map" && tokenAt(close + 1)->type() != TT::COMMA && adjacentAt(close + 1) &&
        tokenAt(2)->type() != TT::COMMA) {
        const auto end = tokenAt(close + 1)->type();

        if (end != TT::RIGHT_PAREN && end != TT::RIGHT_SQUARE && end != TT::RIGHT_BRACE && end != TT::SEMICOLON &&
            end != TT::GREATER && end != TT::QUESTION) {
            std::ignore = advance();
            auto key = parseTypeSignature();
            const auto closing = expect(TT::RIGHT_SQUARE, "to close the type", open);
            auto value = parseTypeAtom();
            const auto written = "map<" + key.toString() + ", " + value.toString() + ">";
            auto diagnostic = make(TYPE,
                                   "the type of a map is " + quoted(written),
                                   name->span().to(previous()->span()),
                                   "a type of another language");
            diagnostic.fixes.push_back(Fix{
                "write " + quoted(written),
                {replace(open->span(), "<"), replace(closing->span(), ", "), replace(endOf(previous()->span()), ">")},
                Safety::Safe});
            reportForeign(std::move(diagnostic), open);
            type = Type::map(key, value);
            return true;
        }
    }

    auto diagnostic = make(TYPE,
                           "the types inside a type are written between `<` and `>`: `list<int>`",
                           open->span().to(tokenAt(close)->span()),
                           "a type of another language");
    diagnostic.fixes.push_back(
        Fix{"change to `<` and `>`", {replace(open->span(), "<"), replace(tokenAt(close)->span(), ">")}, Safety::Safe});
    reportForeign(std::move(diagnostic), open);

    const auto change = [this](int32_t offset, TT type) {
        const auto token = tokenAt(offset);
        (*m_tokens)[static_cast<std::size_t>(m_current + offset)] = std::make_shared<Token>(
            type, token->line(), token->column(), token->span().start, Variant(), token->span());
    };
    change(close, TT::GREATER);
    change(0, TT::LESS);
    return false;
}

// `&str`, `&mut Point`, `*Node`.
void Parser::referenceType()
{
    while (check(TT::AMPERSAND) || check(TT::STAR)) {
        const auto first = advance();

        if (wordAt(0) == "mut" && tokenAt(1)->type() == TT::IDENTIFIER) {
            std::ignore = advance();
        }

        auto diagnostic = make(TYPE,
                               "there are no types of references: lists, maps and instances are passed as they are",
                               first->span(),
                               "not needed");
        diagnostic.fixes.push_back(
            Fix{"remove it",
                {replace(Span{first->span().start, peek()->span().start, first->span().fileId}, "")},
                Safety::Safe});
        reportForeign(std::move(diagnostic), first);
    }
}

// `fn(int) -> int`.
void Parser::foreignFunctionType()
{
    const bool keyword = check(TT::FUN);

    if (tokenAt(1)->type() != TT::LEFT_PAREN || !adjacentAt(1) ||
        (!keyword && !isWordAt(0, "fn") && !isWordAt(0, "Fn") && !isWordAt(0, "func"))) {
        return;
    }

    const auto word = advance();
    auto diagnostic = make(TYPE,
                           "the type of a function has only its parameters and its result: `(int) -> bool`",
                           word->span(),
                           "not needed");
    diagnostic.fixes.push_back(Fix{"remove it", {replace(word->span(), "")}, Safety::Safe});
    reportForeign(std::move(diagnostic), word);
}

// `(x: int) -> int`.
void Parser::namedTypeParameter()
{
    if (!check(TT::IDENTIFIER) || tokenAt(1)->type() != TT::COLON) {
        return;
    }

    const auto name = advance();
    const auto colon = advance();
    auto diagnostic = make(TYPE,
                           "the parameters of a function type have no names: `(int) -> bool`",
                           name->span().to(colon->span()),
                           "a name");
    diagnostic.fixes.push_back(Fix{"remove the name",
                                   {replace(Span{name->span().start, peek()->span().start, name->span().fileId}, "")},
                                   Safety::Safe});
    reportForeign(std::move(diagnostic), name);
}

bool Parser::foreignFunctionArrow()
{
    // `x is (int) => ...` in the guard of an arm is a type and the arrow of the arm.
    if (!check(TT::EQUAL_GREATER) || m_inArmHead) {
        return false;
    }

    const auto arrow = advance();
    auto diagnostic =
        make(TYPE, "the type of a function is written with `->`: `(int) -> bool`", arrow->span(), "write `->`");
    diagnostic.fixes.push_back(Fix::replace("change to `->`", arrow->span(), "=>", "->", Safety::Safe));
    reportForeign(std::move(diagnostic), arrow);
    return true;
}
