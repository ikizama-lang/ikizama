#include "platform/motion.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
#endif

namespace ikizama::gui::platform {

bool systemReducesMotion()
{
#if defined(_WIN32)
    BOOL animations = TRUE;

    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0) == 0) {
        return false;
    }

    return animations == FALSE;
#elif defined(__APPLE__)
    // [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion], through the runtime of Objective-C.
    Class workspaceClass = objc_getClass("NSWorkspace");

    if (workspaceClass == nullptr) {
        return false;
    }

    using GetObject = id (*)(id, SEL);
    using GetFlag = BOOL (*)(id, SEL);
    id workspace = reinterpret_cast<GetObject>(objc_msgSend)(reinterpret_cast<id>(workspaceClass),
                                                             sel_registerName("sharedWorkspace"));
    SEL reduce = sel_registerName("accessibilityDisplayShouldReduceMotion");

    if (workspace == nullptr || !class_respondsToSelector(object_getClass(workspace), reduce)) {
        return false;
    }

    return reinterpret_cast<GetFlag>(objc_msgSend)(workspace, reduce) != NO;
#else
    return false;
#endif
}

} // namespace ikizama::gui::platform
