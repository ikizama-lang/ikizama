// U20: `ui::appearance()`: how the application looks (window/appearance.h), for the theme of the controls, the settings
// of an application and the tests.
#include "module/classes.h"
#include "window/appearance.h"

#include <utility>

namespace ikizama::gui::module {

namespace {

Appearance& appearanceOf(const Constant& value)
{
    return *hostData<Appearance>(value);
}

// The enums are those of C++, in the same order.
template <typename E>
std::optional<E> enumOf(const NativeEnum& enumeration, const Constant& value)
{
    const auto index = asInt(value);
    return index >= 0 && index < std::int64_t(enumeration.members.size()) ? std::optional(E(index)) : std::nullopt;
}

} // namespace

std::pair<const Observable*, const PropertyKey*> appearanceKey(const Constant& value, const std::string& name)
{
    const auto* instance = core::common::hostInstanceOf(value);

    if (instance != nullptr && instance->klass()->qualifiedName() == "ui::Appearance") {
        for (const PropertyKey* key : {&Appearance::schemeKey,
                                       &Appearance::darkKey,
                                       &Appearance::highContrastKey,
                                       &Appearance::accentKey,
                                       &Appearance::densityKey,
                                       &Appearance::motionKey,
                                       &Appearance::reducedMotionKey,
                                       &Appearance::textScaleKey}) {
            if (key->name == name) {
                return {&appearanceOf(value), key};
            }
        }
    }

    return {nullptr, nullptr};
}

void addAppearance(NativeModule& ui, UiModule& module, UiModule::Classes& classes)
{
    classes.colorScheme = &ui.addEnum("ColorScheme", {"System", "Light", "Dark"});
    ui.document("ColorScheme", "The colors of the application: light, dark, or as the system asks.");
    classes.density = &ui.addEnum("Density", {"Compact", "Normal", "Touch"});
    ui.document("Density", "How large the controls are and how close together (`Touch`: for the fingers).");
    // U15.
    const NativeEnum& motion = ui.addEnum("MotionPreference", {"System", "Full", "Reduced"});
    ui.document("MotionPreference",
                "How much the application moves: its animations as they are (`Full`), ended at once (`Reduced`), or "
                "as the system asks.");

    auto& appearance = ui.addClass("Appearance");
    classes.appearance = &appearance;
    const auto read = [&module](const PropertyKey& key, auto get) {
        return [&module, &key, get](NativeContext& context, Args args) {
            const Appearance& data = appearanceOf(args[0]);
            track(module, data, key);
            return get(context, data);
        };
    };
    appearance
        .property(
            "scheme",
            classes.colorScheme->type(),
            read(Appearance::schemeKey,
                 [&classes](NativeContext& context, const Appearance& data) {
                     return context.makeEnum(*classes.colorScheme, ikiint64_t(data.options().scheme));
                 }),
            [&classes](NativeContext&, Args args) {
                if (const auto scheme = enumOf<ColorScheme>(*classes.colorScheme, args[1])) {
                    appearanceOf(args[0]).setScheme(*scheme);
                }

                return none();
            },
            "The color scheme chosen (`System` by default).")
        .property(
            "dark",
            BOOL,
            read(Appearance::darkKey, [](NativeContext&, const Appearance& data) { return boolean(data.isDark()); }),
            {},
            "The application is dark: its `scheme` is, or the system is and the application follows it.")
        .property(
            "highContrast",
            BOOL,
            read(Appearance::highContrastKey,
                 [](NativeContext&, const Appearance& data) { return boolean(data.highContrast()); }),
            [](NativeContext&, Args args) {
                appearanceOf(args[0]).setHighContrast(asBool(args[1]));
                return none();
            },
            "Stronger borders and texts: as the system asks (U28: its setting of more contrast), until the program or "
            "the user writes it.")
        .property(
            "textScale",
            REAL,
            read(Appearance::textScaleKey,
                 [](NativeContext&, const Appearance& data) { return real(data.textScale()); }),
            [](NativeContext&, Args args) {
                appearanceOf(args[0]).setTextScale(float(asReal(args[1])));
                return none();
            },
            "How much larger the texts are than the theme makes them: the scale of the system (its setting of larger "
            "texts), until the program or the user writes it; 0 goes back to the system's. The theme multiplies its "
            "sizes by it.")
        .property(
            "accent",
            optional(classes.color->type()),
            read(Appearance::accentKey,
                 [&classes](NativeContext& context, const Appearance& data) {
                     const auto& accent = data.options().accent;
                     return accent ? makeColor(context, classes, *accent) : none();
                 }),
            [](NativeContext&, Args args) {
                appearanceOf(args[0]).setAccent(isNone(args[1]) ? std::nullopt : std::optional(colorOf(args[1])));
                return none();
            },
            "The accent color chosen, none for the one of the theme.")
        .property(
            "density",
            classes.density->type(),
            read(Appearance::densityKey,
                 [&classes](NativeContext& context, const Appearance& data) {
                     return context.makeEnum(*classes.density, ikiint64_t(data.options().density));
                 }),
            [&classes](NativeContext&, Args args) {
                if (const auto density = enumOf<Density>(*classes.density, args[1])) {
                    appearanceOf(args[0]).setDensity(*density);
                }

                return none();
            },
            "How large the controls are (`Normal` by default).")
        .property(
            "motion",
            motion.type(),
            read(Appearance::motionKey,
                 [&motion](NativeContext& context, const Appearance& data) {
                     return context.makeEnum(motion, ikiint64_t(data.options().motion));
                 }),
            [&motion](NativeContext&, Args args) {
                if (const auto chosen = enumOf<MotionPreference>(motion, args[1])) {
                    appearanceOf(args[0]).setMotion(*chosen);
                }

                return none();
            },
            "The motion chosen (`System` by default).")
        .property(
            "reducedMotion",
            BOOL,
            read(Appearance::reducedMotionKey,
                 [](NativeContext&, const Appearance& data) { return boolean(data.reducedMotion()); }),
            {},
            "The animations end at once (their properties take the values of their end, `onFinished` runs; one that "
            "loops forever stays at its start) and the behaviors write at once: the `motion` chosen is `Reduced`, or "
            "it is `System` and the system asks for less motion.");
    for (const char* name :
         {"scheme", "dark", "highContrast", "accent", "density", "motion", "reducedMotion", "textScale"}) {
        appearance.tracking(name, PropertyTracking::Followed);
    }

    appearance.document(
        {},
        "How the application looks, as its user and the system want it; given by `ui::appearance()`. The "
        "theme of the controls follows it, a binding that reads it too.");
    ui.add("appearance", fn({}, appearance.type()), [&module, &appearance](NativeContext& context, Args) {
        // It lives as long as the application, longer than the program.
        return context.makeInstance(appearance,
                                    std::shared_ptr<Appearance>(std::shared_ptr<void>(), &module.appearance()));
    });
    ui.document(
        "appearance",
        "How the application looks, the same object for the whole application: light or dark, the accent color, "
        "the density. `ui::appearance().scheme = ui::ColorScheme::Dark;`");
}

} // namespace ikizama::gui::module
