#pragma once

// U24: where the dialogs of the system give their answers: on any thread, also after the end of the application.
#include "window/application.h"

#include <cstdint>
#include <mutex>
#include <utility>

namespace ikizama::gui {

struct Application::DialogSink
{
    std::mutex mutex;
    VmThread* thread = nullptr;

    void answer(std::uint64_t id, DialogAnswer answer)
    {
        const std::lock_guard lock(mutex);

        if (thread != nullptr) {
            thread->postDialogAnswer(id, std::move(answer));
        }
    }
};

} // namespace ikizama::gui
