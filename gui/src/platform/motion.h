#pragma once

// U15: whether the system asks for less motion (the setting of accessibility that turns the animations off), read where the
// platform tells it: Windows (SPI_GETCLIENTAREAANIMATION) and macOS (NSWorkspace's
// accessibilityDisplayShouldReduceMotion); false elsewhere (U28: Linux reads it from its settings portal,
// platform/preferences.h).

namespace ikizama::gui::platform {

[[nodiscard]] bool systemReducesMotion();

} // namespace ikizama::gui::platform
