#pragma once

// U02: the messages of an application (ApplicationOptions::log, else the log of SDL), from any thread.
#include "window/options.h"

#include <functional>
#include <string_view>

namespace ikizama::gui {

void logMessage(const std::function<void(LogLevel, std::string_view)>& log, LogLevel level, std::string_view message);

} // namespace ikizama::gui
