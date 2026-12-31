#include <ikizama/core/common/fixes.h>

#include <algorithm>
#include <cassert>

#include <unicode/uchar.h>

using namespace ikizama::core::common;

namespace {

const SourceFile* sourceOf(const FixEdit& edit, const std::vector<const SourceFile*>& sources)
{
    const auto file = edit.span.fileId;
    return file >= 0 && static_cast<std::size_t>(file) < sources.size() ? sources[static_cast<std::size_t>(file)]
                                                                        : nullptr;
}

// Two insertions at the same place too: which one comes first is not known.
bool overlap(const Span& a, const Span& b)
{
    if (a.fileId != b.fileId) {
        return false;
    }

    return a.start == b.start || (a.start < b.end && b.start < a.end);
}

bool prepare(Fix& fix, const std::vector<const SourceFile*>& sources)
{
    for (auto& edit : fix.edits) {
        const auto* source = sourceOf(edit, sources);

        if (!source) {
            return false;
        }

        const auto& text = source->text();
        auto& span = edit.span;

        if (span.start < 0 || span.end < span.start || span.end > text.length()) {
            return false;
        }

        const auto isBlank = [&text](std::int32_t offset) {
            return text.charAt(offset) == u' ' || text.charAt(offset) == u'\t';
        };

        if (edit.adjust == FixEdit::Adjust::AfterSpaces) {
            const auto length = span.length();

            while (span.start < text.length() &&
                   (isBlank(span.start) || text.charAt(span.start) == u'\n' || text.charAt(span.start) == u'\r')) {
                ++span.start;
            }

            span.end = std::min(span.start + length, text.length());
        }

        if (edit.adjust == FixEdit::Adjust::WordInside) {
            const auto word = UnicodeString::fromUTF8(edit.replaced.value_or(""));
            const auto isLetter = [&text](std::int32_t offset) {
                return offset >= 0 && offset < text.length() &&
                       (u_isalnum(text.char32At(offset)) || text.charAt(offset) == u'_');
            };
            auto end = text.indexOf(u'\n', span.end);
            end = end < 0 ? text.length() : end;
            auto at = word.isEmpty() ? -1 : text.indexOf(word, span.start, end - span.start);

            while (at >= 0 && (isLetter(at - 1) || isLetter(at + word.length()))) {
                at = text.indexOf(word, at + 1, end - at - 1);
            }

            if (at < 0) {
                return false;
            }

            span.start = at;
            span.end = at + word.length();
        }

        if (edit.replaced &&
            text.tempSubStringBetween(span.start, span.end) != UnicodeString::fromUTF8(*edit.replaced)) {
            return false;
        }

        if (edit.adjust == FixEdit::Adjust::WithColonAfter) {
            while (span.end < text.length() && isBlank(span.end)) {
                ++span.end;
            }

            if (span.end >= text.length() || text.charAt(span.end) != u':') {
                return false;
            }

            ++span.end;
        }

        if (edit.adjust == FixEdit::Adjust::WithSpacesAfter || edit.adjust == FixEdit::Adjust::WithColonAfter) {
            while (span.end < text.length() && isBlank(span.end)) {
                ++span.end;
            }
        }

        // Done: a second preparation (diagnostics kept by a cache) must not move it again.
        edit.adjust = FixEdit::Adjust::None;
        edit.replaced.reset();
    }

    for (std::size_t i = 0; i < fix.edits.size(); ++i) {
        for (std::size_t j = i + 1; j < fix.edits.size(); ++j) {
            if (overlap(fix.edits[i].span, fix.edits[j].span)) {
                assert(false && "the edits of a fix overlap");
                return false;
            }
        }
    }

    return !fix.edits.empty();
}

} // namespace

void ikizama::core::common::prepareFixes(DiagnosticBag& diagnostics, const std::vector<const SourceFile*>& sources)
{
    diagnostics.forEach([&sources](Diagnostic& diagnostic) {
        std::erase_if(diagnostic.fixes, [&sources](Fix& fix) { return !prepare(fix, sources); });
    });
}

UnicodeString ikizama::core::common::applyEdits(const UnicodeString& text, std::vector<FixEdit> edits)
{
    std::sort(edits.begin(), edits.end(), [](const auto& a, const auto& b) { return a.span.start < b.span.start; });
    UnicodeString result;
    std::int32_t done = 0;

    for (const auto& edit : edits) {
        result.append(text, done, edit.span.start - done);
        result.append(UnicodeString::fromUTF8(edit.text));
        done = edit.span.end;
    }

    return result.append(text, done, text.length() - done);
}

AppliedFixes ikizama::core::common::applyFixes(const std::vector<Diagnostic>& diagnostics,
                                               const std::vector<const SourceFile*>& sources,
                                               const ApplyOptions& options)
{
    AppliedFixes result;

    for (const auto& diagnostic : diagnostics) {
        // The safe one first, whatever its place.
        const auto usable = [&](const Fix& fix) {
            return std::all_of(fix.edits.begin(), fix.edits.end(), [&](const FixEdit& edit) {
                return sourceOf(edit, sources) && (options.onlyFile < 0 || edit.span.fileId == options.onlyFile);
            });
        };
        auto chosen = std::find_if(diagnostic.fixes.begin(), diagnostic.fixes.end(), [&](const Fix& fix) {
            return fix.isSafe() && usable(fix);
        });

        if (chosen == diagnostic.fixes.end() && options.unsafe) {
            chosen = std::find_if(diagnostic.fixes.begin(), diagnostic.fixes.end(), usable);
        }

        if (chosen == diagnostic.fixes.end()) {
            continue;
        }

        const bool free = std::none_of(chosen->edits.begin(), chosen->edits.end(), [&result](const FixEdit& edit) {
            const auto& made = result.edits[edit.span.fileId];
            return std::any_of(
                made.begin(), made.end(), [&edit](const FixEdit& other) { return overlap(edit.span, other.span); });
        });

        if (!free) {
            continue;
        }

        for (const auto& edit : chosen->edits) {
            result.edits[edit.span.fileId].push_back(edit);
        }

        ++result.count;
    }

    std::erase_if(result.edits, [](const auto& entry) { return entry.second.empty(); });

    for (auto& [file, edits] : result.edits) {
        std::sort(edits.begin(), edits.end(), [](const auto& a, const auto& b) { return a.span.start < b.span.start; });
        result.texts.emplace(file, applyEdits(sources[static_cast<std::size_t>(file)]->text(), edits));
    }

    return result;
}
