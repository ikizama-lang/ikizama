// The styles of parts of the text of a TextEdit (marks, the colors of a syntax) and the search in it.
#include "items/textedit.h"

#include <unicode/uchar.h>

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace ikizama::gui {

// U29: the styles of pieces of the text.

std::uint16_t TextEdit::styleIndex(const TextMarkStyle& style)
{
    const auto found = std::find(m_markStyles.begin(), m_markStyles.end(), style);

    if (found != m_markStyles.end()) {
        return std::uint16_t(found - m_markStyles.begin());
    }

    // So many styles: those that no mark has any more are forgotten first.
    if (m_markStyles.size() >= 0xffff) {
        std::vector<bool> used(m_markStyles.size(), false);

        for (std::size_t index = 0; index < m_document.paragraphCount(); ++index) {
            for (const TextMark& mark : m_document.paragraph(index).marks) {
                used[mark.style] = true;
            }
        }

        for (std::size_t index = 0; index < used.size(); ++index) {
            if (!used[index]) {
                m_markStyles[index] = style;
                return std::uint16_t(index);
            }
        }

        throw std::length_error("too many styles in a text");
    }

    m_markStyles.push_back(style);
    return std::uint16_t(m_markStyles.size() - 1);
}

void TextEdit::relayout(std::size_t first, std::size_t last)
{
    m_document.forEachParagraph(first, last, [](std::size_t, TextParagraph& paragraph) {
        paragraph.layout.reset();
        paragraph.measured = false;
        return true;
    });

    requestPolish();
    requestArrange();
    update();
}

void TextEdit::mark(std::size_t start, std::size_t end, const TextMarkStyle& style)
{
    end = std::min(end, m_document.size());

    if (start >= end) {
        return;
    }

    const std::uint16_t index = styleIndex(style);
    const Place from = m_document.placeOf(start);
    const Place to = m_document.placeOf(end);

    m_document.forEachParagraph(from.paragraph, to.paragraph, [&](std::size_t paragraph, TextParagraph& marked) {
        const std::size_t begin = paragraph == from.paragraph ? from.offset : 0;
        const std::size_t finish = paragraph == to.paragraph ? to.offset : marked.text.size();

        if (begin < finish) {
            marked.marks.push_back({std::uint32_t(begin), std::uint32_t(finish), index});
        }

        return true;
    });
    relayout(from.paragraph, to.paragraph);
}

void TextEdit::unmark(std::size_t start, std::size_t end)
{
    end = std::min(end, m_document.size());

    if (start >= end) {
        return;
    }

    const Place from = m_document.placeOf(start);
    const Place to = m_document.placeOf(end);
    bool changed = false;

    m_document.forEachParagraph(from.paragraph, to.paragraph, [&](std::size_t paragraph, TextParagraph& marked) {
        if (marked.marks.empty()) {
            return true;
        }

        const auto begin = std::uint32_t(paragraph == from.paragraph ? from.offset : 0);
        const auto finish =
            std::uint32_t(paragraph == to.paragraph ? to.offset : std::numeric_limits<std::uint32_t>::max());
        std::vector<TextMark> kept;
        bool touched = false;

        for (const TextMark& mark : marked.marks) {
            if (mark.end <= begin || mark.start >= finish) {
                kept.push_back(mark);
                continue;
            }

            touched = true;

            // What is left of it on each side.
            if (mark.start < begin) {
                kept.push_back({mark.start, begin, mark.style});
            }

            if (mark.end > finish) {
                kept.push_back({finish, mark.end, mark.style});
            }
        }

        if (touched) {
            marked.marks = std::move(kept);
            // Only the paragraphs whose marks changed are laid out again.
            marked.layout.reset();
            marked.measured = false;
            changed = true;
        }

        return true;
    });

    if (changed) {
        requestPolish();
        requestArrange();
        update();
    }
}

void TextEdit::setSyntax(std::shared_ptr<const Syntax> syntax)
{
    if (syntax == m_syntax) {
        return;
    }

    m_syntax = std::move(syntax);
    m_highlighted = 0;

    m_document.forEachParagraph(0, m_document.paragraphCount(), [](std::size_t, TextParagraph& paragraph) {
        paragraph.highlighted = false;
        paragraph.syntax.clear();
        paragraph.layout.reset();
        paragraph.measured = false;
        return true;
    });
    requestPolish();
    requestArrange();
    update();
}

void TextEdit::highlightUpTo(std::size_t last) const
{
    if (m_syntax == nullptr || m_document.paragraphCount() == 0) {
        return;
    }

    last = std::min(last, m_document.paragraphCount() - 1);
    SyntaxState state = m_highlighted == 0 ? 0 : m_document.paragraph(m_highlighted - 1).syntaxExit;

    m_document.forEachParagraph(m_highlighted, last, [&](std::size_t, TextParagraph& paragraph) {
        if (!paragraph.highlighted || paragraph.syntaxEntry != state) {
            std::vector<SyntaxRun> runs;
            paragraph.syntaxExit = m_syntax->highlighter.highlight(paragraph.text, state, runs);
            paragraph.syntaxEntry = state;
            paragraph.highlighted = true;

            if (runs != paragraph.syntax) {
                paragraph.syntax = std::move(runs);
                paragraph.layout.reset();
                paragraph.measured = false;
            }
        }

        state = paragraph.syntaxExit;
        return true;
    });
    m_highlighted = std::max(m_highlighted, last + 1);
}

std::vector<TextSpan> TextEdit::styledSpans(const TextParagraph& paragraph) const
{
    // The places where a style starts or ends.
    std::vector<std::uint32_t> cuts{0, std::uint32_t(paragraph.text.size())};

    for (const SyntaxRun& run : paragraph.syntax) {
        cuts.push_back(run.start);
        cuts.push_back(run.end);
    }

    for (const TextMark& mark : paragraph.marks) {
        cuts.push_back(mark.start);
        cuts.push_back(mark.end);
    }

    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    const auto apply = [](TextSpan& span, const TextMarkStyle& style) {
        if (style.color) {
            span.color = style.color;
        }

        if (style.weight) {
            span.weight = style.weight;
        }

        if (style.italic) {
            span.italic = style.italic;
        }

        span.underline = span.underline || style.underline;
        span.strikethrough = span.strikethrough || style.strikethrough;
    };
    std::vector<TextSpan> spans;
    std::size_t run = 0;

    for (std::size_t index = 0; index + 1 < cuts.size(); ++index) {
        const std::uint32_t start = cuts[index];
        const std::uint32_t end = std::min<std::uint32_t>(cuts[index + 1], std::uint32_t(paragraph.text.size()));

        if (start >= end) {
            continue;
        }

        TextSpan span;
        span.text = paragraph.text.substr(start, end - start);

        while (run < paragraph.syntax.size() && paragraph.syntax[run].end <= start) {
            ++run;
        }

        if (m_syntax != nullptr && run < paragraph.syntax.size() && paragraph.syntax[run].start <= start) {
            apply(span, m_syntax->styles[std::size_t(paragraph.syntax[run].kind)]);
        }

        for (const TextMark& mark : paragraph.marks) {
            if (mark.start <= start && mark.end >= end) {
                apply(span, m_markStyles[mark.style]);
            }
        }

        spans.push_back(std::move(span));
    }

    if (spans.empty()) {
        spans.emplace_back();
    }

    return spans;
}

std::size_t TextEdit::find(std::string_view text, std::size_t from, bool backwards, bool matchCase) const
{
    if (text.empty() || m_password) {
        return std::string::npos;
    }

    const std::string whole = m_document.text();
    from = std::min(from, whole.size());
    // The length in bytes of a match of `text` at `at` in `whole`, 0 for none.
    const auto matchAt = [&](std::size_t at) -> bool {
        if (matchCase) {
            return whole.compare(at, text.size(), text) == 0;
        }

        // Letter by letter, as their simple case folding (one code point each).
        std::size_t left = at;
        std::size_t right = 0;

        while (right < text.size()) {
            if (left >= whole.size()) {
                return false;
            }

            UChar32 a = 0;
            UChar32 b = 0;
            U8_NEXT(whole.data(), left, whole.size(), a);
            U8_NEXT(text.data(), right, text.size(), b);

            if (a != b && u_foldCase(a, U_FOLD_CASE_DEFAULT) != u_foldCase(b, U_FOLD_CASE_DEFAULT)) {
                return false;
            }
        }

        return true;
    };
    const auto starts = [&](std::size_t at) {
        return at == whole.size() || (static_cast<unsigned char>(whole[at]) & 0xC0) != 0x80;
    };

    if (!backwards) {
        for (std::size_t pass = 0; pass < 2; ++pass) {
            const std::size_t begin = pass == 0 ? from : 0;
            const std::size_t finish = pass == 0 ? whole.size() : from;

            for (std::size_t at = begin; at < finish; ++at) {
                if (starts(at) && matchAt(at)) {
                    return at;
                }
            }
        }
    }
    else {
        for (std::size_t pass = 0; pass < 2; ++pass) {
            const std::size_t begin = pass == 0 ? from : whole.size();
            const std::size_t finish = pass == 0 ? 0 : from;

            for (std::size_t at = begin; at > finish;) {
                --at;

                if (starts(at) && matchAt(at)) {
                    return at;
                }
            }
        }
    }

    return std::string::npos;
}

} // namespace ikizama::gui
