#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/fixes.h>

#include <unicode/uchar.h>

#include <algorithm>
#include <map>
#include <sstream>

using namespace ikizama::core::common;

namespace {

constexpr const char* STYLE_ERROR = "\x1b[1;31m";
constexpr const char* STYLE_WARNING = "\x1b[1;33m";
constexpr const char* STYLE_GUTTER = "\x1b[1;34m";
constexpr const char* STYLE_REMOVED = "\x1b[31m";
constexpr const char* STYLE_ADDED = "\x1b[32m";
constexpr const char* STYLE_BOLD = "\x1b[1m";
constexpr const char* STYLE_RESET = "\x1b[0m";

constexpr int TAB_WIDTH = 4;

std::string toUtf8(const UnicodeString& text)
{
    std::string result;
    text.toUTF8String(result);
    return result;
}

// A source line as displayed: tabs expanded, and the display column of every character.
struct LineView
{
    std::string text;
    // columns[i] = display column of the i-th character (code point); columns.back() = width of the line.
    std::vector<int> columns;

    explicit LineView(const UnicodeString& line)
    {
        UnicodeString expanded;
        int column = 0;

        for (int32_t i = 0; i < line.length(); i = line.moveIndex32(i, 1)) {
            const auto c = line.char32At(i);
            columns.push_back(column);

            if (c == u'\t') {
                expanded.append(UnicodeString(TAB_WIDTH, u' ', TAB_WIDTH));
                column += TAB_WIDTH;
            }
            else {
                expanded.append(c);
                column += DiagnosticRenderer::displayWidth(c);
            }
        }

        columns.push_back(column);
        text = toUtf8(expanded);
    }

    [[nodiscard]] int columnOf(ikisize_t character) const
    {
        const auto index =
            std::clamp<std::size_t>(static_cast<std::size_t>(std::max<ikisize_t>(character, 0)), 0, columns.size() - 1);
        return columns[index];
    }
};

struct ResolvedLabel
{
    // Index of the source file (Span::fileId).
    int32_t file = 0;
    ikisize_t line = 0;
    // Display columns, [start, end); empty when the label has no span (line only).
    int start = 0;
    int end = 0;
    bool hasSpan = false;
    bool primary = false;
    std::string message;
};

std::string spaces(int count)
{
    return std::string(static_cast<std::size_t>(std::max(count, 0)), ' ');
}

std::string plural(std::size_t count, const char* singular, const char* pluralForm)
{
    return std::to_string(count) + " " + (count == 1 ? singular : pluralForm);
}

} // namespace

int DiagnosticRenderer::displayWidth(UChar32 c)
{
    const auto category = u_charType(c);

    if (category == U_NON_SPACING_MARK || category == U_ENCLOSING_MARK || category == U_FORMAT_CHAR) {
        return 0;
    }

    const auto eastAsianWidth = u_getIntPropertyValue(c, UCHAR_EAST_ASIAN_WIDTH);

    if (eastAsianWidth == U_EA_WIDE || eastAsianWidth == U_EA_FULLWIDTH ||
        u_hasBinaryProperty(c, UCHAR_EMOJI_PRESENTATION)) {
        return 2;
    }

    return 1;
}

std::string DiagnosticRenderer::paint(const std::string& text, const char* style) const
{
    if (!m_options.colors || text.empty()) {
        return text;
    }

    return std::string(style) + text + STYLE_RESET;
}

const SourceFile& DiagnosticRenderer::source(int32_t fileId) const
{
    // An unknown file id (a .ikb without its sources, T26) falls back to the main file: positions are clamped.
    if (fileId < 0 || static_cast<std::size_t>(fileId) >= m_sources.size()) {
        return *m_sources.front();
    }

    return *m_sources[static_cast<std::size_t>(fileId)];
}

std::string DiagnosticRenderer::render(const Diagnostic& diagnostic) const
{
    const bool isError = diagnostic.severity == Severity::Error;
    const char* severityStyle = isError ? STYLE_ERROR : STYLE_WARNING;

    std::ostringstream out;

    // Header: error[E0300]: message
    std::string header = isError ? "error" : "warning";

    if (!diagnostic.code.empty()) {
        header += "[" + diagnostic.code + "]";
    }

    out << paint(header, severityStyle) << paint(": " + diagnostic.message, STYLE_BOLD) << "\n";

    // Labels resolved to files, lines and display columns. A label without span (line only) is in the file of the
    // primary label.
    const auto primaryFile = diagnostic.primary && diagnostic.primary->span ? diagnostic.primary->span->fileId : 0;
    std::vector<ResolvedLabel> labels;
    std::map<std::pair<int32_t, ikisize_t>, LineView> views;

    const auto resolve = [&](const Label& label, bool primary) {
        ResolvedLabel resolved;
        resolved.primary = primary;
        resolved.message = label.message;

        if (label.span.has_value()) {
            const auto& file = source(label.span->fileId);
            const auto start = file.position(label.span->start);
            const auto end = file.position(label.span->end);
            resolved.file = label.span->fileId;
            const auto& view = views.try_emplace({resolved.file, start.line}, file.lineText(start.line)).first->second;

            resolved.line = start.line;
            resolved.hasSpan = true;
            resolved.start = view.columnOf(start.column);
            // A span over several lines is underlined up to the end of its first line.
            resolved.end = end.line == start.line ? view.columnOf(end.column) : view.columns.back();
            resolved.end = std::max(resolved.end, resolved.start + 1);
        }
        else if (label.line.has_value()) {
            resolved.file = primaryFile;
            resolved.line = *label.line;
            views.try_emplace({resolved.file, resolved.line}, source(resolved.file).lineText(resolved.line));
        }
        else {
            return;
        }

        labels.push_back(resolved);
    };

    if (diagnostic.primary.has_value()) {
        resolve(*diagnostic.primary, true);
    }

    for (const auto& label : diagnostic.secondary) {
        resolve(label, false);
    }

    int gutter = 1;

    for (const auto& label : labels) {
        gutter = std::max(gutter, static_cast<int>(std::to_string(label.line + 1).size()));
    }

    for (const auto& fix : diagnostic.fixes) {
        gutter = std::max(gutter, static_cast<int>(std::to_string(lastLine(fix) + 1).size()));
    }

    const auto emptyGutter = spaces(gutter) + " " + paint("|", STYLE_GUTTER);

    // One section per file: the one of the first label first (`-->`), then the others (`:::`, T26).
    std::vector<int32_t> files;

    for (const auto& label : labels) {
        if (std::find(files.begin(), files.end(), label.file) == files.end()) {
            files.push_back(label.file);
        }
    }

    std::sort(files.begin() + (files.empty() ? 0 : 1), files.end());

    for (std::size_t f = 0; f < files.size(); ++f) {
        const auto fileId = files[f];
        const auto& file = source(fileId);

        // Location: file:line:column of the primary label (or of the first label of the section).
        const auto first = std::find_if(labels.begin(), labels.end(), [&](const auto& l) { return l.file == fileId; });
        std::string location = file.name() + ":" + std::to_string(first->line + 1);

        if (f == 0 && diagnostic.primary.has_value() && diagnostic.primary->span.has_value()) {
            location += ":" + std::to_string(file.position(diagnostic.primary->span->start).column + 1);
        }
        else if (f > 0 && first->hasSpan) {
            location += ":" + std::to_string(first->start + 1);
        }

        out << spaces(gutter) << paint(f == 0 ? "-->" : ":::", STYLE_GUTTER) << " " << location << "\n";
        out << emptyGutter << "\n";

        // One block per source line, in order.
        std::map<ikisize_t, std::vector<ResolvedLabel>> byLine;

        for (const auto& label : labels) {
            if (label.file == fileId) {
                byLine[label.line].push_back(label);
            }
        }

        std::optional<ikisize_t> previousLine;

        for (auto& [line, lineLabels] : byLine) {
            if (previousLine.has_value() && line > *previousLine + 1) {
                out << paint("...", STYLE_GUTTER) << "\n";
            }

            previousLine = line;

            const auto number = std::to_string(line + 1);
            const auto& view = views.at({fileId, line});
            out << paint(spaces(gutter - static_cast<int>(number.size())) + number + " |", STYLE_GUTTER);
            out << (view.text.empty() ? "" : " " + view.text) << "\n";
            // Labels without span: their message (if any) under the line.
            std::vector<ResolvedLabel> spanned;

            for (const auto& label : lineLabels) {
                if (label.hasSpan) {
                    spanned.push_back(label);
                }
                else if (!label.message.empty()) {
                    out << emptyGutter << " " << label.message << "\n";
                }
            }

            if (spanned.empty()) {
                continue;
            }

            std::sort(spanned.begin(), spanned.end(), [](const auto& a, const auto& b) { return a.start < b.start; });

            // Underlines: ^^^ for the primary label, --- for the secondary ones; the message of the rightmost
            // label follows its underline.
            std::string underline;
            int width = 0;

            for (const auto& label : spanned) {
                if (label.start > width) {
                    underline += spaces(label.start - width);
                    width = label.start;
                }

                // Overlapping labels: only the part not already underlined.
                const auto marker =
                    std::string(static_cast<std::size_t>(std::max(0, label.end - std::max(label.start, width))),
                                label.primary ? '^' : '-');
                underline += paint(marker, label.primary ? severityStyle : STYLE_GUTTER);
                width = std::max(width, label.end);
            }

            const auto& last = spanned.back();

            if (!last.message.empty()) {
                underline += " " + paint(last.message, last.primary ? severityStyle : STYLE_GUTTER);
            }

            out << emptyGutter << " " << underline << "\n";

            // The other messages, right to left, each below a column of '|'.
            std::vector<ResolvedLabel> pending;

            for (std::size_t i = 0; i + 1 < spanned.size(); ++i) {
                if (!spanned[i].message.empty()) {
                    pending.push_back(spanned[i]);
                }
            }

            while (!pending.empty()) {
                const auto current = pending.back();

                std::string pipes;
                int column = 0;

                for (const auto& label : pending) {
                    pipes += spaces(label.start - column) + paint("|", label.primary ? severityStyle : STYLE_GUTTER);
                    column = label.start + 1;
                }

                out << emptyGutter << " " << pipes << "\n";

                pending.pop_back();
                std::string row;
                column = 0;

                for (const auto& label : pending) {
                    row += spaces(label.start - column) + paint("|", label.primary ? severityStyle : STYLE_GUTTER);
                    column = label.start + 1;
                }

                row += spaces(current.start - column) +
                       paint(current.message, current.primary ? severityStyle : STYLE_GUTTER);
                out << emptyGutter << " " << row << "\n";
            }
        }
    }

    // Notes and help. A note on several lines keeps its indentation.
    if (!diagnostic.notes.empty() || !diagnostic.help.empty() || !diagnostic.fixes.empty()) {
        if (!labels.empty()) {
            out << emptyGutter << "\n";
        }

        const auto writeNote = [&](const char* kind, const std::string& text) {
            const auto prefix = spaces(gutter) + " " + paint("=", STYLE_GUTTER) + " " + paint(kind, STYLE_BOLD) + ": ";
            const auto indent = spaces(gutter + 3 + static_cast<int>(std::string(kind).size()) + 2);
            std::istringstream lines(text);
            std::string line;
            bool first = true;

            while (std::getline(lines, line)) {
                out << (first ? prefix : indent) << line << "\n";
                first = false;
            }
        };

        for (const auto& note : diagnostic.notes) {
            writeNote("note", note);
        }

        for (const auto& text : diagnostic.help) {
            writeNote("help", text);
        }

        for (const auto& fix : diagnostic.fixes) {
            writeNote("fix", fix.title + (fix.isSafe() ? "" : " (to review)"));
            out << renderFix(fix, gutter, primaryFile);
        }
    }

    return out.str();
}

namespace {

// The lines of a file that the edits of a fix change, [first, last], with the edits.
struct ChangedLines
{
    std::int32_t file = 0;
    ikisize_t first = 0;
    ikisize_t last = 0;
    std::vector<FixEdit> edits;
};

std::vector<UnicodeString> linesOf(const UnicodeString& text)
{
    std::vector<UnicodeString> lines;
    std::int32_t start = 0;

    for (;;) {
        const auto end = text.indexOf(u'\n', start);
        auto line = text.tempSubStringBetween(start, end < 0 ? text.length() : end);

        if (line.endsWith(u"\r", 1)) {
            line.truncate(line.length() - 1);
        }

        lines.push_back(line);

        if (end < 0) {
            return lines;
        }

        start = end + 1;
    }
}

} // namespace

ikisize_t DiagnosticRenderer::lastLine(const Fix& fix) const
{
    ikisize_t last = 0;

    for (const auto& edit : fix.edits) {
        const auto added = std::count(edit.text.begin(), edit.text.end(), '\n');
        last = std::max(last, source(edit.span.fileId).position(edit.span.end).line + static_cast<ikisize_t>(added));
    }

    return last;
}

std::string DiagnosticRenderer::renderFix(const Fix& fix, int gutter, std::int32_t mainFile) const
{
    auto edits = fix.edits;
    std::sort(edits.begin(), edits.end(), [](const auto& a, const auto& b) {
        return a.span.fileId != b.span.fileId ? a.span.fileId < b.span.fileId : a.span.start < b.span.start;
    });
    std::vector<ChangedLines> changes;

    for (const auto& edit : edits) {
        const auto& file = source(edit.span.fileId);
        const auto first = file.position(edit.span.start).line;
        const auto last = file.position(edit.span.end).line;

        if (!changes.empty() && changes.back().file == edit.span.fileId && first <= changes.back().last) {
            changes.back().last = std::max(changes.back().last, last);
            changes.back().edits.push_back(edit);
        }
        else {
            changes.push_back(ChangedLines{edit.span.fileId, first, last, {edit}});
        }
    }

    std::ostringstream out;
    const auto emptyGutter = spaces(gutter) + " " + paint("|", STYLE_GUTTER);
    auto shownFile = mainFile;
    std::int32_t previousFile = -1;
    ikisize_t previousLast = 0;

    for (auto& change : changes) {
        const auto& file = source(change.file);

        if (file.text().isEmpty()) {
            continue;
        }

        const auto start = file.lineStart(change.first);
        const auto end =
            change.last + 1 < file.lineCount() ? file.lineStart(change.last + 1) - 1 : file.text().length();
        UnicodeString before;
        file.text().extractBetween(start, end, before);

        for (auto& edit : change.edits) {
            edit.span.start -= start;
            edit.span.end -= start;
        }

        auto removed = linesOf(before);
        auto added = linesOf(applyEdits(before, change.edits));
        std::size_t same = 0;

        // An edit at the start or at the end of a line can leave it as it is (a line inserted before it).
        while (same < removed.size() && same < added.size() && removed[same] == added[same]) {
            ++same;
        }

        while (removed.size() > same && added.size() > same && removed.back() == added.back()) {
            removed.pop_back();
            added.pop_back();
        }

        if (change.file != shownFile) {
            out << spaces(gutter) << paint(":::", STYLE_GUTTER) << " " << file.name() << ":"
                << change.first + static_cast<ikisize_t>(same) + 1 << "\n";
            shownFile = change.file;
        }

        // Changes on lines one after the other are shown together.
        if (change.file != previousFile || change.first != previousLast + 1) {
            out << emptyGutter << "\n";
        }

        previousFile = change.file;
        previousLast = change.last;
        const auto write = [&](const std::vector<UnicodeString>& lines, const char* sign, const char* style) {
            for (auto i = same; i < lines.size(); ++i) {
                const auto number = std::to_string(change.first + static_cast<ikisize_t>(i) + 1);
                const auto text = LineView(lines[i]).text;
                out << spaces(gutter - static_cast<int>(number.size())) << paint(number, STYLE_GUTTER) << " "
                    << paint(sign + (text.empty() ? "" : " " + text), style) << "\n";
            }
        };
        write(removed, "-", STYLE_REMOVED);
        write(added, "+", STYLE_ADDED);
    }

    return out.str();
}

std::string DiagnosticRenderer::render(const DiagnosticBag& bag) const
{
    std::string out;

    for (const auto& diagnostic : bag.diagnostics()) {
        out += render(diagnostic) + "\n";
    }

    return out + summary(bag);
}

std::string DiagnosticRenderer::summary(const DiagnosticBag& bag) const
{
    if (bag.hasErrors()) {
        std::string text = "could not compile `" + source(0).name() + "` due to " +
                           plural(bag.errorCount(), "previous error", "previous errors");
        if (bag.warningCount() > 0) {
            text += "; " + plural(bag.warningCount(), "warning emitted", "warnings emitted");
        }

        return paint("error", STYLE_ERROR) + paint(": " + text, STYLE_BOLD) + "\n";
    }

    if (bag.warningCount() > 0) {
        return paint("warning", STYLE_WARNING) +
               paint(": `" + source(0).name() + "` generated " + plural(bag.warningCount(), "warning", "warnings"),
                     STYLE_BOLD) +
               "\n";
    }

    return {};
}
