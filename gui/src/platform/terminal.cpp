#include "platform/terminal.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace ikizama::gui::platform {

bool hasTerminal()
{
#ifdef _WIN32
    const HANDLE error = GetStdHandle(STD_ERROR_HANDLE);

    if (error != nullptr && error != INVALID_HANDLE_VALUE && GetFileType(error) != FILE_TYPE_CHAR &&
        GetFileType(error) != FILE_TYPE_UNKNOWN) {
        // Redirected to a file or a pipe: someone reads it.
        return true;
    }

    DWORD processes[2] = {};
    return GetConsoleWindow() != nullptr && GetConsoleProcessList(processes, 2) > 1;
#else
    return isatty(STDERR_FILENO) != 0 || isatty(STDIN_FILENO) != 0;
#endif
}

} // namespace ikizama::gui::platform
