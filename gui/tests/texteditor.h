#pragma once

// U22: a window with a text field, used as a user would, for its tests.
#include "items/scene.h"
#include "items/scenehost.h"
#include "items/textedit.h"
#include "text/textsegments.h"
#include "textfonts.h"
#include "window/sdlinput.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

// A window of 400x300 with a field at 10, 10, and who uses it.
class Editor
{
public:
    explicit Editor(Size size = {200, 100}, bool multiline = true)
    {
        scene.setSize({400, 300});
        scene.setHost(&host);
        scene.root().appendChild(field);
        field->setName("field");
        field->setMultiline(multiline);
        field->setPosition({10, 10});

        if (size.width > 0) {
            field->setWidth(size.width);
        }

        if (size.height > 0) {
            field->setHeight(size.height);
        }

        field->edited.connect([this] { ++edits; });
        field->accepted.connect([this] { ++accepted; });
        frame();
    }

    void frame()
    {
        time += 1.0 / 60;
        scene.advance(time);
        SceneDelta delta;
        scene.update(delta);
    }
    void dispatch(const InputEvent& input)
    {
        scene.input().dispatch(input);
        frame();
    }
    Editor& type(std::string_view text)
    {
        for (const TextInput& piece : TextInput::split(text)) {
            dispatch(piece);
        }

        return *this;
    }
    // A character at a time, as the keyboard.
    Editor& typeKeys(std::string_view text)
    {
        for (std::size_t at = 0; at < text.size();) {
            const std::size_t next = nextGrapheme(text, at);
            type(text.substr(at, next - at));
            at = next;
        }

        return *this;
    }
    Editor& key(Key key, Modifiers modifiers = modifiers::None, std::uint32_t scancode = 0)
    {
        KeyInput input;
        input.key = key;
        input.modifiers = modifiers;
        input.scancode = scancode;
        dispatch(input);
        input.pressed = false;
        dispatch(input);
        return *this;
    }
    void compose(std::string_view text, std::size_t start, std::size_t length = 0)
    {
        for (const CompositionInput& piece : CompositionInput::split(text, start, length)) {
            dispatch(piece);
        }
    }
    void pointer(PointerInput::Kind kind,
                 Point point,
                 std::uint8_t clicks = 1,
                 Modifiers modifiers = modifiers::None,
                 MouseButtons button = buttons::Left,
                 PointerType type = PointerType::Mouse)
    {
        PointerInput input;
        input.kind = kind;
        input.type = type;
        input.position = {point.x + field->x(), point.y + field->y()};
        input.button = kind == PointerInput::Kind::Move ? buttons::None : button;
        input.buttons = kind == PointerInput::Kind::Release ? buttons::None : button;
        input.clicks = clicks;
        input.modifiers = modifiers;
        input.time = time;
        dispatch(input);
    }
    void click(Point point, std::uint8_t clicks = 1, Modifiers modifiers = modifiers::None)
    {
        pointer(PointerInput::Kind::Press, point, clicks, modifiers);
        pointer(PointerInput::Kind::Release, point, clicks, modifiers);
    }
    // The middle of the character at the position.
    [[nodiscard]] Point at(std::size_t position) const
    {
        const Rect rect = field->rectOf(position);
        return {rect.x + 1, rect.y + rect.height / 2};
    }
    // The text with `|` at the caret, `[` `]` around the selection.
    [[nodiscard]] std::string shown() const
    {
        std::string text = field->text();

        if (field->hasSelection()) {
            text.insert(field->selectionEnd(), field->cursorPosition() == field->selectionEnd() ? "|]" : "]");
            text.insert(field->selectionStart(), field->cursorPosition() == field->selectionStart() ? "[|" : "[");
        }
        else {
            text.insert(field->cursorPosition(), "|");
        }

        return text;
    }
    void focus()
    {
        field->forceActiveFocus();
        frame();
    }

    class Host : public SceneHost
    {
    public:
        EditingConventions given;
        // The requests wait for answer().
        bool late = false;
        std::vector<std::function<void()>> waiting;

        [[nodiscard]] EditingConventions conventions() const override
        {
            return given;
        }
        void requestClipboardData(ClipboardKind kind,
                                  std::vector<std::string> formats,
                                  std::function<void(const MimeData&)> function) override
        {
            if (!late) {
                SceneHost::requestClipboardData(kind, std::move(formats), std::move(function));
                return;
            }

            waiting.push_back(
                [this, kind, formats, function] { SceneHost::requestClipboardData(kind, formats, function); });
        }
        void answer()
        {
            for (const auto& request : std::exchange(waiting, {})) {
                request();
            }
        }
        [[nodiscard]] std::string clipboard(ClipboardKind kind = ClipboardKind::Clipboard)
        {
            std::string result;
            SceneHost::requestClipboardText(kind, [&](const std::string& text) { result = text; });
            return result;
        }
    } host;
    Scene scene{&testFonts()};
    std::shared_ptr<TextEdit> field = std::make_shared<TextEdit>();
    double time = 0;
    int edits = 0;
    int accepted = 0;
};

constexpr Modifiers Shift = modifiers::Shift;
constexpr Modifiers Control = modifiers::Control;

// A text of many lines, some much longer than the others.
inline std::string largeText(int lines)
{
    std::string text;

    for (int line = 0; line < lines; ++line) {
        text += "Line " + std::to_string(line) + " of a long text, ";

        // Some are much longer than the others: an estimate of their height is wrong.
        for (int more = 0; more < line % 7; ++more) {
            text += "with iiiiiiiiiiiiiiiiiiii WWWWWWWWWWWWW ";
        }

        text += '\n';
    }

    return text;
}

} // namespace ikizama::gui::tests
