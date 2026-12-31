#pragma once

// T52: the layout documents of the formatter (Wadler's "prettier printer", as in Prettier): the formatter describes the
// code as text, places where a line can break and groups that break together; the renderer chooses, group by group
// from the outside, the ones that fit in the width on one line.

#include <memory>
#include <string>
#include <vector>

namespace ikizama::core::compiler::format {

struct DocNode;
using Doc = std::shared_ptr<const DocNode>;

struct DocNode
{
    enum class Kind {
        // Text without line breaks, except in a multi-line string or block comment (written as it is).
        Text,
        // A space, or a line break when its group breaks.
        Line,
        // Nothing, or a line break when its group breaks.
        SoftLine,
        // Always a line break; `blank`: an empty line before the next one (kept from the source).
        HardLine,
        // A line break unless the line is still empty (an own-line comment).
        EnsureLine,
        Concat,
        // Laid out on one line when it fits, else its lines break. `forced`: always broken (a trailing comma).
        Group,
        // The lines inside start one level further.
        Indent,
        // Text written at the end of the line, before its line break (a `//` comment after code).
        LineSuffix,
        // Breaks the groups around it.
        BreakParent,
        // Stops the breaks inside from breaking the groups around it (a block: its statements are on their own lines,
        // the call around a lambda is not broken for that).
        Barrier,
        // Never broken (the expressions of an interpolated string).
        Flat,
        // U19: two layouts of the same code: the first one on one line when it fits, else the second one.
        Choice
    };

    Kind kind = Kind::Text;
    std::string text;
    // Display width of the text (of its last line for a multi-line text); of its first line in firstWidth.
    int width = 0;
    int firstWidth = 0;
    bool multiline = false;
    // Text: an opening bracket (no empty line is kept after it).
    bool opener = false;
    // HardLine, EnsureLine.
    bool blank = false;
    // Group.
    bool forced = false;
    std::vector<Doc> children;
    // A hard break inside, not stopped by a barrier: the groups around it break.
    bool breaks = false;
};

// Display width: the East Asian wide and fullwidth characters count 2 columns.
int displayWidth(const std::string& utf8);

Doc text(const std::string& value, bool opener = false);
Doc line();
Doc softLine();
Doc hardLine(bool blank = false);
Doc ensureLine(bool blank = false);
Doc concat(std::vector<Doc> parts);
Doc group(Doc content, bool forced = false);
Doc indent(Doc content);
Doc lineSuffix(const std::string& value);
Doc breakParent();
Doc barrier(Doc content);
Doc flat(Doc content);
Doc choice(Doc oneLine, Doc broken);

// Whether the document has a line break whatever the width is, also behind a barrier.
bool alwaysBreaks(const Doc& doc);

struct RenderOptions
{
    int width = 120;
    int indent = 4;
    std::string newline = "\n";
    // U19: the indentation of the whole document, in columns (a fragment written inside other code).
    int start = 0;
};

// The text of the document, ending with one line break. The `//` comments at the end of consecutive lines are aligned.
std::string render(const Doc& doc, const RenderOptions& options);

} // namespace ikizama::core::compiler::format
