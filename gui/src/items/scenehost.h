#pragma once

// U22: what the items ask of the system through their scene, on the VM thread: the text of the clipboard, timers (the
// caret that blinks), how the keyboard of the platform edits a text. This class is the one of the tests and of what runs
// headless: a clipboard in memory, no timers, the keys of Windows and Linux everywhere (DU14: the same on every machine).
// The thread of an application gives its own (window/vmthread.cpp). U05: the images: decoded at once here, so that every
// frame of a test shows the images it asked for.
#include "items/dragdrop.h"
#include "items/mimedata.h"
#include "reactive/observable.h"
#include "render/geometry.h"
#include "render/imageloading.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ikizama::gui {

class DragSession;
class PopupBase;
class Scene;
struct SystemMenuEntry;

enum class ClipboardKind : std::uint8_t {
    Clipboard,
    // The text selected last, which the middle button pastes (X11, Wayland).
    Primary,
};

// U26: what a clipboard holds, as the system tells (its formats, best first), for the bindings (`ui::clipboard().formats`):
// the host changes it when the clipboard changes, also by another application.
class ClipboardState final : public Observable
{
public:
    static constexpr PropertyKey formatsKey{"formats"};

    [[nodiscard]] std::string observableName() const override
    {
        return "clipboard";
    }
    [[nodiscard]] const std::vector<std::string>& formats() const
    {
        return m_formats;
    }
    [[nodiscard]] bool hasFormat(std::string_view format) const;
    void setFormats(std::vector<std::string> formats);

private:
    std::vector<std::string> m_formats;
};

struct EditingConventions
{
    // Command for the shortcuts, Option for the words (macOS); otherwise Ctrl for both.
    bool mac = false;
    // Selecting a text with the mouse gives it to ClipboardKind::Primary, the middle button pastes it.
    bool primarySelection = true;
    // How long the caret is shown, then hidden (seconds); 0: it does not blink.
    double caretBlink = 0;
};

class SceneHost
{
public:
    SceneHost();
    virtual ~SceneHost();

    SceneHost(const SceneHost&) = delete;
    SceneHost& operator=(const SceneHost&) = delete;

    [[nodiscard]] virtual EditingConventions conventions() const
    {
        return {};
    }

    // U22: the text of a clipboard (U26: data with only the text).
    void setClipboardText(ClipboardKind kind, std::string text);
    // Calls the function with the text (empty when there is none): at once, or in a later event (the clipboard of the
    // system belongs to the main thread).
    void requestClipboardText(ClipboardKind kind, std::function<void(const std::string&)> function);

    // U26: the data of a clipboard in several formats (empty: nothing). The primary selection keeps only the text.
    virtual void setClipboardData(ClipboardKind kind, MimeData data);
    // Calls the function with the data of the formats asked for that the clipboard has (empty: all of them), at once or in
    // a later event, as the text.
    virtual void requestClipboardData(ClipboardKind kind,
                                      std::vector<std::string> formats,
                                      std::function<void(const MimeData&)> function);
    // What the clipboard holds now, observed by the bindings.
    [[nodiscard]] ClipboardState& clipboardState(ClipboardKind kind)
    {
        return m_clipboardStates[std::size_t(kind)];
    }

    // U26: the data of a drop of another application (DropInput::data): kept by offerDropData() (the main thread, a test),
    // taken once.
    virtual std::uint64_t offerDropData(MimeData data);
    [[nodiscard]] virtual std::optional<MimeData> takeDropData(std::uint64_t id);
    // U29: the user gave these files to the program (dropped them from another application, chose them in a dialog of the
    // system): it may read them, and write them with `write` (the permissions of embed::Vm). Nothing by default.
    virtual void grantAccess(const std::vector<std::string>& /*paths*/, bool /*write*/)
    {
    }

    // U15: the time now on the clock of the frames (seconds); nullopt: the time of the last frame of the scene.
    [[nodiscard]] virtual std::optional<double> now() const
    {
        return std::nullopt;
    }

    // U21b: the user asks for less motion (Appearance::reducedMotion()): what the program scrolls goes there at once.
    [[nodiscard]] virtual bool reducedMotion() const
    {
        return false;
    }

    // Calls the function once after the delay (seconds), on the clock of the frames; 0: no timers here.
    virtual std::uint64_t startTimer(double /*delay*/, std::function<void()> /*function*/)
    {
        return 0;
    }
    virtual void stopTimer(std::uint64_t /*timer*/)
    {
    }

    // U24: the windows of the popups that do not fit in the window of their item (items/popup.h). The part of the screen
    // around the window of the scene, in the units of the scene; here the window alone.
    [[nodiscard]] virtual Rect screenArea(const Scene& scene) const;
    // Opens a window for the popup, without a frame, that never takes the keyboard from the window around it, transparent
    // where nothing is drawn; passive: the pointer goes through it. Its scene, nullptr when there are no such windows (here).
    virtual Scene* openPopupWindow(Scene& /*around*/, PopupBase& /*popup*/, const Rect& /*area*/, bool /*passive*/)
    {
        return nullptr;
    }
    // Where it goes, in the units of the scene around it; true when that changed.
    virtual bool placePopupWindow(Scene& /*popup*/, const Rect& /*area*/)
    {
        return false;
    }
    virtual void closePopupWindow(Scene& /*popup*/)
    {
    }

    // U26: the drag of the application that runs (items/drag.h), one for all its windows; made when first asked.
    [[nodiscard]] DragSession& dragSession();
    [[nodiscard]] DragSession* existingDragSession() const
    {
        return m_dragSession.get();
    }

    // U26: where the corner of the window of the scene is on the screen, in its units; nullopt when the system does not
    // tell (Wayland, headless): a drag then stays in the window it started from.
    [[nodiscard]] virtual std::optional<Point> screenPosition(const Scene& /*scene*/) const
    {
        return std::nullopt;
    }

    // U26: a window for the image of a drag, over the others, transparent, the pointer going through it; the area in the
    // units of the scene it started from. nullptr when there are no such windows (here): the image goes in the overlay
    // of the windows.
    virtual Scene* openDragWindow(Scene& /*around*/, const Rect& /*area*/)
    {
        return nullptr;
    }

    // U26: a drag can go on to other applications from the window of the scene (Linux, platform/dragout.h); here never.
    [[nodiscard]] virtual bool canDragOut(const Scene& /*scene*/) const
    {
        return false;
    }

    // Starts the drag of the system with the data from the window (the left button held); the end comes later
    // (DragSession::systemDragFinished()). False when it cannot.
    virtual bool startSystemDrag(Scene& /*scene*/,
                                 std::shared_ptr<const MimeData> /*data*/,
                                 DropActions /*actions*/,
                                 DropAction /*proposed*/)
    {
        return false;
    }

    virtual void placeDragWindow(Scene& /*window*/, const Rect& /*area*/)
    {
    }

    virtual void closeDragWindow(Scene& /*window*/)
    {
    }

    // U25: the menus of the bar of the window of the scene go in the bar of the system (macOS); empty: none any more. True
    // when the system shows them (the bar of the window is then empty); here never.
    virtual bool showMenuBar(Scene& /*scene*/, const std::vector<SystemMenuEntry>& /*menus*/)
    {
        return false;
    }

    // U25: the scenes of the windows of the application (not those of the popups), for the actions that work in all of
    // them (ShortcutContext::Application); here none but the one of the key.
    [[nodiscard]] virtual std::vector<Scene*> applicationScenes() const
    {
        return {};
    }

    // U05: decodes an image file and calls the function with the result: at once here; in an application, when
    // asynchronous, on the thread of the loader, the function called in a later event.
    virtual void loadImage(const std::string& path, bool /*asynchronous*/, std::function<void(ImageResult)> function)
    {
        function(loadImageFile(path));
    }

private:
    std::array<MimeData, 2> m_clipboards;
    std::array<ClipboardState, 2> m_clipboardStates;
    std::vector<std::pair<std::uint64_t, MimeData>> m_drops;
    std::unique_ptr<DragSession> m_dragSession;
    std::uint64_t m_nextDrop = 1;
};

} // namespace ikizama::gui
