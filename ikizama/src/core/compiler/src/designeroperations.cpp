#include "designeroperations.h"

#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/token.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>
#include <set>

namespace ikizama::core::compiler::designer {

namespace {

bool isIdentifier(const std::string& name)
{
    if (name.empty() || !(std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_')) {
        return false;
    }

    return std::all_of(
        name.begin(), name.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
}

} // namespace

Designer::Designer(const Source& source,
                   const SemanticModel& model,
                   int32_t fileId,
                   const FormatOptions& format,
                   const std::vector<Span>& errors)
    : m_source(source)
    , m_model(model)
    , m_fileId(fileId)
    , m_format(format)
    , m_errors(errors)
    , m_rewrite(source)
{
    m_format.components = true;
}

Result Designer::run(const Operation& operation)
{
    switch (operation.kind) {
        case Operation::Kind::Insert:
            insert(operation);
            break;
        case Operation::Kind::Remove:
            remove(operation);
            break;
        case Operation::Kind::Move:
            move(operation);
            break;
        case Operation::Kind::SetProperty:
            setProperty(operation);
            break;
        case Operation::Kind::RemoveProperty:
            removeProperty(operation);
            break;
        case Operation::Kind::SetId:
            setId(single(operation), operation.name);
            break;
        case Operation::Kind::Wrap:
            wrap(operation);
            break;
        case Operation::Kind::Unwrap:
            unwrap(operation);
            break;
        case Operation::Kind::Duplicate:
            duplicate(operation);
            break;
        case Operation::Kind::AddHandler:
            addHandler(operation);
            break;
    }

    // Never where the file has a syntax error.
    for (const auto& error : m_errors) {
        const bool copied = std::any_of(m_copied.begin(), m_copied.end(), [&](const Extent& extent) {
            return error.start < extent.end && extent.start < std::max(error.end, error.start + 1);
        });

        if (copied || m_rewrite.cuts(error)) {
            throw Refused{"the file has a syntax error there (line " + std::to_string(lineOf(error.start)) + ")"};
        }
    }

    Result result;
    std::optional<int32_t> mark;
    result.text = utf8(m_rewrite.text(0, m_source.length(), &mark));
    result.object = mark;
    return result;
}

std::set<std::string> Designer::taken() const
{
    std::set<std::string> names = m_given;

    for (const auto& object : m_tree->objects) {
        if (!object.id.empty()) {
            names.insert(object.id);
        }
    }

    // The names of the component and of the file (those of the repeaters are ids too), the members of its class.
    for (const auto& visible : m_model.visibleSymbolsAt(m_fileId, objectAt(0).body.start)) {
        names.insert(visible.name);
    }

    for (const auto* type : {&objectAt(0).type}) {
        if (*type) {
            for (const auto& member : m_model.membersOf(**type)) {
                names.insert(member.name);
            }
        }
    }

    if (const auto& symbol = m_tree->symbol) {
        if (const auto& type = m_model.symbol(*symbol).type) {
            for (const auto& member : m_model.membersOf(*type)) {
                names.insert(member.name);
            }
        }
    }

    for (const auto* word : {"self", "parent", "this", "id"}) {
        names.insert(word);
    }

    return names;
}

std::string Designer::unique(std::string base)
{
    if (base.empty() || !isIdentifier(base) || Scanner::isKeyword(utf16(base))) {
        base = "object" + base;
    }

    const auto names = taken();
    auto name = base;
    // `label2` after `label`.
    auto stem = base;

    while (!stem.empty() && std::isdigit(static_cast<unsigned char>(stem.back()))) {
        stem.pop_back();
    }

    for (int n = 2; names.contains(name) || Scanner::isKeyword(utf16(name)); ++n) {
        name = stem + std::to_string(n);
    }

    m_given.insert(name);
    return name;
}

std::string Designer::madeName(std::size_t index)
{
    auto base = objectAt(index).className;

    if (const auto separator = base.rfind("::"); separator != std::string::npos) {
        base = base.substr(separator + 2);
    }

    if (!base.empty()) {
        base.front() = static_cast<char>(std::tolower(static_cast<unsigned char>(base.front())));
    }

    return unique(base);
}

std::vector<Span> Designer::uses(std::size_t index) const
{
    for (const auto& member : objectAt(index).members) {
        if (member.kind == MemberKind::Id) {
            if (const auto occurrence = m_model.symbolAt(m_fileId, member.nameSpan.start)) {
                std::vector<Span> spans;

                for (const auto& reference : m_model.references(occurrence->symbol)) {
                    if (reference.span.fileId == m_fileId) {
                        spans.push_back(reference.span);
                    }
                }

                return spans;
            }

            return {member.nameSpan};
        }
    }

    return {};
}

UnicodeString Designer::renamedCopy(std::size_t index, const Extent& at)
{
    struct Change
    {
        Span span;
        std::string name;
    };
    std::vector<Change> changes;

    for (std::size_t j = 0; j < m_tree->objects.size(); ++j) {
        if (objectAt(j).id.empty() || !within(j, index)) {
            continue;
        }

        const auto name = unique(objectAt(j).id);

        for (const auto& span : uses(j)) {
            if (span.start >= at.start && span.end <= at.end) {
                changes.push_back({span, name});
            }
        }
    }

    std::sort(
        changes.begin(), changes.end(), [](const Change& a, const Change& b) { return a.span.start > b.span.start; });
    auto text = copy(at);

    for (const auto& change : changes) {
        text.replace(change.span.start - at.start, change.span.length(), utf16(change.name));
    }

    return text;
}

void Designer::setId(std::size_t index, std::string name)
{
    notRoot(index);
    const auto& object = objectAt(index);

    if (name.empty()) {
        if (!object.id.empty()) {
            return;
        }

        name = madeName(index);
    }
    else if (name == object.id) {
        return;
    }
    else {
        if (!isIdentifier(name) || Scanner::isKeyword(utf16(name))) {
            throw Refused{"`" + name + "` is not a name"};
        }

        if (taken().contains(name)) {
            throw Refused{"the name `" + name + "` is already used in the component"};
        }

        m_given.insert(name);
    }

    if (!object.id.empty()) {
        for (const auto& span : uses(index)) {
            m_rewrite.must(span.start, span.end, utf16(name));
        }

        return;
    }

    insertMember(Location{bodyOf(index), 0}, utf16("id: " + name + ";"), VALUES, std::nullopt);
}

std::string Designer::nameFor(std::size_t target, std::size_t from)
{
    if (target == from) {
        return "self";
    }

    if (objectAt(from).parent == target) {
        return "parent";
    }

    if (objectAt(target).id.empty()) {
        const auto name = madeName(target);
        m_pendingIds.emplace_back(target, name);
        return name;
    }

    return objectAt(target).id;
}

void Designer::setProperty(const Operation& operation)
{
    if (!operation.values.empty()) {
        setProperties(operation);
        return;
    }

    const auto index = single(operation);
    auto value = operation.value;

    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) {
        value.pop_back();
    }

    value.erase(0, value.find_first_not_of(" \t\r\n"));

    if (!operation.target.empty()) {
        const auto named = nameFor(object(operation.target), index);
        value = value.empty() ? named : named + "." + value;
    }

    if (value.empty()) {
        throw Refused{"the property has no value"};
    }

    checkPropertyName(operation.name);
    // A value that is an expression (the formatter reads it).
    std::optional<int32_t> none;
    std::ignore = format(utf16(operation.name + ": " + value + ";"), 0, none);
    const auto& members = objectAt(index).members;
    std::size_t after = 0;

    for (std::size_t k = 0; k < members.size(); ++k) {
        const auto& member = members[k];

        if (member.kind == MemberKind::Property && member.name == operation.name) {
            if (!member.value) {
                throw Refused{"the property `" + operation.name + "` has no value to change"};
            }

            m_rewrite.must(member.value->start, member.value->end, utf16(value));

            if (value.find('\n') != std::string::npos) {
                reformat(Location{bodyOf(index), k});
            }

            writePendingIds();
            return;
        }

        if (groupOf(member.kind) <= VALUES) {
            after = k + 1;
        }
    }

    insertMember(Location{bodyOf(index), after}, utf16(operation.name + ": " + value + ";"), VALUES, std::nullopt);
    writePendingIds();
}

void Designer::setProperties(const Operation& operation)
{
    const auto index = single(operation);

    if (!operation.target.empty() || !operation.name.empty()) {
        throw Refused{"`values` is given in place of `name`, `value` and `target`"};
    }

    const auto& members = objectAt(index).members;
    std::set<std::string> names;
    UnicodeString added;
    std::size_t after = 0;

    for (std::size_t k = 0; k < members.size(); ++k) {
        if (groupOf(members[k].kind) <= VALUES) {
            after = k + 1;
        }
    }

    for (const auto& [name, written] : operation.values) {
        auto value = written;

        while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) {
            value.pop_back();
        }

        value.erase(0, value.find_first_not_of(" \t\r\n"));

        if (value.empty()) {
            throw Refused{"the property `" + name + "` has no value"};
        }

        checkPropertyName(name);

        if (!names.insert(name).second) {
            throw Refused{"the property `" + name + "` is given twice"};
        }

        std::optional<int32_t> none;
        std::ignore = format(utf16(name + ": " + value + ";"), 0, none);
        const auto found = std::find_if(members.begin(), members.end(), [&](const Member& member) {
            return member.kind == MemberKind::Property && member.name == name;
        });

        if (found == members.end()) {
            added += utf16((added.isEmpty() ? "" : " ") + name + ": " + value + ";");
            continue;
        }

        if (!found->value) {
            throw Refused{"the property `" + name + "` has no value to change"};
        }

        if (value.find('\n') != std::string::npos) {
            throw Refused{"the value of `" + name + "` is not on one line"};
        }

        m_rewrite.must(found->value->start, found->value->end, utf16(value));
    }

    // After the changes in place: a reformat of a one-line object takes them in.
    if (!added.isEmpty()) {
        insertMember(Location{bodyOf(index), after}, added, VALUES, std::nullopt);
    }
}

void Designer::addHandler(const Operation& operation)
{
    const auto index = single(operation);
    const auto& name = operation.name;

    if (!(name.size() > 2 && name.starts_with("on") && std::isupper(static_cast<unsigned char>(name[2])) &&
          isIdentifier(name))) {
        throw Refused{"`" + name + "` is not the name of a handler"};
    }

    const auto& target = objectAt(index);
    std::size_t after = 0;

    for (std::size_t k = 0; k < target.members.size(); ++k) {
        const auto& member = target.members[k];

        if (member.kind == MemberKind::Handler && member.name == name) {
            throw Refused{"`" + target.path + "` already has `" + name + "`"};
        }

        if (groupOf(member.kind) <= 3) {
            after = k + 1;
        }
    }

    std::string parameters;

    if (target.type) {
        for (const auto& member : m_model.membersOf(*target.type)) {
            SemanticModel::Occurrence spelling;
            spelling.spelling = SemanticModel::Occurrence::Spelling::Handler;

            if (member.kind == SemanticModel::Member::Kind::Signal && spelling.written(member.name) == name) {
                for (std::size_t i = 0; i < member.parameters.size(); ++i) {
                    parameters += (i == 0 ? "(" : ", ") + member.parameters[i];
                }

                parameters += member.parameters.empty() ? "" : ")";
                break;
            }
        }
    }

    insertMember(Location{bodyOf(index), after}, utf16(name + parameters + " { }"), 3, std::nullopt);
}

void Designer::writePendingIds()
{
    for (const auto& [target, name] : m_pendingIds) {
        insertMember(Location{bodyOf(target), 0}, utf16("id: " + name + ";"), VALUES, std::nullopt);
    }

    m_pendingIds.clear();
}

void Designer::checkPropertyName(const std::string& name)
{
    if (name.empty()) {
        throw Refused{"the property has no name"};
    }

    std::size_t start = 0;

    while (true) {
        const auto dot = name.find('.', start);
        const auto part = name.substr(start, dot == std::string::npos ? std::string::npos : dot - start);

        if (!isIdentifier(part) || Scanner::isKeyword(utf16(part))) {
            throw Refused{"`" + name + "` is not the name of a property"};
        }

        if (start == 0 && part.size() > 2 && part.starts_with("on") &&
            std::isupper(static_cast<unsigned char>(part[2]))) {
            throw Refused{"`" + name + "` is the name of a handler, not of a property"};
        }

        if (dot == std::string::npos) {
            return;
        }

        start = dot + 1;
    }
}

void Designer::removeProperty(const Operation& operation)
{
    const auto index = single(operation);
    checkPropertyName(operation.name);
    const auto& members = objectAt(index).members;

    for (std::size_t k = 0; k < members.size(); ++k) {
        if (members[k].kind == MemberKind::Property && members[k].name == operation.name) {
            removeMember(Location{bodyOf(index), k});
            return;
        }
    }

    throw Refused{"`" + objectAt(index).path + "` gives no value to `" + operation.name + "`"};
}

void Designer::addImport(const std::string& import)
{
    if (import.empty()) {
        return;
    }

    const auto& tokens = m_source.tokens();
    const Token* last = nullptr;

    for (std::size_t i = 0; i + 1 < tokens.size(); ++i) {
        if (tokens[i]->type() != Token::TokenType::IMPORT) {
            continue;
        }

        const auto& name = tokens[i + 1]->span();

        if (utf8(m_source.slice(name.start, name.end)) == import) {
            return;
        }

        for (auto j = i + 1; j < tokens.size(); ++j) {
            if (tokens[j]->type() == Token::TokenType::SEMICOLON) {
                last = tokens[j].get();
                break;
            }
        }
    }

    const auto line = utf16("import " + import + ";") + m_source.newline();

    if (last != nullptr) {
        const auto at = m_source.nextLine(last->span().end);
        m_rewrite.must(at, at, line);
        return;
    }

    const auto at = tokens.empty() ? 0 : m_source.lineStart(tokens.front()->span().start);
    m_rewrite.must(at, at, line + m_source.newline());
}

UnicodeString Designer::pasted(const std::string& text, int& group)
{
    auto written = utf16(text);
    Scanner scanner(written);
    scanner.setRecovery(true);
    std::ignore = scanner.scanTokens();
    const auto& tokens = scanner.tokens() ? *scanner.tokens() : std::vector<std::shared_ptr<Token>>{};

    if (scanner.errors().size() > 0 || tokens.size() <= 1) {
        throw Refused{"the text is not members of an object"};
    }

    const auto lexeme = [&](std::size_t i) {
        return tokens[i]->lexeme().toString();
    };
    const auto type = [&](std::size_t i) {
        return i < tokens.size() ? tokens[i]->type() : Token::TokenType::END_OF_FILE;
    };
    group = CHILDREN;

    if (type(0) == Token::TokenType::IDENTIFIER &&
        (type(1) == Token::TokenType::COLON || type(1) == Token::TokenType::DOT)) {
        group = VALUES;
    }

    std::map<std::string, std::string> names;
    const auto names0 = taken();

    for (std::size_t i = 0; i + 3 < tokens.size(); ++i) {
        if (type(i) == Token::TokenType::IDENTIFIER && lexeme(i) == "id" && type(i + 1) == Token::TokenType::COLON &&
            type(i + 2) == Token::TokenType::IDENTIFIER && type(i + 3) == Token::TokenType::SEMICOLON) {
            const auto name = lexeme(i + 2);

            if (names0.contains(name) || m_given.contains(name)) {
                names[name] = unique(name);
            }
            else {
                m_given.insert(name);
            }
        }
    }

    for (std::size_t i = tokens.size(); i-- > 0;) {
        if (type(i) != Token::TokenType::IDENTIFIER || (i > 0 && type(i - 1) == Token::TokenType::DOT)) {
            continue;
        }

        if (const auto it = names.find(lexeme(i)); it != names.end()) {
            written.replace(tokens[i]->span().start, tokens[i]->span().length(), utf16(it->second));
        }
    }

    return written;
}

void Designer::insert(const Operation& operation)
{
    const auto location = place(operation.place);
    int group = CHILDREN;
    UnicodeString text;

    if (!operation.text.empty()) {
        text = pasted(operation.text, group);
    }
    else {
        if (operation.className.empty()) {
            throw Refused{"the object has no class"};
        }

        text = utf16(operation.className + " { }");
    }

    addImport(operation.import);
    insertMember(location, text, group, group == CHILDREN ? std::optional<int32_t>(0) : std::nullopt);
}

void Designer::remove(const Operation& operation)
{
    if (operation.objects.empty()) {
        throw Refused{"the operation takes an object"};
    }

    std::vector<std::size_t> indexes;

    for (const auto& path : operation.objects) {
        indexes.push_back(object(path));
        notRoot(indexes.back());
    }

    for (const auto index : indexes) {
        // Not one inside another removed.
        if (std::any_of(indexes.begin(), indexes.end(), [&](std::size_t other) {
                return other != index && within(index, other);
            })) {
            continue;
        }

        removeMember(locate(index));
    }
}

void Designer::move(const Operation& operation)
{
    const auto index = single(operation);
    notRoot(index);
    const auto to = place(operation.place);

    if (within(to.slot.owner, index)) {
        throw Refused{"`" + objectAt(index).path + "` cannot go inside itself"};
    }

    const auto from = locate(index);

    if (from.slot.members == to.slot.members && (to.position == from.position || to.position == from.position + 1)) {
        // Already there.
        m_rewrite.must(objectAt(index).classSpan.start, objectAt(index).classSpan.start, UnicodeString(), 0);
        return;
    }

    const auto at = extent(from.member());
    auto text = copy(at);
    m_filled = to.slot.owner;
    removeMember(from);
    insertMember(to, text, CHILDREN, objectAt(index).classSpan.start - at.start);
}

void Designer::duplicate(const Operation& operation)
{
    const auto index = single(operation);
    notRoot(index);
    const auto from = locate(index);
    const auto at = extent(from.member());
    const auto mark = objectAt(index).classSpan.start - at.start;
    insertMember(Location{from.slot, from.position + 1}, renamedCopy(index, at), CHILDREN, mark);
}

void Designer::wrap(const Operation& operation)
{
    if (operation.objects.empty()) {
        throw Refused{"the operation takes an object"};
    }

    if (operation.className.empty()) {
        throw Refused{"the object around has no class"};
    }

    std::vector<Location> locations;

    for (const auto& path : operation.objects) {
        const auto index = object(path);
        notRoot(index);
        locations.push_back(locate(index));
    }

    std::sort(locations.begin(), locations.end(), [](const Location& a, const Location& b) {
        return a.position < b.position;
    });

    for (std::size_t i = 1; i < locations.size(); ++i) {
        if (locations[i].slot.members != locations[0].slot.members ||
            locations[i].position != locations[0].position + i) {
            throw Refused{"the objects are not one after another in the same parent"};
        }
    }

    addImport(operation.import);
    const auto& first = locations.front();
    const auto start = extent(first.member());
    const auto end = extent(locations.back().member());
    const auto text = copy(Extent{start.start, end.end});
    const auto opening = utf16(operation.className + " {");

    if (first.slot.block == nullptr || first.slot.block->braces) {
        if (ownsLines(Extent{start.start, end.end})) {
            std::optional<int32_t> mark = 0;
            auto formatted = format(opening + m_source.newline() + text + m_source.newline() + UnicodeString(u"}"),
                                    m_source.indent(start.start, m_format.indent),
                                    mark);
            if (formatted.isEmpty() || formatted.charAt(formatted.length() - 1) != u'\n') {
                formatted += m_source.newline();
            }

            m_rewrite.must(m_source.lineStart(start.start), m_source.nextLine(end.end), std::move(formatted), mark);
            return;
        }
    }

    m_rewrite.must(start.start, end.end, opening + UnicodeString(u" ") + text + u" }", 0);
    reformatAround(first.slot);
}

void Designer::unwrap(const Operation& operation)
{
    const auto index = single(operation);
    notRoot(index);
    const auto location = locate(index);
    std::vector<const Member*> children;

    for (const auto& member : objectAt(index).members) {
        if (isChild(member.kind)) {
            children.push_back(&member);
        }
    }

    if (children.empty()) {
        throw Refused{"`" + objectAt(index).path + "` has no objects inside it"};
    }

    std::optional<int32_t> mark;
    const auto joined = [&](const UnicodeString& separator) {
        UnicodeString text;

        for (const auto* child : children) {
            if (!text.isEmpty()) {
                text += separator;
            }

            const auto at = extent(*child);

            if (!mark && child->kind == MemberKind::Object) {
                mark = text.length() + child->range.start - at.start;
            }

            text += copy(at);
        }

        return text;
    };
    const auto& slot = location.slot;
    const auto& member = location.member();

    if (slot.block != nullptr && !slot.block->braces) {
        if (children.size() > 1) {
            auto text = joined(UnicodeString(u" "));

            if (mark) {
                *mark += 2;
            }

            m_rewrite.must(member.range.start, member.range.end, UnicodeString(u"{ ") + text + u" }", mark);
        }
        else {
            m_rewrite.must(member.range.start, member.range.end, joined(UnicodeString(u" ")), mark);
        }

        reformatAround(slot);
        return;
    }

    const auto at = extent(member);

    if (ownsLines(at)) {
        auto formatted = format(joined(m_source.newline()), m_source.indent(at.start, m_format.indent), mark);

        if (formatted.isEmpty() || formatted.charAt(formatted.length() - 1) != u'\n') {
            formatted += m_source.newline();
        }

        m_rewrite.must(m_source.lineStart(at.start), m_source.nextLine(at.end), std::move(formatted), mark);
        return;
    }

    m_rewrite.must(member.range.start, member.range.end, joined(UnicodeString(u" ")), mark);
    reformatAround(slot);
}

} // namespace ikizama::core::compiler::designer
