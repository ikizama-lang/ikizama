#pragma once

// U09: the input of the items (docs/input.md). Two levels:
// - the input of a window (InputEvent): what the main thread tells the VM thread, translated from the events of SDL
//   (window/sdlinput.h), in the logical units of the window. The input simulated by the tests is the same data and
//   enters at the same point (DU14): Application::postInput() → the queue of the VM thread → InputRouter::dispatch().
// - the events of the items (PointerEvent, WheelEvent, KeyEvent, ...): what the router delivers to an item, in the
//   units of the item, with a flag that the item clears to let the event go on to the next one (QML's accepted).
//
// No SDL here: the key codes are those of SDL (SDL_Keycode, checked by window/sdlinput.cpp), the rest is ours.
#include "render/geometry.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

namespace ikizama::gui {

enum class PointerType : std::uint8_t {
    Mouse,
    Touch,
    Pen,
};

// The buttons of a mouse as bits (the tip of a pen and a finger are Left).
using MouseButtons = std::uint8_t;
namespace buttons {
inline constexpr MouseButtons None = 0;
inline constexpr MouseButtons Left = 1;
inline constexpr MouseButtons Right = 2;
inline constexpr MouseButtons Middle = 4;
inline constexpr MouseButtons Back = 8;
inline constexpr MouseButtons Forward = 16;
inline constexpr MouseButtons All = 31;
} // namespace buttons

// The modifier keys held, as bits.
using Modifiers = std::uint8_t;
namespace modifiers {
inline constexpr Modifiers None = 0;
inline constexpr Modifiers Shift = 1;
inline constexpr Modifiers Control = 2;
inline constexpr Modifiers Alt = 4;
// The Windows key, Command on macOS.
inline constexpr Modifiers Super = 8;
} // namespace modifiers

// A key: the key code of SDL (the character of the key in the layout of the keyboard for the printable ones, lower
// case; the others are named here).
using Key = std::uint32_t;
namespace keys {
inline constexpr Key Unknown = 0;
inline constexpr Key Backspace = 0x08;
inline constexpr Key Tab = 0x09;
inline constexpr Key Return = 0x0d;
inline constexpr Key Escape = 0x1b;
inline constexpr Key Space = 0x20;
inline constexpr Key Delete = 0x7f;
inline constexpr Key Right = 0x4000004f;
inline constexpr Key Left = 0x40000050;
inline constexpr Key Down = 0x40000051;
inline constexpr Key Up = 0x40000052;
inline constexpr Key Insert = 0x40000049;
inline constexpr Key Home = 0x4000004a;
inline constexpr Key PageUp = 0x4000004b;
inline constexpr Key End = 0x4000004d;
inline constexpr Key PageDown = 0x4000004e;
inline constexpr Key KeypadEnter = 0x40000058;
inline constexpr Key F1 = 0x4000003a;
// U25: the key of the context menu (SDLK_APPLICATION) and the two Alt keys.
inline constexpr Key Menu = 0x40000065;
inline constexpr Key LeftControl = 0x400000e0;
inline constexpr Key LeftShift = 0x400000e1;
inline constexpr Key LeftAlt = 0x400000e2;
inline constexpr Key LeftSuper = 0x400000e3;
inline constexpr Key RightAlt = 0x400000e6;
// The printable keys: their character ('a', '1', ...).
[[nodiscard]] constexpr Key character(char32_t character)
{
    return Key(character);
}
} // namespace keys

// The shape of the mouse cursor over an item (Item::setCursor()); Inherit takes the parent's.
enum class CursorShape : std::uint8_t {
    Inherit,
    Arrow,
    IBeam,
    Wait,
    Crosshair,
    Progress,
    PointingHand,
    OpenHand,
    ClosedHand,
    Move,
    NotAllowed,
    ResizeHorizontal,
    ResizeVertical,
    ResizeDiagonal,
    ResizeAntiDiagonal,
};

// How an item takes the keyboard focus (Qt's focus policies).
enum class FocusPolicy : std::uint8_t {
    // Only from the program (Item::forceActiveFocus()).
    None,
    // Also by the Tab key (the item is in the chain of Tab).
    Tab,
    // Also by a click on it (or on a child that takes no focus).
    Click,
    // Tab and click.
    Strong,
};

// Why the focus moved.
enum class FocusReason : std::uint8_t {
    Program,
    Tab,
    Backtab,
    Pointer,
    // The window became active or inactive.
    Window,
};

// The input of a window, in its logical units (main thread → VM thread). A time is in seconds on the clock of the
// frames (FrameTime::seconds); a negative time is "now", the time of the last frame (the tests).

struct PointerInput
{
    enum class Kind : std::uint8_t {
        Move,
        Press,
        Release,
        // The pointer left the window (the mouse; a finger lifted is a Release).
        Leave,
        // The system took the pointer away (a touch cancelled): what it pressed is cancelled.
        Cancel,
    };
    Kind kind = Kind::Move;
    PointerType type = PointerType::Mouse;
    // The pointer among those of its type: 0 for the mouse, the finger, the pen.
    std::uint64_t id = 0;
    Point position;
    // Press and Release: the button; the buttons held after the event.
    MouseButtons button = buttons::None;
    MouseButtons buttons = buttons::None;
    Modifiers modifiers = modifiers::None;
    // The clicks of a press in a row (1, 2 for a double click); 0: counted by the router.
    std::uint8_t clicks = 0;
    // 0–1 for a pen, 1 otherwise.
    float pressure = 1;
    double time = -1;
};

struct WheelInput
{
    Point position;
    // In steps of a wheel (a notch is 1): positive y away from the user (scroll up), positive x to the right. Already
    // corrected for the "natural" direction of the system.
    Point delta;
    // A trackpad or a smooth wheel: small fractional steps, applied at once; otherwise each step is animated.
    bool precise = false;
    Modifiers modifiers = modifiers::None;
    double time = -1;
};

// A pinch of a trackpad (SDL3 gives it on macOS and some Wayland compositors).
struct PinchInput
{
    enum class Phase : std::uint8_t {
        Begin,
        Update,
        End,
    };
    Phase phase = Phase::Update;
    // The change of scale since the last update (> 1: zoom in).
    float scale = 1;
    double time = -1;
};

struct KeyInput
{
    bool pressed = true;
    Key key = keys::Unknown;
    // The physical key (SDL_Scancode), independent of the layout.
    std::uint32_t scancode = 0;
    Modifiers modifiers = modifiers::None;
    // A press repeated by the system while the key is held.
    bool repeat = false;
    double time = -1;
};

// Text typed (UTF-8), after the input method: only while the focus item accepts text (Item::acceptsTextInput()). The
// input of a window is plain data (copied into the queue of the VM thread without allocating): a text longer than
// the capacity comes as several, cut between characters (split()).
struct TextInput
{
    static constexpr std::size_t Capacity = 63;
    std::array<char, Capacity> bytes{};
    std::uint8_t size = 0;

    [[nodiscard]] std::string_view text() const
    {
        return {bytes.data(), size};
    }
    // The text in pieces of at most Capacity bytes, cut between characters (a broken sequence is cut anywhere).
    [[nodiscard]] static std::vector<TextInput> split(std::string_view text)
    {
        std::vector<TextInput> pieces;

        while (!text.empty()) {
            std::size_t length = std::min(text.size(), Capacity);

            if (length < text.size()) {
                // Back to the start of a character (not a continuation byte of UTF-8).
                std::size_t cut = length;

                while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
                    --cut;
                }

                if (cut > 0) {
                    length = cut;
                }
            }

            TextInput piece;
            std::copy_n(text.data(), length, piece.bytes.data());
            piece.size = std::uint8_t(length);
            pieces.push_back(piece);
            text.remove_prefix(length);
        }

        return pieces;
    }
};

// U22: the text that an input method is composing (a Japanese reading not converted yet), not typed: the item with the
// focus shows it at its caret until a TextInput types it or an empty composition takes it away. A long one comes in
// pieces, as TextInput; the last one is `last`.
struct CompositionInput
{
    std::array<char, TextInput::Capacity> bytes{};
    std::uint8_t size = 0;
    bool last = true;
    // Where the caret is in the whole composition, and the part being converted after it, in characters (code points).
    std::uint16_t start = 0;
    std::uint16_t length = 0;

    [[nodiscard]] std::string_view text() const
    {
        return {bytes.data(), size};
    }
    [[nodiscard]] static std::vector<CompositionInput> split(std::string_view text,
                                                             std::size_t start,
                                                             std::size_t length)
    {
        std::vector<CompositionInput> pieces;

        for (const TextInput& part : TextInput::split(text)) {
            CompositionInput piece;
            piece.bytes = part.bytes;
            piece.size = part.size;
            piece.last = false;
            pieces.push_back(piece);
        }

        if (pieces.empty()) {
            pieces.emplace_back();
        }

        pieces.back().last = true;
        pieces.back().start = std::uint16_t(std::min<std::size_t>(start, 0xffff));
        pieces.back().length = std::uint16_t(std::min<std::size_t>(length, 0xffff));
        return pieces;
    }
};

// What the text typed is for: an input method and a keyboard on the screen follow it.
enum class TextInputPurpose : std::uint8_t {
    Text,
    Number,
    Password,
};

// U22: what the item with the focus asks of the text input of its window.
struct TextInputState
{
    bool enabled = false;
    TextInputPurpose purpose = TextInputPurpose::Text;

    friend bool operator==(const TextInputState&, const TextInputState&) = default;
};

// The window became the active window of the system or stopped being it.
struct WindowFocusInput
{
    bool active = true;
};

// U26: a drag of another application over the window (SDL_EVENT_DROP_*): it moves, leaves, or is released. The data of
// the drop waits in the host of the scene under its id (SceneHost::takeDropData()); SDL tells nothing of it before.
struct DropInput
{
    enum class Kind : std::uint8_t {
        Move,
        Leave,
        Drop,
    };
    Kind kind = Kind::Move;
    Point position;
    std::uint64_t data = 0;
    double time = -1;
};

using InputEvent = std::
    variant<PointerInput, WheelInput, PinchInput, KeyInput, TextInput, CompositionInput, WindowFocusInput, DropInput>;
static_assert(std::is_trivially_copyable_v<InputEvent>, "the input is copied into the queue of the VM thread");

// The events delivered to the items, in the units of the item. The item clears `accepted` (ignore()) to let the event
// go on: to the item under it for the pointer, to its parent for the keys.

struct PointerEvent
{
    PointerType type = PointerType::Mouse;
    std::uint64_t id = 0;
    // In the units of the item, and of the window.
    Point position;
    Point scenePosition;
    MouseButtons button = buttons::None;
    MouseButtons buttons = buttons::None;
    Modifiers modifiers = modifiers::None;
    std::uint8_t clicks = 0;
    float pressure = 1;
    double time = 0;
    bool accepted = true;

    void ignore()
    {
        accepted = false;
    }
};

struct WheelEvent
{
    Point position;
    Point scenePosition;
    Point delta;
    bool precise = false;
    Modifiers modifiers = modifiers::None;
    double time = 0;
    bool accepted = true;

    void ignore()
    {
        accepted = false;
    }
};

struct PinchEvent
{
    PinchInput::Phase phase = PinchInput::Phase::Update;
    float scale = 1;
    Point position;
    Point scenePosition;
    double time = 0;
    bool accepted = true;

    void ignore()
    {
        accepted = false;
    }
};

struct KeyEvent
{
    Key key = keys::Unknown;
    std::uint32_t scancode = 0;
    Modifiers modifiers = modifiers::None;
    bool repeat = false;
    double time = 0;
    bool accepted = true;

    void ignore()
    {
        accepted = false;
    }
};

struct TextEvent
{
    std::string text;
    bool accepted = true;

    void ignore()
    {
        accepted = false;
    }
};

// U22: the composition of the input method: the whole of it (CompositionInput).
struct CompositionEvent
{
    std::string text;
    std::size_t start = 0;
    std::size_t length = 0;
};

// U25: the user asks for the menu of an item: where (in the units of the item, and of the window), and how: with the
// pointer (a press of its right button) or with the keyboard (the key Menu, Shift+F10: at the item with the focus).
struct ContextMenuEvent
{
    Point position;
    Point scenePosition;
    bool keyboard = false;
    Modifiers modifiers = modifiers::None;
    bool accepted = true;

    void ignore()
    {
        accepted = false;
    }
};

// How far a pointer moves (logical units) before a press becomes a drag (a Flickable, the drag of a MouseArea).
inline constexpr float DragThreshold = 8;
// Two presses closer than this in time and space are a double click (when the system does not count them).
inline constexpr double DoubleClickSeconds = 0.4;
inline constexpr float DoubleClickDistance = 6;

} // namespace ikizama::gui
