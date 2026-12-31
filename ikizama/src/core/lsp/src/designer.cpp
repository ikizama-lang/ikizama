#include "designer.h"
#include "textedits.h"

#include <ikizama/core/compiler/designer.h>
#include <ikizama/core/compiler/semanticmodel.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <sstream>

namespace ikizama::core::lsp::designer {

using ::ikizama::core::common::Severity;
using ::ikizama::core::common::Span;
using ::ikizama::core::common::Type;
using ::ikizama::core::common::json::Value;
using ::ikizama::core::compiler::Compilation;
using ::ikizama::core::compiler::SemanticModel;
namespace core = ::ikizama::core::compiler::designer;

namespace {

using SymbolKind = SemanticModel::SymbolInfo::Kind;
using MemberKind = SemanticModel::TreeMember::Kind;

Value position(const SemanticModel& model, int32_t file, int32_t offset)
{
    const auto [line, character] = model.positionOf(file, offset);
    return Value::makeObject({{"line", line}, {"character", character}});
}

Value range(const SemanticModel& model, const Span& span)
{
    return Value::makeObject(
        {{"start", position(model, span.fileId, span.start)}, {"end", position(model, span.fileId, span.end)}});
}

std::string slice(const SemanticModel& model, const Span& span)
{
    std::string text;

    if (!model.sources().empty()) {
        model.sources().at(static_cast<std::size_t>(span.fileId)).text(span).toUTF8String(text);
    }

    return text;
}

const SemanticModel& modelOf(const Document& document)
{
    if (!document.compilation.model) {
        throw std::runtime_error("the document has no semantic model");
    }

    return *document.compilation.model;
}

// The values and the handlers that an object gives, and its children with the block they are in.
void describeMembers(const SemanticModel& model,
                     const SemanticModel::ComponentTree& tree,
                     const std::vector<SemanticModel::TreeMember>& members,
                     const std::string& inside,
                     Value& values,
                     Value& handlers,
                     Value& children,
                     std::map<std::size_t, std::string>& blocks)
{
    for (const auto& member : members) {
        switch (member.kind) {
            case MemberKind::Property: {
                auto value = Value::makeObject(
                    {{"name", member.name}, {"literal", member.isLiteral}, {"range", range(model, member.range)}});
                if (member.value) {
                    value.set("value", slice(model, *member.value));
                    value.set("valueRange", range(model, *member.value));
                }

                values.push(std::move(value));
                break;
            }
            case MemberKind::Handler:
                handlers.push(Value::makeObject({{"name", member.name}, {"range", range(model, member.range)}}));
                break;
            case MemberKind::Object:
                children.push(tree.objects[member.object].path);

                if (!inside.empty()) {
                    blocks[member.object] = inside;
                }

                break;
            case MemberKind::Repeat:
            case MemberKind::Condition: {
                for (std::size_t b = 0; b < member.blocks.size(); ++b) {
                    const auto& block = member.blocks[b];
                    const auto kind = member.kind == MemberKind::Repeat ? std::string("for")
                                      : block.condition                 ? std::string(b == 0 ? "if" : "elif")
                                                                        : std::string("else");
                    // Their values are not the object's.
                    Value ignored = Value::makeArray();
                    Value ignoredHandlers = Value::makeArray();
                    describeMembers(model, tree, block.members, kind, ignored, ignoredHandlers, children, blocks);
                }

                break;
            }
            default:
                break;
        }
    }
}

bool isHandlerName(const std::string& name)
{
    return name.size() > 2 && name.starts_with("on") && std::isupper(static_cast<unsigned char>(name[2]));
}

std::string handlerOf(const std::string& signal)
{
    auto name = signal;

    if (!name.empty()) {
        name.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(name.front())));
    }

    return "on" + name;
}

Value metadataOf(const SemanticModel::Member& member, Value property)
{
    if (const auto& metadata = member.metadata) {
        if (!metadata->group.empty()) {
            property.set("group", metadata->group);
        }

        if (!metadata->editor.empty()) {
            property.set("editor", metadata->editor);
        }

        if (!metadata->defaultValue.empty()) {
            property.set("default", metadata->defaultValue);
        }

        for (const auto& [key, number] : {std::pair{"minimum", &metadata->minimum},
                                          std::pair{"maximum", &metadata->maximum},
                                          std::pair{"step", &metadata->step}}) {
            if (*number) {
                property.set(key, **number);
            }
        }
    }

    return property;
}

// The errors of a compilation without their places, sorted.
std::vector<std::string> errorsOf(const Compilation& compilation)
{
    std::vector<std::string> errors;

    for (const auto& diagnostic : compilation.diagnostics.diagnostics()) {
        if (diagnostic.severity == Severity::Error) {
            errors.push_back(diagnostic.code + " " + diagnostic.message);
        }
    }

    std::sort(errors.begin(), errors.end());
    return errors;
}

// The type of a property of an object (`width`, `layout.row`), nullopt when the class has not it.
std::optional<Type> propertyType(const SemanticModel& model,
                                 const SemanticModel::TreeObject& object,
                                 const std::string& name)
{
    if (!object.type) {
        return std::nullopt;
    }

    std::optional<Type> type = *object.type;
    std::size_t start = 0;

    while (type) {
        const auto dot = name.find('.', start);
        const auto part = name.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        std::optional<Type> found;

        for (const auto& member : model.membersOf(*type)) {
            if (member.name == part && member.kind == SemanticModel::Member::Kind::Property) {
                found = member.type;
            }
        }

        if (dot == std::string::npos) {
            return found;
        }

        type = found;
        start = dot + 1;
    }

    return std::nullopt;
}

// A number given to a property, as its type writes it: `3` for an int, `3.0` or `2.5` for a real.
std::string numberText(double number, const std::optional<Type>& type)
{
    bool integer = type && type->kind() == ::ikizama::core::common::VariableType::Int;

    if (type && type->isUnion()) {
        const auto members = type->members();
        integer = std::any_of(
                      members.begin(),
                      members.end(),
                      [](const Type& member) { return member.kind() == ::ikizama::core::common::VariableType::Int; }) &&
                  std::none_of(members.begin(), members.end(), [](const Type& member) {
                      return member.kind() == ::ikizama::core::common::VariableType::Real;
                  });
    }

    if (integer) {
        return std::to_string(static_cast<long long>(std::llround(number)));
    }

    if (number == std::floor(number) && std::abs(number) < 1e15) {
        return std::to_string(static_cast<long long>(number)) + ".0";
    }

    std::ostringstream text;
    text.precision(15);
    text << number;
    return text.str();
}

} // namespace

Value model(const Document& document)
{
    const auto& model = modelOf(document);
    auto components = Value::makeArray();

    for (const auto* tree : model.components(document.file)) {
        auto objects = Value::makeArray();
        std::map<std::size_t, std::string> blocks;
        std::vector<Value> described;

        for (const auto& object : tree->objects) {
            auto values = Value::makeArray();
            auto handlers = Value::makeArray();
            auto children = Value::makeArray();
            describeMembers(model, *tree, object.members, "", values, handlers, children, blocks);
            auto value = Value::makeObject({{"path", object.path},
                                            {"class", object.className},
                                            {"range", range(model, object.range)},
                                            {"classRange", range(model, object.classSpan)},
                                            {"closed", object.closed},
                                            {"values", std::move(values)},
                                            {"handlers", std::move(handlers)},
                                            {"children", std::move(children)}});
            if (!object.id.empty()) {
                value.set("id", object.id);
            }

            if (object.parent) {
                value.set("parent", tree->objects[*object.parent].path);
            }

            described.push_back(std::move(value));
        }

        for (std::size_t i = 0; i < described.size(); ++i) {
            if (const auto it = blocks.find(i); it != blocks.end()) {
                described[i].set("inside", it->second);
            }

            objects.push(std::move(described[i]));
        }

        components.push(Value::makeObject(
            {{"name", tree->name}, {"range", range(model, tree->range)}, {"objects", std::move(objects)}}));
    }

    return Value::makeObject({{"version", document.version}, {"components", std::move(components)}});
}

Value properties(const Document& document, const std::string& path)
{
    const auto& model = modelOf(document);
    const auto* object = core::objectNamed(model, document.file, path);

    if (object == nullptr) {
        throw std::invalid_argument("there is no object `" + path + "`");
    }

    // What the object gives.
    std::map<std::string, const SemanticModel::TreeMember*> given;
    std::map<std::string, const SemanticModel::TreeMember*> handlers;

    for (const auto& member : object->members) {
        if (member.kind == MemberKind::Property) {
            given[member.name] = &member;
        }
        else if (member.kind == MemberKind::Handler) {
            handlers[member.name] = &member;
        }
    }

    const bool root = !object->parent;
    auto list = Value::makeArray();
    std::set<std::string> listed;
    // The values of the enums of a type, as written in the document (`ui::TextWrap::Word`).
    const auto choicesOf = [&](const Type& type) {
        auto choices = Value::makeArray();

        for (const auto& part : type.members()) {
            for (const auto& symbol : model.symbols()) {
                if (symbol.kind != SymbolKind::Enum || !symbol.members || !symbol.type || *symbol.type != part) {
                    continue;
                }

                for (const auto id : model.scopes().at(*symbol.members).symbols) {
                    const auto& value = model.symbol(id);

                    if (value.kind == SymbolKind::Constant) {
                        choices.push(symbol.qualifiedName + "::" + value.name);
                    }
                }
            }
        }

        return choices;
    };
    // The values of the same type that the libraries it imports share: the properties of their exported constants
    // (`controls::theme.accent`).
    std::map<std::string, Value> suggestions;
    const auto suggestionsOf = [&](const Type& type) {
        const auto key = type.toString();

        if (const auto it = suggestions.find(key); it != suggestions.end()) {
            return it->second;
        }

        auto found = Value::makeArray();

        if (type.isClass() || type.kind() == ::ikizama::core::common::VariableType::Real ||
            type.kind() == ::ikizama::core::common::VariableType::Int) {
            for (const auto& symbol : model.symbols()) {
                if (symbol.library.empty() || symbol.kind != SymbolKind::Constant || !symbol.type ||
                    !symbol.type->isClass() || symbol.name.starts_with("$")) {
                    continue;
                }

                for (const auto& member : model.membersOf(*symbol.type)) {
                    if (member.isPublic && member.type && *member.type == type &&
                        (member.kind == SemanticModel::Member::Kind::Property ||
                         member.kind == SemanticModel::Member::Kind::Field)) {
                        found.push(symbol.qualifiedName + "." + member.name);
                    }
                }
            }
        }

        suggestions[key] = found;
        return found;
    };
    const auto add = [&](const std::string& name, const SemanticModel::Member& member) {
        auto property = Value::makeObject({{"name", name}});
        property.set("type", member.type ? member.type->toString() : std::string());

        if (!member.documentation.empty()) {
            property.set("documentation", member.documentation);
        }

        property = metadataOf(member, std::move(property));

        if (member.type) {
            // U36: the values of an enum, and the values of the same type that the libraries share (the theme).
            if (auto choices = choicesOf(*member.type); !choices.asArray().empty()) {
                property.set("choices", std::move(choices));
            }

            if (auto shared = suggestionsOf(*member.type); !shared.asArray().empty()) {
                property.set("suggestions", std::move(shared));
            }
        }

        if (const auto it = given.find(name); it != given.end()) {
            const auto& written = *it->second;
            auto value = Value::makeObject({{"literal", written.isLiteral}, {"range", range(model, written.range)}});

            if (written.value) {
                value.set("text", slice(model, *written.value));
            }

            property.set("value", std::move(value));
        }

        listed.insert(name);
        list.push(std::move(property));
    };
    const auto writable = [&](const SemanticModel::Member& member, bool own) {
        return member.kind == SemanticModel::Member::Kind::Property && !member.isReadOnly && (member.isPublic || own);
    };
    const auto isTreeObject = [&](const Type& type) {
        return std::any_of(model.symbols().begin(), model.symbols().end(), [&type](const auto& symbol) {
            return symbol.kind == SymbolKind::Class && symbol.treeObject && symbol.type == type;
        });
    };
    auto signals = Value::makeArray();
    std::set<std::string> handlerNames;
    const auto handler = [&](const std::string& name,
                             const std::string& documentation,
                             const std::vector<std::string>& parameters = {}) {
        if (!handlerNames.insert(name).second) {
            return;
        }

        auto value = Value::makeObject({{"name", name}});

        if (!documentation.empty()) {
            value.set("documentation", documentation);
        }

        if (!parameters.empty()) {
            auto names = Value::makeArray();

            for (const auto& parameter : parameters) {
                names.push(parameter);
            }

            value.set("parameters", std::move(names));
        }

        if (const auto it = handlers.find(name); it != handlers.end()) {
            value.set("range", range(model, it->second->range));
        }

        signals.push(std::move(value));
    };

    if (object->type) {
        for (const auto& member : model.membersOf(*object->type)) {
            if (writable(member, root)) {
                add(member.name, member);
            }
            else if (member.kind == SemanticModel::Member::Kind::Property && member.type && member.type->isClass() &&
                     !isTreeObject(*member.type)) {
                // A group of properties (`anchors`).
                for (const auto& inner : model.membersOf(*member.type)) {
                    if (writable(inner, false)) {
                        add(member.name + "." + inner.name, inner);
                    }
                }
            }
            else if (member.kind == SemanticModel::Member::Kind::Signal) {
                handler(handlerOf(member.name), member.documentation, member.parameters);
            }
            else if (member.kind == SemanticModel::Member::Kind::Method && isHandlerName(member.name)) {
                handler(member.name, member.documentation);
            }
        }
    }

    // What it gives that its class has not (an error of the program), and its other handlers (`onWidthChanged`).
    for (const auto& [name, member] : given) {
        if (!listed.contains(name)) {
            add(name, SemanticModel::Member{});
        }
    }

    for (const auto& [name, member] : handlers) {
        handler(name, {});
    }

    auto result = Value::makeObject({{"object", path},
                                     {"class", object->className},
                                     {"properties", std::move(list)},
                                     {"handlers", std::move(signals)}});
    if (!object->id.empty()) {
        result.set("id", object->id);
    }

    return result;
}

Value palette(const Document& document,
              const ::ikizama::core::common::NativeRegistry& natives,
              const ::ikizama::core::common::LibraryLoader& libraries,
              const std::vector<std::string>& libraryNames)
{
    const auto& model = modelOf(document);
    auto items = Value::makeArray();
    std::set<std::string> names;
    // The modules imported, by their files.
    std::map<int32_t, std::string> modules;

    for (const auto& symbol : model.symbols()) {
        if (symbol.kind == SymbolKind::Module && symbol.moduleFile) {
            modules[*symbol.moduleFile] = symbol.name;
        }
    }

    const auto entry = [&](const std::string& name,
                           const std::string& import,
                           const std::string& library,
                           const std::string& documentation,
                           const std::string& base,
                           const std::optional<SemanticModel::PaletteEntry>& palette) {
        if (!names.insert(name).second) {
            return;
        }

        auto item = Value::makeObject({{"name", name}});

        if (!import.empty()) {
            item.set("import", import);
        }

        if (!library.empty()) {
            item.set("library", library);
        }

        if (palette) {
            item.set("category", palette->category);

            if (!palette->icon.empty()) {
                item.set("icon", palette->icon);
            }
        }

        if (!documentation.empty()) {
            item.set("documentation", documentation);
        }

        if (!base.empty()) {
            item.set("base", base);
        }

        items.push(std::move(item));
    };

    for (const auto& symbol : model.symbols()) {
        if (symbol.kind != SymbolKind::Class || !symbol.treeObject || symbol.name.starts_with("$")) {
            continue;
        }

        if (!symbol.library.empty()) {
            entry(symbol.qualifiedName, {}, symbol.library, symbol.documentation, symbol.base, symbol.palette);
        }
        else if (symbol.declaration && symbol.declaration->fileId == document.file) {
            entry(symbol.name, {}, {}, symbol.documentation, symbol.base, symbol.palette);
        }
        else if (symbol.declaration && symbol.exported) {
            if (const auto it = modules.find(symbol.declaration->fileId); it != modules.end()) {
                entry(it->second + "::" + symbol.name, {}, {}, symbol.documentation, symbol.base, symbol.palette);
            }
        }
    }

    // The items of the module of the components, when the document does not import it.
    if (const auto* module = natives.componentsModule()) {
        const auto& components = *module->components();
        const auto item = module->name() + "::" + components.item;

        for (const auto& className : module->classNames()) {
            const auto* klass = module->findClass(className);

            if (klass != nullptr && klass->isOrDerivesFrom(item) && klass->constructorFunction() != nullptr) {
                entry(klass->qualifiedName(), module->name(), module->name(), klass->documentation(), {}, std::nullopt);
            }
        }
    }

    // The components of the libraries that it could import.
    const auto paletteName = [&]() {
        const auto* module = natives.componentsModule();
        return module && !module->components()->palette.empty() ? module->name() + "::" + module->components()->palette
                                                                : std::string();
    }();
    std::set<std::string> seen;

    for (const auto& name : libraryNames) {
        if (!seen.insert(name).second) {
            continue;
        }

        std::shared_ptr<const ::ikizama::core::common::BytecodeReader::Program> program;

        try {
            program = libraries.load(name);
        } catch (const std::exception&) {
            continue;
        }

        if (!program || !program->script) {
            continue;
        }

        for (const auto& klass : program->script->classes()) {
            if (!klass.isComponent || klass.name.empty() || klass.name.starts_with("$")) {
                continue;
            }

            std::optional<SemanticModel::PaletteEntry> place;

            for (const auto& attribute : klass.attributes) {
                if (paletteName.empty() || attribute.name != paletteName) {
                    continue;
                }

                place = SemanticModel::PaletteEntry{};

                for (const auto& [parameter, value] : attribute.arguments) {
                    if (parameter == "category") {
                        place->category = value;
                    }
                    else if (parameter == "icon") {
                        place->icon = value;
                    }
                }
            }

            const auto& documentation = program->script->documentation();
            const auto described = documentation.find(klass.id);
            entry(name + "::" + klass.name,
                  name,
                  name,
                  described != documentation.end() ? described->second : std::string(),
                  klass.baseType ? klass.baseType->toString() : std::string(),
                  place);
        }
    }

    return Value::makeObject({{"items", std::move(items)}});
}

Value apply(const Document& document,
            const Value& params,
            const ::ikizama::core::compiler::FormatOptions& format,
            const std::function<Compilation(const std::string& text)>& compile)
{
    const auto& model = modelOf(document);
    const auto refused = [](const std::string& reason) {
        return Value::makeObject({{"refused", reason}});
    };

    if (params["version"].isNumber() && params["version"].asInteger() != document.version) {
        return refused("the document has changed (version " + std::to_string(document.version) + ")");
    }

    std::string error;
    // U36: the numbers of `values` (a geometry of the preview), written as the types of their properties write them.
    auto written = params["operation"];

    if (written.isObject() && written["values"].isObject()) {
        const auto* target = written["object"].isString()
                                 ? core::objectNamed(model, document.file, written["object"].asString())
                                 : nullptr;
        auto values = Value::makeObject();

        for (const auto& [name, value] : written["values"].asObject()) {
            if (value.isNumber()) {
                values.set(name,
                           numberText(value.asDouble(),
                                      target != nullptr ? propertyType(model, *target, name) : std::nullopt));
            }
            else {
                values.set(name, value);
            }
        }

        written.set("values", std::move(values));
    }

    const auto operation = core::readOperation(written, error);

    if (!operation) {
        throw std::invalid_argument(error);
    }

    // The syntax errors of the document.
    std::vector<Span> errors;

    for (const auto& diagnostic : document.compilation.diagnostics.diagnostics()) {
        if (diagnostic.severity == Severity::Error && diagnostic.code < "E0200" && diagnostic.primary &&
            diagnostic.primary->span && diagnostic.primary->span->fileId == document.file) {
            errors.push_back(*diagnostic.primary->span);
        }
    }

    auto options = format;
    options.components = true;
    const auto result = core::apply(document.text, model, document.file, *operation, options, errors);

    if (!result.text) {
        return refused(result.error);
    }

    // Nothing that does not compile.
    const auto after = compile(*result.text);
    const auto before = errorsOf(document.compilation);
    const auto now = errorsOf(after);
    std::vector<std::string> added;
    std::set_difference(now.begin(), now.end(), before.begin(), before.end(), std::back_inserter(added));

    if (!added.empty()) {
        for (const auto& diagnostic : after.diagnostics.diagnostics()) {
            if (diagnostic.severity == Severity::Error && diagnostic.code + " " + diagnostic.message == added.front()) {
                auto reason = diagnostic.code + ": " + diagnostic.message;

                if (diagnostic.primary && diagnostic.primary->span && after.model &&
                    diagnostic.primary->span->fileId == document.file) {
                    reason += " (line " +
                              std::to_string(
                                  after.model->positionOf(document.file, diagnostic.primary->span->start).first + 1) +
                              ")";
                }

                return refused(reason);
            }
        }

        return refused(added.front());
    }

    // The object to select: the one made, moved or changed; after a removal, the parent of the first one.
    std::string object;

    if (result.object && after.model) {
        if (const auto* made = core::objectAt(*after.model, document.file, *result.object)) {
            object = made->path;
        }
    }
    else if (!operation->objects.empty()) {
        object = operation->objects.front();

        if (operation->kind == core::Operation::Kind::Remove) {
            const SemanticModel::ComponentTree* tree = nullptr;
            const auto* removed = core::objectNamed(model, document.file, object, &tree);
            object = removed && removed->parent ? tree->objects[*removed->parent].path : std::string();
        }
    }

    auto change =
        Value::makeObject({{"textDocument", Value::makeObject({{"uri", document.uri}, {"version", document.version}})},
                           {"edits", lineTextEdits(document.text, *result.text)}});
    auto answer =
        Value::makeObject({{"edit", Value::makeObject({{"documentChanges", Value::makeArray({std::move(change)})}})}});
    if (!object.empty()) {
        answer.set("object", object);
    }

    return answer;
}

} // namespace ikizama::core::lsp::designer
