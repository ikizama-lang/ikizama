// T82: the patterns of `path::matches` and `fs::glob` (paths.h).

#include "paths.h"
#include "support.h"

#include <algorithm>
#include <cstdint>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

// The characters of a name; a byte that is not UTF-8 (a file of Linux can have any) is a character by itself, outside of
// Unicode.
std::u32string charactersOf(std::string_view text)
{
    std::u32string result;

    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<std::uint8_t>(text[i]);
        const std::size_t length = first < 0x80 ? 1 : first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : first >= 0xC0 ? 2 : 0;
        char32_t c = length == 1 ? first : length == 0 ? 0 : first & (0x7Fu >> length);
        bool valid = length > 0 && i + length <= text.size();

        for (std::size_t j = 1; valid && j < length; ++j) {
            const auto byte = static_cast<std::uint8_t>(text[i + j]);
            valid = (byte & 0xC0) == 0x80;
            c = (c << 6) | (byte & 0x3Fu);
        }

        result += valid ? c : char32_t{0x110000} + first;
        i += valid ? length : 1;
    }

    return result;
}

} // namespace

bool ikizama::core::stdlib::support::isPlainElement(std::string_view element)
{
    return element.find_first_of("*?[") == std::string_view::npos;
}

PathPattern::PathPattern(const std::string& function, const std::vector<std::string_view>& elements)
{
    for (const auto text : elements) {
        if (text == ".") {
            continue;
        }

        Element element;
        element.text = std::string(text);
        element.anyDepth = text == "**";
        const auto characters = charactersOf(text);

        for (std::size_t i = 0; i < characters.size(); ++i) {
            Token token;

            if (characters[i] == U'*') {
                token.kind = Token::Kind::Many;
            }
            else if (characters[i] == U'?') {
                token.kind = Token::Kind::Any;
            }
            else if (characters[i] == U'[') {
                token.kind = Token::Kind::Set;
                auto j = i + 1;

                if (j < characters.size() && characters[j] == U'!') {
                    token.negated = true;
                    ++j;
                }

                // A `]` right after the start is one of the characters.
                const auto first = j;

                while (j < characters.size() && (characters[j] != U']' || j == first)) {
                    const auto low = characters[j];
                    auto high = low;

                    if (j + 2 < characters.size() && characters[j + 1] == U'-' && characters[j + 2] != U']') {
                        high = characters[j + 2];
                        j += 2;
                    }

                    if (high < low) {
                        invalidArgument(function + ": a range of the pattern " + quote(element.text) +
                                        " ends before its start");
                    }

                    token.ranges.emplace_back(low, high);
                    ++j;
                }

                if (j >= characters.size()) {
                    invalidArgument(function + ": a `[` of the pattern " + quote(element.text) +
                                    " is never closed (`[[]` is the character)");
                }

                i = j;
            }
            else {
                token.character = characters[i];
            }

            element.tokens.push_back(std::move(token));
        }

        m_elements.push_back(std::move(element));
    }
}

void PathPattern::add(States& states, std::size_t state) const
{
    if (std::find(states.begin(), states.end(), state) != states.end()) {
        return;
    }

    states.push_back(state);

    // `**` can stand for no element, but at the end.
    if (state + 1 < m_elements.size() && m_elements[state].anyDepth) {
        add(states, state + 1);
    }
}

PathPattern::States PathPattern::start() const
{
    States states;
    add(states, 0);
    return states;
}

PathPattern::States PathPattern::next(const States& states, std::string_view name) const
{
    States result;
    const auto characters = charactersOf(name);

    for (const auto state : states) {
        if (state >= m_elements.size()) {
            continue;
        }

        const auto& element = m_elements[state];

        // The folder above is only itself.
        if (name == "..") {
            if (element.text == name) {
                add(result, state + 1);
            }
        }
        else if (element.anyDepth) {
            add(result, state);

            if (state + 1 == m_elements.size()) {
                add(result, state + 1);
            }
        }
        else if (matches(element.tokens, characters)) {
            add(result, state + 1);
        }
    }

    return result;
}

bool PathPattern::matched(const States& states) const
{
    return std::find(states.begin(), states.end(), m_elements.size()) != states.end();
}

bool PathPattern::goesOn(const States& states) const
{
    return std::any_of(states.begin(), states.end(), [this](std::size_t state) { return state < m_elements.size(); });
}

bool PathPattern::matches(const std::vector<Token>& tokens, std::u32string_view name)
{
    const auto one = [](const Token& token, char32_t c) {
        switch (token.kind) {
            case Token::Kind::Character:
                return token.character == c;
            case Token::Kind::Set:
                return std::any_of(token.ranges.begin(), token.ranges.end(), [c](const auto& range) {
                           return c >= range.first && c <= range.second;
                       }) != token.negated;
            default:
                return true;
        }
    };
    // The last `*` met takes one more character whenever what follows it does not match.
    constexpr auto NONE_YET = static_cast<std::size_t>(-1);
    std::size_t token = 0;
    std::size_t character = 0;
    std::size_t many = NONE_YET;
    std::size_t resume = 0;

    while (character < name.size()) {
        if (token < tokens.size() && tokens[token].kind == Token::Kind::Many) {
            many = token++;
            resume = character;
        }
        else if (token < tokens.size() && one(tokens[token], name[character])) {
            ++token;
            ++character;
        }
        else if (many != NONE_YET) {
            token = many + 1;
            character = ++resume;
        }
        else {
            return false;
        }
    }

    while (token < tokens.size() && tokens[token].kind == Token::Kind::Many) {
        ++token;
    }

    return token == tokens.size();
}
