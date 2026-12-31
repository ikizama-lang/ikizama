// The changes of the text of a TextEdit: their history, undo and redo, the clipboard.
#include "items/textedit.h"

#include "items/scene.h"
#include "text/textmask.h"
#include "text/textsegments.h"

#include <algorithm>
#include <utility>

namespace ikizama::gui {

namespace {

// The history of the changes is cut at its start past these.
constexpr std::size_t MaximumChanges = 10000;
constexpr std::size_t MaximumHistoryBytes = std::size_t{64} * 1024 * 1024;

bool isSpace(char byte)
{
    return byte == ' ' || byte == '\t' || byte == '\n';
}

} // namespace

// The changes.

void TextEdit::apply(std::size_t start, std::size_t end, std::string_view text)
{
    // U29: from the paragraph of the change the colors of the syntax are not known.
    m_highlighted = std::min(m_highlighted, m_document.placeOf(std::min(start, m_document.size())).paragraph);
    m_document.replace(start, end, text);

    if (m_pasteRange) {
        // Where the paste goes: moved by what changes before it; what is written there comes after it.
        auto& [from, to] = *m_pasteRange;

        if (end <= from && start < from) {
            from = from - (end - start) + text.size();
            to = to - (end - start) + text.size();
        }
        else if (start < to) {
            from = std::min(from, start);
            to = from;
        }
    }

    requestPolish();
    requestArrange();
    update();
}

void TextEdit::remember(Change change)
{
    // What was undone is lost.
    while (m_undone > 0) {
        m_historyBytes -= m_history.back().removed.size() + m_history.back().inserted.size();
        m_history.pop_back();
        --m_undone;
    }

    const std::size_t bytes = change.removed.size() + change.inserted.size();

    if (!std::exchange(m_break, false) && !m_history.empty() && m_history.back().kind == change.kind) {
        Change& last = m_history.back();
        bool joined = false;

        if (change.kind == ChangeKind::Typing && change.removed.empty() &&
            change.position == last.position + last.inserted.size()) {
            // A word at a time: the one after a space is another change.
            const bool nextWord = !last.inserted.empty() && isSpace(last.inserted.back()) && !change.inserted.empty() &&
                                  !isSpace(change.inserted.front());
            if (!nextWord) {
                last.inserted += change.inserted;
                joined = true;
            }
        }
        else if (change.kind == ChangeKind::Backspace && change.position + change.removed.size() == last.position) {
            last.removed.insert(0, change.removed);
            last.position = change.position;
            joined = true;
        }
        else if (change.kind == ChangeKind::Delete && change.position == last.position) {
            last.removed += change.removed;
            joined = true;
        }

        if (joined) {
            last.caretAfter = change.caretAfter;
            m_historyBytes += bytes;
            return;
        }
    }

    m_historyBytes += bytes;
    m_history.push_back(std::move(change));
    std::size_t forgotten = 0;

    while (forgotten + 1 < m_history.size() &&
           (m_history.size() - forgotten > MaximumChanges || m_historyBytes > MaximumHistoryBytes)) {
        m_historyBytes -= m_history[forgotten].removed.size() + m_history[forgotten].inserted.size();
        ++forgotten;
    }

    m_history.erase(m_history.begin(), m_history.begin() + std::ptrdiff_t(forgotten));
}

bool TextEdit::edit(std::size_t start, std::size_t end, std::string_view text, ChangeKind kind)
{
    // U29: a binding of the text that waits (its source changed by an earlier change, `controls::TextArea`) goes first:
    // evaluated after this change it would undo it. It writes the same text, unless the program changed it meanwhile.
    settleProperty(TextEditProperties::text);
    end = std::min(end, m_document.size());
    start = std::min(start, end);
    std::string inserted = cleanText(text, !m_multiline);

    if (m_maximumLength > 0 && !inserted.empty()) {
        const std::size_t kept =
            m_document.characters() - (m_document.characterOf(end) - m_document.characterOf(start));
        const std::size_t room = m_maximumLength > kept ? m_maximumLength - kept : 0;

        if (countCharacters(inserted) > room) {
            inserted.resize(graphemeAt(inserted, offsetOfCharacter(inserted, room)));

            if (inserted.empty()) {
                return false;
            }
        }
    }

    std::size_t caret = start + inserted.size();

    if (!m_mask.empty() && !m_multiline) {
        const std::string before = m_document.text();
        const std::string without = before.substr(0, start) + before.substr(end);
        const MaskedText masked =
            applyMask(m_mask, std::string(without).insert(start, inserted), caret, !inserted.empty());
        if (!inserted.empty() && masked.text == applyMask(m_mask, without, start, true).text) {
            // No place takes what was typed.
            return false;
        }

        std::size_t prefix = 0;

        while (prefix < std::min(before.size(), masked.text.size()) && before[prefix] == masked.text[prefix]) {
            ++prefix;
        }

        std::size_t suffix = 0;

        while (suffix < std::min(before.size(), masked.text.size()) - prefix &&
               before[before.size() - 1 - suffix] == masked.text[masked.text.size() - 1 - suffix]) {
            ++suffix;
        }

        // Whole characters.
        const auto continues = [](const std::string& bytes, std::size_t at) {
            return at < bytes.size() && (static_cast<unsigned char>(bytes[at]) & 0xC0) == 0x80;
        };

        while (prefix > 0 && (continues(before, prefix) || continues(masked.text, prefix))) {
            --prefix;
        }

        while (suffix > 0 &&
               (continues(before, before.size() - suffix) || continues(masked.text, masked.text.size() - suffix))) {
            --suffix;
        }

        start = prefix;
        end = before.size() - suffix;
        inserted = masked.text.substr(prefix, masked.text.size() - suffix - prefix);
        caret = masked.caret;
    }

    if (start == end && inserted.empty()) {
        if (caret != m_caret || hasSelection()) {
            moveCaret(snapped(caret), false);
        }

        return false;
    }

    Change change{start, m_document.text(start, end), inserted, m_anchor, m_caret, caret, kind};
    apply(start, end, inserted);
    caret = snapped(caret);
    change.caretAfter = caret;
    remember(std::move(change));
    m_caret = caret;
    m_anchor = caret;
    m_upstream = false;
    m_column.reset();
    follow();
    textEdited();
    return true;
}

void TextEdit::textEdited()
{
    propertyChanged(TextEditProperties::text);
    reportEdit();
    edited.emit();
}

bool TextEdit::insert(std::string_view text)
{
    dropComposition();
    return edit(selectionStart(), selectionEnd(), text, ChangeKind::Other);
}

bool TextEdit::remove(std::size_t start, std::size_t end)
{
    dropComposition();
    start = snapped(std::min(start, m_document.size()));
    end = snapped(std::min(end, m_document.size()));
    return start < end && edit(start, end, {}, ChangeKind::Other);
}

void TextEdit::undo()
{
    dropComposition();
    settleProperty(TextEditProperties::text);

    if (!canUndo()) {
        return;
    }

    const Change& change = m_history[m_history.size() - 1 - m_undone];
    ++m_undone;
    apply(change.position, change.position + change.inserted.size(), change.removed);
    m_column.reset();
    setSelection(change.anchorBefore, change.caretBefore, false);
    textEdited();
}

void TextEdit::redo()
{
    dropComposition();
    settleProperty(TextEditProperties::text);

    if (!canRedo()) {
        return;
    }

    const Change& change = m_history[m_history.size() - m_undone];
    --m_undone;
    apply(change.position, change.position + change.removed.size(), change.inserted);
    m_column.reset();
    setSelection(change.caretAfter, change.caretAfter, false);
    textEdited();
}

std::string TextEdit::selectedText() const
{
    return m_password ? std::string() : m_document.text(selectionStart(), selectionEnd());
}

void TextEdit::copy()
{
    if (hasSelection() && !m_password && scene() != nullptr) {
        scene()->host().setClipboardText(ClipboardKind::Clipboard, selectedText());
    }
}

void TextEdit::cut()
{
    if (hasSelection() && !m_password && !m_readOnly && scene() != nullptr) {
        copy();
        edit(selectionStart(), selectionEnd(), {}, ChangeKind::Other);
    }
}

void TextEdit::paste()
{
    dropComposition();
    requestPaste(ClipboardKind::Clipboard);
}

void TextEdit::requestPaste(ClipboardKind kind)
{
    if (scene() == nullptr) {
        return;
    }

    m_pasteRange = {selectionStart(), selectionEnd()};
    const std::weak_ptr<Item> weak = weak_from_this();
    scene()->host().requestClipboardText(kind, [weak, request = ++m_pasteRequest](const std::string& text) {
        const std::shared_ptr<Item> item = weak.lock();
        auto* self = static_cast<TextEdit*>(item.get());

        if (self == nullptr || request != self->m_pasteRequest || !self->m_pasteRange) {
            return;
        }

        const auto [start, end] = *std::exchange(self->m_pasteRange, std::nullopt);

        if (text.empty()) {
            return;
        }

        self->commitComposition();
        // The system may take a while to answer: what was typed meanwhile comes after the paste, and so does the caret.
        const std::size_t size = self->m_document.size();
        const std::size_t after = self->m_caret > end ? self->m_caret - end : 0;

        if (self->edit(start, end, text, ChangeKind::Other) && after > 0) {
            const std::size_t inserted = self->m_document.size() + (end - start) - size;
            self->moveCaret(self->snapped(start + inserted + after), false);
        }
    });
}

void TextEdit::reportEdit()
{
    const auto report = [this](auto& reported, auto value, const PropertyKey& key) {
        if (reported != value) {
            reported = value;
            propertyChanged(key);
        }
    };
    const bool selection = m_reported.caret != m_caret || m_reported.anchor != m_anchor;
    report(m_reported.caret, m_caret, TextEditProperties::cursorPosition);
    m_reported.anchor = m_anchor;

    if (selection) {
        propertyChanged(TextEditProperties::selection);
    }

    report(m_reported.undo, canUndo(), TextEditProperties::canUndo);
    report(m_reported.redo, canRedo(), TextEditProperties::canRedo);
    report(m_reported.composing, isComposing(), TextEditProperties::composing);
}

} // namespace ikizama::gui
