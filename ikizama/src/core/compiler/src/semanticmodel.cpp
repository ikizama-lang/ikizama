#include <ikizama/core/compiler/semanticmodel.h>
#include "nametext.h"
#include <ikizama/core/compiler/basicmethods.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>
#include <functional>
#include <cctype>
#include <set>

using namespace ikizama::core::common;
using namespace ikizama::core::compiler;

namespace {

bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

} // namespace

std::string SemanticModel::Occurrence::written(const std::string& name) const
{
    if (spelling == Spelling::Name || name.empty()) {
        return name;
    }

    auto handler = name;

    if (handler[0] >= 'a' && handler[0] <= 'z') {
        handler[0] = static_cast<char>(handler[0] - 'a' + 'A');
    }

    return "on" + handler + (spelling == Spelling::ChangeHandler ? "Changed" : "");
}

std::string SemanticModel::Parameter::label() const
{
    auto text = name.empty() ? type.toString() : name + " : " + type.toString();

    if (!defaultValue.empty()) {
        text += " = " + defaultValue;
    }

    return text;
}

std::string SemanticModel::Signature::label() const
{
    std::string text = name + "(";

    for (std::size_t i = 0; i < parameters.size(); ++i) {
        if (i > 0) {
            text += ", ";
        }

        text += parameters[i].label();
    }

    text += ")";

    if (returnType.kind() != VariableType::None) {
        text += " : " + returnType.toString();
    }

    return text;
}

SemanticModel::SemanticModel(std::vector<SourceFile> sources)
    : m_sources(std::move(sources))
    , m_documentSymbols(m_sources.size())
{
}

SemanticModel::SymbolInfo& SemanticModel::addSymbol(SymbolInfo symbol)
{
    symbol.id = m_symbols.size();
    m_symbols.push_back(std::move(symbol));
    return m_symbols.back();
}

SemanticModel::ScopeInfo& SemanticModel::addScope(ScopeInfo scope)
{
    scope.id = m_scopes.size();
    m_scopes.push_back(std::move(scope));
    return m_scopes.back();
}

void SemanticModel::addOccurrence(const Occurrence& occurrence)
{
    m_occurrences.push_back(occurrence);
}

void SemanticModel::addExpression(ExpressionType expression)
{
    m_expressions.push_back(std::move(expression));
}

void SemanticModel::addMemberAccess(MemberAccess access)
{
    m_memberAccesses.push_back(std::move(access));
}

void SemanticModel::addCall(Call call)
{
    m_calls.push_back(std::move(call));
}

void SemanticModel::addClass(const std::string& id, ClassMembers members)
{
    m_classes.emplace_back(id, std::move(members));
}

void SemanticModel::addDocumentSymbols(int32_t fileId, std::vector<DocumentSymbol> symbols)
{
    if (fileId >= 0 && static_cast<std::size_t>(fileId) < m_documentSymbols.size()) {
        m_documentSymbols[static_cast<std::size_t>(fileId)] = std::move(symbols);
    }
}

void SemanticModel::setInternalError(std::string message)
{
    m_internalError = std::move(message);
}

void SemanticModel::finish()
{
    const auto key = [](const Occurrence& o) {
        return std::tuple(o.span.fileId, o.span.start, o.span.end, o.symbol, static_cast<int>(o.role));
    };
    std::sort(m_occurrences.begin(), m_occurrences.end(), [&](const Occurrence& a, const Occurrence& b) {
        return key(a) < key(b);
    });
    m_occurrences.erase(std::unique(m_occurrences.begin(),
                                    m_occurrences.end(),
                                    [&](const Occurrence& a, const Occurrence& b) { return key(a) == key(b); }),
                        m_occurrences.end());
}

bool SemanticModel::contains(const Span& span, int32_t fileId, int32_t offset) const
{
    return span.fileId == fileId && span.start <= offset && offset <= span.end;
}

std::string SemanticModel::text(int32_t fileId, int32_t start, int32_t end) const
{
    if (fileId < 0 || static_cast<std::size_t>(fileId) >= m_sources.size() || end <= start) {
        return {};
    }

    std::string result;
    m_sources[static_cast<std::size_t>(fileId)].text(Span{start, end, fileId}).toUTF8String(result);
    return result;
}

int32_t SemanticModel::depth(ScopeId scope) const
{
    int32_t result = 0;

    for (auto current = m_scopes.at(scope).parent; current; current = m_scopes.at(*current).parent) {
        ++result;
    }

    return result;
}

const SemanticModel::SymbolInfo& SemanticModel::resolve(const SymbolInfo& symbol) const
{
    return symbol.kind == SymbolInfo::Kind::Alias && symbol.target ? m_symbols.at(*symbol.target) : symbol;
}

std::optional<SemanticModel::Occurrence> SemanticModel::symbolAt(int32_t fileId, int32_t offset) const
{
    std::optional<Occurrence> best;

    for (const auto& occurrence : m_occurrences) {
        if (contains(occurrence.span, fileId, offset) && (!best || occurrence.span.length() < best->span.length())) {
            best = occurrence;
        }
    }

    return best;
}

std::optional<Span> SemanticModel::definition(int32_t fileId, int32_t offset) const
{
    const auto occurrence = symbolAt(fileId, offset);

    if (!occurrence) {
        // T67: an abstract method, which has no symbol.
        const auto member = memberAt(fileId, offset);
        return member ? member->declaration : std::nullopt;
    }

    const auto& symbol = m_symbols.at(occurrence->symbol);

    if (symbol.kind == SymbolInfo::Kind::Module && symbol.moduleFile &&
        occurrence->role != Occurrence::Role::Declaration) {
        return Span{0, 0, *symbol.moduleFile};
    }

    return symbol.declaration;
}

std::vector<SemanticModel::Occurrence> SemanticModel::references(SymbolId symbol) const
{
    std::vector<Occurrence> result;

    for (const auto& occurrence : m_occurrences) {
        if (occurrence.symbol == symbol) {
            result.push_back(occurrence);
        }
    }

    return result;
}

std::optional<SemanticModel::ScopeId> SemanticModel::scopeAt(int32_t fileId, int32_t offset) const
{
    std::optional<ScopeId> best;
    int32_t bestLength = 0;
    int32_t bestDepth = 0;
    std::optional<ScopeId> file;

    for (const auto& scope : m_scopes) {
        for (const auto& range : scope.ranges) {
            if (range.fileId != fileId) {
                continue;
            }

            if (scope.kind == ScopeInfo::Kind::File) {
                file = file ? file : std::optional(scope.id);
                continue;
            }

            if (range.start > offset || offset >= range.end) {
                continue;
            }

            const auto scopeDepth = depth(scope.id);

            if (!best || range.length() < bestLength || (range.length() == bestLength && scopeDepth > bestDepth)) {
                best = scope.id;
                bestLength = range.length();
                bestDepth = scopeDepth;
            }
        }
    }

    return best ? best : file;
}

std::vector<SemanticModel::VisibleSymbol> SemanticModel::visibleSymbolsAt(int32_t fileId, int32_t offset) const
{
    std::vector<VisibleSymbol> result;
    const auto scope = scopeAt(fileId, offset);

    if (!scope) {
        return result;
    }

    // The names visible from a scope, the innermost first.
    const auto visible = [&](ScopeId from, bool all) {
        std::vector<VisibleSymbol> names;
        std::set<std::string> seen;
        // In the scopes of the function around the offset, a variable declared later is not visible yet (outside of
        // it, the function may run after the declaration).
        bool sameFunction = true;

        for (std::optional<ScopeId> current = from; current; current = m_scopes.at(*current).parent) {
            for (const auto id : m_scopes.at(*current).symbols) {
                const auto& symbol = m_symbols.at(id);

                if (seen.contains(symbol.name)) {
                    continue;
                }

                const bool later =
                    !all && sameFunction &&
                    (symbol.kind == SymbolInfo::Kind::Variable || symbol.kind == SymbolInfo::Kind::Constant) &&
                    symbol.declaration && symbol.declaration->fileId == fileId && symbol.declaration->start >= offset;
                if (later) {
                    continue;
                }

                seen.insert(symbol.name);
                names.push_back(VisibleSymbol{symbol.name, resolve(symbol).id});
            }

            sameFunction = sameFunction && m_scopes.at(*current).kind != ScopeInfo::Kind::Function;
        }

        return names;
    };

    // `a::b::` before the name being typed: the members of a namespace, a module or a library.
    const auto before = text(fileId, std::max(0, offset - 512), offset);
    auto end = before.size() - namePrefixLength(before);

    if (end >= 2 && before.compare(end - 2, 2, "::") == 0) {
        std::vector<std::string> parts;

        while (end >= 2 && before.compare(end - 2, 2, "::") == 0) {
            end -= 2;
            const auto length = namePrefixLength(before.substr(0, end));

            if (length == 0) {
                return result;
            }

            parts.insert(parts.begin(), before.substr(end - length, length));
            end -= length;
        }

        // The first part is a visible name, the next ones are members.
        const SymbolInfo* owner = nullptr;

        for (const auto& name : visible(*scope, true)) {
            if (name.name == parts.front()) {
                owner = &m_symbols.at(name.symbol);
                break;
            }
        }

        for (std::size_t i = 1; owner && i < parts.size(); ++i) {
            const SymbolInfo* next = nullptr;

            if (owner->members) {
                for (const auto id : m_scopes.at(*owner->members).symbols) {
                    if (m_symbols.at(id).name == parts[i]) {
                        next = &resolve(m_symbols.at(id));
                    }
                }
            }

            owner = next;
        }

        if (!owner || !owner->members) {
            return result;
        }

        if (owner->kind == SymbolInfo::Kind::Class) {
            // T61: its static members; the ones that are not public only inside the class.
            const bool inside = owner->declaration && insideDeclaration(*owner->declaration, fileId, offset);

            for (const auto id : m_scopes.at(*owner->members).symbols) {
                const auto& member = m_symbols.at(id);

                if (member.isStatic && (member.isPublic || inside)) {
                    result.push_back(VisibleSymbol{member.name, member.id});
                }
            }

            return result;
        }

        const bool exportedOnly = owner->kind == SymbolInfo::Kind::Module;

        for (const auto id : m_scopes.at(*owner->members).symbols) {
            const auto& member = m_symbols.at(id);

            if (!exportedOnly || member.exported) {
                result.push_back(VisibleSymbol{member.name, resolve(member).id});
            }
        }

        return result;
    }

    return visible(*scope, false);
}

bool SemanticModel::insideDeclaration(const Span& name, int32_t fileId, int32_t offset) const
{
    if (name.fileId != fileId || fileId < 0 || static_cast<std::size_t>(fileId) >= m_documentSymbols.size()) {
        return false;
    }

    const std::function<bool(const std::vector<DocumentSymbol>&)> find = [&](const auto& symbols) {
        for (const auto& symbol : symbols) {
            if (symbol.selection.start == name.start && symbol.selection.end == name.end) {
                return symbol.range.start <= offset && offset <= symbol.range.end;
            }

            if (find(symbol.children)) {
                return true;
            }
        }

        return false;
    };
    return find(m_documentSymbols[static_cast<std::size_t>(fileId)]);
}

std::vector<SemanticModel::Member> SemanticModel::membersOf(const Type& type) const
{
    if (type.isClass()) {
        for (const auto& [id, klass] : m_classes) {
            if (id != type.classId()) {
                continue;
            }

            // T35: `Box<int>`: the members with `T` as `int`.
            const auto& arguments = type.typeArguments();

            if (klass.typeParameters.empty() || klass.typeParameters.size() != arguments.size()) {
                return klass.members;
            }

            std::map<RawString, Type> bindings;

            for (std::size_t i = 0; i < arguments.size(); ++i) {
                bindings.emplace(klass.typeParameters[i].classId(), arguments[i]);
            }

            auto members = klass.members;

            for (auto& member : members) {
                if (member.type) {
                    member.type = member.type->substituted(bindings);
                }
            }

            return members;
        }

        return {};
    }

    std::vector<Member> members;

    if (type.kind() == VariableType::Error) {
        for (const auto& field : errorFields()) {
            Member member;
            member.name = field.name;
            member.kind = Member::Kind::Field;
            member.type = Type(VariableType::String);
            members.push_back(std::move(member));
        }
    }

    for (const auto& method : enumMethods(type)) {
        Member member;
        member.name = method.name;
        member.kind = Member::Kind::Method;
        member.type = method.type;
        members.push_back(std::move(member));
    }

    for (const auto& method : containerMethods(type)) {
        Member member;
        member.name = method.name;
        member.kind = Member::Kind::Method;
        member.type = method.type;
        member.parameters.assign(method.parameters.begin(), method.parameters.end());

        for (const auto* value : method.defaults) {
            member.defaults.emplace_back(value ? value : "");
        }

        members.push_back(std::move(member));
    }

    // T64: the fields of a variant of an enum with data (its name, the variants left by the narrowing), `name()`,
    // `toString()`.
    auto sum = type.isSum() ? std::optional(type) : std::nullopt;

    if (type.isUnion()) {
        const auto parts = type.members();

        if (std::all_of(parts.begin(), parts.end(), [&parts](const Type& t) {
                return t.isSum() && t.classId() == parts.front().classId();
            })) {
            sum = parts.front().sumOfVariant();
        }
    }

    if (sum) {
        if (const auto layout = sum->layout(); layout && !sum->variant().empty()) {
            if (const auto index = layout->variantIndex(sum->variant())) {
                const auto& variant = layout->variants[*index];

                for (std::size_t i = 0; i < variant.fieldTypes.size(); ++i) {
                    Member member;
                    member.name = variant.named ? variant.fieldNames[i] : std::to_string(i);
                    member.kind = Member::Kind::Field;
                    // T35: with the type arguments of a generic enum.
                    member.type = variant.fieldTypes[i].substituted(sum->typeBindings());
                    members.push_back(std::move(member));
                }
            }
        }

        const Type text(VariableType::String);

        for (const char* name : {"name", "toString"}) {
            if (std::string(name) == "toString" && !satisfies(*sum, TypeConstraint::Printable)) {
                continue;
            }

            Member member;
            member.name = name;
            member.kind = Member::Kind::Method;
            member.type = Type::function({}, text);
            members.push_back(std::move(member));
        }
    }

    // T62: the elements of a tuple, `0`, `1`...
    for (std::size_t i = 0; i < type.elements().size(); ++i) {
        Member member;
        member.name = std::to_string(i);
        member.kind = Member::Kind::Field;
        member.type = type.elements()[i];
        members.push_back(std::move(member));
    }

    // T58: the methods of the basic types, functions of the standard library (the first overload).
    for (const auto& method : basicMethods(type)) {
        const auto overloads = basicMethodOverloads(::ikizama::core::stdlib::standardLibrary(), type, method);

        if (overloads.empty()) {
            continue;
        }

        const auto* function = overloads.front();
        Member member;
        member.name = method.name;
        member.kind = Member::Kind::Method;
        member.type = methodType(function->type);

        for (std::size_t i = 1; i < function->parameters.size(); ++i) {
            member.parameters.push_back(function->parameters[i].name);
        }

        members.push_back(std::move(member));
    }

    return members;
}

std::optional<std::vector<SemanticModel::Member>> SemanticModel::membersAt(int32_t fileId, int32_t offset) const
{
    const MemberAccess* best = nullptr;

    for (const auto& access : m_memberAccesses) {
        if (contains(access.site, fileId, offset) &&
            text(fileId, access.site.start, offset).find('.') != std::string::npos &&
            (!best || access.site.length() < best->site.length())) {
            best = &access;
        }
    }

    if (best) {
        auto members = membersOf(best->objectType);
        // T34: the members that are not public, only after `this.` and `super.` (in the methods of the classes).
        // The site starts at the end of the object: the word before it.
        auto before = text(fileId, std::max(0, best->site.start - 6), best->site.start);
        const auto endsWith = [&before](const std::string& word) {
            return before.size() >= word.size() && before.ends_with(word) &&
                   (before.size() == word.size() ||
                    !(std::isalnum(static_cast<unsigned char>(before[before.size() - word.size() - 1])) ||
                      before[before.size() - word.size() - 1] == '_'));
        };

        if (!endsWith("this") && !endsWith("super")) {
            std::erase_if(members, [](const Member& member) { return !member.isPublic; });
        }

        return members;
    }

    // After a `.` whose expression the compiler did not see (an error): a member, of an unknown type.
    auto before = text(fileId, std::max(0, offset - 256), offset);
    before.resize(before.size() - namePrefixLength(before));

    while (!before.empty() && isSpace(before.back())) {
        before.pop_back();
    }

    if (!before.empty() && before.back() == '.') {
        return std::vector<Member>{};
    }

    return std::nullopt;
}

std::optional<SemanticModel::Member> SemanticModel::memberAt(int32_t fileId, int32_t offset) const
{
    const MemberAccess* best = nullptr;
    // The name at the offset, else the innermost access around it (the spaces around the dot).
    const auto key = [&](const MemberAccess& access) {
        return std::pair(contains(access.nameSpan, fileId, offset) ? 0 : 1, access.site.length());
    };

    for (const auto& access : m_memberAccesses) {
        if (contains(access.site, fileId, offset) && access.nameSpan.length() > 0 &&
            (!best || key(access) < key(*best))) {
            best = &access;
        }
    }

    if (!best) {
        return std::nullopt;
    }

    for (auto& member : membersOf(best->objectType)) {
        if (member.name == best->name) {
            return std::move(member);
        }
    }

    return std::nullopt;
}

const SemanticModel::ExpressionType* SemanticModel::expressionAt(int32_t fileId, int32_t offset) const
{
    const ExpressionType* best = nullptr;

    for (const auto& expression : m_expressions) {
        if (expression.span.length() > 0 && contains(expression.span, fileId, offset) &&
            (!best || expression.span.length() < best->span.length())) {
            best = &expression;
        }
    }

    return best;
}

std::optional<Type> SemanticModel::typeAt(int32_t fileId, int32_t offset) const
{
    const auto* expression = expressionAt(fileId, offset);
    return expression ? std::optional(expression->type) : std::nullopt;
}

std::string SemanticModel::literalValueAt(int32_t fileId, int32_t offset) const
{
    const auto* expression = expressionAt(fileId, offset);
    return expression ? expression->value : std::string();
}

std::optional<SemanticModel::SignatureHelp> SemanticModel::signatureAt(int32_t fileId, int32_t offset) const
{
    const Call* best = nullptr;
    int32_t bestOpen = -1;

    for (const auto& call : m_calls) {
        if (call.span.fileId != fileId || call.signatures.empty()) {
            continue;
        }

        // The `(` after the callee.
        const auto after = text(fileId, call.calleeEnd, call.span.end);
        const auto paren = after.find('(');

        if (paren == std::string::npos || after.find_first_not_of(" \t\r\n") != paren) {
            continue;
        }

        const auto open = call.calleeEnd + static_cast<int32_t>(paren); // ASCII before the `(`
        bool inside = open < offset;

        if (inside && call.closed) {
            inside = offset < call.span.end;
        }
        else if (inside) {
            // Without its `)`: up to the end of the call and the spaces after it.
            const auto tail = text(fileId, call.span.end, offset);
            inside = offset <= call.span.end || tail.find_first_not_of(" \t\r\n") == std::string::npos;
        }

        if (inside && open > bestOpen) {
            best = &call;
            bestOpen = open;
        }
    }

    if (!best) {
        return std::nullopt;
    }

    // The commas of the arguments before the offset (not the ones in nested brackets and strings); T63: the text of the
    // argument where the point is.
    std::size_t commas = 0;
    int nesting = 0;
    char quote = 0;
    std::string argument;

    for (const char c : text(fileId, bestOpen + 1, offset)) {
        argument += c;

        if (quote) {
            quote = c == quote ? 0 : quote;
        }
        else if (c == '"' || c == '\'') {
            quote = c;
        }
        else if (c == '(' || c == '[' || c == '{') {
            ++nesting;
        }
        else if (c == ')' || c == ']' || c == '}') {
            --nesting;
        }
        else if (c == ',' && nesting == 0) {
            ++commas;
            argument.clear();
        }
    }

    std::string argumentName;
    {
        const auto first = argument.find_first_not_of(" \t\r\n");
        auto end = first;

        while (end != std::string::npos && end < argument.size() &&
               (std::isalnum(static_cast<unsigned char>(argument[end])) || argument[end] == '_')) {
            ++end;
        }

        auto colon = end == std::string::npos ? end : argument.find_first_not_of(" \t", end);

        if (first != std::string::npos && end > first && colon != std::string::npos && argument[colon] == ':' &&
            (colon + 1 >= argument.size() || argument[colon + 1] != ':')) {
            argumentName = argument.substr(first, end - first);
        }
    }

    SignatureHelp help;
    help.signatures = best->signatures;
    help.activeSignature = std::min(best->activeSignature, help.signatures.size() - 1);
    help.activeParameter = commas;

    // T63: a named argument (`name: ...`) is its parameter.
    if (!argumentName.empty()) {
        const auto& parameters = help.signatures[help.activeSignature].parameters;

        for (std::size_t i = 0; i < parameters.size(); ++i) {
            if (parameters[i].name == argumentName) {
                help.activeParameter = i;
            }
        }
    }

    return help;
}

std::vector<SemanticModel::DocumentSymbol> SemanticModel::documentSymbols(int32_t fileId) const
{
    if (fileId < 0 || static_cast<std::size_t>(fileId) >= m_documentSymbols.size()) {
        return {};
    }

    return m_documentSymbols[static_cast<std::size_t>(fileId)];
}

int32_t SemanticModel::offsetOf(int32_t fileId, int32_t line, int32_t column) const
{
    if (fileId < 0 || static_cast<std::size_t>(fileId) >= m_sources.size()) {
        return 0;
    }

    const auto& source = m_sources[static_cast<std::size_t>(fileId)];

    if (line < 0) {
        return 0;
    }

    if (line >= source.lineCount()) {
        return source.text().length();
    }

    const auto start = source.lineStart(line);
    auto end = line + 1 < source.lineCount() ? source.lineStart(line + 1) - 1 : source.text().length();

    if (end > start && source.text().charAt(end - 1) == u'\r') {
        --end;
    }

    // Not start + column: an editor may send the largest number for the end of the line.
    return start + std::clamp(column, 0, end - start);
}

std::pair<int32_t, int32_t> SemanticModel::positionOf(int32_t fileId, int32_t offset) const
{
    if (fileId < 0 || static_cast<std::size_t>(fileId) >= m_sources.size()) {
        return {0, 0};
    }

    const auto& source = m_sources[static_cast<std::size_t>(fileId)];
    offset = std::clamp(offset, 0, source.text().length());
    const auto line = source.position(offset).line;
    return {line, offset - source.lineStart(line)};
}
