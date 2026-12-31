// What a program shows outside its windows: the dialogs of the system, the tray, the notifications, the badge.
#include "window/vmthread.h"

#include "platform/desktop.h"
#include "window/log.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace ikizama::gui {

// U24: the dialogs of the system.

std::uint64_t VmThread::showDialog(DialogRequest request, std::function<void(const DialogAnswer&)> function)
{
    const std::uint64_t id = m_nextDialog++;
    tellWindows();
    m_dialogs.push_back({id, std::move(request), std::move(function)});
    const PendingDialog& dialog = m_dialogs.back();

    if (!m_options.headless) {
        m_commands.push(commands::ShowDialog{id, std::make_shared<const DialogRequest>(dialog.request)});
    }
    else if (!m_nextAnswers.empty()) {
        DialogAnswer answer = std::move(m_nextAnswers.front());
        m_nextAnswers.erase(m_nextAnswers.begin());
        startTimer(0, [this, id, answer = std::move(answer)] { deliverDialog(id, answer); });
    }
    else if (!m_options.dialogsWait) {
        log(LogLevel::Warning,
            "nobody can answer a dialog without a window system: cancelled: " + describeDialog(dialog.request));
        startTimer(0, [this, id] { deliverDialog(id, {}); });
    }

    return id;
}

void VmThread::forgetDialog(std::uint64_t id)
{
    for (PendingDialog& dialog : m_dialogs) {
        if (dialog.id == id) {
            dialog.function = nullptr;
        }
    }

    if (m_options.headless) {
        std::erase_if(m_dialogs, [id](const PendingDialog& dialog) { return dialog.id == id; });
    }
}

void VmThread::answerDialog(DialogAnswer answer)
{
    if (m_dialogs.empty()) {
        m_nextAnswers.push_back(std::move(answer));
    }
    else {
        deliverDialog(m_dialogs.front().id, answer);
    }
}

void VmThread::postDialogAnswer(std::uint64_t id, DialogAnswer answer)
{
    {
        const std::lock_guard lock(m_clipboardMutex);
        m_dialogAnswers.emplace_back(id, std::move(answer));
    }
    post(events::DialogAnswered{id});
}

void VmThread::deliverDialog(std::uint64_t id, const DialogAnswer& answer)
{
    const auto found =
        std::find_if(m_dialogs.begin(), m_dialogs.end(), [id](const PendingDialog& dialog) { return dialog.id == id; });
    if (found == m_dialogs.end()) {
        return;
    }

    const PendingDialog dialog = std::move(*found);
    m_dialogs.erase(found);

    if (!dialog.function) {
        return;
    }

    DialogAnswer given = answer;

    if (dialog.request.isMessage() && !given.values.empty() &&
        std::find(dialog.request.buttons.begin(), dialog.request.buttons.end(), given.values.front()) ==
            dialog.request.buttons.end()) {
        given.error = "no button is \"" + given.values.front() + "\": " + describeDialog(dialog.request);
        given.values.clear();
    }

    dialog.function(given);
}

// U27: the desktop outside the windows.

TrayId VmThread::setTray(TrayId tray, TrayData data, std::function<void(std::uint64_t)> chosen)
{
    auto found =
        std::find_if(m_trays.begin(), m_trays.end(), [tray](const TrayState& state) { return state.id == tray; });
    const bool fresh = found == m_trays.end();

    if (fresh) {
        m_trays.push_back({m_nextTray++, {}, {}});
        found = std::prev(m_trays.end());
    }

    found->chosen = std::move(chosen);

    if (!fresh && found->data == data) {
        return found->id;
    }

    found->data = std::move(data);

    if (!m_options.headless) {
        m_commands.push(commands::SetTray{found->id, std::make_shared<const TrayData>(found->data)});
    }

    return found->id;
}

void VmThread::removeTray(TrayId tray)
{
    const auto removed = std::erase_if(m_trays, [tray](const TrayState& state) { return state.id == tray; });

    if (removed == 0) {
        return;
    }

    if (!m_options.headless) {
        m_commands.push(commands::SetTray{tray, nullptr});
    }

    if (m_trays.empty() && m_windows.empty() && m_options.quitOnLastWindowClosed && !m_stopped) {
        quit(0);
    }
}

void VmThread::chooseInTray(TrayId tray, std::uint64_t entry)
{
    for (const TrayState& state : m_trays) {
        if (state.id == tray && state.chosen) {
            // The function may change or remove the tray.
            const auto chosen = state.chosen;
            chosen(entry);
            requestFrame();
            return;
        }
    }
}

bool VmThread::notificationsSupported() const
{
    return m_options.headless || platform::notificationsSupported();
}

std::uint64_t VmThread::showNotification(NotificationRequest request,
                                         std::function<void(const NotificationAnswer&)> function)
{
    const std::uint64_t id = m_nextNotification++;
    m_notifications.push_back({id, std::move(request), std::move(function)});

    if (m_options.headless) {
        // The tests answer it (answerNotification()).
    }
    else if (!platform::notificationsSupported()) {
        // Nothing shows it: it goes, in a later event.
        startTimer(0, [this, id] { deliverNotification(id, {}); });
    }
    else {
        m_commands.push(commands::ShowNotification{
            id, std::make_shared<const NotificationRequest>(m_notifications.back().request)});
    }

    return id;
}

void VmThread::closeNotification(std::uint64_t id)
{
    const auto removed =
        std::erase_if(m_notifications, [id](const ShownNotification& shown) { return shown.id == id; });

    if (removed > 0 && !m_options.headless) {
        m_commands.push(commands::CloseNotification{id});
    }
}

void VmThread::answerNotification(std::uint64_t id, const NotificationAnswer& answer)
{
    deliverNotification(id, answer);
}

void VmThread::postNotificationAnswer(std::uint64_t id, NotificationAnswer answer)
{
    {
        const std::lock_guard lock(m_clipboardMutex);
        m_notificationAnswers.emplace_back(id, std::move(answer));
    }
    post(events::NotificationAnswered{id});
}

void VmThread::deliverNotification(std::uint64_t id, const NotificationAnswer& answer)
{
    const auto found = std::find_if(m_notifications.begin(),
                                    m_notifications.end(),
                                    [id](const ShownNotification& shown) { return shown.id == id; });

    // Answered already (a click, then the system closes it), or taken back.
    if (found == m_notifications.end()) {
        return;
    }

    const ShownNotification shown = std::move(*found);
    m_notifications.erase(found);

    if (shown.function) {
        shown.function(answer);
        requestFrame();
    }
}

void VmThread::setBadge(int count)
{
    count = std::max(0, count);

    if (count == m_badge) {
        return;
    }

    m_badge = count;

    if (!m_options.headless) {
        m_commands.push(commands::SetBadge{count});
    }
}

void VmThread::setProgress(WindowId window, TaskbarProgress state, float value)
{
    WindowState* found = findWindow(window);
    value = std::clamp(value, 0.0f, 1.0f);

    if (found == nullptr || (found->progress == state && found->progressValue == value)) {
        return;
    }

    found->progress = state;
    found->progressValue = value;

    if (!found->untold) {
        commands::UpdateWindow update;
        update.window = window;
        update.progress = std::pair(state, value);
        m_commands.push(std::move(update));
    }
}

} // namespace ikizama::gui
