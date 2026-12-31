// U26: data in several formats and the clipboards (docs/dragdrop.md): `ui::MimeData` (a value: text, HTML, files, an
// image, formats of the program) and `ui::clipboard()` (what it holds, followed by the bindings; written at once, read in
// a later event: the clipboard of the system belongs to the main thread).
#include "items/scenehost.h"
#include "module/classes.h"

#include <utility>

namespace ikizama::gui::module {

namespace {

const Type BYTES{VariableType::Bytes};

struct MimeDataValue
{
    MimeData data;
};

struct ClipboardHandle
{
    ClipboardKind kind = ClipboardKind::Clipboard;
};

std::vector<std::string> stringsOf(const Constant& list)
{
    std::vector<std::string> strings;

    if (!isNone(list)) {
        for (const Constant& item : asList(list)) {
            strings.emplace_back(asString(item));
        }
    }

    return strings;
}

Constant stringList(NativeContext& context, const std::vector<std::string>& strings)
{
    std::vector<Constant> items;
    items.reserve(strings.size());

    for (const std::string& text : strings) {
        items.push_back(context.makeString(RawString(text)));
    }

    return context.makeList(std::move(items));
}

std::string checkedFormat(const Constant& value)
{
    std::string format(asString(value));

    if (!MimeData::isValidFormat(format)) {
        invalidArgument("a format of the data is a MIME type, such as `text/plain` or `application/x-card`, not `" +
                        format + "`");
    }

    return format;
}

Constant optionalString(NativeContext& context, const std::optional<std::string>& text)
{
    return text ? context.makeString(RawString(*text)) : none();
}

} // namespace

Constant makeMimeData(NativeContext& context, const UiModule::Classes& classes, MimeData data)
{
    return context.makeInstance(*classes.mimeData, std::make_shared<MimeDataValue>(MimeDataValue{std::move(data)}));
}

const MimeData& mimeDataOf(const Constant& value)
{
    return valueOf<MimeDataValue>(value).data;
}

void addData(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    auto& data = ui.addClass("MimeData");
    classes.mimeData = &data;
    const Type listOfStrings = Type::list(STRING);
    data.constructor(
            {optional(STRING), optional(STRING), optional(listOfStrings), optional(listOfStrings), optional(BYTES)},
            [&classes](NativeContext& context, Args args) {
                MimeData value;

                if (!isNone(args[0])) {
                    value.setText(std::string(asString(args[0])));
                }

                if (!isNone(args[1])) {
                    value.setHtml(std::string(asString(args[1])));
                }

                std::vector<std::string> uris;

                for (const std::string& path : stringsOf(args[2])) {
                    uris.push_back(MimeData::fileUri(path));
                }

                for (std::string& uri : stringsOf(args[3])) {
                    uris.push_back(std::move(uri));
                }

                if (!uris.empty()) {
                    value.setUris(uris);
                }

                if (!isNone(args[4])) {
                    value.set(formats::Png, std::string(asString(args[4])));
                }

                return makeMimeData(context, classes, std::move(value));
            },
            {NativeParameter("text", Variant()),
             NativeParameter("html", Variant()),
             NativeParameter("files", Variant()),
             NativeParameter("uris", Variant()),
             NativeParameter("image", Variant())})
        .property(
            "text",
            optional(STRING),
            [](NativeContext& context, Args args) { return optionalString(context, mimeDataOf(args[0]).text()); },
            {},
            "The text (`text/plain`), none when there is none.")
        .property(
            "html",
            optional(STRING),
            [](NativeContext& context, Args args) { return optionalString(context, mimeDataOf(args[0]).html()); },
            {},
            "The HTML (`text/html`), none when there is none.")
        .property(
            "files",
            listOfStrings,
            [](NativeContext& context, Args args) { return stringList(context, mimeDataOf(args[0]).files()); },
            {},
            "The paths of the files (the `file://` links of `text/uri-list`).")
        .property(
            "uris",
            listOfStrings,
            [](NativeContext& context, Args args) { return stringList(context, mimeDataOf(args[0]).uris()); },
            {},
            "The links of `text/uri-list`, as they are written (`file:///home/me/a%20b.txt`, `https://...`).")
        .property(
            "image",
            optional(BYTES),
            [](NativeContext& context, Args args) {
                const std::string* png = mimeDataOf(args[0]).png();
                return png != nullptr ? context.makeBytes(RawString(*png)) : none();
            },
            {},
            "The image, the bytes of a PNG file (`image/png`), none when there is none.")
        .property(
            "formats",
            listOfStrings,
            [](NativeContext& context, Args args) { return stringList(context, mimeDataOf(args[0]).formats()); },
            {},
            "The formats, the best first (the text is `text/plain;charset=utf-8`).")
        .property(
            "empty",
            BOOL,
            [](NativeContext&, Args args) { return boolean(mimeDataOf(args[0]).empty()); },
            {},
            "It has no format.")
        .method("has",
                fn({STRING}, BOOL),
                [](NativeContext&, Args args) { return boolean(mimeDataOf(args[0]).has(asString(args[1]))); },
                {"format"})
        .method("get",
                fn({STRING}, optional(BYTES)),
                [](NativeContext& context, Args args) {
                    const std::string* bytes = mimeDataOf(args[0]).get(asString(args[1]));
                    return bytes != nullptr ? context.makeBytes(RawString(*bytes)) : none();
                },
                {"format"})
        .method("getText",
                fn({STRING}, optional(STRING)),
                [](NativeContext& context, Args args) {
                    const std::string* bytes = mimeDataOf(args[0]).get(asString(args[1]));
                    return bytes != nullptr ? context.makeString(RawString(*bytes)) : none();
                },
                {"format"})
        .method("with",
                fn({STRING, BYTES}, data.type()),
                [&classes](NativeContext& context, Args args) {
                    MimeData value = mimeDataOf(args[0]);
                    value.set(checkedFormat(args[1]), std::string(asString(args[2])));
                    return makeMimeData(context, classes, std::move(value));
                },
                {"format", "data"})
        .method("withText",
                fn({STRING, STRING}, data.type()),
                [&classes](NativeContext& context, Args args) {
                    MimeData value = mimeDataOf(args[0]);
                    value.set(checkedFormat(args[1]), std::string(asString(args[2])));
                    return makeMimeData(context, classes, std::move(value));
                },
                {"format", "text"})
        .method("without",
                fn({STRING}, data.type()),
                [&classes](NativeContext& context, Args args) {
                    MimeData value = mimeDataOf(args[0]);
                    value.remove(asString(args[1]));
                    return makeMimeData(context, classes, std::move(value));
                },
                {"format"})
        .method("equals",
                fn({data.type()}, BOOL),
                [](NativeContext&, Args args) { return boolean(mimeDataOf(args[0]) == mimeDataOf(args[1])); })
        .method("toString", fn({}, STRING), [](NativeContext& context, Args args) {
            std::string text = "MimeData(";
            bool first = true;

            for (const std::string& format : mimeDataOf(args[0]).formats()) {
                text += (first ? "" : ", ") + format;
                first = false;
            }

            return context.makeString(RawString(text + ")"));
        });
    data.implements(TypeConstraint::Equatable).implements(TypeConstraint::Printable);
    data.immutable();
    data.document({},
                  "Data in several formats, named by their MIME types, the best first: what a clipboard holds, what a "
                  "drag carries. A value: `with()` gives another one. `ui::MimeData(text: \"Hello\", html: "
                  "\"<b>Hello</b>\")`, `.withText(\"application/x-card\", json::stringify(card.toJson()))`.");
    data.document("init",
                  "The text, the HTML, the paths of files and other links (both in `text/uri-list`), a PNG image; "
                  "the formats left out are not there.");
    data.document("has", "It has the format (any name of the text finds the text).");
    data.document("get", "The bytes of the format, none when there are none.");
    data.document("getText", "The bytes of the format as a text (UTF-8), none when there are none.");
    data.document("with", "The same data with the bytes for the format (replaced, or added after the others).");
    data.document("withText", "The same data with the text for the format, in UTF-8.");
    data.document("without", "The same data without the format.");

    // ui::Clipboard.
    auto& clipboard = ui.addClass("Clipboard");
    classes.clipboard = &clipboard;
    const auto kindOf = [](const Constant& value) {
        return hostData<ClipboardHandle>(value)->kind;
    };
    const auto stateOf = [&module, kindOf](const Constant& value) -> ClipboardState& {
        return module.host().clipboardState(kindOf(value));
    };
    const Type read = fn({data.type()}, NONE);
    const Type readText = fn({STRING}, NONE);
    clipboard
        .property(
            "formats",
            listOfStrings,
            [&module, stateOf](NativeContext& context, Args args) {
                const ClipboardState& state = stateOf(args[0]);
                track(module, state, ClipboardState::formatsKey);
                return stringList(context, state.formats());
            },
            {},
            "The formats it holds, the best first, as the system tells (also when another application changes it).")
        .property(
            "hasText",
            BOOL,
            [&module, stateOf](NativeContext&, Args args) {
                const ClipboardState& state = stateOf(args[0]);
                track(module, state, ClipboardState::formatsKey);
                return boolean(state.hasFormat(formats::Text));
            },
            {},
            "It holds a text (a button that pastes is enabled by it).")
        .method("has",
                fn({STRING}, BOOL),
                [&module, stateOf](NativeContext&, Args args) {
                    const ClipboardState& state = stateOf(args[0]);
                    track(module, state, ClipboardState::formatsKey);
                    return boolean(state.hasFormat(asString(args[1])));
                },
                {"format"})
        .method("setText",
                fn({STRING}, NONE),
                [&module, kindOf](NativeContext&, Args args) {
                    module.host().setClipboardText(kindOf(args[0]), std::string(asString(args[1])));
                    return none();
                },
                {"text"})
        .method("setData",
                fn({data.type()}, NONE),
                [&module, kindOf](NativeContext&, Args args) {
                    module.host().setClipboardData(kindOf(args[0]), mimeDataOf(args[1]));
                    return none();
                },
                {"data"})
        .method("clear",
                fn({}, NONE),
                [&module, kindOf](NativeContext&, Args args) {
                    module.host().setClipboardData(kindOf(args[0]), {});
                    return none();
                })
        .method(
            "read",
            fn({read, optional(listOfStrings)}, NONE),
            [&module, &classes, kindOf, read](NativeContext&, Args args) {
                if (module.vm() == nullptr) {
                    return none();
                }

                // Held until the answer comes.
                auto function = std::make_shared<embed::Value>(embed::Value::fromConstant(*module.vm(), args[1], read));
                module.host().requestClipboardData(
                    kindOf(args[0]), stringsOf(args[2]), [&module, &classes, function, read](const MimeData& answer) {
                        if (module.vm() == nullptr) {
                            return;
                        }

                        NativeContext& context = module.vm()->machine();
                        const Constant value = makeMimeData(context, classes, answer);
                        module.call(*function,
                                    {embed::Value::fromConstant(*module.vm(), value, classes.mimeData->type())});
                    });
                return none();
            },
            {NativeParameter("function"), NativeParameter("formats", Variant())})
        .method("readText",
                fn({readText}, NONE),
                [&module, kindOf, readText](NativeContext&, Args args) {
                    if (module.vm() == nullptr) {
                        return none();
                    }

                    auto function =
                        std::make_shared<embed::Value>(embed::Value::fromConstant(*module.vm(), args[1], readText));
                    module.host().requestClipboardText(kindOf(args[0]), [&module, function](const std::string& text) {
                        if (module.vm() != nullptr) {
                            module.call(*function, {embed::Value(text)});
                        }
                    });
                    return none();
                },
                {"function"});
    for (const char* name : {"formats", "hasText"}) {
        clipboard.tracking(name, PropertyTracking::Followed);
    }

    clipboard.document({},
                       "A clipboard of the system: `ui::clipboard()`, or `ui::clipboard(primary: true)` for the text "
                       "selected last that the middle button pastes (X11, Wayland). What it holds is followed by the "
                       "bindings; it is written at once and read in a later event, as the system answers. In the tests "
                       "and headless it is in memory.");
    clipboard.document("has", "It holds the format (any name of the text finds the text).");
    clipboard.document("setText", "It holds the text, and nothing else (an empty text: nothing).");
    clipboard.document("setData", "It holds the data, in all its formats (the primary selection only the text).");
    clipboard.document("clear", "It holds nothing.");
    clipboard.document(
        "read",
        "Calls the function with the data of the formats asked for that it holds (none asked: all of "
        "them): at once when it is in memory (the tests, headless), else when the system answers, in a later "
        "event.");
    clipboard.document("readText", "Calls the function with the text it holds (empty when none), as `read()`.");

    ui.add("clipboard",
           fn({BOOL}, clipboard.type()),
           [&clipboard](NativeContext& context, Args args) {
               return context.makeInstance(clipboard,
                                           std::make_shared<ClipboardHandle>(ClipboardHandle{
                                               asBool(args[0]) ? ClipboardKind::Primary : ClipboardKind::Clipboard}));
           },
           {NativeParameter("primary", Variant(ikibool_t(false)))});
    ui.document("clipboard",
                "The clipboard of the system (`primary`: the primary selection of X11 and Wayland, the text "
                "selected last). `ui::clipboard().setText(\"Hello\")`, `ui::clipboard().readText((text) => ...)`.");
}

} // namespace ikizama::gui::module
