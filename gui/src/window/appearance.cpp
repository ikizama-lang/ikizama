#include "window/appearance.h"

#include "items/treedump.h"
#include "render/colormath.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace ikizama::gui {

bool readAppearance(std::string_view text, AppearanceOptions& options, std::string& error)
{
    AppearanceOptions result = options;
    std::size_t index = 0;

    while (true) {
        while (index < text.size() && std::isspace(static_cast<unsigned char>(text[index])) != 0) {
            ++index;
        }

        if (index == text.size()) {
            break;
        }

        const std::size_t start = index;

        while (index < text.size() && std::isspace(static_cast<unsigned char>(text[index])) == 0) {
            ++index;
        }

        const std::string_view word = text.substr(start, index - start);

        if (word == "system") {
            result.scheme = ColorScheme::System;
        }
        else if (word == "light") {
            result.scheme = ColorScheme::Light;
        }
        else if (word == "dark") {
            result.scheme = ColorScheme::Dark;
        }
        else if (word == "compact") {
            result.density = Density::Compact;
        }
        else if (word == "normal") {
            result.density = Density::Normal;
        }
        else if (word == "touch") {
            result.density = Density::Touch;
        }
        else if (word == "high-contrast") {
            result.contrast = ContrastPreference::High;
        }
        else if (word == "normal-contrast") {
            result.contrast = ContrastPreference::Normal;
        }
        else if (word == "system-contrast") {
            result.contrast = ContrastPreference::System;
        }
        else if (word == "system-text-scale") {
            result.textScale = 0;
        }
        else if (word.starts_with("text-scale=")) {
            const std::string number(word.substr(11));
            char* end = nullptr;
            const float scale = std::strtof(number.c_str(), &end);

            if (number.empty() || end != number.c_str() + number.size() || !(scale >= 0.5f && scale <= 4.0f)) {
                error = "`" + std::string(word) +
                        "`: the scale of the texts is a number from 0.5 to 4, as `text-scale=1.5`";
                return false;
            }

            result.textScale = scale;
        }
        else if (word == "reduced-motion") {
            result.motion = MotionPreference::Reduced;
        }
        else if (word == "full-motion") {
            result.motion = MotionPreference::Full;
        }
        else if (word == "system-motion") {
            result.motion = MotionPreference::System;
        }
        else if (word == "default-accent") {
            result.accent.reset();
        }
        else if (const auto color = parseColor(word)) {
            result.accent = *color;
        }
        else {
            error = "`" + std::string(word) +
                    "` is not an appearance: `system`, `light` or `dark`, `compact`, `normal` or `touch`, a color or "
                    "`default-accent`, `high-contrast`, `normal-contrast` or `system-contrast`, `reduced-motion`, "
                    "`full-motion` or `system-motion`, `text-scale=1.5` or `system-text-scale`";
            return false;
        }
    }

    options = result;
    return true;
}

std::string appearanceText(const AppearanceOptions& options)
{
    std::string text = options.scheme == ColorScheme::System ? (options.systemDark ? "system (dark)" : "system (light)")
                       : options.scheme == ColorScheme::Light ? "light"
                                                              : "dark";
    text += options.density == Density::Compact  ? " compact"
            : options.density == Density::Normal ? " normal"
                                                 : " touch";
    if (options.accent) {
        text += " " + formatColor(*options.accent);
    }

    if (options.contrast == ContrastPreference::High) {
        text += " high-contrast";
    }
    else if (options.contrast == ContrastPreference::System && options.systemHighContrast) {
        text += " system-contrast (high)";
    }

    if (options.motion == MotionPreference::Reduced) {
        text += " reduced-motion";
    }
    else if (options.motion == MotionPreference::Full) {
        text += " full-motion";
    }
    else if (options.systemReducedMotion) {
        text += " system-motion (reduced)";
    }

    // U28.
    if (options.textScale > 0) {
        text += " text-scale=" + formatNumber(options.textScale);
    }
    else if (options.systemTextScale != 1) {
        text += " system-text-scale (" + formatNumber(options.systemTextScale) + ")";
    }

    return text;
}

void Appearance::setScheme(ColorScheme scheme)
{
    const bool before = isDark();

    if (assignProperty(schemeKey, m_options.scheme, scheme) && isDark() != before) {
        propertyChanged(darkKey);
    }
}

void Appearance::setSystemDark(bool dark)
{
    const bool before = isDark();
    m_options.systemDark = dark;

    if (isDark() != before) {
        propertyChanged(darkKey);
    }
}

void Appearance::setMotion(MotionPreference motion)
{
    const bool before = reducedMotion();

    if (assignProperty(motionKey, m_options.motion, motion) && reducedMotion() != before) {
        propertyChanged(reducedMotionKey);
    }
}

void Appearance::setSystemReducedMotion(bool reduced)
{
    const bool before = reducedMotion();
    m_options.systemReducedMotion = reduced;

    if (reducedMotion() != before) {
        propertyChanged(reducedMotionKey);
    }
}

void Appearance::setHighContrast(bool high)
{
    setContrast(high ? ContrastPreference::High : ContrastPreference::Normal);
}

void Appearance::setContrast(ContrastPreference contrast)
{
    const bool before = highContrast();
    propertyWritten(highContrastKey);
    m_options.contrast = contrast;

    if (highContrast() != before) {
        propertyChanged(highContrastKey);
    }
}

void Appearance::setSystemHighContrast(bool high)
{
    const bool before = highContrast();
    m_options.systemHighContrast = high;

    if (highContrast() != before) {
        propertyChanged(highContrastKey);
    }
}

void Appearance::setTextScale(float scale)
{
    const float before = textScale();
    propertyWritten(textScaleKey);
    m_options.textScale = std::max(scale, 0.0f);

    if (textScale() != before) {
        propertyChanged(textScaleKey);
    }
}

void Appearance::setSystemTextScale(float scale)
{
    const float before = textScale();
    m_options.systemTextScale = scale > 0 ? scale : 1;

    if (textScale() != before) {
        propertyChanged(textScaleKey);
    }
}

void Appearance::setAccent(const std::optional<Color>& accent)
{
    assignProperty(accentKey, m_options.accent, accent);
}

void Appearance::setDensity(Density density)
{
    assignProperty(densityKey, m_options.density, density);
}

void Appearance::set(const AppearanceOptions& options)
{
    setScheme(options.scheme);
    setContrast(options.contrast);
    setTextScale(options.textScale);
    setAccent(options.accent);
    setDensity(options.density);
    setMotion(options.motion);
}

} // namespace ikizama::gui
