#include "module/hotreload.h"

#include "items/flickable.h"
#include "items/layoutproperties.h"
#include "items/rectangle.h"
#include "items/scene.h"
#include "items/text.h"
#include "module/classes.h"
#include "module/components.h"
#include "module/uimodule.h"

#include <ikizama/core/compiler/component.h>
#include <ikizama/core/compiler/expr.h>
#include <ikizama/core/compiler/expressionanalyzer.h>
#include <ikizama/core/compiler/parser.h>
#include <ikizama/core/compiler/parserexception.h>
#include <ikizama/core/compiler/scanner.h>
#include <ikizama/core/compiler/stmt.h>

#include <algorithm>
#include <set>
#include <utility>

namespace ikizama::gui {

namespace {

namespace common = core::common;
namespace compiler = core::compiler;
using common::Constant;
using common::ConstantType;
using common::IkiObjectType;
using common::NativeContext;
using module::PropertyData;

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

bool isComponents(const std::filesystem::path& path)
{
    return compiler::isComponentFile(utf8(path));
}

std::string joined(const std::vector<std::string>& parts, const char* separator)
{
    std::string text;

    for (const auto& part : parts) {
        text += (text.empty() ? "" : separator) + part;
    }

    return text;
}

// A value carried to the new program: a number, true/false or a value of an enum as it is (with its enum); a text; an
// immutable value of the host (ui::Color), its data shared.
struct Carried
{
    Constant plain = common::createConstant();
    std::optional<std::string> text;
    const common::NativeClass* klass = nullptr;
    std::shared_ptr<void> data;
};

const common::ikiobject* objectOf(const Constant& value)
{
    return value.p.data.type == ConstantType::IkiObject ? value.p.data.as.ikiObject : nullptr;
}

std::optional<Carried> carriable(const Constant& value)
{
    switch (value.p.data.type) {
        case ConstantType::IkiBool:
        case ConstantType::IkiInt64:
        case ConstantType::IkiReal64:
            return Carried{value, std::nullopt, nullptr, nullptr};
        case ConstantType::IkiObject: {
            const auto* object = objectOf(value);

            if (object == nullptr) {
                return std::nullopt;
            }

            if (object->type() == IkiObjectType::RawString) {
                return Carried{common::createConstant(), *object->toRawStringPtr(), nullptr, nullptr};
            }

            if (object->type() == IkiObjectType::HostInstance) {
                const auto& host = *static_cast<const common::HostInstance*>(object);

                if (host.klass() != nullptr && host.klass()->isImmutable()) {
                    return Carried{common::createConstant(), std::nullopt, host.klass(), host.data()};
                }
            }

            return std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

// The carried value goes where the new program has this one: of the same kind (a value of an enum: of the same enum).
bool fits(const Carried& carried, const Constant& current)
{
    const auto* object = objectOf(current);

    if (carried.text) {
        return object != nullptr && object->type() == IkiObjectType::RawString;
    }

    if (carried.klass != nullptr) {
        return object != nullptr && object->type() == IkiObjectType::HostInstance &&
               static_cast<const common::HostInstance*>(object)->klass() == carried.klass;
    }

    return current.p.data.type == carried.plain.p.data.type && current.p.data.tag == carried.plain.p.data.tag;
}

Constant make(NativeContext& context, const Carried& carried)
{
    if (carried.text) {
        return context.makeString(*carried.text);
    }

    if (carried.klass != nullptr) {
        return context.makeInstance(*carried.klass, carried.data);
    }

    return carried.plain;
}

// The values of their own of the ui::Property in the fields of an instance of a class of the program (a component), by
// name: the first field of each name (a private field of a base class may have the same).
template <typename Visit>
void forEachProperty(const UiModule::Classes& classes, const Constant& instance, const Visit& visit)
{
    const auto* object = objectOf(instance);

    if (object == nullptr || object->type() != IkiObjectType::Instance) {
        return;
    }

    const auto& made = *static_cast<const common::Instance*>(object);
    const auto& names = made.klass()->fields();
    const auto fields = made.fields();
    std::set<std::string> seen;

    for (std::size_t index = 0; index < fields.size() && index < names.size(); ++index) {
        const auto* field = objectOf(fields[index]);

        if (field == nullptr || field->type() != IkiObjectType::HostInstance ||
            static_cast<const common::HostInstance*>(field)->klass() != classes.property) {
            continue;
        }

        auto& data = module::valueOf<PropertyData>(fields[index]);

        if (data.property == nullptr && seen.insert(names[index]).second) {
            visit(names[index], data);
        }
    }
}

// The type of a property of an object: the declared one for a property of the host, the one of its value for a property of a
// component.
common::Type typeOfProperty(const UiModule::Classes& classes, const Constant& instance, const std::string& name)
{
    std::optional<common::Type> type;
    forEachProperty(classes, instance, [&](const std::string& property, PropertyData& data) {
        if (!type && property == name) {
            const auto value = common::Variant::fromConstant(data.value.get());
            type = common::Type(value.variableType());
        }
    });

    if (type) {
        return *type;
    }

    const auto* host = common::hostInstanceOf(instance);
    const auto* property = host != nullptr ? host->klass()->findProperty(name) : nullptr;
    return property != nullptr ? property->type : common::Type();
}

// The items of a window by their place: the class shown and the `id` of each item from the root, with the index among the
// siblings that have the same ones (`0/Counter[0]/Column[0]/Button#plus[0]`).
template <typename Visit>
void forEachPlace(Item& item, const std::string& place, const Visit& visit)
{
    visit(item, place);
    std::map<std::string, int> counts;
    // A copy: a write may change the children (a repeater).
    const std::vector<std::shared_ptr<Item>> children(item.children().begin(), item.children().end());

    for (const auto& child : children) {
        std::string step = child->shownType();

        if (!child->name().empty()) {
            step += "#" + child->name();
        }

        const int index = counts[step]++;
        forEachPlace(*child, place + "/" + step + "[" + std::to_string(index) + "]", visit);
    }
}

// What the user did in a window of the program before the rebuild.
struct SavedObject
{
    std::map<std::string, Carried> values;
    std::optional<Point> scroll;
};

struct SavedWindow
{
    WindowId id = 0;
    std::optional<Size> asked;
    std::map<std::string, Carried> values;
    std::map<std::string, SavedObject> objects;
    std::string focus;
    bool focusVisible = false;
};

Constant instanceOf(const Item& item)
{
    const ScriptItem* script = scriptOf(item);
    return script != nullptr ? script->instance.get() : common::createConstant();
}

std::vector<SavedWindow> capture(UiModule& module, VmThread& thread)
{
    const auto& classes = module.classes();
    NativeContext& context = thread.vm().context();
    const auto save = [](std::map<std::string, Carried>& values) {
        return [&values](const std::string& name, PropertyData& data) {
            if (data.written) {
                if (auto carried = carriable(data.value.get())) {
                    values[name] = std::move(*carried);
                }
            }
        };
    };
    std::vector<SavedWindow> windows;

    for (const WindowId id : module.windows()) {
        SavedWindow& saved = windows.emplace_back();
        saved.id = id;
        saved.asked = module.askedSize(id);

        if (const embed::Value* object = module.windowObject(id); object != nullptr) {
            forEachProperty(classes, object->toConstant(context), save(saved.values));
        }

        Scene* scene = thread.scene(id);

        if (scene == nullptr) {
            continue;
        }

        scene->closePopups();
        const Item* focus = scene->input().focusItem();
        saved.focusVisible = scene->input().isFocusVisible();
        forEachPlace(scene->root(), std::to_string(windows.size() - 1), [&](Item& item, const std::string& place) {
            SavedObject object;
            forEachProperty(classes, instanceOf(item), save(object.values));

            if (const auto* flickable = dynamic_cast<const Flickable*>(&item);
                flickable != nullptr && (flickable->contentX() != 0 || flickable->contentY() != 0)) {
                object.scroll = Point{flickable->contentX(), flickable->contentY()};
            }

            if (!object.values.empty() || object.scroll) {
                saved.objects[place] = std::move(object);
            }

            if (&item == focus) {
                saved.focus = place;
            }
        });
    }

    return windows;
}

// Gives the new program what the user did; the number of values carried.
std::size_t restore(UiModule& module, VmThread& thread, const std::vector<SavedWindow>& saved)
{
    const auto& classes = module.classes();
    NativeContext& context = thread.vm().context();
    ReactiveGraph& graph = module.graph();
    std::size_t count = 0;
    const auto put = [&](const std::map<std::string, Carried>& values) {
        return [&](const std::string& name, PropertyData& data) {
            const auto found = values.find(name);

            if (found == values.end() || graph.hasBinding(data, PropertyData::valueKey) ||
                !fits(found->second, data.value.get())) {
                return;
            }

            module::propertyTarget(module, data).write(context, make(context, found->second));
            data.written = true;
            ++count;
        };
    };
    const auto windows = module.windows();
    graph.batch([&] {
        for (std::size_t index = 0; index < windows.size() && index < saved.size(); ++index) {
            const SavedWindow& before = saved[index];

            if (const embed::Value* object = module.windowObject(windows[index]); object != nullptr) {
                forEachProperty(classes, object->toConstant(context), put(before.values));
            }

            if (Scene* scene = thread.scene(windows[index]); scene != nullptr && !before.objects.empty()) {
                forEachPlace(scene->root(), std::to_string(index), [&](Item& item, const std::string& place) {
                    if (const auto found = before.objects.find(place); found != before.objects.end()) {
                        forEachProperty(classes, instanceOf(item), put(found->second.values));
                    }
                });
            }
        }
    });
    graph.flush();

    // The positions of the scrolling and the focus once the items are laid out.
    for (std::size_t index = 0; index < windows.size() && index < saved.size(); ++index) {
        Scene* scene = thread.scene(windows[index]);
        const SavedWindow& before = saved[index];

        if (scene == nullptr) {
            continue;
        }

        scene->updateLayout();
        forEachPlace(scene->root(), std::to_string(index), [&](Item& item, const std::string& place) {
            if (const auto found = before.objects.find(place); found != before.objects.end() && found->second.scroll) {
                if (auto* flickable = dynamic_cast<Flickable*>(&item); flickable != nullptr) {
                    flickable->setContentPosition(*found->second.scroll);
                }
            }

            if (!before.focus.empty() && place == before.focus) {
                (void)scene->input().setFocus(&item, before.focusVisible ? FocusReason::Tab : FocusReason::Program);
            }
        });
    }

    return count;
}

// DU15: a file of components parsed (the fast way of the literals).
struct ParsedFile
{
    common::UnicodeString source;
    std::vector<std::shared_ptr<compiler::Token>> tokens;
    std::shared_ptr<std::vector<std::shared_ptr<compiler::Stmt>>> statements;
    std::vector<const compiler::ComponentStmt*> components;
};

void findComponents(const std::vector<std::shared_ptr<compiler::Stmt>>& statements,
                    std::vector<const compiler::ComponentStmt*>& found)
{
    for (const auto& statement : statements) {
        if (const auto* component = dynamic_cast<const compiler::ComponentStmt*>(statement.get())) {
            found.push_back(component);
        }
        else if (const auto* space = dynamic_cast<const compiler::NamespaceStmt*>(statement.get())) {
            if (space->members()) {
                findComponents(*space->members(), found);
            }
        }
    }
}

std::optional<ParsedFile> parseComponents(const std::string& text)
{
    ParsedFile parsed;
    parsed.source = common::UnicodeString::fromUTF8(text);
    compiler::Scanner scanner(parsed.source);

    if (scanner.scanTokens().first != compiler::Scanner::StatusType::OK) {
        return std::nullopt;
    }

    parsed.tokens = *scanner.tokens();
    compiler::Parser parser(std::make_shared<std::vector<std::shared_ptr<compiler::Token>>>(parsed.tokens),
                            compiler::Parser::Source::Components);
    try {
        parser.parse();
    } catch (const std::exception&) {
        return std::nullopt;
    }

    if (!parser.errors().empty() || !parser.statements()) {
        return std::nullopt;
    }

    parsed.statements = parser.statements();
    findComponents(*parsed.statements, parsed.components);
    return parsed;
}

// The object of a component at a place of the origins (`Counter/Column/Text`), with the paths of the component.
const compiler::ObjectNode* objectAt(const ParsedFile& file, const std::string& path)
{
    const auto component = path.substr(0, path.find('/'));

    for (const auto* stmt : file.components) {
        if (!stmt->name() || !stmt->root || stmt->name()->lexeme().toString() != component) {
            continue;
        }

        const auto paths = compiler::componentObjectPaths(*stmt);

        if (!paths.empty() && paths[0] == path) {
            return stmt->root.get();
        }

        const compiler::ObjectNode* found = nullptr;
        compiler::forEachObject(stmt->root->members, [&](const compiler::ObjectNode& node) {
            const auto index = static_cast<std::size_t>(node.index);

            if (found == nullptr && index < paths.size() && paths[index] == path) {
                found = &node;
            }
        });
        return found;
    }

    return nullptr;
}

bool assigns(const compiler::ObjectNode& node, const std::string& name)
{
    return std::any_of(node.members.begin(), node.members.end(), [&](const auto& member) {
        return member->kind == compiler::ObjectMember::Kind::Assignment &&
               static_cast<const compiler::PropertyAssignment&>(*member).name() == name;
    });
}

// An origin of an object (`counter.ikui:12:5 Counter/Column/Text`): its file and its path.
std::optional<std::pair<std::string, std::string>> splitOrigin(const std::string& origin)
{
    const auto space = origin.rfind(' ');

    if (space == std::string::npos) {
        return std::nullopt;
    }

    const auto place = origin.substr(0, space);
    const auto column = place.rfind(':');
    const auto line = column == std::string::npos ? std::string::npos : place.rfind(':', column - 1);

    if (line == std::string::npos) {
        return std::nullopt;
    }

    return std::pair{place.substr(0, line), origin.substr(space + 1)};
}

// A literal changed: where, and its new value.
struct LiteralChange
{
    const compiler::ComponentStmt* component = nullptr;
    const compiler::ObjectNode* node = nullptr;
    std::string name;
    std::shared_ptr<compiler::Token> literal;
    bool negative = false;
};

// Whether a number is written to the property as a real (T90: `width: 100`), none when the property does not take it: its
// declared type for the classes of the host, the value it has for a property of a component.
std::optional<bool> writtenAsReal(const LiteralChange& change, const common::Type& type)
{
    if (change.literal->type() != compiler::Token::TokenType::NUMBER) {
        return false;
    }

    const auto takes = [members = type.members()](common::VariableType kind) {
        return std::any_of(
            members.begin(), members.end(), [kind](const common::Type& member) { return member.kind() == kind; });
    };
    const auto& lexeme = change.literal->lexeme();

    if (lexeme.variableType() == common::VariableType::Int && takes(common::VariableType::Int)) {
        return false;
    }

    if (!takes(common::VariableType::Real) ||
        (lexeme.variableType() == common::VariableType::Int && !compiler::exactReal(lexeme.toIkiInt64()))) {
        return std::nullopt;
    }

    return true;
}

Constant literalValue(NativeContext& context, const LiteralChange& change, bool asReal)
{
    const auto& token = *change.literal;
    using TokenType = compiler::Token::TokenType;

    switch (token.type()) {
        case TokenType::TRUE:
            return module::boolean(true);
        case TokenType::FALSE:
            return module::boolean(false);
        case TokenType::STRING:
            return context.makeString(token.lexeme().toString());
        default:
            break;
    }

    const auto& lexeme = token.lexeme();

    if (!asReal) {
        const auto value = lexeme.toIkiInt64();
        return module::integer(change.negative ? -value : value);
    }

    const auto value = lexeme.variableType() == common::VariableType::Int
                           ? static_cast<ikireal64_t>(lexeme.toIkiInt64())
                           : lexeme.toIkiReal64();
    return module::real(change.negative ? -value : value);
}

// The diagnostics as the tools render them, without the lines of the source under them (their carets need a monospaced
// font, which the overlay has not): the messages, where they are, what the labels say, the notes.
std::string compactDiagnostics(const std::string& text)
{
    std::string compact;
    std::size_t start = 0;

    while (start < text.size()) {
        const auto end = std::min(text.find('\n', start), text.size());
        const std::string line = text.substr(start, end - start);
        start = end + 1;
        const auto first = line.find_first_not_of(' ');

        if (first == std::string::npos) {
            continue;
        }

        const std::string trimmed = line.substr(first);

        if (trimmed.starts_with("error: could not compile") || trimmed.starts_with("warning: ")) {
            continue;
        }

        if (trimmed.starts_with("error") || trimmed.starts_with("warning")) {
            compact += (compact.empty() ? "" : "\n") + trimmed + "\n";
        }
        else if (trimmed.starts_with("--> ")) {
            compact += "    at " + trimmed.substr(4) + "\n";
        }
        else if (trimmed.starts_with("= ")) {
            compact += "    " + trimmed.substr(2) + "\n";
        }
        else if (const auto bar = trimmed.find('|'); bar != std::string::npos) {
            // A label: its carets, then what it says.
            const auto rest = trimmed.substr(bar + 1);
            const auto marks = rest.find_first_of("^-");

            if (marks != std::string::npos && rest.find_first_not_of(" ") == marks) {
                const auto words = rest.find_first_not_of("^- ", marks);

                if (words != std::string::npos) {
                    compact += "    " + rest.substr(words) + "\n";
                }
            }
        }
    }

    return compact.empty() ? text : compact;
}

bool isLiteralToken(compiler::Token::TokenType type)
{
    using TokenType = compiler::Token::TokenType;
    return type == TokenType::NUMBER || type == TokenType::STRING || type == TokenType::TRUE ||
           type == TokenType::FALSE;
}

} // namespace

std::string ReloadReport::summary() const
{
    const std::string what = files.empty() ? std::string("reloaded") : "reloaded " + joined(files, ", ");
    const auto plural = [](std::size_t n, const char* one, const char* many) {
        return std::to_string(n) + " " + (n == 1 ? one : many);
    };

    switch (kind) {
        case Kind::None:
            return {};
        case Kind::Patched:
            return what + ": " + plural(count, "object", "objects") + " given the new values";
        case Kind::InPlace:
            return what + ": in place" + (changes.empty() ? std::string() : " (" + joined(changes, ", ") + ")");
        case Kind::Rebuilt:
            return what + ": rebuilt (" + reason + "), " + plural(count, "value", "values") + " kept";
        case Kind::Failed:
            return what + ": " + reason + " (the errors are over the windows)";
    }

    return {};
}

// The loader of a compilation: the texts given first, then the files of the loader; what it read is remembered.
class HotReload::Loader final : public compiler::ModuleLoader
{
public:
    Loader(const compiler::ModuleLoader& files, const std::map<std::filesystem::path, std::string>& texts)
        : m_files(files)
        , m_texts(texts)
    {
    }

    [[nodiscard]] std::filesystem::path identify(const std::filesystem::path& path) const override
    {
        return m_files.identify(path);
    }

    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& path) const override
    {
        const auto identity = m_files.identify(path);
        std::optional<std::string> text;

        if (const auto found = m_texts.find(identity); found != m_texts.end()) {
            text = found->second;
        }
        else {
            text = m_files.read(path);
        }

        m_read[identity] = text;
        return text;
    }

    [[nodiscard]] std::map<std::filesystem::path, std::optional<std::string>> taken() const
    {
        return std::move(m_read);
    }

private:
    const compiler::ModuleLoader& m_files;
    const std::map<std::filesystem::path, std::string>& m_texts;
    mutable std::map<std::filesystem::path, std::optional<std::string>> m_read;
};

// A rebuild that waits for the end of the event loop.
struct HotReload::Pending
{
    embed::Program program;
    ReloadReport report;
};

HotReload::HotReload(UiModule& module, VmThread& thread, Options options)
    : m_module(module)
    , m_thread(thread)
    , m_options(std::move(options))
    , m_files(std::make_unique<compiler::FileModuleLoader>())
{
}

HotReload::~HotReload()
{
    stopWatching();

    if (m_confirmTimer != 0) {
        m_thread.stopTimer(m_confirmTimer);
    }
}

embed::Result<embed::Program> HotReload::compile()
{
    const compiler::ModuleLoader& files = m_options.loader != nullptr ? *m_options.loader : *m_files;
    const Loader loader(files, m_texts);
    auto text = loader.read(m_options.path);
    const std::string name = m_options.name.empty() ? utf8(m_options.path) : m_options.name;

    if (!text) {
        m_read = loader.taken();
        embed::Error error;
        error.kind = embed::Error::Kind::Usage;
        error.message = "cannot read the file `" + name + "`";
        error.text = "error: " + error.message + "\n";
        return error;
    }

    if (text->starts_with("\xEF\xBB\xBF")) {
        text->erase(0, 3);
    }

    auto program = m_thread.vm().compile(*text, name, m_options.path, loader);
    m_read = loader.taken();
    return program;
}

void HotReload::started(const embed::Program& program, bool ran)
{
    m_program = std::make_unique<embed::Program>(program);
    m_broken = !ran;
    m_module.setRecordingWrites(true);
}

void HotReload::setText(const std::filesystem::path& path, std::optional<std::string> text)
{
    const compiler::ModuleLoader& files = m_options.loader != nullptr ? *m_options.loader : *m_files;
    const auto identity = files.identify(path);

    if (text) {
        m_texts[identity] = std::move(*text);
    }
    else {
        m_texts.erase(identity);
    }
}

std::optional<std::string> HotReload::textOf(const std::filesystem::path& path) const
{
    if (const auto found = m_texts.find(path); found != m_texts.end()) {
        return found->second;
    }

    const compiler::ModuleLoader& files = m_options.loader != nullptr ? *m_options.loader : *m_files;
    return files.read(path);
}

std::vector<std::filesystem::path> HotReload::changedFiles() const
{
    std::vector<std::filesystem::path> changed;

    for (const auto& [path, text] : m_read) {
        if (textOf(path) != text) {
            changed.push_back(path);
        }
    }

    return changed;
}

std::string HotReload::shownName(const std::filesystem::path& path) const
{
    if (m_program) {
        const auto& paths = m_program->paths();
        const auto& sources = m_program->sources();

        for (std::size_t index = 0; index < paths.size() && index < sources.size(); ++index) {
            if (paths[index] == path) {
                return sources[index].name();
            }
        }
    }

    return utf8(path.filename());
}

ReloadReport HotReload::reload(bool force)
{
    const auto changed = changedFiles();

    if ((changed.empty() && !force) || m_pending) {
        return {};
    }

    ReloadReport report;

    for (const auto& path : changed) {
        report.files.push_back(shownName(path));
    }

    const bool components = std::any_of(changed.begin(), changed.end(), isComponents);

    if (!force && components && m_shownErrors.empty() && !m_broken) {
        if (auto patched = patch(changed)) {
            return *patched;
        }
    }

    if (m_confirmTimer != 0) {
        m_thread.stopTimer(std::exchange(m_confirmTimer, 0));
    }

    auto compiled = compile();

    if (!compiled.ok()) {
        report.reason = "it does not compile";
        return failed(std::move(report), compiled.error().text);
    }

    if (force) {
        report.reason = "asked";
        return rebuildWith(std::move(compiled.value()), std::move(report));
    }

    if (components) {
        report.reason = "a component changed";
        return rebuildWith(std::move(compiled.value()), std::move(report));
    }

    return apply(std::move(compiled.value()), std::move(report));
}

ReloadReport HotReload::apply(embed::Program program, ReloadReport report)
{
    if (m_broken) {
        report.reason = "the program stopped with an error";
        return rebuildWith(std::move(program), std::move(report));
    }

    auto reloaded = m_thread.vm().reload(program);

    if (!reloaded.ok()) {
        const auto& error = reloaded.error();
        report.reason = error.diagnostics.empty() ? error.message : error.diagnostics.front().message;
        return rebuildWith(std::move(program), std::move(report));
    }

    if (reloaded.value().topLevel) {
        report.reason = "the top-level code changed";
        return rebuildWith(std::move(program), std::move(report));
    }

    report.kind = ReloadReport::Kind::InPlace;
    m_module.forgetFrames();
    report.changes = reloaded.value().changed;
    report.changes.insert(report.changes.end(), reloaded.value().added.begin(), reloaded.value().added.end());
    m_program = std::make_unique<embed::Program>(std::move(program));
    hideErrors();
    // The bindings may call the new code.
    m_module.graph().reevaluateBindings();
    m_thread.requestFrame();
    return report;
}

ReloadReport HotReload::rebuildWith(embed::Program program, ReloadReport report)
{
    if (m_thread.handlingEvents()) {
        // Not inside an event: when the loop returns.
        m_pending = std::make_unique<Pending>(Pending{std::move(program), std::move(report)});
        m_thread.leaveEventLoop();
        return {};
    }

    report.kind = ReloadReport::Kind::Rebuilt;
    embed::Vm& vm = m_thread.vm();
    const auto saved = capture(m_module, m_thread);
    hideErrors();
    const auto windows = m_module.releaseProgram();

    for (const WindowId id : windows) {
        if (Scene* scene = m_thread.scene(id); scene != nullptr) {
            scene->resetRoot();
        }
    }

    // A program that runs the events itself (`ui::run()`) gets the state before.
    bool restored = false;
    const auto restoreOnce = [&] {
        if (!restored) {
            restored = true;

            for (std::size_t index = 0; index < windows.size() && index < saved.size(); ++index) {
                const auto asked = m_module.askedSize(windows[index]);

                if (asked && saved[index].asked && *asked != *saved[index].asked) {
                    m_thread.setSize(windows[index], asked->width, asked->height);
                }
            }

            for (const WindowId id : m_module.finishAdopting()) {
                m_thread.closeWindow(id);
            }

            report.count = restore(m_module, m_thread, saved);
            m_module.setRecordingWrites(true);
        }
    };
    // The program runs its events: the report is told then (the loop returns when the program ends, or a reload leaves
    // it).
    bool told = false;
    m_module.setBeforeEvents([&] {
        restoreOnce();
        told = true;
        m_program = std::make_unique<embed::Program>(program);

        if (m_onReload) {
            m_onReload(report);
        }
    });
    m_module.adoptWindows(windows);
    auto ran = m_module.run(program);
    m_module.setBeforeEvents(nullptr);

    if (told) {
        m_program = std::make_unique<embed::Program>(std::move(program));
        return {};
    }

    m_program = std::make_unique<embed::Program>(std::move(program));

    if (!ran.ok()) {
        (void)m_module.finishAdopting();
        m_broken = true;

        if (ran.error().kind == embed::Error::Kind::Exit) {
            m_thread.quit(ran.error().exitCode);
            return report;
        }

        report.reason = "its top level stopped with an error";
        return failed(std::move(report), ran.error().text);
    }

    m_broken = false;
    restoreOnce();
    (void)vm.collectGarbage();
    m_thread.requestFrame();
    return report;
}

ReloadReport HotReload::rebuild()
{
    if (!m_pending) {
        return {};
    }

    auto pending = std::move(m_pending);
    return rebuildWith(std::move(pending->program), std::move(pending->report));
}

std::optional<ReloadReport> HotReload::patch(const std::vector<std::filesystem::path>& changed)
{
    if (!m_program) {
        return std::nullopt;
    }

    std::vector<LiteralChange> changes;
    // The files and their texts now, parsed once.
    std::map<std::string, std::filesystem::path> files;
    const auto& paths = m_program->paths();
    const auto& sources = m_program->sources();

    for (std::size_t index = 0; index < paths.size() && index < sources.size(); ++index) {
        files[sources[index].name()] = paths[index];
    }

    std::map<std::string, std::optional<ParsedFile>> parsed;
    const auto parsedFile = [&](const std::string& name) -> const ParsedFile* {
        auto found = parsed.find(name);

        if (found == parsed.end()) {
            std::optional<ParsedFile> file;

            if (const auto path = files.find(name); path != files.end() && isComponents(path->second)) {
                if (const auto text = textOf(path->second)) {
                    file = parseComponents(*text);
                }
            }

            found = parsed.emplace(name, std::move(file)).first;
        }

        return found->second ? &*found->second : nullptr;
    };
    std::map<std::string, std::vector<LiteralChange>> byFile;

    for (const auto& path : changed) {
        const auto before = m_read.find(path);
        const auto now = textOf(path);

        if (!isComponents(path) || before == m_read.end() || !before->second || !now) {
            return std::nullopt;
        }

        const auto old = parseComponents(*before->second);
        const ParsedFile* file = parsedFile(shownName(path));

        if (!old || file == nullptr || old->tokens.size() != file->tokens.size()) {
            return std::nullopt;
        }

        // Only literals differ, each of the same kind (an int and a real are both numbers).
        std::set<const compiler::Token*> literals;

        for (std::size_t index = 0; index < file->tokens.size(); ++index) {
            const auto& a = *old->tokens[index];
            const auto& b = *file->tokens[index];
            using TokenType = compiler::Token::TokenType;
            const bool booleans = (a.type() == TokenType::TRUE || a.type() == TokenType::FALSE) &&
                                  (b.type() == TokenType::TRUE || b.type() == TokenType::FALSE);
            if (a.type() != b.type() && !booleans) {
                return std::nullopt;
            }

            if (a.type() == b.type() && a.lexeme() == b.lexeme()) {
                continue;
            }

            if (!isLiteralToken(b.type())) {
                return std::nullopt;
            }

            literals.insert(file->tokens[index].get());
        }

        // Each the whole value of a property of an object.
        auto& found = byFile[shownName(path)];

        for (const auto* component : file->components) {
            if (!component->root) {
                continue;
            }

            const auto look = [&](const compiler::ObjectNode& node) {
                for (const auto& member : node.members) {
                    if (member->kind != compiler::ObjectMember::Kind::Assignment) {
                        continue;
                    }

                    const auto& assignment = static_cast<const compiler::PropertyAssignment&>(*member);

                    if (!assignment.isLiteral() || assignment.path.size() != 1) {
                        continue;
                    }

                    LiteralChange change{component, &node, assignment.name(), nullptr, false};
                    const compiler::Expr* value = assignment.value.get();

                    if (const auto* unary = dynamic_cast<const compiler::UnaryExpr*>(value)) {
                        change.negative = true;
                        value = unary->rightExpr().get();
                    }

                    change.literal = static_cast<const compiler::LiteralExpr*>(value)->literal();

                    if (literals.erase(change.literal.get()) > 0) {
                        found.push_back(std::move(change));
                    }
                }
            };
            look(*component->root);
            compiler::forEachObject(component->root->members, look);
        }

        if (!literals.empty()) {
            return std::nullopt;
        }
    }

    // The objects made from those places, unless a place where they are used gives the property a value of its own.
    struct Write
    {
        Constant object;
        const LiteralChange* change;
        bool asReal;
    };
    std::vector<Write> writes;
    std::set<const Item*> items;
    bool refused = false;
    const auto overridden = [&](const ScriptItem& script, std::size_t from, const std::string& name) {
        for (std::size_t index = from + 1; index < script.origins.size(); ++index) {
            const auto origin = splitOrigin(script.origins[index]);
            const ParsedFile* file = origin ? parsedFile(origin->first) : nullptr;
            const compiler::ObjectNode* node = file != nullptr ? objectAt(*file, origin->second) : nullptr;

            if (node != nullptr && assigns(*node, name)) {
                return true;
            }
        }

        return false;
    };

    for (const WindowId id : m_module.windows()) {
        Scene* scene = m_thread.scene(id);

        if (scene == nullptr) {
            continue;
        }

        forEachPlace(scene->root(), {}, [&](Item& item, const std::string&) {
            const ScriptItem* script = scriptOf(item);

            if (script == nullptr) {
                return;
            }

            for (std::size_t index = 0; index < script->origins.size(); ++index) {
                const auto origin = splitOrigin(script->origins[index]);
                const auto found = origin ? byFile.find(origin->first) : byFile.end();

                if (found == byFile.end()) {
                    continue;
                }

                for (const auto& change : found->second) {
                    const auto paths = compiler::componentObjectPaths(*change.component);
                    const auto node = static_cast<std::size_t>(change.node->index);

                    if (node >= paths.size() || paths[node] != origin->second ||
                        overridden(*script, index, change.name)) {
                        continue;
                    }

                    // The root of the window is its component (`Counter : ui::Window`).
                    Constant object = script->instance.get();

                    if (&item == &scene->root()) {
                        if (const embed::Value* window = m_module.windowObject(id); window != nullptr) {
                            object = window->toConstant(m_thread.vm().context());
                        }
                    }

                    const auto asReal = writtenAsReal(change, typeOfProperty(m_module.classes(), object, change.name));
                    refused = refused || !asReal;
                    writes.push_back({object, &change, asReal.value_or(false)});
                    items.insert(&item);
                }
            }
        });
    }

    // A number of another type than the property (an error, or a value of a union): compiled.
    if (refused) {
        return std::nullopt;
    }

    NativeContext& context = m_thread.vm().context();
    ReloadReport report;
    report.kind = ReloadReport::Kind::Patched;

    try {
        m_module.graph().batch([&] {
            for (const auto& write : writes) {
                const LiteralChange& change = *write.change;
                const Constant value = literalValue(context, change, write.asReal);
                bool done = false;
                forEachProperty(m_module.classes(), write.object, [&](const std::string& name, PropertyData& data) {
                    if (!done && name == change.name) {
                        done = true;
                        data.propertyWritten(PropertyData::valueKey);
                        module::propertyTarget(m_module, data).write(context, value);
                    }
                });

                if (!done) {
                    const auto target = module::bindingTargetOf(m_module, context, write.object, change.name);
                    target.owner->propertyWritten(*target.key);
                    target.write(context, value);
                }
            }
        });
    } catch (const std::exception&) {
        // Something else than a value: compiled and rebuilt instead.
        return std::nullopt;
    }

    for (const auto& path : changed) {
        const auto name = shownName(path);
        report.files.push_back(name);
        m_read[path] = textOf(path);
        const ParsedFile* file = parsedFile(name);

        for (const auto& change : byFile[name]) {
            // The literal as it is written.
            const auto& span = change.literal->span();
            std::string written;
            file->source.tempSubString(span.start, span.length()).toUTF8String(written);
            const auto objects = compiler::componentObjectPaths(*change.component);
            report.changes.push_back(objects.at(static_cast<std::size_t>(change.node->index)) + "." + change.name +
                                     " = " + (change.negative ? "-" : "") + written);
        }
    }

    report.count = items.size();
    m_thread.requestFrame();
    confirmLater();
    return report;
}

void HotReload::confirmLater()
{
    if (m_confirmTimer != 0) {
        m_thread.stopTimer(m_confirmTimer);
    }

    m_confirmTimer = m_thread.startTimer(
        CONFIRM_DELAY,
        [this] {
            m_confirmTimer = 0;
            const auto report = confirm();

            if (report.kind != ReloadReport::Kind::None && m_onReload) {
                m_onReload(report);
            }
        },
        false,
        true);
}

ReloadReport HotReload::confirm()
{
    if (m_confirmTimer != 0) {
        m_thread.stopTimer(std::exchange(m_confirmTimer, 0));
    }

    auto compiled = compile();

    if (!compiled.ok()) {
        ReloadReport report;
        report.reason = "it does not compile";
        return failed(std::move(report), compiled.error().text);
    }

    auto program = std::move(compiled.value());
    auto reloaded = m_thread.vm().reload(program);

    if (reloaded.ok() && !reloaded.value().topLevel) {
        m_module.forgetFrames();
        // Nothing more to tell: the objects have the values already.
        m_program = std::make_unique<embed::Program>(std::move(program));
        return {};
    }

    ReloadReport report;
    report.reason = reloaded.ok() ? std::string("the top-level code changed") : reloaded.error().message;
    return rebuildWith(std::move(program), std::move(report));
}

ReloadReport HotReload::failed(ReloadReport report, std::string errors)
{
    report.kind = ReloadReport::Kind::Failed;
    report.errors = std::move(errors);
    showErrors(report.errors);
    return report;
}

void HotReload::showErrors(const std::string& text)
{
    hideErrors();
    m_shownErrors = text;
    const std::string shown =
        "The changes are not applied: the application goes on as it was.\n\n" + compactDiagnostics(text);
    for (const WindowId id : m_module.windows()) {
        Scene* scene = m_thread.scene(id);

        if (scene == nullptr) {
            continue;
        }

        auto panel = std::make_shared<Rectangle>();
        panel->setColor(Color::rgb(0x1c0a0a).withAlpha(0.92f));
        panel->setAnchors(Anchors::fill());
        auto label = std::make_shared<Text>();
        label->setText(shown);
        label->setColor(Color::rgb(0xfecaca));
        label->setFontSize(14);
        label->setWrap(TextWrap::Word);
        label->setMaxLines(40);
        Anchors anchors;
        anchors.left = AnchorLine::ofParent(AnchorEdge::Left);
        anchors.right = AnchorLine::ofParent(AnchorEdge::Right);
        anchors.top = AnchorLine::ofParent(AnchorEdge::Top);
        anchors.margins = 16;
        label->setAnchors(anchors);
        panel->appendChild(label);
        scene->overlay().appendChild(panel);
        m_overlays.emplace_back(id, panel);
    }

    m_thread.requestFrame();
}

void HotReload::hideErrors()
{
    for (const auto& [id, panel] : m_overlays) {
        // Not when its window is gone, with its scene.
        if (m_thread.scene(id) != nullptr) {
            panel->removeFromParent();
        }
    }

    if (!m_overlays.empty()) {
        m_thread.requestFrame();
    }

    m_overlays.clear();
    m_shownErrors.clear();
}

void HotReload::watch(double interval, std::function<void(const ReloadReport&)> onReload)
{
    stopWatching();
    m_onReload = std::move(onReload);
    m_watchTimer = m_thread.startTimer(interval, [this] { poll(); }, true, true);
}

void HotReload::stopWatching()
{
    if (m_watchTimer != 0) {
        m_thread.stopTimer(std::exchange(m_watchTimer, 0));
    }
}

void HotReload::poll()
{
    if (m_pending) {
        return;
    }

    const auto report = reload();

    if (report.kind != ReloadReport::Kind::None && m_onReload) {
        m_onReload(report);
    }
}

} // namespace ikizama::gui
