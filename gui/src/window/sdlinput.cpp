#include "window/sdlinput.h"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_pen.h>
#include <SDL3/SDL_touch.h>

#include <cmath>

namespace ikizama::gui {

// The key codes are SDL's.
static_assert(keys::Backspace == SDLK_BACKSPACE);
static_assert(keys::Tab == SDLK_TAB);
static_assert(keys::Return == SDLK_RETURN);
static_assert(keys::Escape == SDLK_ESCAPE);
static_assert(keys::Space == SDLK_SPACE);
static_assert(keys::Delete == SDLK_DELETE);
static_assert(keys::Right == SDLK_RIGHT);
static_assert(keys::Left == SDLK_LEFT);
static_assert(keys::Down == SDLK_DOWN);
static_assert(keys::Up == SDLK_UP);
static_assert(keys::Insert == SDLK_INSERT);
static_assert(keys::Home == SDLK_HOME);
static_assert(keys::PageUp == SDLK_PAGEUP);
static_assert(keys::End == SDLK_END);
static_assert(keys::PageDown == SDLK_PAGEDOWN);
static_assert(keys::KeypadEnter == SDLK_KP_ENTER);
static_assert(keys::F1 == SDLK_F1);
static_assert(keys::Menu == SDLK_APPLICATION);
static_assert(keys::LeftAlt == SDLK_LALT);
static_assert(keys::LeftControl == SDLK_LCTRL);
static_assert(keys::LeftShift == SDLK_LSHIFT);
static_assert(keys::LeftSuper == SDLK_LGUI);
static_assert(keys::RightAlt == SDLK_RALT);
static_assert(keys::character('a') == SDLK_A);

SDL_WindowID SdlInputTranslator::windowOf(const SDL_Event& event)
{
    switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION:
            return event.motion.windowID;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            return event.button.windowID;
        case SDL_EVENT_MOUSE_WHEEL:
            return event.wheel.windowID;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            return event.key.windowID;
        case SDL_EVENT_TEXT_INPUT:
            return event.text.windowID;
        case SDL_EVENT_TEXT_EDITING:
            return event.edit.windowID;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED:
            return event.tfinger.windowID;
        case SDL_EVENT_PEN_DOWN:
        case SDL_EVENT_PEN_UP:
            return event.ptouch.windowID;
        case SDL_EVENT_PEN_MOTION:
            return event.pmotion.windowID;
        case SDL_EVENT_PEN_AXIS:
            return event.paxis.windowID;
        case SDL_EVENT_PINCH_BEGIN:
        case SDL_EVENT_PINCH_UPDATE:
        case SDL_EVENT_PINCH_END:
            return event.pinch.windowID;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            return event.window.windowID;
        default:
            return 0;
    }
}

Modifiers SdlInputTranslator::modifiersOf(SDL_Keymod mod)
{
    Modifiers result = modifiers::None;

    if ((mod & SDL_KMOD_SHIFT) != 0) {
        result |= modifiers::Shift;
    }

    if ((mod & SDL_KMOD_CTRL) != 0) {
        result |= modifiers::Control;
    }

    if ((mod & SDL_KMOD_ALT) != 0) {
        result |= modifiers::Alt;
    }

    if ((mod & SDL_KMOD_GUI) != 0) {
        result |= modifiers::Super;
    }

    return result;
}

MouseButtons SdlInputTranslator::buttonOf(Uint8 button)
{
    switch (button) {
        case SDL_BUTTON_LEFT:
            return buttons::Left;
        case SDL_BUTTON_RIGHT:
            return buttons::Right;
        case SDL_BUTTON_MIDDLE:
            return buttons::Middle;
        case SDL_BUTTON_X1:
            return buttons::Back;
        case SDL_BUTTON_X2:
            return buttons::Forward;
        default:
            return buttons::None;
    }
}

MouseButtons SdlInputTranslator::buttonsOf(SDL_MouseButtonFlags flags)
{
    MouseButtons result = buttons::None;

    for (Uint8 button = SDL_BUTTON_LEFT; button <= SDL_BUTTON_X2; ++button) {
        if ((flags & SDL_BUTTON_MASK(button)) != 0) {
            result |= buttonOf(button);
        }
    }

    return result;
}

double SdlInputTranslator::seconds(std::uint64_t timestamp) const
{
    // The clock of the frames starts at the start of the application; an event from before it is at 0.
    return timestamp > m_startTicks ? double(timestamp - m_startTicks) / 1e9 : 0.0;
}

void SdlInputTranslator::translate(const SDL_Event& event,
                                   float toLogical,
                                   Size logicalSize,
                                   std::vector<InputEvent>& inputs)
{
    inputs.clear();

    if (event.type == SDL_EVENT_TEXT_INPUT) {
        if (event.text.text != nullptr) {
            for (const TextInput& piece : TextInput::split(event.text.text)) {
                inputs.emplace_back(piece);
            }
        }

        return;
    }

    if (event.type == SDL_EVENT_TEXT_EDITING) {
        // The caret is -1 when the input method does not tell it: at the end.
        const std::string_view text = event.edit.text != nullptr ? event.edit.text : "";
        const std::size_t start = event.edit.start >= 0 ? std::size_t(event.edit.start) : text.size();
        const std::size_t length = event.edit.length > 0 ? std::size_t(event.edit.length) : 0;

        for (const CompositionInput& piece : CompositionInput::split(text, start, length)) {
            inputs.emplace_back(piece);
        }

        return;
    }

    if (auto input = translateOne(event, toLogical, logicalSize); input) {
        inputs.push_back(*input);
    }
}

std::optional<InputEvent> SdlInputTranslator::translateOne(const SDL_Event& event, float toLogical, Size logicalSize)
{
    const auto point = [&](float x, float y) {
        return Point{x * toLogical, y * toLogical};
    };

    switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION: {
            if (event.motion.which == SDL_TOUCH_MOUSEID || event.motion.which == SDL_PEN_MOUSEID) {
                return std::nullopt;
            }

            PointerInput input;
            input.kind = PointerInput::Kind::Move;
            input.position = point(event.motion.x, event.motion.y);
            input.buttons = buttonsOf(event.motion.state);
            input.modifiers = modifiersOf(SDL_GetModState());
            input.time = seconds(event.motion.timestamp);
            return input;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (event.button.which == SDL_TOUCH_MOUSEID || event.button.which == SDL_PEN_MOUSEID) {
                return std::nullopt;
            }

            const MouseButtons button = buttonOf(event.button.button);

            if (button == buttons::None) {
                return std::nullopt;
            }

            PointerInput input;
            input.kind = event.button.down ? PointerInput::Kind::Press : PointerInput::Kind::Release;
            input.position = point(event.button.x, event.button.y);
            input.button = button;
            input.buttons = buttonsOf(SDL_GetMouseState(nullptr, nullptr));

            // SDL's state may lag behind the event: the button of the event decides.
            if (event.button.down) {
                input.buttons |= button;
            }
            else {
                input.buttons &= MouseButtons(~button);
            }

            input.clicks = event.button.clicks;
            input.modifiers = modifiersOf(SDL_GetModState());
            input.time = seconds(event.button.timestamp);
            return input;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            if (event.wheel.which == SDL_TOUCH_MOUSEID || event.wheel.which == SDL_PEN_MOUSEID) {
                return std::nullopt;
            }

            WheelInput input;
            const float flip = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
            input.position = point(event.wheel.mouse_x, event.wheel.mouse_y);
            input.delta = {event.wheel.x * flip, event.wheel.y * flip};
            // Whole steps are a wheel with notches; fractions a trackpad or a smooth wheel.
            input.precise = event.wheel.x != std::trunc(event.wheel.x) || event.wheel.y != std::trunc(event.wheel.y);
            input.modifiers = modifiersOf(SDL_GetModState());
            input.time = seconds(event.wheel.timestamp);
            return input;
        }
        case SDL_EVENT_PINCH_BEGIN:
        case SDL_EVENT_PINCH_UPDATE:
        case SDL_EVENT_PINCH_END: {
            PinchInput input;
            input.phase = event.type == SDL_EVENT_PINCH_BEGIN ? PinchInput::Phase::Begin
                          : event.type == SDL_EVENT_PINCH_END ? PinchInput::Phase::End
                                                              : PinchInput::Phase::Update;
            input.scale = event.pinch.scale;
            input.time = seconds(event.pinch.timestamp);
            return input;
        }
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            KeyInput input;
            input.pressed = event.key.down;
            input.key = event.key.key;
            input.scancode = std::uint32_t(event.key.scancode);
            input.modifiers = modifiersOf(event.key.mod);
            input.repeat = event.key.repeat;
            input.time = seconds(event.key.timestamp);
            return input;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            PointerInput input;
            input.type = PointerType::Touch;
            input.id = std::uint64_t(event.tfinger.fingerID);
            input.position = {event.tfinger.x * logicalSize.width, event.tfinger.y * logicalSize.height};
            input.pressure = event.tfinger.pressure;
            input.time = seconds(event.tfinger.timestamp);
            input.modifiers = modifiersOf(SDL_GetModState());

            switch (event.type) {
                case SDL_EVENT_FINGER_DOWN:
                    input.kind = PointerInput::Kind::Press;
                    input.button = buttons::Left;
                    input.buttons = buttons::Left;
                    break;
                case SDL_EVENT_FINGER_UP:
                    input.kind = PointerInput::Kind::Release;
                    input.button = buttons::Left;
                    break;
                case SDL_EVENT_FINGER_MOTION:
                    input.kind = PointerInput::Kind::Move;
                    input.buttons = buttons::Left;
                    break;
                default:
                    input.kind = PointerInput::Kind::Cancel;
                    break;
            }

            return input;
        }
        case SDL_EVENT_PEN_AXIS:
            if (event.paxis.axis == SDL_PEN_AXIS_PRESSURE) {
                m_pressure[event.paxis.which] = event.paxis.value;
            }

            return std::nullopt;
        case SDL_EVENT_PEN_DOWN:
        case SDL_EVENT_PEN_UP: {
            // The tip (an eraser is a tip too); the buttons of the barrel are not translated.
            PointerInput input;
            input.type = PointerType::Pen;
            input.id = event.ptouch.which;
            input.kind = event.ptouch.down ? PointerInput::Kind::Press : PointerInput::Kind::Release;
            input.position = point(event.ptouch.x, event.ptouch.y);
            input.button = buttons::Left;
            input.buttons = event.ptouch.down ? buttons::Left : buttons::None;
            m_penDown[event.ptouch.which] = event.ptouch.down;
            const auto pressure = m_pressure.find(event.ptouch.which);
            input.pressure = pressure != m_pressure.end() ? pressure->second : (event.ptouch.down ? 1.0f : 0.0f);
            input.modifiers = modifiersOf(SDL_GetModState());
            input.time = seconds(event.ptouch.timestamp);
            return input;
        }
        case SDL_EVENT_PEN_MOTION: {
            PointerInput input;
            input.type = PointerType::Pen;
            input.id = event.pmotion.which;
            input.kind = PointerInput::Kind::Move;
            input.position = point(event.pmotion.x, event.pmotion.y);
            const auto down = m_penDown.find(event.pmotion.which);
            input.buttons = down != m_penDown.end() && down->second ? buttons::Left : buttons::None;
            const auto pressure = m_pressure.find(event.pmotion.which);
            input.pressure = pressure != m_pressure.end() ? pressure->second : 0.0f;
            input.modifiers = modifiersOf(SDL_GetModState());
            input.time = seconds(event.pmotion.timestamp);
            return input;
        }
        case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
            PointerInput input;
            input.kind = PointerInput::Kind::Leave;
            input.time = seconds(event.window.timestamp);
            return input;
        }
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            return WindowFocusInput{true};
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            return WindowFocusInput{false};
        default:
            return std::nullopt;
    }
}

} // namespace ikizama::gui
