#pragma once

// U20: how the application looks, as its user and its system want it: light or dark, the contrast, the accent color, the
// density. The theme of the controls (gui/lib/theme.ikui) and the items of the applications follow it (`ui::appearance()`,
// docs/controls.md): a change goes through the reactive graph, nothing is made again. One for an application, on the VM
// thread (VmThread::appearance()): the system tells its color scheme through the main thread, the program and the tools
// (`ikizama-gui drive`, the tests, DU15) write the rest.
#include "reactive/observable.h"
#include "render/color.h"

#include <optional>
#include <string>
#include <string_view>

namespace ikizama::gui {

enum class ColorScheme {
    // The one of the system (light when it does not tell).
    System,
    Light,
    Dark,
};

// U15: the motion of the animations: full, reduced (they end at once: the system or the user asks for less motion), or as
// the system says.
enum class MotionPreference {
    System,
    Full,
    Reduced,
};

// U28: the contrast of the colors: as the system asks (more contrast in its settings of accessibility), or chosen.
enum class ContrastPreference {
    System,
    Normal,
    High,
};

// How close together the controls are.
enum class Density {
    Compact,
    Normal,
    // Larger, for the fingers.
    Touch,
};

struct AppearanceOptions
{
    ColorScheme scheme = ColorScheme::System;
    // What the system asks (the main thread sets it, with a window system).
    bool systemDark = false;
    // U28: chosen, or as the system asks (read by the main thread at the start, platform/preferences.h).
    ContrastPreference contrast = ContrastPreference::System;
    bool systemHighContrast = false;
    // U28: how much larger the texts are (1: as the theme makes them); 0 the scale of the system.
    float textScale = 0;
    float systemTextScale = 1;
    // nullopt: the accent of the theme.
    std::optional<Color> accent;
    Density density = Density::Normal;
    // U15.
    MotionPreference motion = MotionPreference::System;
    // What the system asks (read by the main thread at the start, where the platform tells it).
    bool systemReducedMotion = false;

    friend bool operator==(const AppearanceOptions&, const AppearanceOptions&) = default;
};

// Changes the options as a text says, words separated by spaces in any order: `system`, `light` or `dark`; `compact`,
// `normal` or `touch`; a color (`#e11d48`, `teal`) or `default-accent`; `high-contrast` or `normal-contrast` (U28: or
// `system-contrast`); U15: `reduced-motion`, `full-motion` or `system-motion`; U28: `text-scale=1.5` or `system-text-scale`.
// False, with the error, for another word (the options unchanged).
[[nodiscard]] bool readAppearance(std::string_view text, AppearanceOptions& options, std::string& error);
// The options in the same words, with the scheme that the system asks: `dark compact #e11d48`, `system (light) normal`.
[[nodiscard]] std::string appearanceText(const AppearanceOptions& options);

class Appearance final : public Observable
{
public:
    static constexpr PropertyKey schemeKey{"scheme"};
    static constexpr PropertyKey darkKey{"dark"};
    static constexpr PropertyKey highContrastKey{"highContrast"};
    static constexpr PropertyKey accentKey{"accent"};
    static constexpr PropertyKey densityKey{"density"};
    static constexpr PropertyKey motionKey{"motion"};
    static constexpr PropertyKey reducedMotionKey{"reducedMotion"};
    static constexpr PropertyKey textScaleKey{"textScale"};

    Appearance() = default;
    explicit Appearance(AppearanceOptions options) : m_options(options)
    {
    }

    [[nodiscard]] std::string observableName() const override
    {
        return "appearance";
    }

    [[nodiscard]] const AppearanceOptions& options() const
    {
        return m_options;
    }
    // The scheme shown: the one chosen, else the one of the system.
    [[nodiscard]] bool isDark() const
    {
        return m_options.scheme == ColorScheme::Dark ||
               (m_options.scheme == ColorScheme::System && m_options.systemDark);
    }

    // U15: the animations end at once: chosen, or as the system asks.
    [[nodiscard]] bool reducedMotion() const
    {
        return m_options.motion == MotionPreference::Reduced ||
               (m_options.motion == MotionPreference::System && m_options.systemReducedMotion);
    }
    // U28: the colors have more contrast: chosen, or as the system asks.
    [[nodiscard]] bool highContrast() const
    {
        return m_options.contrast == ContrastPreference::High ||
               (m_options.contrast == ContrastPreference::System && m_options.systemHighContrast);
    }
    // U28: the scale of the texts, chosen or the system's.
    [[nodiscard]] float textScale() const
    {
        return m_options.textScale > 0 ? m_options.textScale : m_options.systemTextScale;
    }

    void setScheme(ColorScheme scheme);
    void setMotion(MotionPreference motion);
    void setSystemReducedMotion(bool reduced);
    void setSystemDark(bool dark);
    // Chosen (false: normal, whatever the system asks).
    void setHighContrast(bool high);
    void setContrast(ContrastPreference contrast);
    void setSystemHighContrast(bool high);
    // 0: the one of the system.
    void setTextScale(float scale);
    void setSystemTextScale(float scale);
    void setAccent(const std::optional<Color>& accent);
    void setDensity(Density density);
    // All of them but the scheme of the system.
    void set(const AppearanceOptions& options);

private:
    AppearanceOptions m_options;
};

} // namespace ikizama::gui
