#include "window/log.h"

#include <SDL3/SDL_log.h>

#include <string>

namespace ikizama::gui {

void logMessage(const std::function<void(LogLevel, std::string_view)>& log, LogLevel level, std::string_view message)
{
    if (log) {
        log(level, message);
        return;
    }

    const std::string text(message);

    switch (level) {
        case LogLevel::Info:
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "%s", text.c_str());
            break;
        case LogLevel::Warning:
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s", text.c_str());
            break;
        case LogLevel::Error:
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", text.c_str());
            break;
    }
}

} // namespace ikizama::gui
