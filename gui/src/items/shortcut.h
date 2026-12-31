#pragma once

// U25: the keys of the shortcuts (docs/menus.md): a key with the modifiers held (KeyChord), written as a text (`Ctrl+S`,
// `Ctrl+Shift+Z`, `F5`) or as one of the standard keys of the platforms (StandardKey::Copy).
//
// Two ways to read a text. The tests (`ui::test::pressKey("Ctrl+S")`) name the keys pressed: Ctrl is Control everywhere.
// A shortcut of an action names a command of the platform: Ctrl is the key of the commands, Command on macOS, where Meta is
// then Control (as Qt does), so that one text gives `Ctrl+S` on Windows and Linux and `⌘S` on macOS.
#include "items/input.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

struct KeyChord
{
    Key key = keys::Unknown;
    Modifiers modifiers = modifiers::None;

    friend bool operator==(const KeyChord&, const KeyChord&) = default;
};

// `Return`, `a`, `Ctrl+Shift+S`, `F5`, `Ctrl++`, the keys named as they are pressed (U25: `Alt` alone is the key Alt,
// held); nullopt when it is not one.
[[nodiscard]] std::optional<KeyChord> parseKeyChord(std::string_view text);
// `Ctrl`, `Ctrl+Shift`; empty: none.
[[nodiscard]] std::optional<Modifiers> parseModifiers(std::string_view text);

// The text of a shortcut for the platform (mac: Ctrl is Command, Meta is Control); nullopt when it is not one.
[[nodiscard]] std::optional<KeyChord> parseShortcut(std::string_view text, bool mac);

// The commands that every application has, with the keys of each platform.
enum class StandardKey : std::uint8_t {
    New,
    Open,
    Save,
    SaveAs,
    Close,
    Quit,
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    Delete,
    SelectAll,
    Find,
    FindNext,
    FindPrevious,
    Replace,
    Print,
    Refresh,
    ZoomIn,
    ZoomOut,
    Preferences,
    Help,
    FullScreen,
    Bold,
    Italic,
    Underline,
    Back,
    Forward,
};

inline constexpr std::array StandardKeyNames{
    "New",     "Open",   "Save",      "SaveAs", "Close",     "Quit",        "Undo",     "Redo",
    "Cut",     "Copy",   "Paste",     "Delete", "SelectAll", "Find",        "FindNext", "FindPrevious",
    "Replace", "Print",  "Refresh",   "ZoomIn", "ZoomOut",   "Preferences", "Help",     "FullScreen",
    "Bold",    "Italic", "Underline", "Back",   "Forward",
};
static_assert(StandardKeyNames.size() == std::size_t(StandardKey::Forward) + 1);

// The keys of a standard command on the platform, the one shown first; never empty.
[[nodiscard]] std::vector<KeyChord> standardShortcuts(StandardKey key, bool mac);

// How a menu shows the shortcut: `Ctrl+Shift+S` (the modifiers in the order Ctrl, Alt, Shift, Meta); on macOS with the
// symbols of the system, in its order: `⇧⌘S`.
[[nodiscard]] std::string shortcutText(const KeyChord& chord, bool mac);
// The name of a key alone: `S`, `F5`, `Delete`, `+`; empty for one without a name.
[[nodiscard]] std::string keyName(Key key);

// The key pressed is the one of the chord, with the same modifiers held. The letters of a keyboard of another script (a
// Russian one) are the ones in their place on the American keyboard, by the physical key: Ctrl+S is where S is.
[[nodiscard]] bool matchesChord(const KeyChord& chord, const KeyEvent& event);
// The letter of the American keyboard where the key is (by the scancode), or the key itself.
[[nodiscard]] Key latinKey(Key key, std::uint32_t scancode);

// U25: the mnemonic of a text of a menu (`&File`: Alt+F, F underlined): the text without the marks (`&&` is an `&`), and
// where the character marked is in it, in bytes; nullopt when none is.
struct Mnemonic
{
    std::string text;
    std::optional<std::size_t> position;
    // The key of the character marked (lower case), keys::Unknown for none.
    Key key = keys::Unknown;
};
[[nodiscard]] Mnemonic parseMnemonic(std::string_view text);

} // namespace ikizama::gui
