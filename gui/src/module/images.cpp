// U05: ui::Image, ui::Icon, ui::Path and ui::Layer (items/imageitem.h, items/pathitem.h, items/layeritem.h,
// docs/images.md) and their enums. A source is the path of a resource (its editor is "file"): the compiler makes a
// literal relative to the folder of the program, and the module reads it from there (UiModule::resolveResource()).
#include "items/imageitem.h"
#include "items/layeritem.h"
#include "items/pathitem.h"

#include "module/itemclass.h"
#include "render/icons.h"

#include <algorithm>
#include <string>

namespace ikizama::gui::module {

namespace {

// The source of an image item, relative to the folder of the program.
template <typename T>
ItemClass& addSource(ItemClass& builder, UiModule& module, const char* documentation)
{
    return builder.text<T>(
        "source",
        &ImageSourceProperties::source,
        [](const T& item) { return item.source(); },
        [&module](T& item, std::string source) {
            std::string path = module.resolveResource(source);
            item.setSource(std::move(source), std::move(path));
        },
        {"Image", Variant(RawString()), std::nullopt, std::nullopt, std::nullopt, "file"},
        documentation);
}

template <typename T>
void addStatus(ItemClass& builder, UiModule::Classes& classes)
{
    const NativeEnum& status = *classes.imageStatus;
    builder.property<T>(
        "status",
        &ImageSourceProperties::status,
        status.type(),
        [&status](NativeContext& context, T& item) { return context.makeEnum(status, ikiint64_t(item.status())); },
        nullptr,
        {},
        "`Loading` while the file is decoded, `Ready`, or `Error` (the reason is in the log of the application, U0009).");
    builder.flag<T>(
        "asynchronous",
        &ImageSourceProperties::asynchronous,
        [](const T& item) { return item.asynchronous(); },
        [](T& item, bool value) { item.setAsynchronous(value); },
        {"Image", Variant(ikibool_t{true})},
        "Decoded on a thread of its own while the window goes on (the default); false: before the source is set. "
        "Headless (the tests) the images are always ready at once.");
}

} // namespace

void addImages(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item)
{
    classes.fillMode = &ui.addEnum("FillMode", {"Stretch", "Fit", "Fill", "Center", "Tile", "NinePatch"});
    ui.document("FillMode",
                "How an image fills its item: `Stretch` to its size, `Fit` as large as it fits with its proportions, "
                "`Fill` covering it (cut), `Center` at its own size, `Tile` repeated, `NinePatch` with its corners at "
                "their size (`slice`).");
    classes.imageStatus = &ui.addEnum("ImageStatus", {"Null", "Loading", "Ready", "Error"});
    ui.document("ImageStatus",
                "Where the image of a `ui::Image` or a `ui::Icon` is: none, loading, ready, or an error.");
    classes.fillRule = &ui.addEnum("FillRule", {"NonZero", "EvenOdd"});
    ui.document("FillRule", "Which parts of a path that crosses itself are inside it (SVG's fill-rule).");
    classes.joinStyle = &ui.addEnum("JoinStyle", {"Miter", "Round", "Bevel"});
    ui.document("JoinStyle", "How the segments of a stroke meet: sharp, rounded or cut.");
    classes.capStyle = &ui.addEnum("CapStyle", {"Butt", "Round", "Square"});
    ui.document("CapStyle", "How a stroke ends: flat at its end, rounded, or square beyond it.");

    ui.add("icons", fn({}, Type::list(STRING)), [](NativeContext& context, Args) {
        std::vector<Constant> names;

        for (const EmbeddedIcon& icon : embeddedIcons()) {
            names.push_back(context.makeString(RawString(icon.name)));
        }

        return context.makeList(std::move(names));
    });
    ui.pure("icons");
    ui.document("icons",
                "The names of the built-in icons, sorted (the source of a `ui::Icon`, the `icon` of a `Button`): a "
                "subset of Lucide.");

    // ui::Image.
    auto& imageClass = ui.addClass("Image");
    classes.image = &imageClass;
    classes.itemClasses["Image"] = &imageClass;
    imageClass.base(item.native());
    ItemClass image(ui, module, classes, imageClass, &item);
    addSource<ImageItem>(image,
                         module,
                         "The file of the image: PNG, JPEG, WebP or SVG (sharp at every scale). A relative path is "
                         "relative to the file where it is written.");
    addStatus<ImageItem>(image, classes);
    image
        .choice<ImageItem, FillMode>(
            "fillMode",
            &ImageProperties::fillMode,
            *classes.fillMode,
            [](const ImageItem& i) { return i.fillMode(); },
            [](ImageItem& i, FillMode v) { i.setFillMode(v); },
            {"Image", Variant(ikiint64_t(FillMode::Stretch))},
            "How the image fills the item (`Stretch`).")
        .flag<ImageItem>(
            "smooth",
            &ImageProperties::smooth,
            [](const ImageItem& i) { return i.smooth(); },
            [](ImageItem& i, bool v) { i.setSmooth(v); },
            {"Image", Variant(ikibool_t{true})},
            "Filtered when scaled; false: the nearest pixel (pixel art).")
        .color<ImageItem>(
            "color",
            &ImageProperties::color,
            classes,
            [](const ImageItem& i) { return i.color(); },
            [](ImageItem& i, const Color& c) { i.setColor(c); },
            {"Image", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "Multiplies its pixels: white (the default) shows them as they are; its alpha is an opacity.")
        .real<ImageItem>(
            "radius",
            &ImageProperties::radius,
            [](const ImageItem& i) { return i.radius(); },
            [](ImageItem& i, float v) { i.setRadius(v); },
            {"Image", Variant(ikireal64_t{0}), 0.0},
            "The radius of its corners, antialiased (a round avatar: half its size).")
        .real<ImageItem>(
            "slice",
            &ImageProperties::slices,
            [](const ImageItem& i) { return i.slices().left; },
            [](ImageItem& i, float v) { i.setSlices(BorderWidths::all(std::max(v, 0.0f))); },
            {"Image", Variant(ikireal64_t{0}), 0.0},
            "`NinePatch`: the size of the corners of the image (its pixels), drawn at their size; the edges and the "
            "middle stretch.");
    imageClass.document(
        {},
        "An image from a file, fitted into the item by `fillMode`; its implicit size is the size of the "
        "image (pixels, or the units of an SVG).");
    addConstructor<ImageItem>(module, classes, image, "An image.");

    // ui::Icon.
    auto& iconClass = ui.addClass("Icon");
    classes.icon = &iconClass;
    classes.itemClasses["Icon"] = &iconClass;
    iconClass.base(item.native());
    ItemClass icon(ui, module, classes, iconClass, &item);
    addSource<IconItem>(
        icon,
        module,
        "A built-in icon by its name (`\"save\"`, `\"search\"`: the icons of Lucide, docs/images.md), or "
        "the file of an SVG drawn in one color.");
    addStatus<IconItem>(icon, classes);
    icon.color<IconItem>(
        "color",
        &IconProperties::color,
        classes,
        [](const IconItem& i) { return i.color(); },
        [](IconItem& i, const Color& c) { i.setColor(c); },
        {"Image", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
        "The color it is painted with (black by default).");
    iconClass.document({},
                       "A monochrome icon painted with `color`, fitted into the item; 24 × 24 by default (the built-in "
                       "icons are drawn on a grid of 24).");
    addConstructor<IconItem>(module, classes, icon, "An icon.");

    // ui::Path.
    auto& pathClass = ui.addClass("Path");
    classes.path = &pathClass;
    classes.itemClasses["Path"] = &pathClass;
    pathClass.base(item.native());
    ItemClass path(ui, module, classes, pathClass, &item);
    path.text<PathItem>(
            "data",
            &PathProperties::data,
            [](const PathItem& p) { return p.data(); },
            [](PathItem& p, std::string v) {
                p.setData(std::move(v));

                if (!p.dataError().empty()) {
                    invalidArgument("the data of a ui::Path: " + p.dataError() + " (SVG path data: \"M 0 0 L 10 10\")");
                }
            },
            {"Path", Variant(RawString())},
            "The shape as SVG path data, in the units of the item: `M x y` moves, `L` `H` `V` draw lines, `C` `S` `Q` "
            "`T` curves, `A` arcs, `Z` closes (lowercase: relative).")
        .color<PathItem>(
            "fill",
            &PathProperties::fill,
            classes,
            [](const PathItem& p) { return p.fill(); },
            [](PathItem& p, const Color& c) { p.setFill(c); },
            {"Path", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The color of its inside (transparent by default: not filled).")
        .choice<PathItem, FillRule>(
            "fillRule",
            &PathProperties::fillRule,
            *classes.fillRule,
            [](const PathItem& p) { return p.fillRule(); },
            [](PathItem& p, FillRule v) { p.setFillRule(v); },
            {"Path", Variant(ikiint64_t(FillRule::NonZero))},
            "Which parts of a shape that crosses itself are inside it.")
        .color<PathItem>(
            "stroke",
            &PathProperties::stroke,
            classes,
            [](const PathItem& p) { return p.stroke(); },
            [](PathItem& p, const Color& c) { p.setStroke(c); },
            {"Path", std::nullopt, std::nullopt, std::nullopt, std::nullopt, "color"},
            "The color of its line (black by default; transparent: none).")
        .real<PathItem>(
            "strokeWidth",
            &PathProperties::strokeWidth,
            [](const PathItem& p) { return p.strokeStyle().width; },
            [](PathItem& p, float v) { p.setStrokeWidth(v); },
            {"Path", Variant(ikireal64_t{1}), 0.0},
            "The width of its line, across the path (0: none).")
        .choice<PathItem, JoinStyle>(
            "joinStyle",
            &PathProperties::joinStyle,
            *classes.joinStyle,
            [](const PathItem& p) { return p.strokeStyle().join; },
            [](PathItem& p, JoinStyle v) { p.setJoinStyle(v); },
            {"Path", Variant(ikiint64_t(JoinStyle::Miter))},
            "How the segments of the line meet.")
        .choice<PathItem, CapStyle>(
            "capStyle",
            &PathProperties::capStyle,
            *classes.capStyle,
            [](const PathItem& p) { return p.strokeStyle().cap; },
            [](PathItem& p, CapStyle v) { p.setCapStyle(v); },
            {"Path", Variant(ikiint64_t(CapStyle::Butt))},
            "How the line ends.")
        .real<PathItem>(
            "miterLimit",
            &PathProperties::miterLimit,
            [](const PathItem& p) { return p.strokeStyle().miterLimit; },
            [](PathItem& p, float v) { p.setMiterLimit(v); },
            {"Path", Variant(ikireal64_t{4}), 1.0},
            "How far a sharp join may go (in widths of the line) before it is cut.")
        .property<PathItem>(
            "dashes",
            &PathProperties::dashes,
            Type::list(REAL),
            [](NativeContext& context, PathItem& p) {
                std::vector<Constant> dashes;

                for (const float dash : p.strokeStyle().dashes) {
                    dashes.push_back(real(double(dash)));
                }

                return context.makeList(std::move(dashes));
            },
            [](NativeContext&, PathItem& p, const Constant& value) {
                std::vector<float> dashes;

                for (const Constant& dash : asList(value)) {
                    dashes.push_back(asFinite(dash, "a dash"));
                }

                p.setDashes(std::move(dashes));
            },
            {"Path"},
            "The lengths of the dashes and of the gaps of the line, alternated (`[6.0, 4.0]`); empty: a solid line.")
        .real<PathItem>(
            "dashOffset",
            &PathProperties::dashOffset,
            [](const PathItem& p) { return p.strokeStyle().dashOffset; },
            [](PathItem& p, float v) { p.setDashOffset(v); },
            {"Path", Variant(ikireal64_t{0})},
            "Where the dashes start along the line (animated: marching ants).");
    pathClass.document({},
                       "A shape drawn from SVG path data, filled and stroked; its implicit size reaches what it draws. "
                       "The pointer is on it only inside its fill or on its line.");
    addConstructor<PathItem>(module, classes, path, "A path.");

    // ui::Layer.
    auto& layerClass = ui.addClass("Layer");
    classes.layer = &layerClass;
    classes.itemClasses["Layer"] = &layerClass;
    layerClass.base(item.native());
    ItemClass layer(ui, module, classes, layerClass, &item);
    const Meta effect{"Effects", Variant(ikireal64_t{1}), 0.0};
    layer
        .real<LayerItem>(
            "radius",
            &LayerProperties::radius,
            [](const LayerItem& l) { return l.radius(); },
            [](LayerItem& l, float v) { l.setRadius(v); },
            {"Effects", Variant(ikireal64_t{0}), 0.0},
            "The radius of its corners: what is in it is cut there, antialiased.")
        .real<LayerItem>(
            "blur",
            &LayerProperties::blur,
            [](const LayerItem& l) { return l.blur(); },
            [](LayerItem& l, float v) { l.setBlur(v); },
            {"Effects", Variant(ikireal64_t{0}), 0.0},
            "A Gaussian blur of what is in it (its standard deviation, as CSS's `blur()`).")
        .property<LayerItem>(
            "shadow",
            &LayerProperties::shadow,
            optional(classes.shadow->type()),
            [&classes](NativeContext& context, LayerItem& l) {
                if (!l.shadow()) {
                    return none();
                }

                return context.makeInstance(*classes.shadow, std::make_shared<ShadowValue>(ShadowValue{*l.shadow()}));
            },
            [](NativeContext&, LayerItem& l, const Constant& value) {
                if (isNone(value)) {
                    l.setShadow(std::nullopt);
                }
                else {
                    l.setShadow(valueOf<ShadowValue>(value).shadow);
                }
            },
            {"Effects"},
            "A shadow of what is in it (the shape of its pixels, not of the item), under it: the color, offset and blur "
            "of the `ui::Shadow`.")
        .real<LayerItem>(
            "saturation",
            &LayerProperties::saturation,
            [](const LayerItem& l) { return l.saturation(); },
            [](LayerItem& l, float v) { l.setSaturation(v); },
            effect,
            "The intensity of the colors: 1 as they are, 0 gray.")
        .real<LayerItem>(
            "contrast",
            &LayerProperties::contrast,
            [](const LayerItem& l) { return l.contrast(); },
            [](LayerItem& l, float v) { l.setContrast(v); },
            effect,
            "1 as they are, 0 all middle gray, above 1 stronger.")
        .real<LayerItem>(
            "brightness",
            &LayerProperties::brightness,
            [](const LayerItem& l) { return l.brightness(); },
            [](LayerItem& l, float v) { l.setBrightness(v); },
            effect,
            "A factor of the colors: 1 as they are, 0 black.")
        .property<LayerItem>(
            "mask",
            &LayerProperties::mask,
            optional(classes.item->type()),
            [&module](NativeContext& context, LayerItem& l) {
                Item* mask = l.mask();
                return mask != nullptr ? module.instanceOf(context, mask->shared_from_this()) : none();
            },
            [](NativeContext&, LayerItem& l, const Constant& value) {
                Item* mask = isNone(value) ? nullptr : UiModule::itemOf(value);
                l.setMask(mask != nullptr ? mask->shared_from_this() : std::shared_ptr<Item>());
            },
            {"Effects"},
            "One of its children whose alpha masks the layer: drawn only as the mask (a gradient fades the layer, a "
            "shape cuts it), visible or not.");
    layerClass.document({},
                        "Its children drawn as one picture, the size of the item (what is outside is cut): its opacity "
                        "is a group's (the children do not show through each other), with rounded corners, a blur, a "
                        "shadow, colors and a mask.");
    addConstructor<LayerItem>(module, classes, layer, "A layer.");
}

} // namespace ikizama::gui::module
