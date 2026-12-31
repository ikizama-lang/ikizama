#include "formatdoc.h"

#include <unicode/uchar.h>
#include <unicode/utf8.h>

#include <algorithm>
#include <cstdint>
#include <utility>

namespace ikizama::core::compiler::format {

namespace {

Doc make(DocNode::Kind kind)
{
    auto node = std::make_shared<DocNode>();
    node->kind = kind;
    return node;
}

// Whether the node breaks the groups around it (see DocNode::breaks).
bool breaksAround(const std::vector<Doc>& children)
{
    return std::any_of(children.begin(), children.end(), [](const Doc& child) { return child && child->breaks; });
}

} // namespace

int displayWidth(const std::string& utf8)
{
    int width = 0;
    int32_t i = 0;
    const auto length = static_cast<int32_t>(utf8.size());
    const auto* bytes = reinterpret_cast<const uint8_t*>(utf8.data());

    while (i < length) {
        UChar32 c = 0;
        U8_NEXT(bytes, i, length, c);

        if (c < 0) {
            ++width;
            continue;
        }

        const auto eastAsian = u_getIntPropertyValue(c, UCHAR_EAST_ASIAN_WIDTH);
        if (eastAsian == U_EA_WIDE || eastAsian == U_EA_FULLWIDTH) {
            width += 2;
        }
        else if (u_getCombiningClass(c) == 0 && u_charType(c) != U_NON_SPACING_MARK &&
                 u_charType(c) != U_ENCLOSING_MARK && c != 0x200D && !(c >= 0xFE00 && c <= 0xFE0F)) {
            ++width;
        }
    }

    return width;
}

Doc text(const std::string& value, bool opener)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::Text;
    node->text = value;
    node->opener = opener;

    if (const auto newline = value.find('\n'); newline != std::string::npos) {
        node->multiline = true;
        node->firstWidth = displayWidth(value.substr(0, newline));
        node->width = displayWidth(value.substr(value.rfind('\n') + 1));
    }
    else {
        node->width = node->firstWidth = displayWidth(value);
    }

    return node;
}

Doc line()
{
    return make(DocNode::Kind::Line);
}

Doc softLine()
{
    return make(DocNode::Kind::SoftLine);
}

Doc hardLine(bool blank)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::HardLine;
    node->blank = blank;
    node->breaks = true;
    return node;
}

Doc ensureLine(bool blank)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::EnsureLine;
    node->blank = blank;
    node->breaks = true;
    return node;
}

Doc concat(std::vector<Doc> parts)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::Concat;
    std::erase(parts, nullptr);
    node->breaks = breaksAround(parts);
    node->children = std::move(parts);
    return node;
}

Doc group(Doc content, bool forced)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::Group;
    // A group forced by a trailing comma breaks alone; one with a hard break inside breaks the groups around it too.
    node->forced = forced || (content && content->breaks);
    node->breaks = content && content->breaks;
    node->children.push_back(std::move(content));
    return node;
}

Doc indent(Doc content)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::Indent;
    node->breaks = content && content->breaks;
    node->children.push_back(std::move(content));
    return node;
}

Doc lineSuffix(const std::string& value)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::LineSuffix;
    node->text = value;
    return node;
}

Doc breakParent()
{
    auto node = make(DocNode::Kind::BreakParent);
    std::const_pointer_cast<DocNode>(node)->breaks = true;
    return node;
}

Doc barrier(Doc content)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::Barrier;
    node->children.push_back(std::move(content));
    return node;
}

Doc flat(Doc content)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::Flat;
    node->children.push_back(std::move(content));
    return node;
}

Doc choice(Doc oneLine, Doc broken)
{
    auto node = std::make_shared<DocNode>();
    node->kind = DocNode::Kind::Choice;
    node->children = {std::move(oneLine), std::move(broken)};
    return node;
}

bool alwaysBreaks(const Doc& doc)
{
    if (!doc || doc->kind == DocNode::Kind::Flat) {
        return false;
    }

    if (doc->kind == DocNode::Kind::HardLine || doc->kind == DocNode::Kind::EnsureLine ||
        doc->kind == DocNode::Kind::BreakParent || doc->forced || doc->multiline) {
        return true;
    }

    if (doc->kind == DocNode::Kind::Choice) {
        return alwaysBreaks(doc->children.front());
    }

    return std::any_of(doc->children.begin(), doc->children.end(), alwaysBreaks);
}

namespace {

enum class Mode {
    Break,
    Flat,
    // Inside Flat: nothing breaks, not even a forced group.
    AlwaysFlat
};

struct Command
{
    int indent = 0;
    Mode mode = Mode::Break;
    const DocNode* doc = nullptr;
};

struct OutputLine
{
    std::string code;
    int width = 0;
    // A `//` comment at its end (without the space before it).
    std::string suffix;
    // Ends inside a multi-line text: written as it is.
    bool verbatim = false;
};

class Renderer
{
public:
    explicit Renderer(const RenderOptions& options) : m_options(options)
    {
    }

    std::string run(const Doc& doc)
    {
        m_indent = m_column = m_options.start;
        std::vector<Command> commands{{m_options.start, Mode::Break, doc.get()}};

        while (!commands.empty()) {
            const auto command = commands.back();
            commands.pop_back();
            process(command, commands);
        }

        finishLine(false);
        return output();
    }

private:
    void process(const Command& command, std::vector<Command>& commands)
    {
        const auto* doc = command.doc;

        switch (doc->kind) {
            case DocNode::Kind::Text:
                write(*doc);
                break;
            case DocNode::Kind::Concat:
                for (auto it = doc->children.rbegin(); it != doc->children.rend(); ++it) {
                    commands.push_back({command.indent, command.mode, it->get()});
                }

                break;
            case DocNode::Kind::Indent:
                // A group laid out on one line has no line to indent: the blocks inside it (a lambda) are indented
                // from the line they start on.
                commands.push_back({command.indent + (command.mode == Mode::Break ? m_options.indent : 0),
                                    command.mode,
                                    doc->children.front().get()});
                break;
            case DocNode::Kind::Barrier:
                // A block is laid out on its own, also inside a group on one line.
                commands.push_back({command.indent,
                                    command.mode == Mode::AlwaysFlat ? Mode::AlwaysFlat : Mode::Break,
                                    doc->children.front().get()});
                break;
            case DocNode::Kind::Flat:
                commands.push_back({command.indent, Mode::AlwaysFlat, doc->children.front().get()});
                break;
            case DocNode::Kind::Choice: {
                auto mode = command.mode;
                const auto* oneLine = doc->children.front().get();

                if (mode == Mode::Break && fits({command.indent, Mode::Flat, oneLine}, commands)) {
                    mode = Mode::Flat;
                }

                commands.push_back({command.indent, mode, mode == Mode::Break ? doc->children.back().get() : oneLine});
                break;
            }
            case DocNode::Kind::Group: {
                Mode mode = Mode::Flat;

                if (command.mode == Mode::AlwaysFlat) {
                    mode = Mode::AlwaysFlat;
                }
                else if (doc->forced) {
                    mode = Mode::Break;
                }
                else if (command.mode == Mode::Break) {
                    const Command next{command.indent, Mode::Flat, doc->children.front().get()};
                    mode = fits(next, commands) ? Mode::Flat : Mode::Break;
                }

                commands.push_back({command.indent, mode, doc->children.front().get()});
                break;
            }
            case DocNode::Kind::Line:
            case DocNode::Kind::SoftLine:
                if (command.mode == Mode::Break) {
                    newLine(command.indent, false);
                }
                else if (doc->kind == DocNode::Kind::Line) {
                    writeText(" ", 1);
                }

                break;
            case DocNode::Kind::HardLine:
                if (command.mode == Mode::AlwaysFlat) {
                    // Inside an interpolated string the code stays on its line.
                    writeText(" ", 1);
                    break;
                }

                newLine(command.indent, doc->blank);
                break;
            case DocNode::Kind::EnsureLine:
                if (command.mode == Mode::AlwaysFlat) {
                    break;
                }

                if (!m_lineEmpty) {
                    newLine(command.indent, doc->blank);
                }
                else {
                    m_indent = command.indent;

                    if (doc->blank) {
                        blankLine();
                    }
                }

                break;
            case DocNode::Kind::LineSuffix:
                m_suffixes.push_back(doc->text);
                break;
            case DocNode::Kind::BreakParent:
                break;
        }
    }

    // Whether the next command, laid out flat, fits in the rest of the line, with what follows it up to the next
    // possible line break.
    bool fits(const Command& next, const std::vector<Command>& rest) const
    {
        int remaining = m_options.width - m_column;
        std::vector<Command> stack{next};
        auto restIndex = rest.size();

        while (true) {
            if (stack.empty()) {
                if (restIndex == 0) {
                    return true;
                }

                stack.push_back(rest[--restIndex]);
            }

            const auto command = stack.back();
            stack.pop_back();
            const auto* doc = command.doc;

            switch (doc->kind) {
                case DocNode::Kind::Text:
                    remaining -= doc->multiline ? doc->firstWidth : doc->width;

                    if (remaining < 0) {
                        return false;
                    }

                    if (doc->multiline) {
                        return true;
                    }

                    break;
                case DocNode::Kind::Concat:
                    for (auto it = doc->children.rbegin(); it != doc->children.rend(); ++it) {
                        stack.push_back({command.indent, command.mode, it->get()});
                    }

                    break;
                case DocNode::Kind::Indent:
                case DocNode::Kind::Barrier:
                    stack.push_back({command.indent, command.mode, doc->children.front().get()});
                    break;
                case DocNode::Kind::Flat:
                    stack.push_back({command.indent, Mode::AlwaysFlat, doc->children.front().get()});
                    break;
                case DocNode::Kind::Choice:
                    stack.push_back(
                        {command.indent,
                         command.mode,
                         (command.mode == Mode::Break ? doc->children.back() : doc->children.front()).get()});
                    break;
                case DocNode::Kind::Group: {
                    auto mode = command.mode;

                    if (doc->forced && mode != Mode::AlwaysFlat) {
                        mode = Mode::Break;
                    }

                    stack.push_back({command.indent, mode, doc->children.front().get()});
                    break;
                }
                case DocNode::Kind::Line:
                case DocNode::Kind::SoftLine:
                    if (command.mode == Mode::Break) {
                        return true;
                    }

                    if (doc->kind == DocNode::Kind::Line) {
                        --remaining;

                        if (remaining < 0) {
                            return false;
                        }
                    }

                    break;
                case DocNode::Kind::HardLine:
                case DocNode::Kind::EnsureLine:
                    if (command.mode == Mode::AlwaysFlat) {
                        --remaining;
                        break;
                    }

                    return true;
                case DocNode::Kind::LineSuffix:
                case DocNode::Kind::BreakParent:
                    break;
            }
        }
    }

    void write(const DocNode& doc)
    {
        if (!doc.multiline) {
            writeText(doc.text, doc.width);
            m_afterOpener = doc.opener;
            return;
        }

        // A multi-line string or comment: its lines after the first are written as they are.
        std::size_t start = 0;
        bool first = true;

        while (true) {
            const auto end = doc.text.find('\n', start);
            const auto part = doc.text.substr(start, end == std::string::npos ? std::string::npos : end - start);

            if (!first) {
                m_lines.push_back(std::move(m_current));
                m_current = OutputLine{};
                m_lineEmpty = false;
            }

            writeText(part, displayWidth(part));
            m_current.verbatim = end != std::string::npos;
            first = false;

            if (end == std::string::npos) {
                break;
            }

            m_current.verbatim = true;
            start = end + 1;
        }

        m_current.verbatim = false;
        m_afterOpener = false;
    }

    void writeText(const std::string& value, int width)
    {
        if (value.empty()) {
            return;
        }

        if (m_lineEmpty) {
            m_current.code.append(static_cast<std::size_t>(m_indent), ' ');
            m_current.width = m_indent;
            m_column = m_indent;
            m_lineEmpty = false;
        }

        m_current.code += value;
        m_current.width += width;
        m_column += width;
    }

    void finishLine(bool keepEmpty)
    {
        if (!m_suffixes.empty()) {
            std::string suffix;

            for (const auto& part : m_suffixes) {
                suffix += (suffix.empty() ? "" : " ") + part;
            }

            m_suffixes.clear();

            if (m_lineEmpty) {
                writeText(suffix, displayWidth(suffix));
            }
            else {
                m_current.suffix = std::move(suffix);
            }
        }

        if (!m_current.verbatim) {
            while (!m_current.code.empty() && m_current.code.back() == ' ') {
                m_current.code.pop_back();
                --m_current.width;
            }
        }

        if (!m_current.code.empty() || keepEmpty) {
            m_lines.push_back(std::move(m_current));
        }

        m_current = OutputLine{};
    }

    void newLine(int indent, bool blank)
    {
        finishLine(true);
        m_lineEmpty = true;
        m_indent = indent;
        m_column = indent;

        if (blank) {
            blankLine();
        }
    }

    // An empty line before the next one, unless there is one already or the previous line opens a block.
    void blankLine()
    {
        if (m_lines.empty() || m_afterOpener) {
            return;
        }

        if (m_lines.back().code.empty() && m_lines.back().suffix.empty()) {
            return;
        }

        m_lines.push_back(OutputLine{});
    }

    std::string output()
    {
        // The empty lines at the end are dropped.
        while (!m_lines.empty() && m_lines.back().code.empty() && m_lines.back().suffix.empty()) {
            m_lines.pop_back();
        }

        alignSuffixes();
        std::string out;

        for (const auto& line : m_lines) {
            out += line.code;

            if (!line.suffix.empty()) {
                out += line.suffix;
            }

            out += m_options.newline;
        }

        return out;
    }

    // The comments after the code of consecutive lines start in the same column (one space after the longest line).
    void alignSuffixes()
    {
        std::size_t i = 0;

        while (i < m_lines.size()) {
            if (m_lines[i].suffix.empty() || m_lines[i].code.empty()) {
                ++i;
                continue;
            }

            auto end = i;
            int column = 0;

            while (end < m_lines.size() && !m_lines[end].suffix.empty() && !m_lines[end].code.empty()) {
                column = std::max(column, m_lines[end].width + 1);
                ++end;
            }

            for (auto k = i; k < end; ++k) {
                auto& line = m_lines[k];
                line.code.append(static_cast<std::size_t>(column - line.width), ' ');
                line.width = column;
            }

            i = end;
        }
    }

    const RenderOptions& m_options;
    std::vector<OutputLine> m_lines;
    OutputLine m_current;
    std::vector<std::string> m_suffixes;
    int m_indent = 0;
    int m_column = 0;
    bool m_lineEmpty = true;
    bool m_afterOpener = false;
};

} // namespace

std::string render(const Doc& doc, const RenderOptions& options)
{
    return Renderer(options).run(doc);
}

} // namespace ikizama::core::compiler::format
