#include "preview/preview.h"

#include "items/scene.h"
#include "items/treedump.h"
#include "preview/previewobjects.h"

#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/common/source.h>
#include <ikizama/core/compiler/component.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>
#include <variant>

namespace ikizama::gui::preview {

namespace {

// The message that stands for the last text of a file that waits (PreviewLogic::receive()).
constexpr const char* LATEST_TEXT = "$latestText";

// The errors of JSON-RPC.
constexpr int INVALID_PARAMS = -32602;
constexpr int METHOD_NOT_FOUND = -32601;
constexpr int INVALID_REQUEST = -32600;
// The request is right but the preview cannot do it now (no program runs).
constexpr int NOT_READY = -32002;

struct ProtocolError : std::runtime_error
{
    ProtocolError(int errorCode, const std::string& message) : std::runtime_error(message), code(errorCode)
    {
    }
    int code;
};

core::common::NativeRegistry& withStandardLibrary(core::common::NativeRegistry& registry)
{
    core::stdlib::addStandardLibrary(registry);
    return registry;
}

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

std::filesystem::path pathOf(const std::string& text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

// The same file, whatever the spelling of the path.
bool sameFile(const std::filesystem::path& a, const std::filesystem::path& b)
{
    std::error_code error;
    const auto left = std::filesystem::weakly_canonical(a, error);

    if (error) {
        return a == b;
    }

    const auto right = std::filesystem::weakly_canonical(b, error);
    return error ? a == b : left == right;
}

std::string renderWarnings(const embed::Program& program)
{
    std::vector<const common::SourceFile*> sources;

    for (const auto& source : program.sources()) {
        sources.push_back(&source);
    }

    common::DiagnosticBag bag;

    for (const auto& warning : program.warnings()) {
        bag.add(warning);
    }

    return common::DiagnosticRenderer(sources, {}).render(bag);
}

const char* kindName(ReloadReport::Kind kind)
{
    switch (kind) {
        case ReloadReport::Kind::None:
            return "none";
        case ReloadReport::Kind::Patched:
            return "patched";
        case ReloadReport::Kind::InPlace:
            return "inPlace";
        case ReloadReport::Kind::Rebuilt:
            return "rebuilt";
        case ReloadReport::Kind::Failed:
            return "failed";
    }

    return "none";
}

// The argument of an attribute of a module, or nullptr.
const std::string* argumentOf(const common::Function::Attribute& attribute, std::string_view name)
{
    for (const auto& [parameter, value] : attribute.arguments) {
        if (parameter == name) {
            return &value;
        }
    }

    return nullptr;
}

const common::Function::Attribute* previewAttribute(const embed::ComponentDeclaration& component)
{
    for (const auto& attribute : component.attributes) {
        if (attribute.name == "ui::preview") {
            return &attribute;
        }
    }

    return nullptr;
}

// The component that a file of components shows by itself (as Compiler::showComponent()): the last exported one with a
// base, else the last one with a base.
std::string defaultComponent(const std::vector<embed::ComponentDeclaration>& components)
{
    const embed::ComponentDeclaration* shown = nullptr;

    for (const auto& component : components) {
        if (!component.base.empty() && (shown == nullptr || component.exported || !shown->exported)) {
            shown = &component;
        }
    }

    return shown != nullptr ? shown->name : std::string();
}

} // namespace

PreviewLogic::PreviewLogic(PreviewOptions options)
    : m_options(std::move(options))
    , m_module(withStandardLibrary(m_registry))
    , m_component(m_options.component)
    , m_design(m_options.design)
{
}

PreviewLogic::~PreviewLogic() = default;

void PreviewLogic::receive(json::Value message)
{
    const std::lock_guard lock(m_mutex);

    // The texts of an editor that is typed come faster than a large program is compiled: of those of a file that wait,
    // only the last one is applied (where the first one was).
    if (message["method"].isString() && message["method"].asString() == "preview/setText" &&
        message.find("id") == nullptr && message["params"]["file"].isString()) {
        const std::string file = message["params"]["file"].asString();
        const bool queued = m_latestTexts.contains(file);
        m_latestTexts.insert_or_assign(file, std::move(message));

        if (queued) {
            return;
        }

        message = json::Value::makeObject({{"method", LATEST_TEXT}, {"file", file}});
    }

    if (m_receiving == nullptr) {
        m_waiting.push_back(std::move(message));
        return;
    }

    m_receiving->postCall([this, message = std::move(message)](VmThread&) { handle(message); });
}

void PreviewLogic::notify(const std::string& method, json::Value params) const
{
    if (m_options.send) {
        m_options.send(
            json::Value::makeObject({{"jsonrpc", "2.0"}, {"method", method}, {"params", std::move(params)}}));
    }
}

void PreviewLogic::handle(const json::Value& message)
{
    if (message["method"].isString() && message["method"].asString() == LATEST_TEXT) {
        json::Value latest;
        {
            const std::lock_guard lock(m_mutex);
            const auto found = m_latestTexts.find(message["file"].asString());

            if (found == m_latestTexts.end()) {
                return;
            }

            latest = std::move(found->second);
            m_latestTexts.erase(found);
        }
        handle(latest);
        return;
    }

    const json::Value* id = message.find("id");
    const std::string method = message["method"].isString() ? message["method"].asString() : std::string();
    json::Value answer = json::Value::makeObject({{"jsonrpc", "2.0"}});

    try {
        if (method.empty()) {
            throw ProtocolError(INVALID_REQUEST, "a request has a method");
        }

        json::Value result = request(method, message["params"]);
        answer.set("result", std::move(result));
    } catch (const ProtocolError& error) {
        answer.set("error", json::Value::makeObject({{"code", error.code}, {"message", error.what()}}));
    }

    // A notification has no answer.
    if (id != nullptr && m_options.send) {
        answer.set("id", *id);
        m_options.send(answer);
    }
}

json::Value PreviewLogic::request(const std::string& method, const json::Value& params)
{
    if (m_thread == nullptr || !m_reload) {
        throw ProtocolError(NOT_READY, "the preview has not started");
    }

    VmThread& thread = *m_thread;
    const auto number = [&](std::string_view name) {
        const json::Value& value = params[name];

        if (!value.isNumber()) {
            throw ProtocolError(INVALID_PARAMS, method + " needs the number `" + std::string(name) + "`");
        }

        return float(value.asDouble());
    };

    if (method == "preview/setText") {
        if (!params["file"].isString() || !(params["text"].isString() || params["text"].isNull())) {
            throw ProtocolError(INVALID_PARAMS, "preview/setText needs `file` and `text` (a text or null)");
        }

        m_reload->setText(pathOf(params["file"].asString()),
                          params["text"].isString() ? std::optional(params["text"].asString()) : std::nullopt);
        reported(m_reload->reload());
        return nullptr;
    }

    if (method == "preview/show" || method == "preview/design") {
        if (method == "preview/show") {
            const json::Value& component = params["component"];

            if (!component.isString() && !component.isNull()) {
                throw ProtocolError(INVALID_PARAMS, "preview/show needs `component`, a name or null");
            }

            m_component = component.isString() ? component.asString() : std::string();
        }
        else {
            if (!params["enabled"].isBool()) {
                throw ProtocolError(INVALID_PARAMS, "preview/design needs `enabled`, true or false");
            }

            m_design = params["enabled"].asBool();
        }

        m_selected.clear();
        m_hovered.reset();
        m_insertion.reset();
        applyMode();
        applyAppearance();
        reported(m_reload->reload(true));
        return nullptr;
    }

    if (method == "preview/appearance") {
        if (!params["appearance"].isString()) {
            throw ProtocolError(INVALID_PARAMS, "preview/appearance needs `appearance`, its words");
        }

        AppearanceOptions options = m_baseAppearance.value_or(thread.appearance().options());
        std::string error;

        if (!readAppearance(params["appearance"].asString(), options, error)) {
            throw ProtocolError(INVALID_PARAMS, error);
        }

        m_baseAppearance = options;
        applyAppearance();
        return json::Value::makeObject({{"appearance", appearanceText(thread.appearance().options())}});
    }

    if (method == "preview/components") {
        return componentsJson();
    }

    if (method == "preview/pick") {
        const WindowId window = windowOf(params);
        const Point point{number("x"), number("y")};
        const auto found = pick(window, point);
        return found ? objectJson(found->first, *found->second, window) : json::Value();
    }

    if (method == "preview/select") {
        json::Value result = json::Value::makeObject();
        m_selected.clear();

        if (params["paths"].isArray()) {
            // The objects chosen in the editor (its Structure view): the paths of a file, the one shown by default.
            const std::string name =
                sourceName(params["file"].isString() ? pathOf(params["file"].asString()) : m_options.path);
            for (const json::Value& path : params["paths"].asArray()) {
                if (!path.isString()) {
                    throw ProtocolError(INVALID_PARAMS, "preview/select needs `paths`, the paths of objects");
                }

                if (!name.empty() && !selectedHas(Key{name, path.asString()})) {
                    m_selected.push_back(Key{name, path.asString()});
                }
            }
        }
        else if (params["file"].isString()) {
            const auto line = int(number("line"));
            const auto character = int(number("character"));

            if (auto key = objectAt(pathOf(params["file"].asString()), line, character)) {
                m_selected.push_back(std::move(*key));
            }
        }

        json::Value items = json::Value::makeArray();
        json::Value paths = json::Value::makeArray();

        for (const Key& key : m_selected) {
            paths.push(key.path);
        }

        if (!m_selected.empty()) {
            result.set("path", m_selected.front().path);

            // In a page that is not shown, or out of a view that scrolls: shown.
            if (const auto made = itemsOf(m_selected.front()); !made.empty()) {
                reveal(made.front().first, *made.front().second);
            }

            for (const Key& key : m_selected) {
                for (const auto& [window, item] : itemsOf(key)) {
                    items.push(json::Value::makeObject(
                        {{"window", std::int64_t(window)}, {"path", key.path}, {"rect", rectJson(sceneRect(*item))}}));
                }
            }
        }

        result.set("paths", std::move(paths));
        result.set("items", std::move(items));
        refreshOverlay();
        return result;
    }

    if (method == "preview/insertion") {
        if (!params["x"].isNumber()) {
            m_insertion.reset();
            refreshOverlay();
            return nullptr;
        }

        const WindowId window = windowOf(params);
        json::Value result = insertionAt(window, Point{number("x"), number("y")}, nullptr);
        refreshOverlay();
        return result;
    }

    if (method == "preview/resize") {
        const WindowId window = windowOf(params);
        const float width = number("width");
        const float height = number("height");

        if (!(width >= 1 && height >= 1)) {
            throw ProtocolError(INVALID_PARAMS, "preview/resize needs a `width` and a `height` of 1 or more");
        }

        thread.setSize(window, width, height);
        thread.requestFrame();
        return nullptr;
    }

    if (method == "preview/pointer" || method == "preview/key") {
        // Input as the window gives it (the tests, the recorded sessions): through the preview first, as the input of the
        // system.
        const WindowId window = windowOf(params);
        Modifiers modifiers = modifiers::None;

        if (params["modifiers"].isArray()) {
            for (const json::Value& word : params["modifiers"].asArray()) {
                const auto parsed = word.isString() ? parseModifiers(word.asString()) : std::nullopt;

                if (!parsed) {
                    throw ProtocolError(INVALID_PARAMS, method + ": `modifiers` are words as `ctrl`, `shift`, `alt`");
                }

                modifiers = Modifiers(modifiers | *parsed);
            }
        }

        if (method == "preview/key") {
            const auto chord = params["key"].isString() ? parseKeyChord(params["key"].asString()) : std::nullopt;

            if (!chord) {
                throw ProtocolError(INVALID_PARAMS, "preview/key needs `key`, a key as `Delete` or `Ctrl+D`");
            }

            KeyInput key;
            key.key = chord->key;
            key.modifiers = Modifiers(chord->modifiers | modifiers);
            thread.dispatchInput(window, key);
            key.pressed = false;
            thread.dispatchInput(window, key);
            return nullptr;
        }

        static const std::map<std::string, PointerInput::Kind> kinds{{"press", PointerInput::Kind::Press},
                                                                     {"move", PointerInput::Kind::Move},
                                                                     {"release", PointerInput::Kind::Release}};
        const auto kind = params["kind"].isString() ? kinds.find(params["kind"].asString()) : kinds.end();

        if (kind == kinds.end()) {
            throw ProtocolError(INVALID_PARAMS, "preview/pointer needs `kind`: press, move or release");
        }

        PointerInput pointer;
        pointer.kind = kind->second;
        pointer.position = Point{number("x"), number("y")};
        pointer.modifiers = modifiers;
        pointer.button = kind->second == PointerInput::Kind::Move ? buttons::None : buttons::Left;
        pointer.buttons = kind->second == PointerInput::Kind::Release ? buttons::None : m_pointerButtons;

        if (kind->second == PointerInput::Kind::Press) {
            pointer.buttons = buttons::Left;
        }

        m_pointerButtons = pointer.buttons;
        thread.dispatchInput(window, pointer);
        return nullptr;
    }

    if (method == "preview/tree") {
        TreeDumpOptions options;
        options.properties = params["properties"].asBool(false);
        std::string text;

        for (const WindowId window : m_module.windows()) {
            if (Scene* scene = thread.scene(window); scene != nullptr) {
                scene->updateLayout();
                text += gui::dumpTree(scene->root(), options);
            }
        }

        return json::Value::makeObject({{"tree", text}});
    }

    if (method == "preview/quit") {
        thread.quit(0);
        return nullptr;
    }

    throw ProtocolError(METHOD_NOT_FOUND, "no method `" + method + "` in the protocol of the preview");
}

void PreviewLogic::start(VmThread& thread)
{
    m_thread = &thread;
    embed::Vm& vm = thread.vm();
    m_module.attach(vm, &thread);
    m_module.setResourceFolderOf(m_options.path);
    vm.setArguments(m_options.arguments);
    m_baseAppearance = thread.appearance().options();
    m_reload = std::make_unique<HotReload>(
        m_module,
        thread,
        HotReload::Options{.path = m_options.path, .name = m_options.name, .loader = m_options.loader});
    const auto onReload = [this](const ReloadReport& report) {
        reported(report);
    };

    if (m_options.watchInterval > 0) {
        m_reload->watch(m_options.watchInterval, onReload);
    }
    else {
        m_reload->setOnReload(onReload);
    }

    // The messages from now on, and those that came before.
    {
        const std::lock_guard lock(m_mutex);
        m_receiving = &thread;

        for (auto& message : m_waiting) {
            thread.postCall([this, message = std::move(message)](VmThread&) { handle(message); });
        }

        m_waiting.clear();
    }
    applyMode();
    auto program = m_reload->compile();

    if (!program.ok()) {
        // Nothing is shown until it compiles.
        ReloadReport report;
        report.kind = ReloadReport::Kind::Failed;
        report.reason = "it does not compile";
        report.errors = program.error().text;
        thread.log(LogLevel::Error, report.errors);
        tellReloaded("failed", &report);
    }
    else {
        const embed::Program& compiled = program.value();

        if (!compiled.warnings().empty()) {
            thread.log(LogLevel::Warning, renderWarnings(compiled));
        }

        // The appearance of a preview before it is made, so that nothing animates to it.
        applyAppearance(&compiled);
        bool told = false;
        m_module.setBeforeEvents([&] {
            m_reload->started(compiled);
            told = true;
            tellReloaded("started", nullptr);
        });
        auto result = m_module.run(compiled);
        m_module.setBeforeEvents(nullptr);

        if (!result.ok() && result.error().kind == embed::Error::Kind::Exit) {
            thread.quit(result.error().exitCode);
            return;
        }

        m_reload->started(compiled, result.ok());

        if (!told) {
            if (result.ok()) {
                tellReloaded("started", nullptr);
            }
            else {
                thread.log(LogLevel::Error, result.error().text);
                ReloadReport report;
                report.kind = ReloadReport::Kind::Failed;
                report.reason = "its top level stopped with an error";
                report.errors = result.error().text;
                tellReloaded("failed", &report);
            }
        }
    }

    while (!thread.stopped()) {
        if (!m_reload->rebuildPending()) {
            thread.runEventLoop();
        }

        if (!m_reload->rebuildPending()) {
            break;
        }

        reported(m_reload->rebuild());
    }
}

void PreviewLogic::applyMode()
{
    embed::Vm& vm = m_thread->vm();
    auto options = vm.compilerOptions();
    options.shownComponent = m_component;
    vm.setCompilerOptions(std::move(options));
    m_module.setDesign(m_design);
}

std::string PreviewLogic::shownComponent(const embed::Program* program) const
{
    if (!m_component.empty()) {
        return m_component;
    }

    if (program == nullptr && m_reload) {
        program = m_reload->program();
    }

    return program != nullptr ? defaultComponent(program->components()) : std::string();
}

void PreviewLogic::applyAppearance(const embed::Program* program)
{
    AppearanceOptions options = m_baseAppearance.value_or(m_thread->appearance().options());

    if (program == nullptr && m_reload) {
        program = m_reload->program();
    }

    if (program != nullptr) {
        const std::string shown = shownComponent(program);

        for (const auto& component : program->components()) {
            const auto* attribute = component.name == shown ? previewAttribute(component) : nullptr;
            const std::string* words = attribute != nullptr ? argumentOf(*attribute, "appearance") : nullptr;
            std::string error;

            if (words != nullptr && !readAppearance(*words, options, error)) {
                m_thread->log(LogLevel::Warning, "the appearance of the preview `" + shown + "`: " + error);
            }
        }
    }

    // Design: what the component shows when nothing moves.
    if (m_design) {
        options.motion = MotionPreference::Reduced;
    }

    Appearance& appearance = m_thread->appearance();

    if (options != appearance.options()) {
        m_thread->graph().batch([&] { appearance.set(options); });
        m_thread->graph().flush();
    }
}

void PreviewLogic::reported(const ReloadReport& report)
{
    if (report.kind == ReloadReport::Kind::None) {
        return;
    }

    if (m_options.onReload) {
        m_options.onReload(report);
    }
    else {
        if (report.kind == ReloadReport::Kind::Failed) {
            m_thread->log(LogLevel::Error, report.errors);
        }

        m_thread->log(LogLevel::Info, report.summary());
    }

    applyAppearance();
    tellReloaded(kindName(report.kind), &report);
    // The objects selected are made again: found again by their places.
    refreshOverlay();
}

void PreviewLogic::tellReloaded(const std::string& kind, const ReloadReport* report)
{
    json::Value params = componentsJson();
    params.set("kind", kind);

    if (report != nullptr) {
        params.set("summary", report->summary());

        if (!report->errors.empty()) {
            params.set("errors", report->errors);
        }
    }

    notify("preview/reloaded", std::move(params));
}

json::Value PreviewLogic::componentsJson() const
{
    json::Value components = json::Value::makeArray();
    const embed::Program* program = m_reload ? m_reload->program() : nullptr;

    if (program != nullptr) {
        for (const auto& component : program->components()) {
            json::Value entry = json::Value::makeObject({{"name", component.name},
                                                         {"base", component.base},
                                                         {"exported", component.exported},
                                                         {"line", std::max(0, component.line - 1)}});
            if (const auto* attribute = previewAttribute(component)) {
                json::Value preview = json::Value::makeObject();

                if (const auto* name = argumentOf(*attribute, "name")) {
                    preview.set("name", *name);
                }

                if (const auto* appearance = argumentOf(*attribute, "appearance")) {
                    preview.set("appearance", *appearance);
                }

                entry.set("preview", std::move(preview));
            }

            components.push(std::move(entry));
        }
    }

    const std::string shown = shownComponent();
    std::error_code error;
    const auto absolute = std::filesystem::absolute(m_options.path, error);
    return json::Value::makeObject({{"file", utf8(error ? m_options.path : absolute)},
                                    {"components", std::move(components)},
                                    {"shown", shown.empty() ? json::Value() : json::Value(shown)},
                                    {"design", m_design}});
}

std::optional<SourceObject> PreviewLogic::objectOfOrigin(const std::string& origin) const
{
    const embed::Program* program = m_reload ? m_reload->program() : nullptr;
    const auto split = splitOrigin(origin);

    if (program == nullptr || !split) {
        return std::nullopt;
    }

    const auto& sources = program->sources();
    const auto& paths = program->paths();

    for (std::size_t index = 0; index < sources.size() && index < paths.size(); ++index) {
        if (sources[index].name() != split->name) {
            continue;
        }

        SourceObject object;
        object.file = paths[index];
        object.name = split->name;
        object.path = split->path;
        object.line = std::max(0, split->line - 1);
        object.character = std::max(0, split->column - 1);

        // Where it is in the text now (the editor may have changed it since it was compiled).
        if (const auto parsed = parseCache().get(paths[index], split->name, m_reload->textOf(paths[index]))) {
            forEachObjectPath(*parsed, [&](const compiler::ObjectNode& node, const std::string& path) {
                if (path == split->path && !object.end) {
                    std::tie(object.line, object.character) = lspPosition(*parsed->file, node.span.start);
                    object.end = lspPosition(*parsed->file, node.span.end);
                }
            });
        }

        return object;
    }

    return std::nullopt;
}

std::optional<std::pair<SourceObject, Item*>> PreviewLogic::sourceOf(Item& item) const
{
    // The objects of the component shown first: an item inside a component that it uses (defined in the same file or
    // not) is the use of that component, as the editor sees it.
    const std::string shown = shownComponent();

    for (const bool ofShown : {true, false}) {
        if (ofShown && shown.empty()) {
            continue;
        }

        for (Item* current = &item; current != nullptr; current = current->parent()) {
            const ItemAttachment* attachment = current->attachment();

            if (attachment == nullptr) {
                continue;
            }

            for (const std::string& origin : attachment->sources()) {
                auto object = objectOfOrigin(origin);

                if (object && (!ofShown || object->path.substr(0, object->path.find('/')) == shown)) {
                    return std::pair{std::move(*object), current};
                }
            }
        }
    }

    return std::nullopt;
}

json::Value PreviewLogic::objectJson(const SourceObject& object, const Item& item, WindowId window) const
{
    json::Value value = json::Value::makeObject({{"file", utf8(object.file)},
                                                 {"line", object.line},
                                                 {"character", object.character},
                                                 {"path", object.path},
                                                 {"type", item.shownType()},
                                                 {"window", std::int64_t(window)},
                                                 {"rect", rectJson(sceneRect(item))}});
    if (object.end) {
        value.set("end", json::Value::makeObject({{"line", object.end->first}, {"character", object.end->second}}));
    }

    return value;
}

WindowId PreviewLogic::windowOf(const json::Value& params) const
{
    const auto windows = m_module.windows();
    const auto asked = params["window"].asInteger(0);

    if (asked == 0) {
        if (windows.empty()) {
            throw ProtocolError(NOT_READY, "no window is open");
        }

        return windows.front();
    }

    if (std::find(windows.begin(), windows.end(), WindowId(asked)) == windows.end()) {
        throw ProtocolError(INVALID_PARAMS, "no window " + std::to_string(asked));
    }

    return WindowId(asked);
}

std::optional<std::pair<SourceObject, Item*>> PreviewLogic::pick(WindowId window, Point point) const
{
    Scene* scene = m_thread->scene(window);

    if (scene == nullptr) {
        return std::nullopt;
    }

    scene->updateLayout();

    for (Item* item : scene->input().pick(point)) {
        if (auto found = sourceOf(*item)) {
            return found;
        }
    }

    return std::nullopt;
}

std::vector<std::pair<WindowId, Item*>> PreviewLogic::itemsOf(const Key& key) const
{
    std::vector<std::pair<WindowId, Item*>> found;
    const std::function<void(WindowId, Item&)> visit = [&](WindowId window, Item& item) {
        if (const ItemAttachment* attachment = item.attachment(); attachment != nullptr) {
            for (const std::string& origin : attachment->sources()) {
                const auto split = splitOrigin(origin);

                if (split && split->name == key.name && split->path == key.path) {
                    found.emplace_back(window, &item);
                    break;
                }
            }
        }

        for (const auto& child : item.children()) {
            visit(window, *child);
        }
    };

    for (const WindowId window : m_module.windows()) {
        if (Scene* scene = m_thread->scene(window); scene != nullptr) {
            visit(window, scene->root());
        }
    }

    return found;
}

std::optional<PreviewLogic::Key> PreviewLogic::objectAt(const std::filesystem::path& file,
                                                        int line,
                                                        int character) const
{
    const embed::Program* program = m_reload ? m_reload->program() : nullptr;

    if (program == nullptr) {
        return std::nullopt;
    }

    const auto& sources = program->sources();
    const auto& paths = program->paths();

    for (std::size_t index = 0; index < sources.size() && index < paths.size(); ++index) {
        if (!sameFile(paths[index], file)) {
            continue;
        }

        const auto parsed = parseCache().get(paths[index], sources[index].name(), m_reload->textOf(paths[index]));

        if (!parsed) {
            return std::nullopt;
        }

        const auto offset = offsetOf(*parsed->file, line, character);
        std::optional<Key> best;
        std::int32_t bestLength = std::numeric_limits<std::int32_t>::max();
        forEachObjectPath(*parsed, [&](const compiler::ObjectNode& node, const std::string& path) {
            if (offset >= node.span.start && offset <= node.span.end && node.span.length() < bestLength) {
                bestLength = node.span.length();
                best = Key{sources[index].name(), path};
            }
        });
        return best;
    }

    return std::nullopt;
}

std::string PreviewLogic::sourceName(const std::filesystem::path& file) const
{
    const embed::Program* program = m_reload ? m_reload->program() : nullptr;

    if (program == nullptr) {
        return {};
    }

    const auto& sources = program->sources();
    const auto& paths = program->paths();

    for (std::size_t index = 0; index < sources.size() && index < paths.size(); ++index) {
        if (sameFile(paths[index], file)) {
            return sources[index].name();
        }
    }

    return {};
}

bool PreviewLogic::takeInput(VmThread& /*thread*/, WindowId window, const InputEvent& input)
{
    if (const auto* pointer = std::get_if<PointerInput>(&input); pointer != nullptr) {
        const bool alt = (pointer->modifiers & modifiers::Alt) != 0;

        if (!m_design && !m_altPress && !(pointer->kind == PointerInput::Kind::Press && alt)) {
            return false;
        }

        switch (pointer->kind) {
            case PointerInput::Kind::Press:
                if (pointer->button == buttons::Left) {
                    m_altPress = !m_design;
                    const auto found = pick(window, pointer->position);
                    m_selected.clear();

                    if (found) {
                        m_selected.push_back(Key{found->first.name, found->first.path});
                    }

                    tellSelected(window, found);
                    refreshOverlay();
                }

                break;
            case PointerInput::Kind::Release:
                if (pointer->buttons == buttons::None) {
                    m_altPress = false;
                }

                break;
            case PointerInput::Kind::Move:
                if (m_design) {
                    const auto found = pick(window, pointer->position);
                    const auto hovered =
                        found ? std::optional(Key{found->first.name, found->first.path}) : std::nullopt;
                    if (hovered != m_hovered) {
                        m_hovered = hovered;
                        refreshOverlay();
                    }
                }

                break;
            case PointerInput::Kind::Leave:
            case PointerInput::Kind::Cancel:
                m_altPress = false;

                if (m_hovered) {
                    m_hovered.reset();
                    refreshOverlay();
                }

                break;
        }

        return true;
    }

    if (!m_design || std::holds_alternative<WindowFocusInput>(input)) {
        return false;
    }

    // Esc: the object around the one selected.
    if (const auto* key = std::get_if<KeyInput>(&input);
        key != nullptr && key->pressed && key->key == keys::Escape && !m_selected.empty()) {
        const auto items = itemsOf(m_selected.front());
        std::optional<std::pair<SourceObject, Item*>> around;

        if (!items.empty() && items.front().second->parent() != nullptr) {
            around = sourceOf(*items.front().second->parent());
        }

        m_selected.clear();

        if (around) {
            m_selected.push_back(Key{around->first.name, around->first.path});
        }

        tellSelected(items.empty() ? window : items.front().first, around);
        refreshOverlay();
    }

    return true;
}

void PreviewLogic::frame(VmThread& /*thread*/, const FrameTime& /*time*/)
{
    if (!m_selected.empty() || m_hovered || !m_layers.empty()) {
        refreshOverlay();
    }
}

void PreviewLogic::event(VmThread& /*thread*/, const Event& event)
{
    if (const auto* closed = std::get_if<events::WindowClosed>(&event); closed != nullptr) {
        m_module.windowClosed(closed->window);
    }
}

void PreviewLogic::closeRequested(VmThread& thread, WindowId window)
{
    if (m_module.closeRequested(window)) {
        thread.closeWindow(window);
    }
}

void PreviewLogic::stop(VmThread& /*thread*/)
{
    {
        const std::lock_guard lock(m_mutex);
        m_receiving = nullptr;
    }
    m_layers.clear();
    m_reload.reset();
    m_module.detach();
}

} // namespace ikizama::gui::preview
