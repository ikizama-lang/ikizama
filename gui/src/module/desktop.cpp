// U27: ui::TrayIcon, ui::Notification and ui::setBadge() (docs/desktop.md): what an application shows of itself outside
// its windows (window/desktop.h).
#include "window/desktop.h"

#include "items/imageitem.h"
#include "items/menu.h"
#include "module/objectclass.h"
#include "render/imageloading.h"
#include "window/vmthread.h"

#include <ikizama/core/common/hostreference.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <system_error>

namespace ikizama::gui::module {

namespace {

using core::common::TracedValue;
using core::common::WeakValue;

// The longest side of the icon given to the system, in pixels.
constexpr int TrayIconSize = 64;

// Straight RGBA from premultiplied.
Image straight(const Image& premultiplied)
{
    Image result = premultiplied;

    for (std::size_t index = 0; index + 3 < result.pixels.size(); index += 4) {
        const std::uint8_t alpha = result.pixels[index + 3];

        for (std::size_t channel = 0; channel < 3; ++channel) {
            result.pixels[index + channel] =
                alpha == 0 ? 0 : std::uint8_t(std::min(255, result.pixels[index + channel] * 255 / alpha));
        }
    }

    return result;
}

// The pixels of the icon of a tray: a file, or a built-in icon painted with the color.
std::shared_ptr<const Image> trayImage(const std::string& source,
                                       const std::string& path,
                                       const Color& color,
                                       std::string& error)
{
    const ImageResult loaded = isIconName(source) ? loadIcon(source) : loadImageFile(path);

    if (!loaded.content) {
        error = loaded.error;
        return nullptr;
    }

    Image pixels;

    if (const auto* bitmap = dynamic_cast<const Bitmap*>(loaded.content.get()); bitmap != nullptr) {
        pixels = straight(bitmap->pixels());
    }
    else {
        const Rect bounds = loaded.content->bounds();
        const float side = std::max(bounds.width, bounds.height);
        const float scale = side > 0 ? float(TrayIconSize) / side : 1.0f;
        const auto raster = loaded.content->rasterize(scale, scale, bounds);

        if (!raster) {
            error = "the image is empty";
            return nullptr;
        }

        pixels = straight(raster->image);
    }

    // The built-in icons are drawn with currentColor (black): painted with the color.
    if (isIconName(source)) {
        const std::array<std::uint8_t, 3> rgb = {std::uint8_t(std::lround(color.red * 255)),
                                                 std::uint8_t(std::lround(color.green * 255)),
                                                 std::uint8_t(std::lround(color.blue * 255))};

        for (std::size_t index = 0; index + 3 < pixels.pixels.size(); index += 4) {
            std::copy(rgb.begin(), rgb.end(), pixels.pixels.begin() + std::ptrdiff_t(index));
            pixels.pixels[index + 3] = std::uint8_t(std::lround(pixels.pixels[index + 3] * color.alpha));
        }
    }

    return std::make_shared<const Image>(std::move(pixels));
}

struct TrayIconData final : ScriptObject
{
    static constexpr PropertyKey iconKey{"icon"};
    static constexpr PropertyKey colorKey{"color"};
    static constexpr PropertyKey toolTipKey{"toolTip"};
    static constexpr PropertyKey visibleKey{"visible"};
    static constexpr PropertyKey menuKey{"menu"};
    static constexpr PropertyKey shownKey{"shown"};

    std::string observableName() const override
    {
        return toolTip.empty() ? "tray icon" : "tray icon \"" + toolTip + "\"";
    }

    ~TrayIconData() override
    {
        if (id != 0 && thread != nullptr) {
            thread->removeTray(id);
        }
    }

    UiModule* module = nullptr;
    VmThread* thread = nullptr;
    // Made: what the constructor gives it is set.
    bool ready = false;
    std::string source;
    std::optional<Color> color;
    std::string toolTip;
    bool visible = true;
    std::shared_ptr<MenuPopup> menu;
    TracedValue menuValue;
    // Shown by the system.
    TrayId id = 0;
    // The entries of the menu as the system shows them, and the items of their ids (id - 1).
    std::vector<SystemMenuEntry> entries;
    std::vector<std::weak_ptr<MenuEntry>> items;
    // Follows the menu.
    Effect effect;
    // The pixels of the icon, made again when the source or the color change.
    std::shared_ptr<const Image> image;
    std::string imageFor;
    WeakValue self;
    const NativeClass* klass = nullptr;

    // The color of a built-in icon: the one given, else the text of the system's scheme.
    [[nodiscard]] Color iconColor() const
    {
        if (color) {
            return *color;
        }

        const bool dark = thread != nullptr && thread->appearance().options().systemDark;
        return dark ? Color::rgb(0xffffff) : Color::rgb(0x000000);
    }
};

TrayIconData& trayOf(const Constant& value)
{
    return static_cast<TrayIconData&>(*hostData<ScriptObject>(value));
}

// What the system shows of a menu, read through the graph: the effect that calls it runs again when it changes.
void readEntries(UiModule& module,
                 const Item& container,
                 TrayIconData& data,
                 std::vector<SystemMenuEntry>& into,
                 std::vector<std::shared_ptr<MenuEntry>>& found);

void readMenu(UiModule& module,
              const MenuPopup& menu,
              TrayIconData& data,
              std::vector<SystemMenuEntry>& into,
              std::vector<std::shared_ptr<MenuEntry>>& found)
{
    readEntries(module, menu.content(), data, into, found);

    // Never a separator first, last, nor two in a row.
    std::vector<SystemMenuEntry> cleaned;

    for (SystemMenuEntry& entry : into) {
        if (entry.kind == SystemMenuEntry::Kind::Separator &&
            (cleaned.empty() || cleaned.back().kind == SystemMenuEntry::Kind::Separator)) {
            continue;
        }

        cleaned.push_back(std::move(entry));
    }

    if (!cleaned.empty() && cleaned.back().kind == SystemMenuEntry::Kind::Separator) {
        cleaned.pop_back();
    }

    into = std::move(cleaned);
}

void readEntries(UiModule& module,
                 const Item& container,
                 TrayIconData& data,
                 std::vector<SystemMenuEntry>& into,
                 std::vector<std::shared_ptr<MenuEntry>>& found)
{
    track(module, container, ItemProperties::children);

    for (const auto& child : container.children()) {
        track(module, *child, ItemProperties::visible);

        if (!child->isVisible()) {
            continue;
        }

        if (dynamic_cast<MenuSeparatorItem*>(child.get()) != nullptr) {
            into.push_back({SystemMenuEntry::Kind::Separator, 0, {}, {}, true, false, false, {}});
            continue;
        }

        auto* entry = dynamic_cast<MenuEntry*>(child.get());

        if (entry == nullptr) {
            if (dynamic_cast<PopupBase*>(child.get()) == nullptr) {
                readEntries(module, *child, data, into, found);
            }

            continue;
        }

        for (const PropertyKey* key : std::initializer_list<const PropertyKey*>{&MenuProperties::text,
                                                                                &MenuProperties::checkable,
                                                                                &MenuProperties::checked,
                                                                                &ItemProperties::enabled,
                                                                                &ItemProperties::children}) {
            track(module, *entry, *key);
        }

        SystemMenuEntry line;
        line.text = entry->mnemonic().text;
        line.enabled = entry->isEnabled();
        line.checkable = entry->isCheckable();
        line.checked = entry->isChecked();

        if (const MenuPopup* submenu = entry->submenu(); submenu != nullptr) {
            line.kind = SystemMenuEntry::Kind::Menu;
            readMenu(module, *submenu, data, line.entries, found);
        }
        else {
            found.push_back(std::static_pointer_cast<MenuEntry>(entry->shared_from_this()));
            line.id = found.size();
        }

        into.push_back(std::move(line));
    }
}

// Tells the system what the tray shows now (or that it is gone).
void push(TrayIconData& data)
{
    VmThread* thread = data.thread;

    if (thread == nullptr || !data.ready) {
        return;
    }

    if (!data.visible) {
        if (data.id != 0) {
            thread->removeTray(std::exchange(data.id, 0));
            data.propertyChanged(TrayIconData::shownKey);
        }

        return;
    }

    const std::string path = data.module->resolveResource(data.source);
    const Color color = data.iconColor();
    const std::string imageFor = data.source.empty() ? std::string() : path + "|" + colorText(color);

    if (imageFor != data.imageFor) {
        data.imageFor = imageFor;
        data.image = nullptr;

        if (!data.source.empty()) {
            std::string error;
            data.image = trayImage(data.source, path, color, error);

            if (!data.image) {
                data.module->reportGuiError("U0009", "the icon of the tray cannot be read: " + error);
            }
        }
    }

    TrayData shown;
    shown.icon = data.image;
    shown.iconSource = data.source;
    shown.toolTip = data.toolTip;
    shown.menu = data.entries;
    const std::weak_ptr<ScriptObject> weak = data.shared_from_this();
    const bool fresh = data.id == 0;
    data.id = thread->setTray(data.id, std::move(shown), [weak](std::uint64_t entry) {
        const auto held = weak.lock();

        if (held == nullptr) {
            return;
        }

        auto& tray = static_cast<TrayIconData&>(*held);

        if (entry == 0 || entry > tray.items.size()) {
            return;
        }

        if (const auto item = tray.items[entry - 1].lock(); item != nullptr) {
            (void)item->trigger();
        }
    });

    if (fresh) {
        data.propertyChanged(TrayIconData::shownKey);
    }
}

// The effect that follows the menu (none without one).
void followMenu(TrayIconData& data)
{
    data.effect.reset();
    data.entries.clear();
    data.items.clear();

    if (data.menu == nullptr) {
        push(data);
        return;
    }

    const std::weak_ptr<ScriptObject> weak = data.shared_from_this();
    UiModule& module = *data.module;
    data.effect = module.graph().effect(
        [weak, &module] {
            const auto held = weak.lock();

            if (held == nullptr) {
                return;
            }

            auto& tray = static_cast<TrayIconData&>(*held);
            std::vector<SystemMenuEntry> entries;
            std::vector<std::shared_ptr<MenuEntry>> found;

            if (tray.menu != nullptr) {
                readMenu(module, *tray.menu, tray, entries, found);
            }

            tray.entries = std::move(entries);
            tray.items.assign(found.begin(), found.end());
            push(tray);
        },
        &data,
        &TrayIconData::menuKey);
}

struct NotificationData final : ScriptObject
{
    static constexpr PropertyKey titleKey{"title"};
    static constexpr PropertyKey bodyKey{"body"};
    static constexpr PropertyKey iconKey{"icon"};
    static constexpr PropertyKey actionsKey{"actions"};
    static constexpr PropertyKey shownKey{"shown"};

    std::string observableName() const override
    {
        return "notification \"" + request.title + "\"";
    }

    NotificationRequest request;
    // The id of the one shown, 0: none.
    std::uint64_t id = 0;
    WeakValue self;
    const NativeClass* klass = nullptr;
    std::vector<std::unique_ptr<TracedValue>> clicked;
    std::vector<std::unique_ptr<TracedValue>> action;
    std::vector<std::unique_ptr<TracedValue>> closed;
};

NotificationData& notificationOf(const Constant& value)
{
    return static_cast<NotificationData&>(*hostData<ScriptObject>(value));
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

const Type ActionHandler = fn({STRING}, NONE);

void answered(UiModule& module, NotificationData& data, const NotificationAnswer& answer)
{
    data.id = 0;
    data.propertyChanged(NotificationData::shownKey);

    if (module.vm() == nullptr) {
        return;
    }

    switch (answer.kind) {
        case NotificationAnswer::Kind::Clicked:
            callAll(module, data.clicked, fn({}, NONE), {});
            break;
        case NotificationAnswer::Kind::Action: {
            const bool known = answer.action >= 0 && std::size_t(answer.action) < data.request.actions.size();
            callAll(module,
                    data.action,
                    ActionHandler,
                    {embed::Value(known ? data.request.actions[std::size_t(answer.action)] : std::string())});
            break;
        }
        case NotificationAnswer::Kind::Failed:
            module.reportGuiError(
                "U0018", "the system did not show the notification \"" + data.request.title + "\": " + answer.error);
            callAll(module, data.closed, fn({}, NONE), {});
            break;
        case NotificationAnswer::Kind::Closed:
            callAll(module, data.closed, fn({}, NONE), {});
            break;
    }
}

void show(UiModule& module, NotificationData& data)
{
    VmThread* thread = module.thread();

    if (thread == nullptr) {
        throw NativeError("U0003", "a notification needs an application of the GUI: run the script with ikizama-gui");
    }

    // Shown again: the one before goes (without an answer).
    if (data.id != 0) {
        thread->closeNotification(std::exchange(data.id, 0));
        module.releaseAnimation(&data);
    }

    // Read through the graph: a binding of a property that waits is evaluated first (`body: $"{done} done";` right after
    // `done += 1`).
    for (const PropertyKey* key : {&NotificationData::titleKey,
                                   &NotificationData::bodyKey,
                                   &NotificationData::iconKey,
                                   &NotificationData::actionsKey}) {
        track(module, data, *key);
    }

    NotificationRequest request = data.request;

    if (!request.icon.empty()) {
        const std::string resolved = module.resolveResource(request.icon);
        std::error_code error;
        const auto path =
            std::filesystem::absolute(std::filesystem::path(std::u8string(resolved.begin(), resolved.end())), error);
        const auto text = path.u8string();
        request.icon = error ? resolved : std::string(text.begin(), text.end());
    }

    // Held until it is answered (the program may drop it).
    module.holdAnimation(&data, embed::Value::fromConstant(*module.vm(), data.self.get(), data.klass->type()));
    const std::weak_ptr<ScriptObject> weak = data.shared_from_this();
    data.id = thread->showNotification(std::move(request), [&module, weak](const NotificationAnswer& answer) {
        if (const auto held = weak.lock(); held != nullptr) {
            answered(module, static_cast<NotificationData&>(*held), answer);
            module.releaseAnimation(held.get());
        }
    });
    data.propertyChanged(NotificationData::shownKey);
}

template <typename Data>
void addHandlerTo(NativeClass& klass,
                  const char* name,
                  const Type& type,
                  std::vector<std::unique_ptr<TracedValue>> Data::* handlers,
                  const char* documentation)
{
    klass.method(name,
                 fn({type}, NONE),
                 [handlers](NativeContext& context, Args args) {
                     (static_cast<Data&>(*hostData<ScriptObject>(args[0])).*handlers)
                         .push_back(std::make_unique<TracedValue>(context, args[1]));
                     return none();
                 },
                 {"handler"});
    klass.document(name, documentation);
}

// The constructor of a class of objects: its writable properties by name.
// made: before the properties are set; done: after.
template <typename Data>
void addConstructor(const ObjectClass& builder,
                    std::function<void(Data&)> made,
                    std::function<void(Data&)> done,
                    const char* documentation)
{
    NativeClass& klass = builder.native();
    auto properties = builder.constructorProperties();
    std::vector<Type> types;
    std::vector<NativeParameter> names;

    for (const auto& property : properties) {
        types.push_back(optional(property.type));
        names.emplace_back(property.name, Variant());
    }

    klass.constructor(
        std::move(types),
        [&klass, made = std::move(made), done = std::move(done), properties = std::move(properties)](
            NativeContext& context, Args args) {
            auto data = std::make_shared<Data>();
            data->klass = &klass;
            const Constant instance = context.makeInstance(klass, std::shared_ptr<ScriptObject>(data));
            data->self.set(context, instance);
            made(*data);

            for (std::size_t index = 0; index < properties.size(); ++index) {
                if (!isNone(args[index])) {
                    const std::array<Constant, 2> pair{instance, args[index]};
                    properties[index].set(context, pair);
                }
            }

            done(*data);
            return instance;
        },
        std::move(names));
    klass.document("init", documentation);
}

std::vector<std::string> strings(const Constant& value)
{
    std::vector<std::string> result;

    for (const Constant& item : asList(value)) {
        result.emplace_back(asString(item));
    }

    return result;
}

void addTrayIcon(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    auto& klass = ui.addClass("TrayIcon");
    classes.trayIcon = &klass;
    ObjectClass builder(module, classes, klass, nullptr);
    const Type menuType = optional(classes.menu->type());
    builder
        .property<TrayIconData>(
            "icon",
            &TrayIconData::iconKey,
            STRING,
            [](NativeContext& context, TrayIconData& data) { return context.makeString(RawString(data.source)); },
            [](NativeContext&, TrayIconData& data, const Constant& value) {
                if (std::string source(asString(value)); source != data.source) {
                    data.source = std::move(source);
                    data.propertyChanged(TrayIconData::iconKey);
                    push(data);
                }
            },
            "An image file (PNG, SVG, ...) relative to the program, or the name of a built-in icon (`ui::icons()`); "
            "empty: the system's own.")
        .property<TrayIconData>(
            "color",
            &TrayIconData::colorKey,
            optional(classes.color->type()),
            [&classes](NativeContext& context, TrayIconData& data) {
                return data.color ? makeColor(context, classes, *data.color) : none();
            },
            [](NativeContext&, TrayIconData& data, const Constant& value) {
                std::optional<Color> color;

                if (!isNone(value)) {
                    color = colorOf(value);
                }

                if (color != data.color) {
                    data.color = color;
                    data.propertyChanged(TrayIconData::colorKey);
                    push(data);
                }
            },
            "The color of a built-in icon; none: white when the system is dark, else black.")
        .property<TrayIconData>(
            "toolTip",
            &TrayIconData::toolTipKey,
            STRING,
            [](NativeContext& context, TrayIconData& data) { return context.makeString(RawString(data.toolTip)); },
            [](NativeContext&, TrayIconData& data, const Constant& value) {
                if (std::string text(asString(value)); text != data.toolTip) {
                    data.toolTip = std::move(text);
                    data.propertyChanged(TrayIconData::toolTipKey);
                    push(data);
                }
            },
            "The text shown when the pointer rests on it (where the system shows one): the name of the application.")
        .property<TrayIconData>(
            "visible",
            &TrayIconData::visibleKey,
            BOOL,
            [](NativeContext&, TrayIconData& data) { return boolean(data.visible); },
            [](NativeContext&, TrayIconData& data, const Constant& value) {
                if (asBool(value) != data.visible) {
                    data.visible = asBool(value);
                    data.propertyChanged(TrayIconData::visibleKey);
                    push(data);
                }
            },
            "It is in the tray (true by default).")
        .property<TrayIconData>(
            "menu",
            &TrayIconData::menuKey,
            menuType,
            [](NativeContext&, TrayIconData& data) { return data.menuValue.get(); },
            [](NativeContext& context, TrayIconData& data, const Constant& value) {
                std::shared_ptr<MenuPopup> menu;

                if (!isNone(value)) {
                    auto* item = dynamic_cast<MenuPopup*>(UiModule::itemOf(value));

                    if (item == nullptr) {
                        invalidArgument("the menu of a tray icon is a ui::Menu");
                    }

                    menu = std::static_pointer_cast<MenuPopup>(item->shared_from_this());
                }

                if (menu != data.menu) {
                    data.menu = std::move(menu);
                    data.menuValue.set(context, value);
                    data.propertyChanged(TrayIconData::menuKey);
                    followMenu(data);
                }
            },
            "What a click on it opens: its entries (`ui::MenuItem`, `ui::MenuSeparator`, submenus), shown by the "
            "system. A `Menu` written in a tray icon is its menu.")
        .property<TrayIconData>(
            "shown",
            &TrayIconData::shownKey,
            BOOL,
            [](NativeContext&, TrayIconData& data) { return boolean(data.id != 0); },
            nullptr,
            "The system shows it (headless and in the tests: kept by the application, `ui::test::tray()`).");
    klass.children(classes.menu->qualifiedName());
    addConstructor<TrayIconData>(
        builder,
        [&module](TrayIconData& data) {
            data.module = &module;
            data.thread = module.thread();

            if (data.thread == nullptr) {
                throw NativeError("U0003",
                                  "a tray icon needs an application of the GUI: run the script with ikizama-gui");
            }
        },
        // Shown at once, with what the constructor gave it.
        [](TrayIconData& data) {
            data.ready = true;
            push(data);
        },
        "Shows an icon in the tray of the system.");
    klass.method("remove", fn({}, NONE), [](NativeContext&, Args args) {
        TrayIconData& data = trayOf(args[0]);
        data.visible = false;
        data.propertyChanged(TrayIconData::visibleKey);
        push(data);
        return none();
    });
    klass.document("remove", "Takes it out of the tray (as `visible = false`).");
    klass.trace([](const void* object, core::common::Tracer& tracer) {
        const auto& data = static_cast<const TrayIconData&>(*static_cast<const ScriptObject*>(object));
        tracer(data.menuValue);
        data.reactions.trace(tracer);
    });
    klass.document(
        {},
        "An icon of the application in the tray of the system (the area of notification of the taskbar, the right of "
        "the bar of the menus of macOS), with a menu: the application can live there without windows (it does not "
        "quit when its last window closes while a tray icon is shown). Alive while the program holds it, or the item "
        "around it in a component. A click on it opens its menu (the system decides; there is no other click). In "
        "the tests nothing is shown: `ui::test::tray()` describes it, `ui::test::chooseInTray()` chooses in its menu.");
}

void addNotification(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    auto& klass = ui.addClass("Notification");
    classes.notification = &klass;
    ObjectClass builder(module, classes, klass, nullptr);
    builder
        .property<NotificationData>(
            "title",
            &NotificationData::titleKey,
            STRING,
            [](NativeContext& context, NotificationData& data) {
                return context.makeString(RawString(data.request.title));
            },
            [](NativeContext&, NotificationData& data, const Constant& value) {
                data.request.title = asString(value);
                data.propertyChanged(NotificationData::titleKey);
            },
            "Its first line, in bold.")
        .property<NotificationData>(
            "body",
            &NotificationData::bodyKey,
            STRING,
            [](NativeContext& context, NotificationData& data) {
                return context.makeString(RawString(data.request.body));
            },
            [](NativeContext&, NotificationData& data, const Constant& value) {
                data.request.body = asString(value);
                data.propertyChanged(NotificationData::bodyKey);
            },
            "What it says, under the title.")
        .property<NotificationData>(
            "icon",
            &NotificationData::iconKey,
            STRING,
            [](NativeContext& context, NotificationData& data) {
                return context.makeString(RawString(data.request.icon));
            },
            [](NativeContext&, NotificationData& data, const Constant& value) {
                data.request.icon = asString(value);
                data.propertyChanged(NotificationData::iconKey);
            },
            "An image file (PNG) shown with it, relative to the program; empty: the icon of the application.")
        .property<NotificationData>(
            "actions",
            &NotificationData::actionsKey,
            Type::list(STRING),
            [](NativeContext& context, NotificationData& data) {
                std::vector<Constant> items;

                for (const std::string& action : data.request.actions) {
                    items.push_back(context.makeString(RawString(action)));
                }

                return context.makeList(std::move(items));
            },
            [](NativeContext&, NotificationData& data, const Constant& value) {
                data.request.actions = strings(value);
                data.propertyChanged(NotificationData::actionsKey);
            },
            "Its buttons (`[\"Open\", \"Later\"]`), where the system shows them: a click on one calls `onAction`.")
        .property<NotificationData>(
            "shown",
            &NotificationData::shownKey,
            BOOL,
            [](NativeContext&, NotificationData& data) { return boolean(data.id != 0); },
            nullptr,
            "Shown and not answered yet.");
    klass.method("show", fn({}, NONE), [&module](NativeContext&, Args args) {
        show(module, notificationOf(args[0]));
        return none();
    });
    klass.document("show",
                   "Shows it (again: the one shown before goes); the application goes on, a handler gets what the user "
                   "does with it.");
    klass.method("close", fn({}, NONE), [&module](NativeContext&, Args args) {
        NotificationData& data = notificationOf(args[0]);

        if (data.id != 0 && module.thread() != nullptr) {
            module.thread()->closeNotification(std::exchange(data.id, 0));
            data.propertyChanged(NotificationData::shownKey);
            module.releaseAnimation(&data);
        }

        return none();
    });
    klass.document("close", "Takes it back from the screen and the list of the system; no handler runs.");
    addHandlerTo<NotificationData>(
        klass, "onClicked", fn({}, NONE), &NotificationData::clicked, "The user clicked it (not one of its buttons).");
    addHandlerTo<NotificationData>(
        klass, "onAction", ActionHandler, &NotificationData::action, "The user clicked one of its buttons: its text.");
    addHandlerTo<NotificationData>(
        klass,
        "onClosed",
        fn({}, NONE),
        &NotificationData::closed,
        "It went without a click: dismissed by the user, expired, or not shown at all (U0018, or a system without "
        "notifications).");
    klass.staticFunction("supported", fn({}, BOOL), [&module](NativeContext&, Args) {
        return boolean(module.thread() != nullptr && module.thread()->notificationsSupported());
    });
    klass.document("supported",
                   "The system can show notifications for the application: Linux with a session bus, Windows, macOS "
                   "inside an application bundle (`ikizama-gui bundle`); always in the tests. Elsewhere a notification "
                   "shown is closed at once.");
    addConstructor<NotificationData>(
        builder,
        [](NotificationData&) {},
        [](NotificationData&) {},
        "A notification, not shown yet: `show()` shows it.");
    klass.trace([](const void* object, core::common::Tracer& tracer) {
        const auto& data = static_cast<const NotificationData&>(*static_cast<const ScriptObject*>(object));

        for (const auto* handlers : {&data.clicked, &data.action, &data.closed}) {
            for (const auto& handler : *handlers) {
                tracer(*handler);
            }
        }

        data.reactions.trace(tracer);
    });
    klass.document({},
                   "A notification of the system: a title, a text, buttons, shown by the system out of the windows and "
                   "kept in its list. Exactly one handler runs for each `show()`: `onClicked`, `onAction` or "
                   "`onClosed`. In the tests nothing is shown: `ui::test::notifications()` lists them, "
                   "`ui::test::clickNotification()` answers.");
}

} // namespace

bool addTrayMenu(UiModule& module, NativeContext& context, const Constant& parent, const Constant& child)
{
    const auto* instance = core::common::hostInstanceOf(parent);

    if (instance == nullptr || module.classes().trayIcon == nullptr ||
        !instance->klass()->isOrDerivesFrom(module.classes().trayIcon->qualifiedName())) {
        return false;
    }

    auto* menu = dynamic_cast<MenuPopup*>(UiModule::itemOf(child));

    if (menu == nullptr) {
        invalidArgument("a tray icon takes a ui::Menu, its menu");
    }

    TrayIconData& data = trayOf(parent);
    data.menu = std::static_pointer_cast<MenuPopup>(menu->shared_from_this());
    data.menuValue.set(context, child);
    data.propertyChanged(TrayIconData::menuKey);
    followMenu(data);
    return true;
}

void addDesktop(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    addTrayIcon(ui, module, classes);
    addNotification(ui, module, classes);
    ui.add("setBadge", fn({INT}, NONE), [&module](NativeContext&, Args args) {
        if (module.thread() == nullptr) {
            throw NativeError("U0003",
                              "ui::setBadge() needs an application of the GUI: run the script with ikizama-gui");
        }

        module.thread()->setBadge(int(std::clamp<std::int64_t>(asInt(args[0]), 0, 1'000'000)));
        return none();
    });
    ui.document("setBadge",
                "The number on the icon of the application in the taskbar or the dock (unread messages, tasks); 0 "
                "takes it away. Linux: the docks that follow the Unity launcher API (KDE, Dash to Dock).");
}

} // namespace ikizama::gui::module
