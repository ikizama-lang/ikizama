// The input of a TextEdit: the caret and the selection, the pointer, the texts dragged, the keys, the composition of an
// input method.
#include "items/textedit.h"

#include "items/drag.h"
#include "items/scene.h"
#include "text/textsegments.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ikizama::gui {

namespace {

// The caret stops blinking, shown, after this many turns without input: a window left open draws nothing.
constexpr int MaximumBlinks = 20;
// The view follows a pointer out of it at this speed, for each unit of distance (units per second).
constexpr float DragScrollSpeed = 8;

} // namespace

// The caret.

std::size_t TextEdit::snapped(std::size_t position) const
{
    const Place place = m_document.placeOf(position);
    const std::string& text = m_document.paragraph(place.paragraph).text;
    const std::size_t offset =
        graphemeAt(text, place.offset) == place.offset ? place.offset : nextGrapheme(text, place.offset);
    return m_document.positionOf({place.paragraph, offset});
}

std::size_t TextEdit::next(std::size_t position) const
{
    const Place place = m_document.placeOf(position);
    const std::string& text = m_document.paragraph(place.paragraph).text;

    if (place.offset >= text.size()) {
        return std::min(position + 1, m_document.size());
    }

    return position - place.offset + nextGrapheme(text, place.offset);
}

std::size_t TextEdit::previous(std::size_t position) const
{
    const Place place = m_document.placeOf(position);

    if (place.offset == 0) {
        return position > 0 ? position - 1 : 0;
    }

    return position - place.offset + previousGrapheme(m_document.paragraph(place.paragraph).text, place.offset);
}

std::size_t TextEdit::nextWord(std::size_t position, bool end) const
{
    if (m_password) {
        // Where its words are is not to be seen.
        return m_document.size();
    }

    const Place place = m_document.placeOf(position);
    const std::string& text = m_document.paragraph(place.paragraph).text;

    if (place.offset >= text.size()) {
        return std::min(position + 1, m_document.size());
    }

    return position - place.offset + (end ? nextWordEnd(text, place.offset) : nextWordStart(text, place.offset));
}

std::size_t TextEdit::previousWord(std::size_t position) const
{
    if (m_password) {
        return 0;
    }

    const Place place = m_document.placeOf(position);

    if (place.offset == 0) {
        return position > 0 ? position - 1 : 0;
    }

    return position - place.offset + previousWordStart(m_document.paragraph(place.paragraph).text, place.offset);
}

std::pair<std::size_t, std::size_t> TextEdit::around(std::size_t position, Granularity granularity) const
{
    if (granularity == Granularity::Character) {
        return {position, position};
    }

    const Place place = m_document.placeOf(position);
    const std::string& text = m_document.paragraph(place.paragraph).text;
    const std::size_t start = position - place.offset;

    if (granularity == Granularity::Paragraph || m_password) {
        return {start, start + text.size()};
    }

    const auto [from, to] = wordAt(text, place.offset);
    return {start + from, start + to};
}

bool TextEdit::isRightToLeft() const
{
    const CaretPlace caret = caretPlace();
    const TextLayout& layout = layoutOf(caret.paragraph);
    return caret.line < layout.lines.size() && layout.lines[caret.line].rightToLeft;
}

void TextEdit::follow()
{
    m_reveal = true;
    requestArrange();
    restartBlink();
    update();
}

void TextEdit::setSelection(std::size_t anchor, std::size_t caret, bool upstream)
{
    m_anchor = anchor;
    m_caret = caret;
    m_upstream = upstream;
    m_break = true;
    follow();
    reportEdit();
}

void TextEdit::moveCaret(std::size_t position, bool extend, bool upstream, bool keepColumn)
{
    if (!keepColumn) {
        m_column.reset();
    }

    setSelection(extend ? m_anchor : position, position, upstream);
}

void TextEdit::select(std::size_t anchor, std::size_t caret)
{
    dropComposition();
    const std::size_t size = m_document.size();
    m_column.reset();
    setSelection(snapped(std::min(anchor, size)), snapped(std::min(caret, size)), false);
}

void TextEdit::selectAll()
{
    select(0, m_document.size());
}

void TextEdit::moveLines(int lines, bool extend)
{
    CaretPlace caret = caretPlace();
    const float column = m_column.value_or(caret.x);
    std::size_t paragraph = caret.paragraph;
    auto line = std::ptrdiff_t(caret.line);

    for (int left = std::abs(lines); left > 0; --left) {
        if (lines < 0) {
            if (line > 0) {
                --line;
            }
            else if (paragraph > 0) {
                --paragraph;
                line = std::ptrdiff_t(layoutOf(paragraph).lines.size()) - 1;
            }
            else {
                // Over the first line: its start.
                moveCaret(0, extend);
                return;
            }
        }
        else if (line + 1 < std::ptrdiff_t(layoutOf(paragraph).lines.size())) {
            ++line;
        }
        else if (paragraph + 1 < m_document.paragraphCount()) {
            ++paragraph;
            line = 0;
        }
        else {
            moveCaret(m_document.size(), extend);
            return;
        }
    }

    const TextLayout& layout = layoutOf(paragraph);

    if (layout.lines.empty()) {
        return;
    }

    const TextLine& target = layout.lines[std::size_t(line)];
    const ContentHit found = hitParagraph(paragraph, {column, target.top + target.height / 2});
    moveCaret(found.position, extend, found.upstream, true);
    m_column = column;
}

void TextEdit::restartBlink()
{
    m_caretShown = true;
    m_blinks = 0;
    ++m_blinkGeneration;

    if (scene() == nullptr) {
        return;
    }

    if (m_blinkTimer != 0) {
        scene()->host().stopTimer(std::exchange(m_blinkTimer, 0));
    }

    if (hasActiveFocus() && scene()->host().conventions().caretBlink > 0) {
        scheduleBlink();
    }
}

void TextEdit::scheduleBlink()
{
    const std::weak_ptr<Item> weak = weak_from_this();
    m_blinkTimer =
        scene()->host().startTimer(scene()->host().conventions().caretBlink, [weak, generation = m_blinkGeneration] {
            const std::shared_ptr<Item> item = weak.lock();
            auto* self = static_cast<TextEdit*>(item.get());

            if (self == nullptr || generation != self->m_blinkGeneration || self->scene() == nullptr) {
                return;
            }

            self->m_blinkTimer = 0;
            ++self->m_blinks;
            self->m_caretShown = !self->m_caretShown || self->m_blinks >= MaximumBlinks;
            self->update();

            if (self->m_blinks < MaximumBlinks) {
                self->scheduleBlink();
            }
        });
}

void TextEdit::focusChanged(FocusReason reason)
{
    if (hasActiveFocus()) {
        if (!m_multiline && (reason == FocusReason::Tab || reason == FocusReason::Backtab)) {
            // As everywhere: what is typed next takes the place of the value.
            selectAll();
        }
        else if (reason != FocusReason::Window && reason != FocusReason::Pointer) {
            follow();
        }
    }
    else {
        commitComposition();
        m_break = true;

        if (!hasFocus()) {
            m_selecting = false;
            setKeepsGrab(false);

            if (!m_multiline) {
                showStart();
            }
        }
    }

    restartBlink();
    update();
}

// The mouse.

void TextEdit::pointerPressed(PointerEvent& event)
{
    if (event.type == PointerType::Touch) {
        // A finger scrolls; without moving it puts the caret (pointerReleased()).
        m_touching = true;
        Flickable::pointerPressed(event);
        return;
    }

    if (event.button == buttons::Middle) {
        if (m_readOnly || scene() == nullptr || !scene()->host().conventions().primarySelection) {
            event.ignore();
            return;
        }

        commitComposition();
        const ContentHit found = hit(event.position);
        moveCaret(found.position, false, found.upstream);
        requestPaste(ClipboardKind::Primary);
        return;
    }

    if (m_selecting) {
        return;
    }

    commitComposition();
    const ContentHit found = hit(event.position);

    // U26: a press in the selection may drag it.
    const bool single = std::max<int>(event.clicks, 1) == 1 && (event.modifiers & modifiers::Shift) == 0;

    if (single && event.button == buttons::Left && hasSelection() && !m_password &&
        found.position >= selectionStart() && found.position < selectionEnd()) {
        m_mayDragText = true;
        m_selecting = true;
        m_pressScene = event.scenePosition;
        setKeepsGrab(true);
        return;
    }

    m_selecting = true;
    m_pointer = event.position;
    m_scrolledAt = event.time;
    // A Flickable around it does not take the drag that selects.
    setKeepsGrab(true);

    if ((event.modifiers & modifiers::Shift) != 0) {
        m_granularity = Granularity::Character;
        m_pressed = {m_anchor, m_anchor};
        moveCaret(found.position, true, found.upstream);
        return;
    }

    const int clicks = (std::max<int>(event.clicks, 1) - 1) % 3;
    m_granularity = clicks == 0 ? Granularity::Character : clicks == 1 ? Granularity::Word : Granularity::Paragraph;
    m_pressed = around(found.position, m_granularity);
    m_column.reset();
    setSelection(m_pressed.first, m_pressed.second, clicks == 0 && found.upstream);
}

void TextEdit::extendSelectionTo(Point point)
{
    // Out of the view, to its edge: the view follows (animate()).
    const ContentHit found =
        hit({m_multiline ? point.x : std::clamp(point.x, 0.0f, width()), std::clamp(point.y, 0.0f, height())});
    const auto [start, end] = around(found.position, m_granularity);
    m_column.reset();

    if (start < m_pressed.first) {
        setSelection(m_pressed.second, start, found.upstream && m_granularity == Granularity::Character);
    }
    else {
        setSelection(m_pressed.first,
                     std::max(end, m_pressed.second),
                     found.upstream && m_granularity == Granularity::Character);
    }
}

void TextEdit::pointerMoved(PointerEvent& event)
{
    if (m_touching) {
        Flickable::pointerMoved(event);
        return;
    }

    if (!m_selecting) {
        return;
    }

    // U26: the text selected is dragged once the pointer moves far enough.
    if (m_mayDragText) {
        (void)startTextDrag(event);
        return;
    }

    m_pointer = event.position;
    extendSelectionTo(event.position);

    if (!boundingRect().contains(event.position)) {
        requestAnimation();
    }
}

void TextEdit::animate(double seconds)
{
    Flickable::animate(seconds);
    const double passed = std::clamp(seconds - std::exchange(m_scrolledAt, seconds), 0.0, 0.1);

    if (!m_selecting) {
        return;
    }

    const auto outside = [](float at, float length) {
        return at < 0 ? at : std::max(0.0f, at - length);
    };
    const Point distance{outside(m_pointer.x, width()), outside(m_pointer.y, height())};
    const Point before{contentX(), contentY()};

    if (distance.x == 0 && distance.y == 0) {
        return;
    }

    const auto step = float(passed) * DragScrollSpeed;
    setContentPosition({before.x + distance.x * step, before.y + distance.y * step});
    const bool moved = before.x != contentX() || before.y != contentY();

    if (moved) {
        extendSelectionTo(m_pointer);
    }

    if (moved || passed == 0) {
        requestAnimation();
    }
}

void TextEdit::pointerReleased(PointerEvent& event)
{
    if (m_touching) {
        m_touching = false;
        const bool tap = !isDragging();
        Flickable::pointerReleased(event);

        if (tap) {
            commitComposition();
            const ContentHit found = hit(event.position);
            const auto [start, end] =
                around(found.position, event.clicks >= 2 ? Granularity::Word : Granularity::Character);
            m_column.reset();
            setSelection(start, end, start == end && found.upstream);
        }

        return;
    }

    if (event.button != buttons::Left || !m_selecting) {
        return;
    }

    m_selecting = false;
    setKeepsGrab(false);

    // U26: a press in the selection that did not drag it: the caret goes there.
    if (std::exchange(m_mayDragText, false)) {
        const ContentHit found = hit(event.position);
        m_column.reset();
        setSelection(found.position, found.position, found.upstream);
        return;
    }

    if (hasSelection() && !m_password && scene() != nullptr && scene()->host().conventions().primarySelection) {
        scene()->host().setClipboardText(ClipboardKind::Primary, selectedText());
    }
}

bool TextEdit::startTextDrag(const PointerEvent& event)
{
    const float distance = std::hypot(event.scenePosition.x - m_pressScene.x, event.scenePosition.y - m_pressScene.y);

    if (distance < DragThreshold || scene() == nullptr) {
        return false;
    }

    m_mayDragText = false;
    m_selecting = false;
    setKeepsGrab(false);

    if (!m_textDrag) {
        m_textDrag = std::make_shared<Drag>();
        const std::weak_ptr<Item> weak = weak_from_this();
        m_textDrag->finished.connect([weak](DropAction action) {
            if (const auto item = weak.lock(); item != nullptr) {
                static_cast<TextEdit&>(*item).textDragFinished(action);
            }
        });
    }

    MimeData data;
    data.setText(selectedText());
    m_textDrag->setData(std::move(data));
    m_textDrag->setSource(shared_from_this());
    m_textDrag->setSupportedActions(m_readOnly ? dropActions::Copy : dropActions::Copy | dropActions::Move);
    m_textDrag->setProposedAction(m_readOnly ? DropAction::Copy : DropAction::Move);
    // Only the cursor: the text stays where it is until the drop.
    m_textDrag->setImageShown(false);
    m_dragged = {selectionStart(), selectionEnd()};
    m_droppedHere = false;
    return scene()->host().dragSession().start(
        m_textDrag, *scene(), event.type, event.id, event.scenePosition, m_pressScene);
}

void TextEdit::textDragFinished(DropAction action)
{
    // Moved elsewhere: the text goes from here.
    if (action == DropAction::Move && !std::exchange(m_droppedHere, false) && !m_readOnly &&
        m_dragged.second <= m_document.size() && m_dragged.first < m_dragged.second) {
        edit(m_dragged.first, m_dragged.second, {}, ChangeKind::Other);
    }

    m_droppedHere = false;
}

bool TextEdit::takesTextDrag(const DragEvent& event) const
{
    return !m_readOnly && event.drag != nullptr && event.drag->mayHave(formats::Text);
}

void TextEdit::dragEnter(DragEvent& event)
{
    if (!takesTextDrag(event)) {
        event.ignore();
        return;
    }

    m_dropCaret = positionAt(event.position);
    update();
}

void TextEdit::dragMove(DragEvent& event)
{
    dragEnter(event);
}

void TextEdit::dragLeave()
{
    if (m_dropCaret) {
        m_dropCaret.reset();
        update();
    }
}

void TextEdit::dragDrop(DragEvent& event)
{
    const auto keep = shared_from_this();
    dragLeave();
    const std::optional<std::string> text =
        event.drag != nullptr && event.drag->data != nullptr ? event.drag->data->text() : std::nullopt;

    if (!takesTextDrag(event) || !text || text->empty()) {
        event.ignore();
        return;
    }

    commitComposition();
    std::size_t position = positionAt(event.position);
    const bool own = event.drag->source.lock().get() == this;

    if (own && position >= m_dragged.first && position <= m_dragged.second) {
        // On itself: nothing moves.
        event.accept(event.action());
        m_droppedHere = true;
        return;
    }

    if (own && event.action() == DropAction::Move) {
        m_droppedHere = true;

        // The part after the other first: the positions before it stay.
        if (position > m_dragged.second) {
            edit(position, position, *text, ChangeKind::Other);
            edit(m_dragged.first, m_dragged.second, {}, ChangeKind::Other);
            position -= m_dragged.second - m_dragged.first;
        }
        else {
            edit(m_dragged.first, m_dragged.second, {}, ChangeKind::Other);
            edit(position, position, *text, ChangeKind::Other);
        }
    }
    else {
        edit(position, position, *text, ChangeKind::Other);
    }

    const std::size_t end = std::min(position + cleanText(*text, !m_multiline).size(), m_document.size());
    setSelection(position, end, false);
    forceActiveFocus(FocusReason::Pointer);
    event.accept(event.action());
}

void TextEdit::pointerCancelled()
{
    m_mayDragText = false;

    if (std::exchange(m_touching, false)) {
        Flickable::pointerCancelled();
    }

    m_selecting = false;
    setKeepsGrab(false);
}

// The keyboard.

void TextEdit::keyPressed(KeyEvent& event)
{
    if (isComposing()) {
        // The input method's: the Return that ends a composition is not one of the text.
        return;
    }

    // A handler of the script first: it takes the key, or lets it go on with `ignore()`.
    Flickable::keyPressed(event);

    if (event.accepted) {
        return;
    }

    event.accepted = true;
    const bool mac = scene() != nullptr && scene()->host().conventions().mac;
    const auto held = [&](Modifiers modifier) {
        return (event.modifiers & modifier) != 0;
    };
    const bool shift = held(modifiers::Shift);
    // AltGr is Ctrl+Alt on Windows: it types.
    const bool command = mac ? held(modifiers::Super) : held(modifiers::Control) && !held(modifiers::Alt);
    const bool word = mac ? held(modifiers::Alt) : command;
    const bool edits = !m_readOnly;

    switch (event.key) {
        case keys::Left:
        case keys::Right: {
            // The direction of the paragraph says which side the next character is on.
            const bool rightToLeft = isRightToLeft();
            const bool ahead = (event.key == keys::Right) != rightToLeft;

            if (mac && command) {
                const CaretPlace caret = caretPlace();
                const TextLayout& layout = layoutOf(caret.paragraph);

                if (ahead) {
                    const TextLayout::Hit end = layout.lineEnd(caret.line);
                    moveCaret(m_document.positionOf({caret.paragraph, fromDisplay(caret.paragraph, end.position)}),
                              shift,
                              end.upstream);
                }
                else {
                    moveCaret(m_document.positionOf(
                                  {caret.paragraph, fromDisplay(caret.paragraph, layout.lines[caret.line].start)}),
                              shift);
                }
            }
            else if (word) {
                moveCaret(ahead ? nextWord(m_caret, mac) : previousWord(m_caret), shift);
            }
            else if (!shift && hasSelection()) {
                moveCaret(ahead ? selectionEnd() : selectionStart(), false);
            }
            else {
                moveCaret(ahead ? next(m_caret) : previous(m_caret), shift);
            }

            return;
        }
        case keys::Up:
        case keys::Down:
            if (mac && command) {
                moveCaret(event.key == keys::Up ? 0 : m_document.size(), shift);
                return;
            }

            if (!m_multiline) {
                // The control around it may have a use for them (the steps of a number).
                break;
            }

            moveLines(event.key == keys::Up ? -1 : 1, shift);
            return;
        case keys::PageUp:
        case keys::PageDown: {
            if (!m_multiline) {
                break;
            }

            const int lines = std::max(1, int(height() / std::max(1.0f, m_lineHeight)) - 1);
            moveLines(event.key == keys::PageUp ? -lines : lines, shift);
            return;
        }
        case keys::Home:
        case keys::End: {
            const bool end = event.key == keys::End;

            if (command) {
                moveCaret(end ? m_document.size() : 0, shift);
                return;
            }

            const CaretPlace caret = caretPlace();
            const TextLayout& layout = layoutOf(caret.paragraph);

            if (layout.lines.empty()) {
                return;
            }

            const TextLayout::Hit target =
                end ? layout.lineEnd(caret.line) : TextLayout::Hit{layout.lines[caret.line].start, false};
            moveCaret(m_document.positionOf({caret.paragraph, fromDisplay(caret.paragraph, target.position)}),
                      shift,
                      target.upstream);
            return;
        }
        case keys::Backspace:
        case keys::Delete: {
            const bool back = event.key == keys::Backspace;

            if (!back && shift && !mac) {
                cut();
                return;
            }

            if (!edits) {
                break;
            }

            if (hasSelection()) {
                edit(selectionStart(), selectionEnd(), {}, ChangeKind::Other);
            }
            else if (back) {
                const std::size_t start = mac && command
                                              ? m_document.positionOf({m_document.placeOf(m_caret).paragraph, 0})
                                          : word ? previousWord(m_caret)
                                                 : previous(m_caret);
                edit(start, m_caret, {}, word || command ? ChangeKind::Other : ChangeKind::Backspace);
            }
            else {
                edit(m_caret,
                     word ? nextWord(m_caret, true) : next(m_caret),
                     {},
                     word ? ChangeKind::Other : ChangeKind::Delete);
            }

            return;
        }
        case keys::Insert:
            if (command) {
                copy();
                return;
            }

            if (shift && edits) {
                requestPaste(ClipboardKind::Clipboard);
                return;
            }

            break;
        case keys::Return:
        case keys::KeypadEnter:
            if (m_multiline && edits && !command && !held(modifiers::Alt)) {
                edit(selectionStart(), selectionEnd(), "\n", ChangeKind::Other);
                return;
            }

            if (edits && (!m_multiline || command)) {
                accepted.emit();
            }

            // Also for who is around it (the main button of a dialog).
            break;
        case keys::Tab:
            if (m_tabInserts && m_multiline && edits && !shift && !command && !held(modifiers::Alt)) {
                edit(selectionStart(), selectionEnd(), "\t", ChangeKind::Other);
                return;
            }

            break;
        default: {
            // The keys without a character have the codes of SDL from 0x40000000.
            const bool printable = event.key >= keys::Space && event.key < 0x40000000 && event.key != keys::Delete;

            if (!printable) {
                break;
            }

            if (!command) {
                // The text comes with a TextInput; the key is of nobody else (a Space would scroll the page). U25: Alt alone
                // types nothing outside macOS (AltGr is Ctrl+Alt): Alt and a letter are for the menus.
                if (edits && !held(modifiers::Super) && (mac || !held(modifiers::Alt) || held(modifiers::Control))) {
                    return;
                }

                break;
            }

            // The letter of the key; of a keyboard of another script, the one in its place on the American one.
            constexpr std::uint32_t ScancodeA = 4;
            constexpr std::uint32_t Letters = 26;
            Key letter = event.key;

            if (letter > 0x7f && event.scancode >= ScancodeA && event.scancode < ScancodeA + Letters) {
                letter = keys::character(U'a') + (event.scancode - ScancodeA);
            }

            switch (letter) {
                case 'a':
                    selectAll();
                    return;
                case 'c':
                    copy();
                    return;
                case 'x':
                    cut();
                    return;
                case 'v':
                    if (edits) {
                        requestPaste(ClipboardKind::Clipboard);
                        return;
                    }

                    break;
                case 'z':
                    if (edits) {
                        shift ? redo() : undo();
                        return;
                    }

                    break;
                case 'y':
                    if (edits && !mac) {
                        redo();
                        return;
                    }

                    break;
                default:
                    break;
            }

            break;
        }
    }

    event.ignore();
}

void TextEdit::textInput(TextEvent& event)
{
    if (m_readOnly) {
        event.ignore();
        return;
    }

    if (isComposing()) {
        // Its result.
        m_composition.clear();
        compositionChanged();
    }

    edit(selectionStart(), selectionEnd(), event.text, ChangeKind::Typing);
    reportEdit();
}

void TextEdit::textComposition(CompositionEvent& event)
{
    if (m_readOnly || (event.text.empty() && !isComposing())) {
        return;
    }

    if (!isComposing() && hasSelection()) {
        edit(selectionStart(), selectionEnd(), {}, ChangeKind::Other);
    }

    m_composition = cleanText(event.text, true);
    m_compositionStart = offsetOfCharacter(m_composition, event.start);
    m_compositionEnd = std::max(m_compositionStart, offsetOfCharacter(m_composition, event.start + event.length));
    compositionChanged();
    follow();
    reportEdit();
}

void TextEdit::compositionChanged()
{
    TextParagraph& paragraph = m_document.paragraph(m_document.placeOf(m_caret).paragraph);
    paragraph.layout.reset();
    paragraph.measured = false;
    requestPolish();
    requestArrange();
    update();
}

void TextEdit::commitComposition()
{
    if (!isComposing()) {
        return;
    }

    const std::string text = std::exchange(m_composition, {});
    compositionChanged();

    if (scene() != nullptr) {
        // The input method forgets it.
        scene()->input().restartTextInput(*this);
    }

    edit(m_caret, m_caret, text, ChangeKind::Typing);
    reportEdit();
}

void TextEdit::dropComposition()
{
    if (!isComposing()) {
        return;
    }

    m_composition.clear();
    compositionChanged();

    if (scene() != nullptr) {
        scene()->input().restartTextInput(*this);
    }

    reportEdit();
}

} // namespace ikizama::gui
