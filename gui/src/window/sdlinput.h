#pragma once

// U09: the events of SDL as the input of a window (items/input.h), on the main thread. The coordinates of SDL are in
// the units of the window of the system (points on macOS, pixels on Windows): they become logical units; a touch is
// normalized to the window. SDL turns touches and pens into mouse events too: those copies are dropped, the touches and
// the pens are translated themselves.
#include "items/input.h"

#include <SDL3/SDL_events.h>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace ikizama::gui {

class SdlInputTranslator
{
public:
    // startTicks: SDL_GetTicksNS() at the start of the application (the clock of the frames).
    explicit SdlInputTranslator(std::uint64_t startTicks = 0) : m_startTicks(startTicks)
    {
    }

    // The window of SDL the event is input for, 0 when it is not input.
    [[nodiscard]] static SDL_WindowID windowOf(const SDL_Event& event);
    // The input of the event, appended to the vector (emptied first): toLogical turns the coordinates of the window into
    // logical units, logicalSize is the size of the window (for the touches). Nothing for the events that are not input
    // (or are dropped); a long text is several inputs.
    void translate(const SDL_Event& event, float toLogical, Size logicalSize, std::vector<InputEvent>& inputs);

    // Exposed for the tests.
    [[nodiscard]] static Modifiers modifiersOf(SDL_Keymod mod);
    [[nodiscard]] static MouseButtons buttonOf(Uint8 button);
    [[nodiscard]] static MouseButtons buttonsOf(SDL_MouseButtonFlags flags);

private:
    [[nodiscard]] double seconds(std::uint64_t timestamp) const;
    [[nodiscard]] std::optional<InputEvent> translateOne(const SDL_Event& event, float toLogical, Size logicalSize);

    std::uint64_t m_startTicks;
    // The pressure of each pen in contact.
    std::unordered_map<std::uint32_t, float> m_pressure;
    // The pens in contact (their tip is the left button).
    std::unordered_map<std::uint32_t, bool> m_penDown;
};

} // namespace ikizama::gui
