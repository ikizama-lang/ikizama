// The visual editor: the members written, moved and removed with the layout of the text around them.
#include "designeroperations.h"

#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>
#include <memory>

namespace ikizama::core::compiler::designer {

int groupOf(MemberKind kind)
{
    switch (kind) {
        case MemberKind::Declaration:
            return 0;
        case MemberKind::Id:
        case MemberKind::Property:
        case MemberKind::Behavior:
            return 1;
        case MemberKind::States:
        case MemberKind::Transitions:
            return 2;
        case MemberKind::Handler:
            return 3;
        case MemberKind::Object:
        case MemberKind::Repeat:
        case MemberKind::Condition:
            return 4;
    }

    return 4;
}

bool isChild(MemberKind kind)
{
    return groupOf(kind) == CHILDREN;
}

std::size_t Designer::lineOf(int32_t offset) const
{
    const auto& sources = m_model.sources();
    return static_cast<std::size_t>(m_fileId) < sources.size()
               ? sources[static_cast<std::size_t>(m_fileId)].position(offset).line + 1
               : 0;
}

std::size_t Designer::object(const std::string& path)
{
    const Tree* tree = nullptr;
    const auto* found = objectNamed(m_model, m_fileId, path, &tree);

    if (found == nullptr) {
        throw Refused{"there is no object `" + path + "`"};
    }

    if (m_tree != nullptr && m_tree != tree) {
        throw Refused{"the objects are in different components"};
    }

    m_tree = tree;
    const auto index = static_cast<std::size_t>(found - m_tree->objects.data());

    // Where a `}` is missing, the objects around it are not known.
    for (std::optional<std::size_t> at = index; at; at = objectAt(*at).parent) {
        const auto& parent = objectAt(*at).parent;

        // A `}` taken by an object inside it.
        if (!objectAt(*at).closed || (parent && objectAt(*at).range.end > objectAt(*parent).body.end)) {
            throw Refused{"the object `" + objectAt(parent && objectAt(*at).closed ? *parent : *at).path +
                          "` has no `}`"};
        }
    }

    return index;
}

std::size_t Designer::single(const Operation& operation)
{
    if (operation.objects.size() != 1) {
        throw Refused{"the operation takes one object"};
    }

    return object(operation.objects.front());
}

const Object& Designer::objectAt(std::size_t index) const
{
    return m_tree->objects[index];
}

void Designer::notRoot(std::size_t index) const
{
    if (index == 0) {
        throw Refused{"`" + objectAt(0).path + "` is the component itself"};
    }
}

bool Designer::within(std::size_t inner, std::size_t outer) const
{
    for (std::optional<std::size_t> at = inner; at; at = objectAt(*at).parent) {
        if (*at == outer) {
            return true;
        }
    }

    return false;
}

std::optional<Location> Designer::find(const std::vector<Member>& list, const Slot& slot, std::size_t index)
{
    for (std::size_t k = 0; k < list.size(); ++k) {
        const auto& member = list[k];

        if (member.kind == MemberKind::Object && member.object == index) {
            return Location{slot, k};
        }

        if (member.kind == MemberKind::Repeat || member.kind == MemberKind::Condition) {
            const auto holder = std::make_shared<const Location>(Location{slot, k});

            for (const auto& block : member.blocks) {
                if (auto found = find(block.members, Slot{&block.members, slot.owner, &block, holder}, index)) {
                    return found;
                }
            }
        }
    }

    return std::nullopt;
}

Location Designer::locate(std::size_t index) const
{
    const auto parent = objectAt(index).parent.value_or(0);
    const auto& members = objectAt(parent).members;

    if (auto found = find(members, Slot{&members, parent, nullptr, nullptr}, index)) {
        return *found;
    }

    throw Refused{"the object `" + objectAt(index).path + "` is not in its parent"};
}

Slot Designer::bodyOf(std::size_t index) const
{
    return Slot{&objectAt(index).members, index, nullptr, nullptr};
}

Span Designer::inside(const Slot& slot) const
{
    if (slot.block == nullptr) {
        return objectAt(slot.owner).body;
    }

    if (!slot.block->braces) {
        return slot.block->range;
    }

    return Span{slot.block->range.start + 1, slot.block->range.end - 1, slot.block->range.fileId};
}

Location Designer::place(const Place& place)
{
    if (!place.before.empty()) {
        const auto before = object(place.before);
        notRoot(before);
        auto location = locate(before);

        if (!place.parent.empty() && object(place.parent) != location.slot.owner) {
            throw Refused{"`" + place.before + "` is not a child of `" + place.parent + "`"};
        }

        return location;
    }

    if (place.parent.empty()) {
        throw Refused{"the place has no parent"};
    }

    const auto parent = object(place.parent);
    const auto slot = bodyOf(parent);
    const auto& members = *slot.members;
    std::vector<std::size_t> children;

    for (std::size_t k = 0; k < members.size(); ++k) {
        if (isChild(members[k].kind)) {
            children.push_back(k);
        }
    }

    if (place.index && *place.index < children.size()) {
        return Location{slot, children[*place.index]};
    }

    return Location{slot, children.empty() ? members.size() : children.back() + 1};
}

Extent Designer::extent(const Member& member) const
{
    return extentOf(m_source, member.range);
}

bool Designer::ownsLines(const Extent& extent) const
{
    return m_source.blankBefore(extent.start) && m_source.blankAfter(extent.end);
}

UnicodeString Designer::spaces(int columns) const
{
    return UnicodeString(std::u16string(static_cast<std::size_t>(std::max(0, columns)), u' ').c_str());
}

UnicodeString Designer::copy(const Extent& extent)
{
    for (const auto& error : m_errors) {
        if (error.start < extent.end && extent.start < std::max(error.end, error.start + 1)) {
            throw Refused{"the file has a syntax error there (line " + std::to_string(lineOf(error.start)) + ")"};
        }
    }

    m_copied.push_back(extent);
    return m_source.slice(extent.start, extent.end);
}

UnicodeString Designer::format(const UnicodeString& members, int column, std::optional<int32_t>& mark) const
{
    auto formatted = formatMembers(utf8(members), column, m_format);

    if (!formatted.text) {
        const auto& diagnostics = formatted.diagnostics.diagnostics();
        throw Refused{diagnostics.empty() ? std::string("the members cannot be written there")
                                          : "the text is not members of an object: " + diagnostics.front().message};
    }

    auto result = utf16(*formatted.text);

    if (mark) {
        // The same tokens: the mark is on the token with as many before it.
        const auto before = tokenStarts(members);
        const auto k = std::lower_bound(before.begin(), before.end(), *mark) - before.begin();
        const auto after = tokenStarts(result);
        mark = static_cast<std::size_t>(k) < after.size() ? std::optional(after[static_cast<std::size_t>(k)])
                                                          : std::nullopt;
    }

    if (m_source.newline() != UnicodeString(u"\n")) {
        std::optional<int32_t> moved = mark;
        UnicodeString converted;

        for (int32_t i = 0; i < result.length(); ++i) {
            if (result.charAt(i) == u'\n' && (i == 0 || result.charAt(i - 1) != u'\r')) {
                if (mark && i < *mark) {
                    ++*moved;
                }

                converted += u'\r';
            }

            converted += result.charAt(i);
        }

        result = converted;
        mark = moved;
    }

    return result;
}

std::vector<int32_t> Designer::tokenStarts(const UnicodeString& text)
{
    Scanner scanner(text);
    scanner.setRecovery(true);
    std::ignore = scanner.scanTokens();
    std::vector<int32_t> starts;

    if (scanner.tokens()) {
        for (const auto& token : *scanner.tokens()) {
            if (token->type() != Token::TokenType::END_OF_FILE) {
                starts.push_back(token->span().start);
            }
        }
    }

    return starts;
}

int Designer::column(const Slot& slot) const
{
    for (const auto& member : *slot.members) {
        const auto at = extent(member).start;

        if (m_source.blankBefore(at)) {
            return m_source.indent(at, m_format.indent);
        }
    }

    const auto opening = slot.block != nullptr ? slot.block->range.start : objectAt(slot.owner).range.start;
    return m_source.indent(opening, m_format.indent) + m_format.indent;
}

void Designer::reformat(const Location& location)
{
    const auto at = extent(location.member());

    if (ownsLines(at)) {
        const auto start = m_source.lineStart(at.start);
        const auto end = m_source.nextLine(at.end);
        std::optional<int32_t> mark;
        const auto text = m_rewrite.text(start, end, &mark);
        auto formatted = format(text, m_source.indent(at.start, m_format.indent), mark);

        if (formatted.isEmpty() || formatted.charAt(formatted.length() - 1) != u'\n') {
            formatted += m_source.newline();
        }

        m_rewrite.must(start, end, std::move(formatted), mark, true);
        return;
    }

    reformatAround(location.slot);
}

void Designer::reformatAround(const Slot& slot)
{
    if (slot.holder) {
        reformat(*slot.holder);
    }
    else if (slot.owner != 0) {
        reformat(locate(slot.owner));
    }
    else {
        // The body of the component.
        const auto& root = objectAt(0);
        std::optional<int32_t> mark;
        const auto text = m_rewrite.text(root.body.start, root.body.end, &mark);
        const auto indent = m_source.indent(root.range.start, m_format.indent);
        auto formatted = format(text, indent + m_format.indent, mark);
        UnicodeString body = m_source.newline();

        if (mark) {
            *mark += body.length();
        }

        body += formatted;

        if (!formatted.isEmpty() && formatted.charAt(formatted.length() - 1) != u'\n') {
            body += m_source.newline();
        }

        body += spaces(indent);
        m_rewrite.must(root.body.start, root.body.end, std::move(body), mark, true);
    }
}

UnicodeString Designer::inlined(UnicodeString text, std::optional<int32_t>& mark) const
{
    Scanner scanner(text);
    scanner.setRecovery(true);
    std::ignore = scanner.scanTokens();

    if (scanner.tokens() && !scanner.tokens()->empty()) {
        const auto& comments = scanner.tokens()->back()->comments();

        if (!comments.empty() && !comments.back().block) {
            text += m_source.newline();
        }

        if (!scanner.tokens()->front()->comments().empty()) {
            text.insert(0, m_source.newline());

            if (mark) {
                *mark += m_source.newline().length();
            }
        }
    }

    return text;
}

void Designer::insertMember(const Location& location, UnicodeString member, int group, std::optional<int32_t> mark)
{
    auto text = std::move(member);
    const auto& slot = location.slot;
    const auto& members = *slot.members;
    const auto k = location.position;

    if (slot.block != nullptr && !slot.block->braces) {
        // `for (x in xs) A { }`: the block gets its braces.
        text = inlined(std::move(text), mark);
        const auto& only = members.front();
        UnicodeString opening(u"{ ");
        UnicodeString closing(u" }");

        if (k == 0) {
            if (mark) {
                *mark += opening.length();
            }

            opening += text + UnicodeString(u" ");
            m_rewrite.must(only.range.start, only.range.start, opening, mark);
            m_rewrite.must(only.range.end, only.range.end, closing);
        }
        else {
            m_rewrite.must(only.range.start, only.range.start, opening);

            if (mark) {
                *mark += 1;
            }

            m_rewrite.must(only.range.end, only.range.end, UnicodeString(u" ") + text + closing, mark);
        }

        reformatAround(slot);
        return;
    }

    const auto body = inside(slot);
    const Member* previous = k > 0 ? &members[k - 1] : nullptr;
    const Member* next = k < members.size() ? &members[k] : nullptr;
    const auto oneLine = [&]() {
        text = inlined(std::move(text), mark);

        if (next != nullptr) {
            m_rewrite.must(next->range.start, next->range.start, text + UnicodeString(u" "), mark);
        }
        else {
            if (mark) {
                *mark += 1;
            }

            // Before its comment.
            const auto at = previous != nullptr ? previous->range.end : body.start;
            m_rewrite.must(at, at, UnicodeString(u" ") + text, mark);
        }

        reformatAround(slot);
    };

    if (!m_source.contains(body.start, body.end, u'\n')) {
        oneLine();
        return;
    }

    auto formatted = format(text, column(slot), mark);

    if (formatted.isEmpty() || formatted.charAt(formatted.length() - 1) != u'\n') {
        formatted += m_source.newline();
    }

    int32_t point = 0;
    bool blankBefore = false;
    bool blankAfter = false;

    if (previous != nullptr && (groupOf(previous->kind) == group || next == nullptr)) {
        const auto at = extent(*previous);

        if (!m_source.blankAfter(at.end)) {
            oneLine();
            return;
        }

        point = m_source.nextLine(at.end);
        blankBefore = groupOf(previous->kind) != group;
        blankAfter = next != nullptr && groupOf(next->kind) != group && !m_source.blankLine(point);
    }
    else if (next != nullptr) {
        const auto at = extent(*next);

        if (!m_source.blankBefore(at.start)) {
            oneLine();
            return;
        }

        point = m_source.lineStart(at.start);
        blankBefore = previous != nullptr && groupOf(previous->kind) != group && point > 0 &&
                      !m_source.blankLine(m_source.lineStart(point - 1));
        blankAfter = groupOf(next->kind) != group;
    }
    else {
        // An empty body: before its `}` alone on its line.
        if (!m_source.blankBefore(body.end)) {
            oneLine();
            return;
        }

        point = m_source.lineStart(body.end);
    }

    UnicodeString written;

    if (blankBefore) {
        written += m_source.newline();
    }

    if (mark) {
        *mark += written.length();
    }

    written += formatted;

    if (blankAfter) {
        written += m_source.newline();
    }

    m_rewrite.must(point, point, std::move(written), mark);
}

void Designer::removeMember(const Location& location)
{
    const auto& slot = location.slot;
    const auto& member = location.member();

    if (slot.block != nullptr && !slot.block->braces) {
        // The only member of a block without braces: the repeater goes, or the branch stays empty.
        const auto& holder = slot.holder->member();

        if (holder.kind == MemberKind::Repeat || holder.blocks.size() == 1) {
            removeMember(*slot.holder);
        }
        else {
            m_rewrite.must(member.range.start, member.range.end, UnicodeString(u"{ }"));
        }

        return;
    }

    const auto at = extent(member);

    // The last member: the braces as the formatter writes them, `{ }` (when nothing else is there, a comment).
    if (slot.members->size() == 1 && m_filled != slot.owner) {
        const auto body = inside(slot);
        const auto blank = [&](int32_t from, int32_t to) {
            for (auto i = from; i < to; ++i) {
                if (!isSpace(m_source.text().charAt(i)) && m_source.text().charAt(i) != u'\n') {
                    return false;
                }
            }

            return true;
        };

        if (blank(body.start, at.start) && blank(at.end, body.end)) {
            m_rewrite.must(body.start, body.end, UnicodeString(u" "));
            return;
        }
    }

    if (ownsLines(at)) {
        auto start = m_source.lineStart(at.start);
        auto end = m_source.nextLine(at.end);
        // No empty line left before the `}` or next to another one, nor after the `{`.
        const bool blankAbove = start > 0 && m_source.blankLine(m_source.lineStart(start - 1));
        const bool closingBelow = end < m_source.length() && [&]() {
            for (auto i = end; i < m_source.length(); ++i) {
                const auto c = m_source.text().charAt(i);

                if (!isSpace(c)) {
                    return c == u'}';
                }
            }

            return false;
        }();

        if (blankAbove && (m_source.blankLine(end) || closingBelow) &&
            m_rewrite.replace(m_source.lineStart(start - 1), end, UnicodeString(), std::nullopt, false)) {
            return;
        }

        bool openingAbove = false;

        for (auto i = start; i-- > 0;) {
            const auto c = m_source.text().charAt(i);

            if (!isSpace(c) && c != u'\n') {
                openingAbove = c == u'{';
                break;
            }
        }

        if (openingAbove && m_source.blankLine(end) &&
            m_rewrite.replace(start, m_source.nextLine(end), UnicodeString(), std::nullopt, false)) {
            return;
        }

        m_rewrite.must(start, end, UnicodeString());
        return;
    }

    // On a line with other members: with the spaces after it, else those before it.
    auto start = member.range.start;
    auto end = at.end;
    const auto& text = m_source.text();
    auto after = end;

    while (after < m_source.length() && (text.charAt(after) == u' ' || text.charAt(after) == u'\t')) {
        ++after;
    }

    if (after > end && after < m_source.length() && text.charAt(after) != u'\n' && text.charAt(after) != u'\r') {
        end = after;
    }
    else {
        while (start > 0 && (text.charAt(start - 1) == u' ' || text.charAt(start - 1) == u'\t')) {
            --start;
        }
    }

    m_rewrite.must(start, end, UnicodeString());
}

} // namespace ikizama::core::compiler::designer
