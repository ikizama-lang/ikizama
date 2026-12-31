#include "text/textmask.h"

#include <unicode/uchar.h>
#include <unicode/utf8.h>

#include <cstdint>
#include <vector>

namespace ikizama::gui {

namespace {

// A place of the mask, or a sign.
struct Place
{
    UChar32 character = 0;
    bool literal = false;
};

struct Character
{
    UChar32 value = 0;
    std::size_t start = 0;
    std::size_t end = 0;
};

std::vector<Character> charactersOf(std::string_view text)
{
    std::vector<Character> characters;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    const auto length = std::int32_t(text.size());

    for (std::int32_t at = 0; at < length;) {
        const std::int32_t start = at;
        UChar32 c = 0;
        U8_NEXT(bytes, at, length, c);
        characters.push_back({c < 0 ? 0xfffd : c, std::size_t(start), std::size_t(at)});
    }

    return characters;
}

std::vector<Place> placesOf(std::string_view mask)
{
    std::vector<Place> places;
    bool escaped = false;

    for (const Character& character : charactersOf(mask)) {
        const UChar32 c = character.value;

        if (!escaped && c == '\\') {
            escaped = true;
            continue;
        }

        places.push_back({c, escaped || (c != '#' && c != 'A' && c != 'N' && c != '*')});
        escaped = false;
    }

    return places;
}

bool takes(const Place& place, UChar32 c)
{
    switch (place.character) {
        case '#':
            return u_isdigit(c) != 0;
        case 'A':
            return u_isalpha(c) != 0;
        case 'N':
            return u_isalnum(c) != 0;
        default:
            return true;
    }
}

void append(std::string& text, UChar32 c)
{
    char bytes[U8_MAX_LENGTH];
    std::int32_t length = 0;
    U8_APPEND_UNSAFE(reinterpret_cast<std::uint8_t*>(bytes), length, c);
    text.append(bytes, std::size_t(length));
}

} // namespace

MaskedText applyMask(std::string_view mask, std::string_view text, std::size_t caret, bool adding)
{
    const std::vector<Place> places = placesOf(mask);
    const std::vector<Character> characters = charactersOf(text);
    MaskedText result;
    // The signs passed over, written only when a character (or the caret that goes on) comes after them.
    std::string pending;
    std::size_t place = 0;
    const auto skipSigns = [&] {
        while (place < places.size() && places[place].literal) {
            append(pending, places[place].character);
            ++place;
        }
    };

    for (const Character& character : characters) {
        const bool beforeCaret = character.start < caret;

        // The sign itself, written already or typed.
        if (place < places.size() && places[place].literal && places[place].character == character.value) {
            result.text += pending;
            pending.clear();
            append(result.text, character.value);
            ++place;
        }
        else {
            skipSigns();

            if (place >= places.size()) {
                break;
            }

            if (!takes(places[place], character.value)) {
                continue;
            }

            result.text += pending;
            pending.clear();
            append(result.text, character.value);
            ++place;
        }

        if (beforeCaret) {
            result.caret = result.text.size();
        }
    }

    if (adding && !result.text.empty()) {
        // The signs after the last character, so that the next one is typed right after them.
        const bool atEnd = result.caret == result.text.size();
        skipSigns();
        result.text += pending;

        if (atEnd) {
            result.caret = result.text.size();
        }
    }

    return result;
}

bool maskComplete(std::string_view mask, std::string_view text)
{
    const std::vector<Place> places = placesOf(mask);
    const std::vector<Character> characters = charactersOf(text);

    if (characters.size() != places.size()) {
        return false;
    }

    for (std::size_t index = 0; index < places.size(); ++index) {
        const bool fits = places[index].literal ? places[index].character == characters[index].value
                                                : takes(places[index], characters[index].value);
        if (!fits) {
            return false;
        }
    }

    return true;
}

} // namespace ikizama::gui
