#include "items/shortcut.h"

#include "items/keynames.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace ikizama::gui {

namespace {

std::string lower(std::string_view text)
{
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return result;
}

std::string utf8(char32_t code)
{
    std::string text;

    if (code < 0x80) {
        text += char(code);
    }
    else if (code < 0x800) {
        text += char(0xC0 | (code >> 6));
        text += char(0x80 | (code & 0x3F));
    }
    else if (code < 0x10000) {
        text += char(0xE0 | (code >> 12));
        text += char(0x80 | ((code >> 6) & 0x3F));
        text += char(0x80 | (code & 0x3F));
    }
    else {
        text += char(0xF0 | (code >> 18));
        text += char(0x80 | ((code >> 12) & 0x3F));
        text += char(0x80 | ((code >> 6) & 0x3F));
        text += char(0x80 | (code & 0x3F));
    }

    return text;
}

// The first character of a UTF-8 text and its length in bytes (0 for an empty text).
std::pair<char32_t, std::size_t> firstCharacter(std::string_view text)
{
    if (text.empty()) {
        return {0, 0};
    }

    const auto first = static_cast<unsigned char>(text[0]);
    const std::size_t length = first < 0x80 ? 1 : (first < 0xe0 ? 2 : (first < 0xf0 ? 3 : 4));
    char32_t code = first < 0x80 ? first : first & (0xffu >> (length + 1));
    const std::size_t end = std::min(length, text.size());

    for (std::size_t next = 1; next < end; ++next) {
        code = (code << 6) | (static_cast<unsigned char>(text[next]) & 0x3f);
    }

    return {code, end};
}

// The key that types the character: its own code, lower case for the letters of ASCII (the codes of SDL).
Key keyOf(char32_t character)
{
    return keys::character(character >= 'A' && character <= 'Z' ? character + ('a' - 'A') : character);
}

std::optional<Key> parseKey(std::string_view text)
{
    const auto [character, length] = firstCharacter(text);

    if (length == text.size() && character > 0x20 && character != 0x7f) {
        return keyOf(character);
    }

    const std::string name = lower(text);

    for (const NamedKey& named : NamedKeys) {
        if (lower(named.name) == name) {
            return named.key;
        }
    }

    if (name == "enter" || name == "esc" || name == "del" || name == "backtab") {
        return name == "esc"       ? keys::Escape
               : name == "del"     ? keys::Delete
               : name == "backtab" ? keys::Tab
                                   : keys::Return;
    }

    if (name == "pgup" || name == "pgdown") {
        return name == "pgup" ? keys::PageUp : keys::PageDown;
    }

    for (int index = 1; index <= 12; ++index) {
        if (name == "f" + std::to_string(index)) {
            return keys::F1 + Key(index - 1);
        }
    }

    return std::nullopt;
}

KeyChord chord(Key key, Modifiers held = modifiers::None)
{
    return {key, held};
}

} // namespace

std::optional<Modifiers> parseModifiers(std::string_view text)
{
    Modifiers result = modifiers::None;

    while (!text.empty()) {
        const std::size_t plus = std::min(text.find('+'), text.size());
        const std::string name = lower(text.substr(0, plus));

        if (name == "ctrl" || name == "control") {
            result |= modifiers::Control;
        }
        else if (name == "shift") {
            result |= modifiers::Shift;
        }
        else if (name == "alt" || name == "option") {
            result |= modifiers::Alt;
        }
        else if (name == "meta" || name == "super" || name == "cmd" || name == "command" || name == "win") {
            result |= modifiers::Super;
        }
        else {
            return std::nullopt;
        }

        if (plus == text.size()) {
            break;
        }

        text.remove_prefix(plus + 1);

        if (text.empty()) {
            return std::nullopt;
        }
    }

    return result;
}

std::optional<KeyChord> parseKeyChord(std::string_view text)
{
    // The key is after the last `+` that is not the key itself (`Ctrl++`).
    KeyChord result;
    const std::size_t split = text.size() > 1 ? text.rfind('+', text.size() - 2) : std::string_view::npos;

    if (split != std::string_view::npos) {
        const auto parsed = split > 0 ? parseModifiers(text.substr(0, split)) : std::nullopt;

        if (!parsed) {
            return std::nullopt;
        }

        result.modifiers = *parsed;
        text.remove_prefix(split + 1);
    }

    // A modifier alone (`Alt`): its key, held.
    if (const auto alone = parseModifiers(text);
        alone && *alone != modifiers::None && text.find('+') == std::string_view::npos) {
        result.modifiers |= *alone;
        result.key = *alone == modifiers::Control ? keys::LeftControl
                     : *alone == modifiers::Shift ? keys::LeftShift
                     : *alone == modifiers::Alt   ? keys::LeftAlt
                                                  : keys::LeftSuper;
        return result;
    }

    const auto key = parseKey(text);

    if (!key) {
        return std::nullopt;
    }

    result.key = *key;
    return result;
}

std::optional<KeyChord> parseShortcut(std::string_view text, bool mac)
{
    // Spaces around the `+` are allowed (`Ctrl + S`); a space alone is the space bar.
    std::string compact;

    for (const char c : text) {
        if (c != ' ') {
            compact += c;
        }
    }

    std::optional<KeyChord> parsed = parseKeyChord(compact.empty() && !text.empty() ? "Space" : compact);

    // A modifier is never the key of a shortcut.
    if (!parsed || parsed->key == keys::Unknown ||
        (parsed->key >= keys::LeftControl && parsed->key <= keys::LeftSuper)) {
        return std::nullopt;
    }

    if (mac) {
        // Ctrl is the key of the commands, Meta the Control key.
        const bool control = (parsed->modifiers & modifiers::Control) != 0;
        const bool command = (parsed->modifiers & modifiers::Super) != 0;
        parsed->modifiers &= Modifiers(~(modifiers::Control | modifiers::Super));
        parsed->modifiers |= (control ? modifiers::Super : 0) | (command ? modifiers::Control : 0);
    }

    return parsed;
}

std::vector<KeyChord> standardShortcuts(StandardKey key, bool mac)
{
    using namespace modifiers;
    const Modifiers command = mac ? Super : Control;
    const auto letter = [](char c) {
        return keys::character(char32_t(c));
    };

    switch (key) {
        case StandardKey::New:
            return {chord(letter('n'), command)};
        case StandardKey::Open:
            return {chord(letter('o'), command)};
        case StandardKey::Save:
            return {chord(letter('s'), command)};
        case StandardKey::SaveAs:
            return {chord(letter('s'), command | Shift)};
        case StandardKey::Close:
            if (mac) {
                return {chord(letter('w'), command)};
            }

            return {chord(letter('w'), Control), chord(keys::F1 + 3, Control)};
        case StandardKey::Quit:
            return {chord(letter('q'), command)};
        case StandardKey::Undo:
            return {chord(letter('z'), command)};
        case StandardKey::Redo:
            if (mac) {
                return {chord(letter('z'), command | Shift)};
            }

            return {chord(letter('y'), Control), chord(letter('z'), Control | Shift)};
        case StandardKey::Cut:
            if (mac) {
                return {chord(letter('x'), command)};
            }

            return {chord(letter('x'), Control), chord(keys::Delete, Shift)};
        case StandardKey::Copy:
            if (mac) {
                return {chord(letter('c'), command)};
            }

            return {chord(letter('c'), Control), chord(keys::Insert, Control)};
        case StandardKey::Paste:
            if (mac) {
                return {chord(letter('v'), command)};
            }

            return {chord(letter('v'), Control), chord(keys::Insert, Shift)};
        case StandardKey::Delete:
            return {chord(keys::Delete)};
        case StandardKey::SelectAll:
            return {chord(letter('a'), command)};
        case StandardKey::Find:
            return {chord(letter('f'), command)};
        case StandardKey::FindNext:
            if (mac) {
                return {chord(letter('g'), command)};
            }

            return {chord(keys::F1 + 2), chord(letter('g'), Control)};
        case StandardKey::FindPrevious:
            if (mac) {
                return {chord(letter('g'), command | Shift)};
            }

            return {chord(keys::F1 + 2, Shift), chord(letter('g'), Control | Shift)};
        case StandardKey::Replace:
            return {mac ? chord(letter('f'), command | Alt) : chord(letter('h'), Control)};
        case StandardKey::Print:
            return {chord(letter('p'), command)};
        case StandardKey::Refresh:
            if (mac) {
                return {chord(letter('r'), command)};
            }

            return {chord(keys::F1 + 4), chord(letter('r'), Control)};
        case StandardKey::ZoomIn:
            return {chord(letter('+'), command), chord(letter('='), command), chord(letter('='), command | Shift)};
        case StandardKey::ZoomOut:
            return {chord(letter('-'), command)};
        case StandardKey::Preferences:
            return {chord(letter(','), command)};
        case StandardKey::Help:
            if (mac) {
                return {chord(letter('?'), command), chord(letter('/'), command | Shift)};
            }

            return {chord(keys::F1)};
        case StandardKey::FullScreen:
            return {mac ? chord(letter('f'), Super | Control) : chord(keys::F1 + 10)};
        case StandardKey::Bold:
            return {chord(letter('b'), command)};
        case StandardKey::Italic:
            return {chord(letter('i'), command)};
        case StandardKey::Underline:
            return {chord(letter('u'), command)};
        case StandardKey::Back:
            return {mac ? chord(letter('['), command) : chord(keys::Left, Alt)};
        case StandardKey::Forward:
            return {mac ? chord(letter(']'), command) : chord(keys::Right, Alt)};
    }

    return {chord(keys::Unknown)};
}

std::string keyName(Key key)
{
    for (const NamedKey& named : NamedKeys) {
        if (named.key == key) {
            return named.name;
        }
    }

    if (key >= keys::F1 && key < keys::F1 + 12) {
        return "F" + std::to_string(key - keys::F1 + 1);
    }

    if (key > 0x20 && key < 0x110000 && key != 0x7f) {
        const char32_t character = key >= 'a' && key <= 'z' ? char32_t(key - 'a' + 'A') : char32_t(key);
        return utf8(character);
    }

    return {};
}

std::string shortcutText(const KeyChord& chord, bool mac)
{
    std::string name = keyName(chord.key);

    if (mac) {
        // The symbols of the keys that have one, as the menus of macOS show them.
        static constexpr std::array<std::pair<Key, const char*>, 15> Symbols{{
            {keys::Backspace, "⌫"},
            {keys::Delete, "⌦"},
            {keys::Return, "↩"},
            {keys::KeypadEnter, "⌤"},
            {keys::Escape, "⎋"},
            {keys::Tab, "⇥"},
            {keys::Left, "←"},
            {keys::Right, "→"},
            {keys::Up, "↑"},
            {keys::Down, "↓"},
            {keys::Home, "↖"},
            {keys::End, "↘"},
            {keys::PageUp, "⇞"},
            {keys::PageDown, "⇟"},
            {keys::Space, "Space"},
        }};

        for (const auto& [key, symbol] : Symbols) {
            if (key == chord.key) {
                name = symbol;
            }
        }

        std::string text;

        if ((chord.modifiers & modifiers::Control) != 0) {
            text += "⌃";
        }

        if ((chord.modifiers & modifiers::Alt) != 0) {
            text += "⌥";
        }

        if ((chord.modifiers & modifiers::Shift) != 0) {
            text += "⇧";
        }

        if ((chord.modifiers & modifiers::Super) != 0) {
            text += "⌘";
        }

        return text + name;
    }

    std::string text;
    const auto add = [&text](const char* modifier) {
        text += modifier;
        text += '+';
    };

    if ((chord.modifiers & modifiers::Control) != 0) {
        add("Ctrl");
    }

    if ((chord.modifiers & modifiers::Alt) != 0) {
        add("Alt");
    }

    if ((chord.modifiers & modifiers::Shift) != 0) {
        add("Shift");
    }

    if ((chord.modifiers & modifiers::Super) != 0) {
        add("Meta");
    }

    return text + name;
}

Key latinKey(Key key, std::uint32_t scancode)
{
    // SDL_SCANCODE_A to SDL_SCANCODE_Z.
    constexpr std::uint32_t ScancodeA = 4;
    constexpr std::uint32_t Letters = 26;

    if (key > 0x7f && key < 0x40000000 && scancode >= ScancodeA && scancode < ScancodeA + Letters) {
        return keys::character(U'a') + (scancode - ScancodeA);
    }

    return key;
}

bool matchesChord(const KeyChord& chord, const KeyEvent& event)
{
    if (chord.key == keys::Unknown || chord.modifiers != event.modifiers) {
        return false;
    }

    return chord.key == event.key || chord.key == latinKey(event.key, event.scancode);
}

Mnemonic parseMnemonic(std::string_view text)
{
    Mnemonic result;
    result.text.reserve(text.size());

    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] != '&' || index + 1 == text.size()) {
            result.text += text[index];
            continue;
        }

        ++index;

        if (text[index] == '&') {
            result.text += '&';
            continue;
        }

        if (!result.position) {
            const auto [character, length] = firstCharacter(text.substr(index));

            if (character > 0x20) {
                result.position = result.text.size();
                result.key = keyOf(character);
            }
        }

        result.text += text[index];
    }

    return result;
}

} // namespace ikizama::gui
