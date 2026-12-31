#pragma once

// U28: what the user asked of the system for the accessibility (DU10, docs/accessibility.md), read where the platform tells
// it, at the start: more contrast (Windows SPI_GETHIGHCONTRAST, macOS accessibilityDisplayShouldIncreaseContrast, Linux the
// settings portal: `org.freedesktop.appearance contrast`, or GNOME's `high-contrast`), larger texts (Windows its "Text
// size", the TextScaleFactor of HKCU\Software\Microsoft\Accessibility; Linux GNOME's `text-scaling-factor`; macOS has
// none: 1), less motion (U15's systemReducesMotion(),
// on Linux GNOME's `enable-animations`). Headless none of them is read: the tests are the same everywhere.

namespace ikizama::gui::platform {

struct SystemPreferences
{
    bool highContrast = false;
    float textScale = 1;
    bool reducedMotion = false;
};

[[nodiscard]] SystemPreferences readSystemPreferences();

} // namespace ikizama::gui::platform
