#pragma once

// U32: the preview of the components (docs/tools.md "The preview"): `ikizama-gui --preview card.ikui` shows a component of
// a file in a window and follows the changes of its files, saved or not, as the hot reload does (module/hotreload.h). The
// component is the one the file shows when it runs (its last exported one) or the one asked (`--component`, CompilerOptions
// ::shownComponent); a component marked `#[ui::preview("Long title", appearance = "dark")]` is a preview: its tree gives
// the values of the example, the attribute its name and how the application looks while it is shown.
//
// Two modes. Live: the component works (clicks, handlers, timers, animations); Alt+click on an item says which object of
// the sources made it. Design (DU15, the canvas of the visual editor of U36): nothing of the logic runs after the component
// is made (no input reaches the items, no timer fires, the animations end at once), a click selects an object, the pointer
// shows the one under it, Esc selects the one around it. The preview never changes the text: the editor does (the views of
// the visual editor in VS Code), and the preview follows it.
//
// The editor speaks to it with the protocol of docs/tools.md ("The protocol of the preview"): JSON-RPC 2.0 framed as LSP
// (Content-Length), the requests below, and two notifications from the preview, `preview/reloaded` (after the start and each
// reload: what happened, the components of the file, the errors) and `preview/selected` (the object the user chose):
//
//     preview/setText {file, text}         the text of a file in the editor, not saved (null: the file's again)
//     preview/show {component}             another component (null: the one of the file)
//     preview/design {enabled}             design mode on or off (the component is made again)
//     preview/appearance {appearance}      `dark compact #e11d48` (window/appearance.h)
//     preview/components                   the components of the file, which one is shown
//     preview/pick {x, y, window}          the object at a point of a window, as preview/selected tells it
//     preview/select {file, line, character} | {paths} | {}       the objects made by the object of the source at the
//                                          position (or by those of the paths), shown selected (their rectangles in the
//                                          answer); {} clears
//     preview/insertion {x, y, window} | {}            where an object dropped at the point would go (U08), shown, with
//                                          its place in the text (U35)
//     preview/resize {width, height, window}           U36: another size of the window
//     preview/pointer {kind, x, y, modifiers, window}  U36: input of the pointer as from the window (the tests)
//     preview/key {key, modifiers, window}             U36: a key pressed in the window (the tests)
//     preview/tree {properties}            the textual tree of the windows (DU14)
//     preview/quit
//
// The positions in the sources are those of LSP: lines from 0, characters in UTF-16 code units; the files are absolute
// paths. The windows are named by their ids (those of the answers; none: the first one), the points and rectangles are in
// their logical units.
#include "items/item.h"
#include "module/hotreload.h"
#include "module/uimodule.h"
#include "window/vmthread.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/compiler/pipeline.h>

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui {
class StackLayout;
}

namespace ikizama::gui::preview {

struct PreviewOptions
{
    // The file of components (or a program) shown, and its name in the messages (empty: the path).
    std::filesystem::path path;
    std::string name;
    // The component shown first (empty: the one the file shows); design mode at the start.
    std::string component;
    bool design = false;
    // os::args() of the program.
    std::vector<std::string> arguments;
    // The files read again every interval (seconds, a timer of the VM thread); 0: only on a request of the protocol.
    double watchInterval = 0.2;
    // Where the files are read (nullptr: the disk).
    const core::compiler::ModuleLoader* loader = nullptr;
    // The messages to the client (answers and notifications), as JSON-RPC objects, on the VM thread; none: no client.
    std::function<void(const core::common::json::Value&)> send;
    // The reports of the reloads, for a terminal (default: the log of the application: the errors as errors, the summary
    // as information).
    std::function<void(const ReloadReport&)> onReload;
};

// A place in the sources: the object of a component that made an item (its origin, U18).
struct SourceObject
{
    // The absolute path of the file (empty when the program does not know it) and its name in the program.
    std::filesystem::path file;
    std::string name;
    // Where the object starts (LSP: line from 0, character in UTF-16 code units), and where it ends when its file parses.
    int line = 0;
    int character = 0;
    std::optional<std::pair<int, int>> end;
    // The path of the object in its component (`Card/Column/Text`, U31).
    std::string path;
};

class PreviewLogic final : public Logic
{
public:
    explicit PreviewLogic(PreviewOptions options);
    ~PreviewLogic() override;

    // The natives of the VM (ApplicationOptions::vm.natives): the standard library and the module ui.
    [[nodiscard]] const core::common::NativeRegistry& natives() const
    {
        return m_registry;
    }
    [[nodiscard]] UiModule& module()
    {
        return m_module;
    }

    // Any thread: a message of the client (a request or a notification of JSON-RPC 2.0), handled on the VM thread in the
    // order they come (those that come before the start wait for it).
    void receive(core::common::json::Value message);

    void start(VmThread& thread) override;
    void event(VmThread& thread, const Event& event) override;
    bool takeInput(VmThread& thread, WindowId window, const InputEvent& input) override;
    void frame(VmThread& thread, const FrameTime& time) override;
    void closeRequested(VmThread& thread, WindowId window) override;
    void stop(VmThread& thread) override;

    // VM thread: the hot reload of the program (nullptr before the start).
    [[nodiscard]] HotReload* hotReload()
    {
        return m_reload.get();
    }
    // VM thread: the component shown by the program (the one that runs, else this one): its name, empty when none is.
    [[nodiscard]] std::string shownComponent(const embed::Program* program = nullptr) const;

private:
    struct Key
    {
        std::string name;
        std::string path;
        friend bool operator==(const Key&, const Key&) = default;
    };
    struct Shown
    {
        WindowId window = 0;
        Rect rect;
        int kind = 0;
        friend bool operator==(const Shown&, const Shown&) = default;
    };

    void handle(const core::common::json::Value& message);
    core::common::json::Value request(const std::string& method, const core::common::json::Value& params);
    void notify(const std::string& method, core::common::json::Value params) const;

    // The compiler options and the module for the component and the mode; then the appearance.
    void applyMode();
    void applyAppearance(const embed::Program* program = nullptr);
    void reported(const ReloadReport& report);
    void tellReloaded(const std::string& kind, const ReloadReport* report);
    [[nodiscard]] core::common::json::Value componentsJson() const;

    // The object of the sources of the program that made the item, the item itself or the nearest of its ancestors that
    // has one (the items inside a control are the control's); the item it found.
    [[nodiscard]] std::optional<std::pair<SourceObject, Item*>> sourceOf(Item& item) const;
    [[nodiscard]] std::optional<SourceObject> objectOfOrigin(const std::string& origin) const;
    [[nodiscard]] core::common::json::Value objectJson(const SourceObject& object,
                                                       const Item& item,
                                                       WindowId window) const;
    // The item at the point of the window that comes from the sources of the program.
    [[nodiscard]] std::optional<std::pair<SourceObject, Item*>> pick(WindowId window, Point point) const;
    // The window by the id of the protocol (0 or none: the first one).
    [[nodiscard]] WindowId windowOf(const core::common::json::Value& params) const;
    // The items made from the object of a key, in every window.
    [[nodiscard]] std::vector<std::pair<WindowId, Item*>> itemsOf(const Key& key) const;
    // The object of the source at a position of a file (the innermost one around it).
    [[nodiscard]] std::optional<Key> objectAt(const std::filesystem::path& file, int line, int character) const;
    // The selection, the object under the pointer and the place of an insertion, drawn over the windows.
    // U32: the item shown: the pages of the StackLayouts around it chosen (through what chooses them: a TabBar), the views
    // around it scrolled to it.
    void reveal(WindowId window, Item& item);
    void choosePage(StackLayout& stack, int index);
    void refreshOverlay();
    void clearOverlay();

    // The item that holds the children of an object (a control's `#[container]` holds those written in it).
    [[nodiscard]] Item* containerOf(const Key& key, Item& item) const;
    // Where an object dropped at the point would go: the answer of preview/insertion (null when nowhere), its highlight
    // shown. The items of `dragged` and those inside them are not places.
    [[nodiscard]] core::common::json::Value insertionAt(WindowId window, Point point, const Item* dragged);
    // The index among the children written in the object `parent` (objects, repeaters, conditions) of the member that has
    // the object `child`, nullopt when it is not one of them.
    [[nodiscard]] std::optional<std::size_t> writtenIndex(const Key& parent, const Key& child) const;
    void tellSelected(WindowId window, const std::optional<std::pair<SourceObject, Item*>>& clicked);
    [[nodiscard]] bool selectedHas(const Key& key) const;
    // The name in the program of one of its files (empty: not one of them).
    [[nodiscard]] std::string sourceName(const std::filesystem::path& file) const;

    PreviewOptions m_options;
    core::common::NativeRegistry m_registry;
    UiModule m_module;
    std::unique_ptr<HotReload> m_reload;
    VmThread* m_thread = nullptr;
    std::string m_component;
    bool m_design = false;
    // How the application looks without the appearance of a preview (the command line, preview/appearance).
    std::optional<AppearanceOptions> m_baseAppearance;

    // The messages that came before the start.
    std::mutex m_mutex;
    VmThread* m_receiving = nullptr;
    std::vector<core::common::json::Value> m_waiting;
    // The last `preview/setText` of each file that waits to be applied, by file.
    std::map<std::string, core::common::json::Value> m_latestTexts;

    // The objects selected (several from the editor, preview/select with paths).
    std::vector<Key> m_selected;
    std::optional<Key> m_hovered;
    std::optional<std::pair<WindowId, Rect>> m_insertion;
    // Live mode: a press with Alt taken, until its release.
    bool m_altPress = false;
    std::vector<Shown> m_shown;
    std::vector<std::pair<WindowId, std::shared_ptr<Item>>> m_layers;

    // The buttons held by the input of preview/pointer.
    MouseButtons m_pointerButtons = buttons::None;
};

} // namespace ikizama::gui::preview
