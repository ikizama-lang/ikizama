#pragma once

#include <ikizama/core/common/basetypes.h>
#include <ikizama/core/common/source.h>

#include <cstddef>
#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ikizama {
namespace core {
namespace common {

enum class Severity {
    Error,
    Warning
};

// A message attached to a range of the source. When only the line is known (errors that do not carry a span
// yet), the renderer shows the line without underlining it.
struct Label
{
    std::optional<Span> span;
    // 0-based; used when span is empty.
    std::optional<ikisize_t> line;
    std::string message;

    [[nodiscard]] static Label at(const Span& span, std::string message = {})
    {
        return Label{span, std::nullopt, std::move(message)};
    }

    [[nodiscard]] static Label atLine(ikisize_t line, std::string message = {})
    {
        return Label{std::nullopt, line, std::move(message)};
    }
};

// T66: a change of the source: the text of the span is replaced by `text` (an empty span: an insertion).
struct FixEdit
{
    // What the span means before prepareFixes() looks at the source, which who makes the diagnostic does not have.
    enum class Adjust {
        None,
        // A removal takes the spaces after it too (`public fun` -> `fun`).
        WithSpacesAfter,
        // The same with the `:` after it (`@outer: for` -> `for`).
        WithColonAfter,
        // The span starts after the spaces and the line breaks that follow its start.
        AfterSpaces,
        // T84: the span has more than what is replaced: the first word that is `replaced` in it, or after it
        // on its last line (a name in a type; a type error of a parameter is at its name).
        WordInside
    };

    Span span;
    std::string text;
    // The text that must be there, when known: the fix is dropped when the source has another one (a token made by the
    // compiler has the place of something else).
    std::optional<std::string> replaced;
    Adjust adjust = Adjust::None;
};

// T66: a correction of the problem of a diagnostic, applied by the tools (`ikizamac --fix`, the editors). Its edits do not
// overlap; they can be in several files.
struct Fix
{
    enum class Safety {
        // It changes nothing beyond the problem: applied without a review.
        Safe,
        // It may not be what was meant: somebody has to look at it.
        Maybe
    };

    // In the imperative, without a final period: "change to `count`".
    std::string title;
    std::vector<FixEdit> edits;
    Safety safety = Safety::Maybe;

    [[nodiscard]] bool isSafe() const
    {
        return safety == Safety::Safe;
    }
    // `replaced` is the text of the span.
    [[nodiscard]] static Fix replace(
        std::string title, const Span& span, std::string replaced, std::string text, Safety safety)
    {
        return Fix{std::move(title), {FixEdit{span, std::move(text), std::move(replaced)}}, safety};
    }
    // Before the character at the start of the span.
    [[nodiscard]] static Fix insert(std::string title, const Span& at, std::string text, Safety safety)
    {
        return Fix{std::move(title), {FixEdit{Span{at.start, at.start, at.fileId}, std::move(text), {}}}, safety};
    }
};

// An error or warning of any stage (scanner, parser, compiler, VM), rendered by DiagnosticRenderer:
//
//     error[E0300]: mismatched types
//       --> example.iki:12:20
//        |
//     12 |     var x : int = 4.0;
//        |             ---   ^^^ expected `int`, found `real`
//        |             |
//        |             expected due to this
//        |
//        = help: there are no implicit conversions between `int` and `real`
//        = fix: write `4`
//        |
//     12 -     var x : int = 4.0;
//     12 +     var x : int = 4;
//
// Codes (D6): E0xxx errors, W0xxx warnings, catalog in docs/errors.md. Internal errors have no code.
struct Diagnostic
{
    Severity severity = Severity::Error;
    std::string code;
    std::string message;
    std::optional<Label> primary;
    std::vector<Label> secondary;
    std::vector<std::string> notes;
    std::vector<std::string> help;
    // T66: alternatives, the most likely first.
    std::vector<Fix> fixes;

    [[nodiscard]] static Diagnostic error(std::string code, std::string message)
    {
        Diagnostic diagnostic;
        diagnostic.code = std::move(code);
        diagnostic.message = std::move(message);
        return diagnostic;
    }

    [[nodiscard]] static Diagnostic warning(std::string code, std::string message)
    {
        Diagnostic diagnostic = error(std::move(code), std::move(message));
        diagnostic.severity = Severity::Warning;
        return diagnostic;
    }

    Diagnostic& withPrimary(Label label)
    {
        primary = std::move(label);
        return *this;
    }

    Diagnostic& withSecondary(Label label)
    {
        secondary.push_back(std::move(label));
        return *this;
    }

    Diagnostic& withNote(std::string note)
    {
        notes.push_back(std::move(note));
        return *this;
    }

    Diagnostic& withHelp(std::string text)
    {
        help.push_back(std::move(text));
        return *this;
    }

    Diagnostic& withFix(Fix fix)
    {
        fixes.push_back(std::move(fix));
        return *this;
    }
};

// Collects the diagnostics of a compilation. After maxErrors errors, further errors are counted but not stored
// (cascades of errors are rarely useful).
class DiagnosticBag
{
public:
    static constexpr std::size_t DEFAULT_MAX_ERRORS = 100;

    explicit DiagnosticBag(std::size_t maxErrors = DEFAULT_MAX_ERRORS) : m_maxErrors(maxErrors)
    {
    }

    void add(Diagnostic diagnostic)
    {
        if (diagnostic.severity == Severity::Error) {
            if (++m_errorCount > m_maxErrors) {
                return;
            }
        }
        else {
            ++m_warningCount;
        }

        m_diagnostics.push_back(std::move(diagnostic));
    }

    [[nodiscard]] const std::vector<Diagnostic>& diagnostics() const
    {
        return m_diagnostics;
    }

    // T66: changes every diagnostic kept (prepareFixes()).
    template <typename Function>
    void forEach(Function function)
    {
        for (auto& diagnostic : m_diagnostics) {
            function(diagnostic);
        }
    }

    // Sorts the diagnostics from index `first` on by the start of their primary span, keeping the order of
    // diagnostics at the same position; the ones without a span keep their place. Used by the compiler, whose
    // passes do not visit the code in source order (e.g. functions are declared on entering their block).
    void sortByPosition(std::size_t first)
    {
        const auto hasSpan = [](const Diagnostic& d) {
            return d.primary.has_value() && d.primary->span.has_value();
        };

        std::vector<std::size_t> slots;
        std::vector<Diagnostic> spanned;

        for (std::size_t i = first; i < m_diagnostics.size(); ++i) {
            if (hasSpan(m_diagnostics[i])) {
                slots.push_back(i);
                spanned.push_back(std::move(m_diagnostics[i]));
            }
        }

        std::stable_sort(spanned.begin(), spanned.end(), [](const Diagnostic& a, const Diagnostic& b) {
            const auto& x = *a.primary->span;
            const auto& y = *b.primary->span;
            return x.fileId != y.fileId ? x.fileId < y.fileId : x.start < y.start;
        });

        for (std::size_t i = 0; i < slots.size(); ++i) {
            m_diagnostics[slots[i]] = std::move(spanned[i]);
        }
    }

    [[nodiscard]] std::size_t errorCount() const
    {
        return m_errorCount;
    }

    [[nodiscard]] std::size_t warningCount() const
    {
        return m_warningCount;
    }

    [[nodiscard]] bool hasErrors() const
    {
        return m_errorCount > 0;
    }

    [[nodiscard]] bool limitReached() const
    {
        return m_errorCount >= m_maxErrors;
    }

private:
    std::vector<Diagnostic> m_diagnostics;
    std::size_t m_maxErrors;
    std::size_t m_errorCount = 0;
    std::size_t m_warningCount = 0;
};

} // namespace common
} // namespace core
} // namespace ikizama
