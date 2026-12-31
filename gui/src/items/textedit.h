#pragma once

// U22: the text field (docs/textedit.md): a text edited as in an application of the system, on one line or on more. The
// controls of the library (`controls::TextField`, `TextArea`) put it in a box; by itself it draws the text, the selection
// and the caret only.
//
// It is a Flickable on its text: the wheel, a finger and the scroll bars scroll it, and it follows its caret. The text is
// a TextDocument (text/textdocument.h): each paragraph is laid out on its own when it comes into view, so that typing in a
// large text costs the layout of one paragraph; the height of the others is an estimate until they are seen, and the view
// stays on what it shows when an estimate turns out wrong.
//
// Positions are byte offsets in the UTF-8 of the text, on the boundaries of the graphemes.
#include "items/flickable.h"
#include "items/scenehost.h"
#include "items/signal.h"
#include "items/text.h"
#include "text/syntax.h"
#include "text/textdocument.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui {

class TextEdit : public Flickable
{
public:
    TextEdit();
    ~TextEdit() override;

    [[nodiscard]] std::string_view typeName() const override
    {
        return "TextEdit";
    }

    // The text, without what the input method is composing.
    [[nodiscard]] std::string text() const
    {
        return m_document.text();
    }
    // The program's text: what differs is replaced, so that the caret stays where it was; the history of the changes is
    // forgotten. The text in place already changes nothing.
    void setText(std::string_view text);
    [[nodiscard]] const TextDocument& document() const
    {
        return m_document;
    }

    // As for a Text (its maxWidth, maxLines and elide are ignored). The lines wrap by default, at the width of the item.
    [[nodiscard]] const TextStyle& style() const
    {
        return m_style;
    }
    void setStyle(TextStyle style);
    [[nodiscard]] VerticalAlignment verticalAlignment() const
    {
        return m_verticalAlignment;
    }
    // Where the text goes when the item is taller than it.
    void setVerticalAlignment(VerticalAlignment alignment);

    // Return starts a new line (the default). Otherwise the text is one line, which never wraps: its line feeds become
    // spaces, and Return is accepted().
    [[nodiscard]] bool isMultiline() const
    {
        return m_multiline;
    }
    void setMultiline(bool multiline);
    // Its text can be selected and copied, not changed (the program still changes it).
    [[nodiscard]] bool isReadOnly() const
    {
        return m_readOnly;
    }
    void setReadOnly(bool readOnly);
    // A dot for each character; it cannot be copied, and no input method composes it.
    [[nodiscard]] bool isPassword() const
    {
        return m_password;
    }
    void setPassword(bool password);
    // The most characters (code points) the user can write; 0: no limit.
    [[nodiscard]] std::size_t maximumLength() const
    {
        return m_maximumLength;
    }
    void setMaximumLength(std::size_t length);
    // The shape of the text the user writes (text/textmask.h), empty: any. For one line.
    [[nodiscard]] const std::string& mask() const
    {
        return m_mask;
    }
    void setMask(std::string mask);
    [[nodiscard]] TextInputPurpose purpose() const
    {
        return m_purpose;
    }
    void setPurpose(TextInputPurpose purpose);
    // Tab writes a tab instead of moving the focus (Shift+Tab still moves it): an editor of code.
    [[nodiscard]] bool tabInserts() const
    {
        return m_tabInserts;
    }
    void setTabInserts(bool inserts);

    // Shown in the place of a text that is empty, one line.
    [[nodiscard]] const std::string& placeholder() const
    {
        return m_placeholder;
    }
    void setPlaceholder(std::string text);
    [[nodiscard]] const Color& placeholderColor() const
    {
        return m_placeholderColor;
    }
    void setPlaceholderColor(const Color& color);
    [[nodiscard]] const Color& selectionColor() const
    {
        return m_selectionColor;
    }
    void setSelectionColor(const Color& color);
    // The color of the text when not set.
    [[nodiscard]] const std::optional<Color>& cursorColor() const
    {
        return m_cursorColor;
    }
    void setCursorColor(const std::optional<Color>& color);
    [[nodiscard]] float cursorWidth() const
    {
        return m_cursorWidth;
    }
    void setCursorWidth(float width);

    // The caret, and the other end of the selection (the same position when nothing is selected).
    [[nodiscard]] std::size_t cursorPosition() const
    {
        return m_caret;
    }
    [[nodiscard]] std::size_t anchorPosition() const
    {
        return m_anchor;
    }
    void setCursorPosition(std::size_t position)
    {
        select(position, position);
    }
    void select(std::size_t anchor, std::size_t caret);
    void selectAll();
    [[nodiscard]] std::size_t selectionStart() const
    {
        return std::min(m_caret, m_anchor);
    }
    [[nodiscard]] std::size_t selectionEnd() const
    {
        return std::max(m_caret, m_anchor);
    }
    [[nodiscard]] bool hasSelection() const
    {
        return m_caret != m_anchor;
    }
    // Empty for a password.
    [[nodiscard]] std::string selectedText() const;

    // Changes as the user makes them (undone with undo(), limited by the mask and the maximum length), also when it is
    // read-only. False when nothing changed.
    bool insert(std::string_view text);
    bool remove(std::size_t start, std::size_t end);
    void undo();
    void redo();
    [[nodiscard]] bool canUndo() const
    {
        return m_undone < m_history.size();
    }
    [[nodiscard]] bool canRedo() const
    {
        return m_undone > 0;
    }
    void copy();
    void cut();
    void paste();

    // U29: the styles of pieces of the text (docs/textedit.md, "Styles"). A mark styles the bytes [start, end), over the
    // marks before it; it moves with the text (a piece deleted loses it, a text written in it has none). unmark()
    // removes the marks of the piece (all of them by default).
    void mark(std::size_t start, std::size_t end, const TextMarkStyle& style);
    void unmark(std::size_t start = 0, std::size_t end = std::size_t(-1));
    // The colors of the syntax, under the marks; nullptr: none.
    struct Syntax
    {
        explicit Syntax(SyntaxRules rules) : highlighter(std::move(rules))
        {
        }

        SyntaxHighlighter highlighter;
        std::array<TextMarkStyle, SYNTAX_KINDS> styles;
    };
    [[nodiscard]] const std::shared_ptr<const Syntax>& syntax() const
    {
        return m_syntax;
    }
    void setSyntax(std::shared_ptr<const Syntax> syntax);
    // U29: the next place of the text (from `from` on, or before it backwards, around the end), npos when it is not there;
    // without `matchCase` the letters are compared as lower case (of ASCII and of the other scripts that ICU knows).
    [[nodiscard]] std::size_t find(std::string_view text, std::size_t from, bool backwards, bool matchCase) const;

    // What the input method is composing, shown at the caret; empty: nothing.
    [[nodiscard]] const std::string& composition() const
    {
        return m_composition;
    }
    [[nodiscard]] bool isComposing() const
    {
        return !m_composition.empty();
    }

    // The caret, in the units of the item (out of it when it is scrolled away).
    [[nodiscard]] Rect cursorRect() const;
    [[nodiscard]] Rect rectOf(std::size_t position) const;
    // The position nearest to a point of the item.
    [[nodiscard]] std::size_t positionAt(Point point) const;

    // The user changed the text: typed, deleted, pasted, undone.
    Signal<> edited;
    // Return on one line (on more, Return with Ctrl).
    Signal<> accepted;

    [[nodiscard]] bool acceptsTextInput() const override
    {
        return !m_readOnly;
    }
    [[nodiscard]] TextInputPurpose textInputPurpose() const override
    {
        return m_password ? TextInputPurpose::Password : m_purpose;
    }
    [[nodiscard]] Rect textInputArea() const override;
    [[nodiscard]] float baselineOffset() const override;
    void describe(ItemDescription& description) const override;
    // U28: a text box whose value is its text (dots for a password); a screen reader sets it, or replaces the selection.
    void accessible(AccessibleInfo& info) const override;
    bool accessibleAction(const AccessibleActionRequest& request) override;

protected:
    void paint(RenderList& list) const override;
    void polish() override;
    void arrange() override;
    void geometryChanged() override;
    void sceneChanged() override;
    void focusChanged(FocusReason reason) override;
    void pointerPressed(PointerEvent& event) override;
    void pointerMoved(PointerEvent& event) override;
    void pointerReleased(PointerEvent& event) override;
    void pointerCancelled() override;
    void keyPressed(KeyEvent& event) override;
    void textInput(TextEvent& event) override;
    void textComposition(CompositionEvent& event) override;
    void animate(double seconds) override;
    [[nodiscard]] bool drawsContent() const override
    {
        return true;
    }

private:
    using Place = TextDocument::Place;

    enum class ChangeKind : std::uint8_t {
        Typing,
        Backspace,
        Delete,
        // Undone by itself: a paste, a new line.
        Other,
    };
    // A change of the history: `inserted` took the place of `removed` at the position.
    struct Change
    {
        std::size_t position = 0;
        std::string removed;
        std::string inserted;
        std::size_t anchorBefore = 0;
        std::size_t caretBefore = 0;
        std::size_t caretAfter = 0;
        ChangeKind kind = ChangeKind::Other;
    };
    // The caret in the content: its line is [top, top + height).
    struct CaretPlace
    {
        std::size_t paragraph = 0;
        std::uint32_t line = 0;
        float x = 0;
        double top = 0;
        float height = 0;
    };
    struct ContentHit
    {
        std::size_t position = 0;
        bool upstream = false;
    };
    // What a press extends the selection by.
    enum class Granularity : std::uint8_t {
        Character,
        Word,
        Paragraph,
    };

    // The layout. mutable: a question on the geometry lays out the paragraphs it needs.
    [[nodiscard]] FontCollection* fonts() const;
    [[nodiscard]] TextStyle paragraphStyle() const;
    // The width where the lines wrap; 0: they do not.
    [[nodiscard]] float wrapWidth() const;
    // Every paragraph is to be laid out again.
    void layoutChanged();
    // After a change of the style or of the width: the sizes are estimates again.
    void refreshLayout() const;
    // The paragraph laid out (an empty layout without fonts).
    [[nodiscard]] const TextLayout& layoutOf(std::size_t paragraph) const;
    void measureAll() const;
    // Lays out the paragraphs in the view, keeping what it shows in place.
    void layoutVisible();
    void updateExtent();
    // True when the view moved.
    bool revealCaret();
    // The view back at the start of the text (a field left by the focus).
    void showStart();
    // The text of a paragraph as it is shown (dots, what is being composed) and its positions there.
    [[nodiscard]] std::size_t toDisplay(const Place& place) const;
    [[nodiscard]] std::size_t fromDisplay(std::size_t paragraph, std::size_t offset) const;
    [[nodiscard]] float paragraphLeft(const TextParagraph& paragraph) const;
    // Where the content starts in the item, by the vertical alignment.
    [[nodiscard]] float contentTop() const;
    [[nodiscard]] CaretPlace caretPlace(std::size_t position, bool upstream) const;
    [[nodiscard]] CaretPlace caretPlace() const;
    [[nodiscard]] ContentHit hitParagraph(std::size_t paragraph, Point point) const;
    [[nodiscard]] ContentHit hit(Point point) const;

    // The caret.
    void moveCaret(std::size_t position, bool extend, bool upstream = false, bool keepColumn = false);
    void moveLines(int lines, bool extend);
    [[nodiscard]] std::size_t next(std::size_t position) const;
    [[nodiscard]] std::size_t previous(std::size_t position) const;
    [[nodiscard]] std::size_t nextWord(std::size_t position, bool end) const;
    [[nodiscard]] std::size_t previousWord(std::size_t position) const;
    [[nodiscard]] std::pair<std::size_t, std::size_t> around(std::size_t position, Granularity granularity) const;
    [[nodiscard]] bool isRightToLeft() const;
    void extendSelectionTo(Point point);
    void restartBlink();
    void scheduleBlink();
    // The position, or the next boundary of a grapheme.
    [[nodiscard]] std::size_t snapped(std::size_t position) const;
    void setSelection(std::size_t anchor, std::size_t caret, bool upstream);

    // The changes.
    bool edit(std::size_t start, std::size_t end, std::string_view text, ChangeKind kind);
    // U26: the text dragged over it, and dropped.
    void dragEnter(DragEvent& event) override;
    void dragMove(DragEvent& event) override;
    void dragLeave() override;
    void dragDrop(DragEvent& event) override;
    void apply(std::size_t start, std::size_t end, std::string_view text);
    void remember(Change change);
    void textEdited();
    void compositionChanged();
    // What was being composed becomes text (a click, the focus that goes), or is dropped.
    void commitComposition();
    void dropComposition();
    void requestPaste(ClipboardKind kind);
    // U14: tells the graph of the changes of the caret, the selection, the history and the composition.
    void reportEdit();
    // A change that the caret follows.
    void follow();
    // U29: the index of the style in the table (the same style the same index).
    std::uint16_t styleIndex(const TextMarkStyle& style);
    // Highlights the paragraphs up to `last` whose state is not known (from m_highlighted on); a paragraph that changes
    // is laid out again.
    void highlightUpTo(std::size_t last) const;
    // The spans of a paragraph with its styles (the syntax, then the marks).
    [[nodiscard]] std::vector<TextSpan> styledSpans(const TextParagraph& paragraph) const;
    // The paragraphs from the first to the last are laid out again.
    void relayout(std::size_t first, std::size_t last);

    mutable TextDocument m_document;
    TextStyle m_style;
    VerticalAlignment m_verticalAlignment = VerticalAlignment::Top;
    bool m_multiline = true;
    bool m_readOnly = false;
    bool m_password = false;
    bool m_tabInserts = false;
    std::size_t m_maximumLength = 0;
    std::string m_mask;
    TextInputPurpose m_purpose = TextInputPurpose::Text;
    std::string m_placeholder;
    Color m_placeholderColor{0.5f, 0.5f, 0.5f, 1};
    // Laid out when it is drawn.
    mutable std::unique_ptr<TextLayout> m_placeholderLayout;
    Color m_selectionColor{0.35f, 0.6f, 1.0f, 0.4f};
    std::optional<Color> m_cursorColor;
    float m_cursorWidth = 1;
    // U29.
    std::vector<TextMarkStyle> m_markStyles;
    std::shared_ptr<const Syntax> m_syntax;
    // The first paragraph whose colors of the syntax may not be those of the state before it.
    mutable std::size_t m_highlighted = 0;

    std::size_t m_caret = 0;
    std::size_t m_anchor = 0;
    // The caret is at the end of the line before the one that its position starts (TextLayout::hitAt()).
    bool m_upstream = false;
    // Where the caret goes back to across shorter lines, while it moves up and down.
    std::optional<float> m_column;
    bool m_caretShown = true;
    std::uint64_t m_blinkTimer = 0;
    // A timer that fires after it was replaced has another one.
    std::uint64_t m_blinkGeneration = 0;
    int m_blinks = 0;

    // What the input method composes is in the layout of the paragraph of the caret, not in the document.
    std::string m_composition;
    // In the composition (bytes): the part being converted, at whose end the caret is.
    std::size_t m_compositionStart = 0;
    std::size_t m_compositionEnd = 0;

    // The changes, the last m_undone of them undone. m_break: the next one is not joined to the last.
    std::vector<Change> m_history;
    std::size_t m_undone = 0;
    std::size_t m_historyBytes = 0;
    bool m_break = true;

    // The layout: what the paragraphs were laid out for.
    mutable bool m_stale = true;
    mutable float m_wrapWidth = 0;
    mutable float m_lineHeight = 0;
    mutable float m_characterWidth = 0;
    mutable float m_baseline = 0;
    mutable std::size_t m_layouts = 0;
    bool m_reveal = false;

    // The press of the mouse that selects: what it took first.
    bool m_selecting = false;
    // U26: a press in the selection may drag its text (else, released, it puts the caret there); the drag, the part of
    // the text it took, where the text dragged over the field would go.
    bool m_mayDragText = false;
    Point m_pressScene;
    std::shared_ptr<Drag> m_textDrag;
    std::pair<std::size_t, std::size_t> m_dragged;
    bool m_droppedHere = false;
    std::optional<std::size_t> m_dropCaret;
    bool startTextDrag(const PointerEvent& event);
    void textDragFinished(DropAction action);
    [[nodiscard]] bool takesTextDrag(const DragEvent& event) const;
    Granularity m_granularity = Granularity::Character;
    std::pair<std::size_t, std::size_t> m_pressed;
    Point m_pointer;
    double m_scrolledAt = 0;
    bool m_touching = false;
    // Where a text of the clipboard asked for goes, kept through the changes made until it comes; the last request.
    std::optional<std::pair<std::size_t, std::size_t>> m_pasteRange;
    std::uint64_t m_pasteRequest = 0;

    struct Reported
    {
        std::size_t caret = 0;
        std::size_t anchor = 0;
        bool undo = false;
        bool redo = false;
        bool composing = false;
    } m_reported;
};

// The properties of a TextEdit for the reactive graph, by their keys; those of its style are TextProperties. The text, the caret, the selection and the history
// follow the user.
struct TextEditProperties : FlickableProperties
{
    static constexpr PropertyKey text{"text"};
    static constexpr PropertyKey multiline{"multiline"};
    static constexpr PropertyKey readOnly{"readOnly"};
    static constexpr PropertyKey password{"password"};
    static constexpr PropertyKey maximumLength{"maximumLength"};
    static constexpr PropertyKey mask{"mask"};
    static constexpr PropertyKey purpose{"purpose"};
    static constexpr PropertyKey tabInserts{"tabInserts"};
    static constexpr PropertyKey placeholder{"placeholder"};
    static constexpr PropertyKey placeholderColor{"placeholderColor"};
    static constexpr PropertyKey selectionColor{"selectionColor"};
    static constexpr PropertyKey cursorColor{"cursorColor"};
    static constexpr PropertyKey cursorWidth{"cursorWidth"};
    // The position of the caret, and the ends of the selection with the text in it.
    static constexpr PropertyKey cursorPosition{"cursorPosition"};
    static constexpr PropertyKey selection{"selection"};
    static constexpr PropertyKey canUndo{"canUndo"};
    static constexpr PropertyKey canRedo{"canRedo"};
    static constexpr PropertyKey composing{"composing"};
    // U29.
    static constexpr PropertyKey syntax{"syntax"};
};

} // namespace ikizama::gui
