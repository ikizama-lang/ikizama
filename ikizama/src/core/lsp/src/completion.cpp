// The language server: the completion and the help of the calls.
#include "serverimpl.h"

#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/semanticmodel.h>
#include <ikizama/project/sources.h>

#include <algorithm>
#include <cctype>
#include <functional>

namespace ikizama::core::lsp {

namespace {

// The keywords and the names of the built-in types, completed everywhere a name can be written.
const std::vector<std::string>& keywords()
{
    static const std::vector<std::string> words{"and",
                                                "as",
                                                "break",
                                                "class",
                                                "const",
                                                "continue",
                                                "elif",
                                                "else",
                                                "export",
                                                "false",
                                                "for",
                                                "fun",
                                                "if",
                                                "import",
                                                "in",
                                                "namespace",
                                                "none",
                                                "or",
                                                "return",
                                                "this",
                                                "true",
                                                "use",
                                                "var",
                                                "while",
                                                "bool",
                                                "int",
                                                "real",
                                                "string",
                                                "list",
                                                "map",
                                                "typename",
                                                "typeof",
                                                "enum",
                                                "is",
                                                // T42.
                                                "try",
                                                "catch",
                                                "finally",
                                                "panic",
                                                "error",
                                                // T34.
                                                "super",
                                                "abstract",
                                                "override",
                                                "public",
                                                "private",
                                                "protected",
                                                // T61.
                                                "static",
                                                // T44e: the built-in function (not a keyword, like `error`).
                                                "range",
                                                // T44f: likewise.
                                                "assert",
                                                // T43.
                                                "yield",
                                                "generator"};
    return words;
}

} // namespace

bool isKeyword(const std::string& name)
{
    return ::ikizama::core::compiler::Scanner::isKeyword(::ikizama::core::common::UnicodeString::fromUTF8(name));
}

namespace {

int completionKind(SymbolKind kind)
{
    switch (kind) {
        case SymbolKind::Method:
            return 2;
        case SymbolKind::Function:
        case SymbolKind::NativeFunction:
            return 3;
        case SymbolKind::Field:
            return 5;
        case SymbolKind::Class:
            return 7;
        case SymbolKind::Namespace:
        case SymbolKind::Module:
        case SymbolKind::Library:
            return 9;
        case SymbolKind::Constant:
            return 21;
        case SymbolKind::TypeAlias:
        case SymbolKind::TypeParameter:
            return 25; // type parameter: the closest kind for a name of a type
        case SymbolKind::Enum:
            return 13;
        case SymbolKind::Property:
            return 10;
        case SymbolKind::Signal:
            return 23; // event
        default:
            return 6; // variable
    }
}

} // namespace

// --- Features ---

Value Server::Impl::completion(const Value& params)
{
    const auto& uri = params["textDocument"]["uri"].asString();
    auto& analysis = this->analysis(uri);
    const auto& model = analysis.model();
    const auto offset = offsetOf(analysis, params["position"]);
    Value items = Value::makeArray();

    // The text of the line before the position.
    const auto& doc = document(uri);
    const auto line = static_cast<int>(params["position"]["line"].asInteger());
    const auto lineStart = utf8Offset(doc.text, line, 0);
    const auto cursor = utf8Offset(doc.text, line, static_cast<int>(params["position"]["character"].asInteger()));
    const auto before = doc.text.substr(lineStart, cursor - lineStart);

    // T34b: `#[dep`: the attributes.
    {
        auto name = before;

        // T78a: also `#[ui::pre` (the attributes of the imported native modules).
        while (!name.empty() &&
               (std::isalnum(static_cast<unsigned char>(name.back())) || name.back() == '_' || name.back() == ':')) {
            name.pop_back();
        }

        if (name.ends_with("#[")) {
            for (const auto& [attributeName, attribute] : model.attributesOf(analysis.file)) {
                items.push(Value::makeObject(
                    {{"label", attributeName},
                     {"kind", 14},
                     {"documentation", Value::makeObject({{"kind", "markdown"}, {"value", attribute->description}})}}));
            }

            return Value::makeObject({{"isIncomplete", false}, {"items", items}});
        }
    }

    // T34c: `#[derive(equatable, `: the arguments of an attribute not written yet (the names of a list, the parameters
    // of the others: `note = `).
    if (const auto hash = before.rfind("#["); hash != std::string::npos) {
        const auto open = before.find('(', hash);
        const auto name = before.substr(hash + 2, open == std::string::npos ? std::string::npos : open - hash - 2);
        const auto* definition = model.findAttribute(analysis.file, name);
        const auto arguments = open == std::string::npos ? std::string() : before.substr(open + 1);
        const bool inString = std::count(arguments.begin(), arguments.end(), '"') % 2 == 1;

        if (definition && open != std::string::npos && arguments.find(')') == std::string::npos && inString) {
            return Value::makeObject({{"isIncomplete", false}, {"items", items}});
        }

        if (definition && open != std::string::npos && arguments.find(')') == std::string::npos) {
            // The arguments before the one being written.
            std::vector<std::string> written;
            std::size_t start = 0;

            for (auto comma = arguments.find(','); comma != std::string::npos; comma = arguments.find(',', start)) {
                auto argument = arguments.substr(start, comma - start);
                argument.erase(0, argument.find_first_not_of(" \t"));
                argument.erase(argument.find_last_not_of(" \t") + 1);
                written.push_back(argument);
                start = comma + 1;
            }

            auto current = arguments.substr(start);
            current.erase(0, current.find_first_not_of(" \t"));
            const bool atName = std::all_of(current.begin(), current.end(), [](char c) {
                return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
            });

            // U19: `#[container(`: the objects of the component that follows.
            if (atName && name == "container") {
                for (const auto* component : model.components(analysis.file)) {
                    if (component->nameSpan.start > offset) {
                        for (const auto& object : component->objects) {
                            if (!object.id.empty()) {
                                items.push(Value::makeObject(
                                    {{"label", object.id}, {"kind", 6}, {"detail", object.className}}));
                            }
                        }

                        break;
                    }
                }

                return Value::makeObject({{"isIncomplete", false}, {"items", items}});
            }

            if (atName) {
                const auto documentation = [](const std::string& text) {
                    return Value::makeObject({{"kind", "markdown"}, {"value", text}});
                };

                for (const auto& known : definition->names) {
                    if (std::find(written.begin(), written.end(), known.name) == written.end()) {
                        items.push(Value::makeObject({{"label", known.name},
                                                      {"kind", 20},
                                                      {"documentation", documentation(known.description)}}));
                    }
                }

                // The parameters given by name, and the positional ones given in order.
                std::size_t positional = 0;
                std::set<std::string> given;

                for (const auto& argument : written) {
                    if (const auto equal = argument.find('='); equal != std::string::npos) {
                        auto parameter = argument.substr(0, equal);
                        parameter.erase(parameter.find_last_not_of(" \t") + 1);
                        given.insert(parameter);
                    }
                    else {
                        ++positional;
                    }
                }

                for (const auto& parameter : definition->parameters) {
                    if (parameter.positional && positional > 0) {
                        --positional;
                        continue;
                    }

                    if (!given.contains(parameter.name)) {
                        items.push(Value::makeObject({{"label", parameter.name + " = "},
                                                      {"kind", 5},
                                                      {"insertText", parameter.name + " = "},
                                                      {"filterText", parameter.name}}));
                    }
                }

                return Value::makeObject({{"isIncomplete", false}, {"items", items}});
            }
        }
    }

    // `import "dir/fi`: the files and the directories.
    const auto quote = before.find('"');

    if (before.find_first_not_of(" \t") != std::string::npos &&
        before.compare(before.find_first_not_of(" \t"), 6, "import") == 0 && quote != std::string::npos &&
        before.find('"', quote + 1) == std::string::npos) {
        const auto partial = before.substr(quote + 1);
        const auto slash = partial.rfind('/');
        const auto directory =
            doc.path.parent_path() /
            std::filesystem::path(
                std::u8string(partial.begin(),
                              partial.begin() + static_cast<std::ptrdiff_t>(slash == std::string::npos ? 0 : slash)));
        const auto segment = slash == std::string::npos ? partial : partial.substr(slash + 1);
        const auto character = static_cast<int>(params["position"]["character"].asInteger());
        const auto editRange = Value::makeObject(
            {{"start", position(line, character - utf16Length(segment))}, {"end", position(line, character)}});
        std::error_code error;
        std::vector<std::pair<std::string, bool>> entries;

        for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
            const auto name = toUtf8(entry.path().filename());

            if (name.starts_with(".")) {
                continue;
            }

            const bool isDirectory = entry.is_directory(error);

            if (isDirectory || entry.path().extension() == ".iki" || entry.path().extension() == ".ikui") {
                entries.emplace_back(name, isDirectory);
            }
        }

        std::sort(entries.begin(), entries.end());

        for (const auto& [name, isDirectory] : entries) {
            const auto text = isDirectory ? name + "/" : name;
            items.push(Value::makeObject({{"label", text},
                                          {"kind", isDirectory ? 19 : 17},
                                          {"textEdit", Value::makeObject({{"range", editRange}, {"newText", text}})}}));
        }

        return Value::makeObject({{"isIncomplete", false}, {"items", items}});
    }

    const auto addSymbol = [&](const std::string& name, const SemanticModel::SymbolInfo& symbol) {
        auto item = Value::makeObject({{"label", name}, {"kind", completionKind(symbol.kind)}});

        if (symbol.type && symbol.kind != SymbolKind::Enum) {
            item.set("detail", symbol.type->toString());
        }
        else if (!symbol.overloads.empty()) {
            item.set(
                "detail",
                symbol.overloads.front().toString() +
                    (symbol.overloads.size() > 1 ? " (+" + std::to_string(symbol.overloads.size() - 1) + " overloads)"
                                                 : ""));
        }

        if (!symbol.documentation.empty()) {
            item.set(
                "documentation",
                Value::makeObject({{"kind", "markdown"},
                                   {"value", ::ikizama::core::compiler::documentationMarkdown(symbol.documentation)}}));
        }

        // T34b: CompletionItemTag.Deprecated.
        if (!symbol.deprecation.empty()) {
            auto tags = Value::makeArray();
            tags.push(Value(1));
            item.set("tags", std::move(tags));
        }

        items.push(std::move(item));
    };

    // U19: in the tree of a component.
    if (const auto at = model.treePositionAt(analysis.file, offset)) {
        return treeCompletion(analysis, *at, doc.text.substr(cursor), offset);
    }

    if (const auto members = model.membersAt(analysis.file, offset)) {
        for (const auto& member : *members) {
            auto item = Value::makeObject({{"label", member.name},
                                           {"kind",
                                            member.kind == SemanticModel::Member::Kind::Field      ? 5
                                            : member.kind == SemanticModel::Member::Kind::Property ? 10
                                            : member.kind == SemanticModel::Member::Kind::Signal   ? 23
                                                                                                   : 2}});
            if (member.type) {
                item.set("detail", member.type->toString());
            }

            if (!member.documentation.empty()) {
                item.set("documentation",
                         Value::makeObject(
                             {{"kind", "markdown"},
                              {"value", ::ikizama::core::compiler::documentationMarkdown(member.documentation)}}));
            }

            items.push(std::move(item));
        }

        return Value::makeObject({{"isIncomplete", false}, {"items", items}});
    }

    const auto visibleSymbols = model.visibleSymbolsAt(analysis.file, offset);

    // U19: the value of a property of an enum type: the values of the enum first.
    if (const auto type = model.assignedTypeAt(analysis.file, offset)) {
        // What is written of the value: `ui::TextW`.
        auto written = before.size();

        while (written > 0 && (std::isalnum(static_cast<unsigned char>(before[written - 1])) ||
                               before[written - 1] == '_' || before[written - 1] == ':')) {
            --written;
        }

        const auto character = static_cast<int>(params["position"]["character"].asInteger());

        // `wrap:ui::` without a space: the `:` of the property is not of the value.
        while (written < before.size() && before[written] == ':') {
            ++written;
        }

        const auto editRange =
            Value::makeObject({{"start", position(line, character - utf16Length(before.substr(written)))},
                               {"end", position(line, character)}});
        for (const auto& part : type->members()) {
            for (const auto& symbol : model.symbols()) {
                if (symbol.kind != SymbolKind::Enum || !symbol.members || !symbol.type || *symbol.type != part) {
                    continue;
                }

                auto name = symbol.qualifiedName;

                for (const auto& visible : visibleSymbols) {
                    name = visible.symbol == symbol.id ? visible.name : name;
                }

                for (const auto id : model.scopes().at(*symbol.members).symbols) {
                    const auto& value = model.symbol(id);

                    if (value.kind != SymbolKind::Constant) {
                        continue;
                    }

                    const auto label = name + "::" + value.name;
                    auto item = Value::makeObject(
                        {{"label", label},
                         {"kind", 20},
                         {"sortText", "0"},
                         {"textEdit", Value::makeObject({{"range", editRange}, {"newText", label}})}});
                    if (!value.documentation.empty()) {
                        item.set(
                            "documentation",
                            Value::makeObject(
                                {{"kind", "markdown"},
                                 {"value", ::ikizama::core::compiler::documentationMarkdown(value.documentation)}}));
                    }

                    items.push(std::move(item));
                }
            }
        }
    }

    for (const auto& visible : visibleSymbols) {
        addSymbol(visible.name, model.symbol(visible.symbol));
    }

    // After `a::` only the members.
    auto trimmed = before;

    while (!trimmed.empty() && (std::isalnum(static_cast<unsigned char>(trimmed.back())) || trimmed.back() == '_')) {
        trimmed.pop_back();
    }

    if (!trimmed.ends_with("::")) {
        for (const auto& word : keywords()) {
            items.push(Value::makeObject({{"label", word}, {"kind", 14}}));
        }

        if (model.insideTree(analysis.file, offset)) {
            items.push(Value::makeObject({{"label", "self"}, {"kind", 14}}));
            items.push(Value::makeObject({{"label", "parent"}, {"kind", 14}}));
        }
    }

    return Value::makeObject({{"isIncomplete", false}, {"items", items}});
}

Value Server::Impl::treeCompletion(const Analysis& analysis,
                                   const SemanticModel::TreePosition& at,
                                   const std::string& text,
                                   int32_t offset) const
{
    const auto& model = analysis.model();
    const auto& object = at.component->objects[at.object];
    Value items = Value::makeArray();
    // The prefix is replaced by what the item writes; what follows the name is already there when its first character
    // after the name is the one that the item writes (`wid|th: 10.0;`).
    const auto editRange =
        Value::makeObject({{"start", range(analysis, Span{offset - utf16Length(at.prefix), offset, 0})["start"]},
                           {"end", range(analysis, Span{offset, offset, 0})["end"]}});
    auto next = text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
    next = next == std::string::npos ? next : text.find_first_not_of(" \t", next);

    // Nothing written yet: what follows is another member.
    if (at.prefix.empty() && next != 0) {
        next = std::string::npos;
    }

    const auto following = next == std::string::npos ? '\0' : text[next];
    const auto followed = [&](char c) {
        return following == c && text.compare(next, 2, "::") != 0;
    };

    struct Item
    {
        std::string label;
        int kind;
        // What follows the label: with the places of a snippet, and without.
        std::string snippet;
        std::string plain;
        // The order of the groups of items.
        const char* order;
        std::string detail = {};
        std::string documentation = {};
        bool again = false;
    };
    const auto add = [&](const Item& item) {
        auto value =
            Value::makeObject({{"label", item.label}, {"kind", item.kind}, {"sortText", item.order + item.label}});
        if (!item.detail.empty()) {
            value.set("detail", item.detail);
        }

        if (!item.documentation.empty()) {
            value.set(
                "documentation",
                Value::makeObject({{"kind", "markdown"},
                                   {"value", ::ikizama::core::compiler::documentationMarkdown(item.documentation)}}));
        }

        if (m_snippets && item.snippet != item.plain) {
            value.set("insertTextFormat", 2);
        }

        value.set("textEdit",
                  Value::makeObject(
                      {{"range", editRange}, {"newText", item.label + (m_snippets ? item.snippet : item.plain)}}));
        if (item.again) {
            // The completion of what comes after `anchors.` or `ui::`.
            value.set("command",
                      Value::makeObject({{"title", "Suggest"}, {"command", "editor.action.triggerSuggest"}}));
        }

        items.push(std::move(value));
    };
    const auto isTreeObject = [&](const Type& type) {
        return std::any_of(model.symbols().begin(), model.symbols().end(), [&type](const auto& symbol) {
            return symbol.kind == SymbolKind::Class && symbol.treeObject && symbol.type == type;
        });
    };
    const auto writes = [](const SemanticModel::Member& member) {
        return member.kind == SemanticModel::Member::Kind::Property && !member.isReadOnly && member.isPublic;
    };

    // U16: the states of a transition.
    if (at.stateName) {
        for (const auto& name : at.states) {
            add({name, 13, "", "", "0"});
        }

        if (at.behavior) {
            add({"*", 13, "", "", "1", {}, "Any state, and none."});
        }

        return Value::makeObject({{"isIncomplete", false}, {"items", items}});
    }

    // The type whose properties are given: the one of the object, or of its group. U16: in a state also the ones of
    // another object of the tree, named first.
    auto type = object.type;
    std::string groups;

    for (const auto& group : at.groups) {
        groups += group + ".";

        if (const auto* named =
                at.inState && &group == &at.groups.front() ? at.component->objectNamed(group) : nullptr) {
            type = named->type;
            continue;
        }

        std::optional<Type> found;

        for (const auto& member : type ? model.membersOf(*type) : std::vector<SemanticModel::Member>{}) {
            if (member.name == group) {
                found = member.type;
            }
        }

        type = found;
    }

    // Not the properties that the object gives already (but the one being written).
    const auto given = [&](const std::string& name) {
        if (at.inState) {
            return std::find(at.given.begin(), at.given.end(), groups + name) != at.given.end();
        }

        return std::any_of(object.members.begin(), object.members.end(), [&](const auto& member) {
            return member.kind == SemanticModel::TreeMember::Kind::Property && member.name == groups + name &&
                   !(member.nameSpan.start <= offset && offset <= member.nameSpan.end);
        });
    };

    if (at.inState && at.groups.empty()) {
        for (const auto& other : at.component->objects) {
            if (!other.id.empty()) {
                const bool dot = followed('.');
                add({other.id, 6, dot ? "" : ".", dot ? "" : ".", "2", other.className, {}, !dot});
            }
        }
    }

    // U15: after `behavior`, the properties it can animate. U16: those of a transition.
    if (at.behavior) {
        for (const auto& member : type ? model.membersOf(*type) : std::vector<SemanticModel::Member>{}) {
            if (member.kind == SemanticModel::Member::Kind::Property && !member.isReadOnly && member.type &&
                (member.isPublic || !object.parent) && model.isAnimated(*member.type) &&
                !(at.inState && given(member.name))) {
                const bool colon = followed(':');
                add({member.name,
                     10,
                     colon ? "" : ": $0;",
                     colon ? "" : ": ",
                     "1",
                     member.type->toString(),
                     member.documentation});
            }
        }

        return Value::makeObject({{"isIncomplete", false}, {"items", items}});
    }

    if (type && !at.objectsOnly) {
        for (const auto& member : model.membersOf(*type)) {
            const auto detail = member.type ? member.type->toString() : std::string();
            // In the component itself also its own members; in an object only the public ones.
            if (writes(member) || (member.kind == SemanticModel::Member::Kind::Property && !object.parent &&
                                   at.groups.empty() && !member.isReadOnly)) {
                if (!given(member.name)) {
                    const bool colon = followed(':');
                    add({member.name, 10, colon ? "" : ": $0;", colon ? "" : ": ", "1", detail, member.documentation});
                }
            }
            else if (member.kind == SemanticModel::Member::Kind::Property && member.type && member.type->isClass() &&
                     !isTreeObject(*member.type)) {
                // A group of properties (`anchors`).
                const auto inside = model.membersOf(*member.type);

                if (std::any_of(inside.begin(), inside.end(), writes)) {
                    const bool dot = followed('.');
                    add({member.name, 10, dot ? "" : ".", dot ? "" : ".", "1", detail, member.documentation, !dot});
                }
            }

            if (!at.groups.empty() || at.inState) {
                continue;
            }

            // The handlers: of the signals, of the methods of the host that take one, of the changes of the properties.
            const auto handler = [&](const std::string& name,
                                     const std::vector<std::string>& parameters,
                                     const char* order,
                                     const std::string& what) {
                std::string places;
                std::string plain;

                for (std::size_t i = 0; i < parameters.size(); ++i) {
                    places += (i == 0 ? "(" : ", ") + ("${" + std::to_string(i + 1)) + ":" + parameters[i] + "}";
                    plain += (i == 0 ? "(" : ", ") + parameters[i];
                }

                places += parameters.empty() ? "" : ")";
                plain += parameters.empty() ? "" : ")";
                const bool body = followed('{') || followed('(');
                add({name,
                     23,
                     body ? "" : places + " { $0 }",
                     body ? "" : plain + " { }",
                     order,
                     what,
                     member.documentation});
            };
            SemanticModel::Occurrence spelling;
            if (member.kind == SemanticModel::Member::Kind::Signal && member.isPublic) {
                spelling.spelling = SemanticModel::Occurrence::Spelling::Handler;
                handler(spelling.written(member.name), member.parameters, "2", detail);
            }
            else if (member.kind == SemanticModel::Member::Kind::Method && member.name.size() > 2 &&
                     member.name.starts_with("on") && std::isupper(static_cast<unsigned char>(member.name[2])) &&
                     member.type && member.type->parameters().size() == 1 &&
                     member.type->parameters().front().isFunction()) {
                handler(member.name, {}, "2", member.type->parameters().front().toString());
            }
            else if (member.kind == SemanticModel::Member::Kind::Property && member.type && member.isPublic &&
                     !(member.isReadOnly && member.type->isClass()) && at.prefix.starts_with("on")) {
                spelling.spelling = SemanticModel::Occurrence::Spelling::ChangeHandler;
                handler(spelling.written(member.name), {}, "4", detail);
            }
        }

        if (at.groups.empty() && !at.inState) {
            const bool body = followed('{');
            add({"onCompleted",
                 23,
                 body ? "" : " { $0 }",
                 body ? "" : " { }",
                 "4",
                 {},
                 "Runs once the outermost component being made has all its objects and values."});
            // U15.
            add({"behavior",
                 14,
                 " ${1:property}: $0;",
                 " ",
                 "4",
                 {},
                 "Animates every change of a property: `behavior opacity: ui::Ease(150);`."});
            // U16.
            const auto has = [&](SemanticModel::TreeMember::Kind kind) {
                return std::any_of(
                    object.members.begin(), object.members.end(), [&](const auto& m) { return m.kind == kind; });
            };
            const auto members = type ? model.membersOf(*type) : std::vector<SemanticModel::Member>{};

            if (std::any_of(
                    members.begin(), members.end(), [&](const auto& m) { return m.name == "state" && writes(m); })) {
                if (!has(SemanticModel::TreeMember::Kind::States)) {
                    add({"states",
                         14,
                         body ? "" : " {\n    ${1:name} when (${2:condition}) { $0 }\n}",
                         body ? "" : " { }",
                         "4",
                         {},
                         "The values of some properties while a state holds: `states { pressed when (area.pressed) { "
                         "scale: 0.97; } }`."});
                }

                if (!has(SemanticModel::TreeMember::Kind::Transitions)) {
                    add({"transitions",
                         14,
                         body ? "" : " {\n    ${1:*} -> ${2:*} { $0 }\n}",
                         body ? "" : " { }",
                         "4",
                         {},
                         "The motions of the properties from a state to another: `transitions { * -> pressed { scale: "
                         "ui::Ease(80); } }`."});
                }
            }

            if (object.parent && object.id.empty()) {
                add({"id",
                     14,
                     followed(':') ? "" : ": $0;",
                     followed(':') ? "" : ": ",
                     "0",
                     {},
                     "The name of the object."});
            }
        }
    }

    if (!at.groups.empty() || at.inState) {
        return Value::makeObject({{"isIncomplete", false}, {"items", items}});
    }

    // The objects: the classes of the items and the components, and the libraries that have some.
    const std::function<bool(const SemanticModel::SymbolInfo&)> hasObjects = [&](const auto& symbol) {
        if (symbol.kind != SymbolKind::Library && symbol.kind != SymbolKind::Module &&
            symbol.kind != SymbolKind::Namespace) {
            return false;
        }

        const auto& members =
            symbol.members ? model.scopes().at(*symbol.members).symbols : std::vector<SemanticModel::SymbolId>{};
        return std::any_of(members.begin(), members.end(), [&](auto id) {
            const auto& member = model.resolve(model.symbol(id));
            return (member.kind == SymbolKind::Class && member.treeObject) || hasObjects(member);
        });
    };

    for (const auto& visible : model.visibleSymbolsAt(analysis.file, offset)) {
        const auto& symbol = model.symbol(visible.symbol);

        if (symbol.kind == SymbolKind::Class && symbol.treeObject && symbol.id != at.component->symbol) {
            const bool brace = followed('{');
            add({visible.name, 7, brace ? "" : " { $0 }", brace ? "" : " { }", "3", symbol.base, symbol.documentation});
        }
        else if (hasObjects(symbol)) {
            const bool colons = next != std::string::npos && text.compare(next, 2, "::") == 0;
            add({visible.name, 9, colons ? "" : "::", colons ? "" : "::", "3", {}, symbol.documentation, !colons});
        }
    }

    // After `ui::` nothing else.
    const auto& source = model.sources().at(static_cast<std::size_t>(analysis.file));
    const auto start = offset - utf16Length(at.prefix);

    if (start > 0 && source.text().charAt(start - 1) == u':') {
        return Value::makeObject({{"isIncomplete", false}, {"items", items}});
    }

    add({"for", 14, " (${1:item} in ${2:items}) $0", " (", "5", {}, "An object for each element of a list."});
    add({"if", 14, " (${1:condition}) $0", " (", "5", {}, "Objects that are there while the condition holds."});

    if (!object.parent && !at.objectsOnly) {
        add({"property", 14, " ${1:name} : ${2:int} = ${3:0};", " ", "5", {}, "A property of the component."});
        add({"signal", 14, " ${1:name}($2);", " ", "5", {}, "A signal of the component."});
        add({"fun", 14, " ${1:name}($2) { $0 }", " ", "5"});

        for (const auto* word : {"const", "var", "static", "private", "protected", "override"}) {
            add({word, 14, " ", " ", "5"});
        }
    }

    return Value::makeObject({{"isIncomplete", false}, {"items", items}});
}

Value Server::Impl::signatureHelp(const Value& params)
{
    auto& analysis = this->analysis(params["textDocument"]["uri"].asString());
    const auto help = analysis.model().signatureAt(analysis.file, offsetOf(analysis, params["position"]));

    if (!help) {
        return Value();
    }

    Value signatures = Value::makeArray();

    for (const auto& signature : help->signatures) {
        // The label, with the range of each parameter in it (UTF-16 offsets).
        std::string label = signature.name + "(";
        Value parameters = Value::makeArray();

        for (std::size_t i = 0; i < signature.parameters.size(); ++i) {
            label += i > 0 ? ", " : "";
            const auto start = utf16Length(label);
            const auto& parameter = signature.parameters[i];
            label += parameter.label();
            parameters.push(Value::makeObject({{"label", Value::makeArray({start, utf16Length(label)})}}));
        }

        label += ")";

        if (signature.returnType.kind() != VariableType::None) {
            label += " : " + signature.returnType.toString();
        }

        auto item = Value::makeObject({{"label", label}, {"parameters", parameters}});

        if (!signature.documentation.empty()) {
            item.set("documentation", Value::makeObject({{"kind", "markdown"}, {"value", signature.documentation}}));
        }

        signatures.push(std::move(item));
    }

    return Value::makeObject({{"signatures", signatures},
                              {"activeSignature", help->activeSignature},
                              {"activeParameter", help->activeParameter}});
}

} // namespace ikizama::core::lsp
