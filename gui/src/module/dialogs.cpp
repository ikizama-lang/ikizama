// U24: ui::FileDialog and ui::MessageDialog (docs/windows.md): the dialogs of the system (window/dialogs.h).
#include "window/dialogs.h"

#include "module/objectclass.h"
#include "window/vmthread.h"

#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/hostreference.h>

#include <algorithm>
#include <array>
#include <cctype>

namespace ikizama::gui::module {

namespace {

using core::common::TracedValue;
using core::common::WeakValue;

const Type Filters = Type::list(Type::tuple({STRING, Type::list(STRING)}));

struct DialogData final : ScriptObject
{
    static constexpr PropertyKey titleKey{"title"};
    static constexpr PropertyKey openedKey{"opened"};
    static constexpr PropertyKey modeKey{"mode"};
    static constexpr PropertyKey folderKey{"folder"};
    static constexpr PropertyKey fileNameKey{"fileName"};
    static constexpr PropertyKey filtersKey{"filters"};
    static constexpr PropertyKey writableKey{"writable"};
    static constexpr PropertyKey textKey{"text"};
    static constexpr PropertyKey levelKey{"level"};
    static constexpr PropertyKey buttonsKey{"buttons"};

    std::string observableName() const override
    {
        return "dialog";
    }

    DialogRequest request;
    std::string folder;
    std::string fileName;
    // U29: the files opened may be written too.
    bool writable = false;
    // As the program gave them.
    TracedValue filters;
    // While it is shown; the instance is then held by the module.
    std::uint64_t id = 0;
    WeakValue self;
    const NativeClass* klass = nullptr;
    // The handlers: of the files chosen or of the button, and of a dialog closed without choosing.
    std::vector<std::unique_ptr<TracedValue>> answered;
    std::vector<std::unique_ptr<TracedValue>> rejected;
};

DialogData& dialogOf(const Constant& value)
{
    return static_cast<DialogData&>(*hostData<ScriptObject>(value));
}

template <typename T>
void assign(DialogData& data, const PropertyKey& key, T& field, T value)
{
    if (field != value) {
        field = std::move(value);
        data.propertyChanged(key);
    }
}

void callAll(UiModule& module,
             const std::vector<std::unique_ptr<TracedValue>>& handlers,
             const Type& type,
             const std::vector<embed::Value>& arguments)
{
    const std::size_t count = handlers.size();

    for (std::size_t index = 0; index < count && index < handlers.size() && module.vm() != nullptr; ++index) {
        module.call(embed::Value::fromConstant(*module.vm(), handlers[index]->get(), type), arguments);
    }
}

const Type FilesHandler = fn({Type::list(STRING)}, NONE);
const Type ButtonHandler = fn({STRING}, NONE);

void answer(UiModule& module, DialogData& data, const DialogAnswer& given)
{
    data.id = 0;
    data.propertyChanged(DialogData::openedKey);

    if (!given.error.empty()) {
        module.reportGuiError("U0015", "the dialog cannot be shown: " + given.error);
    }

    if (module.vm() == nullptr) {
        return;
    }

    if (data.request.isMessage()) {
        callAll(module,
                data.answered,
                ButtonHandler,
                {embed::Value(given.values.empty() ? std::string() : given.values.front())});
        return;
    }

    if (given.values.empty()) {
        callAll(module, data.rejected, fn({}, NONE), {});
        return;
    }

    // U29: the user chose them: the program may use them (a file to write may be read again, a file opened is written
    // only when the dialog says so; a folder is chosen with what is inside it).
    if (module.thread() != nullptr) {
        module.thread()->grantAccess(given.values, data.writable || data.request.kind == DialogRequest::Kind::SaveFile);
    }

    NativeContext& context = module.vm()->machine();
    std::vector<Constant> paths;

    for (const std::string& path : given.values) {
        paths.push_back(context.makeString(RawString(path)));
    }

    callAll(module,
            data.answered,
            FilesHandler,
            {embed::Value::fromConstant(*module.vm(), context.makeList(std::move(paths)), Type::list(STRING))});
}

void show(UiModule& module, DialogData& data)
{
    VmThread* thread = module.thread();

    if (thread == nullptr) {
        throw NativeError("U0003", "a dialog needs an application of the GUI: run the script with ikizama-gui");
    }

    if (data.id != 0) {
        return;
    }

    DialogRequest request = data.request;

    if (!request.isMessage()) {
        request.location = data.folder;

        if (request.kind == DialogRequest::Kind::SaveFile && !data.fileName.empty()) {
            const char last = request.location.empty() ? '/' : request.location.back();
            request.location += (last == '/' || last == '\\' ? "" : "/") + data.fileName;
        }
    }

    // About the last window opened: the one in front.
    for (const WindowState& window : thread->windows()) {
        if (!window.isPopup()) {
            request.window = window.id;
        }
    }

    // Held until it is answered (the program may drop it).
    module.holdAnimation(&data, embed::Value::fromConstant(*module.vm(), data.self.get(), data.klass->type()));
    const std::weak_ptr<ScriptObject> weak = data.shared_from_this();
    data.id = thread->showDialog(std::move(request), [&module, weak](const DialogAnswer& given) {
        if (const auto held = weak.lock(); held != nullptr) {
            answer(module, static_cast<DialogData&>(*held), given);
            module.releaseAnimation(held.get());
        }
    });
    data.propertyChanged(DialogData::openedKey);
}

void addHandlerTo(NativeClass& klass,
                  const char* name,
                  const Type& type,
                  std::vector<std::unique_ptr<TracedValue>> DialogData::* handlers,
                  const char* documentation)
{
    klass.method(name,
                 fn({type}, NONE),
                 [handlers](NativeContext& context, Args args) {
                     (dialogOf(args[0]).*handlers).push_back(std::make_unique<TracedValue>(context, args[1]));
                     return none();
                 },
                 {"handler"});
    klass.document(name, documentation);
}

void finish(UiModule& module, const ObjectClass& builder, DialogRequest request, const char* documentation)
{
    NativeClass& klass = builder.native();
    klass.method("open", fn({}, NONE), [&module](NativeContext&, Args args) {
        show(module, dialogOf(args[0]));
        return none();
    });
    klass.document("open", "Shows it (nothing while it is shown); the application goes on, a handler gets the answer.");
    auto properties = builder.constructorProperties();
    std::vector<Type> types;
    std::vector<NativeParameter> names;

    for (const auto& property : properties) {
        types.push_back(optional(property.type));
        names.emplace_back(property.name, Variant());
    }

    klass.constructor(
        std::move(types),
        [&klass, request = std::move(request), properties = std::move(properties)](NativeContext& context, Args args) {
            auto data = std::make_shared<DialogData>();
            data->request = request;
            data->klass = &klass;
            const Constant instance = context.makeInstance(klass, std::shared_ptr<ScriptObject>(data));
            data->self.set(context, instance);

            for (std::size_t index = 0; index < properties.size(); ++index) {
                if (!isNone(args[index])) {
                    const std::array<Constant, 2> pair{instance, args[index]};
                    properties[index].set(context, pair);
                }
            }

            return instance;
        },
        std::move(names));
    klass.document("init", documentation);
    klass.trace([](const void* object, core::common::Tracer& tracer) {
        const auto& data = static_cast<const DialogData&>(*static_cast<const ScriptObject*>(object));

        for (const auto* handlers : {&data.answered, &data.rejected}) {
            for (const auto& handler : *handlers) {
                tracer(*handler);
            }
        }

        tracer(data.filters);
        data.reactions.trace(tracer);
    });
}

void addCommon(ObjectClass& builder)
{
    builder.property<DialogData>(
        "title",
        &DialogData::titleKey,
        STRING,
        [](NativeContext& context, DialogData& data) { return context.makeString(RawString(data.request.title)); },
        [](NativeContext&, DialogData& data, const Constant& value) {
            assign(data, DialogData::titleKey, data.request.title, std::string(asString(value)));
        },
        "The title of its window (some systems show none).");
    builder.property<DialogData>(
        "opened",
        &DialogData::openedKey,
        BOOL,
        [](NativeContext&, DialogData& data) { return boolean(data.id != 0); },
        nullptr,
        "It is shown, and waits for the user.");
}

std::vector<std::string> strings(const Constant& value)
{
    std::vector<std::string> result;

    for (const Constant& item : asList(value)) {
        result.emplace_back(asString(item));
    }

    return result;
}

Constant stringList(NativeContext& context, const std::vector<std::string>& texts)
{
    std::vector<Constant> items;

    for (const std::string& text : texts) {
        items.push_back(context.makeString(RawString(text)));
    }

    return context.makeList(std::move(items));
}

} // namespace

void addDialogs(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    classes.fileDialogMode = &ui.addEnum("FileDialogMode", {"Open", "OpenMultiple", "Save", "Folder"});
    ui.document("FileDialogMode",
                "What a `ui::FileDialog` chooses: a file or several that exist, a file to write, a folder.");
    classes.messageLevel = &ui.addEnum("MessageLevel", {"Info", "Warning", "Error"});
    ui.document("MessageLevel", "How serious a message is: its icon.");

    auto& files = ui.addClass("FileDialog");
    classes.fileDialog = &files;
    ObjectClass file(module, classes, files, nullptr);
    addCommon(file);
    file.property<DialogData>(
            "mode",
            &DialogData::modeKey,
            classes.fileDialogMode->type(),
            [&classes](NativeContext& context, DialogData& data) {
                return context.makeEnum(*classes.fileDialogMode, ikiint64_t(data.request.kind));
            },
            [](NativeContext&, DialogData& data, const Constant& value) {
                assign(data, DialogData::modeKey, data.request.kind, DialogRequest::Kind(asInt(value)));
            },
            "What it chooses: a file to open by default.")
        .property<DialogData>(
            "folder",
            &DialogData::folderKey,
            STRING,
            [](NativeContext& context, DialogData& data) { return context.makeString(RawString(data.folder)); },
            [](NativeContext&, DialogData& data, const Constant& value) {
                assign(data, DialogData::folderKey, data.folder, std::string(asString(value)));
            },
            "Where it starts (empty: where the system decides, usually where it was the last time).")
        .property<DialogData>(
            "fileName",
            &DialogData::fileNameKey,
            STRING,
            [](NativeContext& context, DialogData& data) { return context.makeString(RawString(data.fileName)); },
            [](NativeContext&, DialogData& data, const Constant& value) {
                assign(data, DialogData::fileNameKey, data.fileName, std::string(asString(value)));
            },
            "The name proposed for a file to write.")
        .property<DialogData>(
            "writable",
            &DialogData::writableKey,
            BOOL,
            [](NativeContext&, DialogData& data) { return boolean(data.writable); },
            [](NativeContext&, DialogData& data, const Constant& value) {
                assign(data, DialogData::writableKey, data.writable, asBool(value));
            },
            "The files (or the folder) opened may be written too, not only read: an editor that saves the file it "
            "opened. A file to write (`Save`) always may.")
        .property<DialogData>(
            "filters",
            &DialogData::filtersKey,
            Filters,
            [](NativeContext& context, DialogData& data) {
                return isNone(data.filters.get()) ? context.makeList({}) : data.filters.get();
            },
            [](NativeContext& context, DialogData& data, const Constant& value) {
                std::vector<std::pair<std::string, std::vector<std::string>>> filters;

                for (const Constant& filter : asList(value)) {
                    const auto& parts =
                        static_cast<const core::common::TupleObject*>(filter.p.data.as.ikiObject)->items();
                    std::vector<std::string> extensions = strings(parts[1]);

                    for (std::string& extension : extensions) {
                        // `*.png` and `.png` are `png`.
                        if (extension.starts_with("*.")) {
                            extension.erase(0, 2);
                        }
                        else if (extension.starts_with('.')) {
                            extension.erase(0, 1);
                        }

                        const bool valid =
                            extension == "*" ||
                            (!extension.empty() && std::all_of(extension.begin(), extension.end(), [](unsigned char c) {
                                return std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.';
                            }));
                        if (!valid) {
                            invalidArgument(
                                "\"" + extension +
                                "\" is not an extension of a file: letters and digits, or `*` for any file");
                        }
                    }

                    filters.emplace_back(asString(parts[0]), std::move(extensions));
                }

                data.filters.set(context, value);
                assign(data, DialogData::filtersKey, data.request.filters, std::move(filters));
            },
            "The kinds of files to choose among, each a name and its extensions: `[(\"Images\", [\"png\", \"jpg\"]), "
            "(\"All files\", [\"*\"])]`. Empty: any file.");
    addHandlerTo(files,
                 "onAccepted",
                 FilesHandler,
                 &DialogData::answered,
                 "The user chose: the paths of the files (one, but with `OpenMultiple`), or of the folder.");
    addHandlerTo(files, "onRejected", fn({}, NONE), &DialogData::rejected, "The user closed it without choosing.");
    finish(module, file, {}, "A dialog of files, not shown yet: `open()` shows it.");
    files.document(
        {},
        "The dialog of the system to choose files or a folder. In the tests it is not shown: "
        "`ui::test::answerDialog()` answers it. The program may read the files chosen (and what is in a folder) "
        "without `--allow-read`, and write the one of `Save` (or the ones opened, when `writable`) without "
        "`--allow-write`: the user gave them.");

    auto& messages = ui.addClass("MessageDialog");
    classes.messageDialog = &messages;
    ObjectClass message(module, classes, messages, nullptr);
    addCommon(message);
    message
        .property<DialogData>(
            "text",
            &DialogData::textKey,
            STRING,
            [](NativeContext& context, DialogData& data) { return context.makeString(RawString(data.request.text)); },
            [](NativeContext&, DialogData& data, const Constant& value) {
                assign(data, DialogData::textKey, data.request.text, std::string(asString(value)));
            },
            "What it says.")
        .property<DialogData>(
            "level",
            &DialogData::levelKey,
            classes.messageLevel->type(),
            [&classes](NativeContext& context, DialogData& data) {
                return context.makeEnum(*classes.messageLevel, ikiint64_t(data.request.level));
            },
            [](NativeContext&, DialogData& data, const Constant& value) {
                assign(data, DialogData::levelKey, data.request.level, MessageLevel(asInt(value)));
            },
            "How serious it is: its icon.")
        .property<DialogData>(
            "buttons",
            &DialogData::buttonsKey,
            Type::list(STRING),
            [](NativeContext& context, DialogData& data) { return stringList(context, data.request.buttons); },
            [](NativeContext&, DialogData& data, const Constant& value) {
                auto buttons = strings(value);

                if (buttons.empty()) {
                    invalidArgument("a message has at least a button");
                }

                assign(data, DialogData::buttonsKey, data.request.buttons, std::move(buttons));
            },
            "Its buttons (`[\"OK\"]` by default): Return presses the first, Escape the last.");
    addHandlerTo(messages,
                 "onAnswered",
                 ButtonHandler,
                 &DialogData::answered,
                 "The user pressed a button: its text, empty when the message was closed without one.");
    DialogRequest request;
    request.kind = DialogRequest::Kind::Message;
    request.buttons = {"OK"};
    finish(module, message, std::move(request), "A message, not shown yet: `open()` shows it.");
    messages.document({},
                      "A message in a window of the system, for what goes wrong before (or without) the windows of the "
                      "application; `controls::MessageBox` is the one in the window, in the theme. In the tests "
                      "`ui::test::answerDialog()` answers it.");
}

} // namespace ikizama::gui::module
