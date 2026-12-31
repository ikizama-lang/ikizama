#pragma once

// U10: the native module `ui` (docs/module.md): the items of U07–U09 as classes of the host (T78a) with their properties
// as fields, a constructor with named arguments (T63) for every writable property, the hierarchy ui::Item →
// ui::Rectangle → ...; values (ui::Color, ui::Point, ui::Font, ...), enums, windows, handlers and timers.
//
//     import ui;
//     const window = ui::Window(title: "Counter", width: 320.0, height: 200.0);
//     const label = ui::Text(text: "0", fontSize: 32.0);
//     window.content.add(label);
//
// An item and its instance in the script are one object: the item remembers its instance (an attachment of the item,
// ScriptItem), so that `item.parent`, `item.children` and the handlers give the script the instance it made (also of a
// class of the script that extends ui::Item, T78c). The instance is a traced handle (T79): alive while the instance of
// its parent is (the parent's class traces its children), while a window shows it or while the script holds it; the
// handlers are traced by their item: a cycle item → closure → item is collected when the tree is not reachable.
//
// The handlers run on the VM thread, in the order of the events: from the event loop of the thread after the top level
// of the script, or inside `ui::run()`. A runtime error of a handler is reported (onError, the log of the application) and
// the application goes on.
#include "items/item.h"
#include "module/components.h"
#include "module/frames.h"
#include "module/reactions.h"
#include "render/color.h"
#include "render/geometry.h"
#include "window/events.h"

#include <ikizama/embed.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ikizama::gui {

class Appearance;
class SceneHost;
class VmThread;

namespace apptest {
class AppDriver;
class TestSession;
} // namespace apptest

class UiModule
{
public:
    // Adds the module `ui` to the registry. Its functions refer to the module: it must outlive the VMs that use the
    // registry.
    explicit UiModule(core::common::NativeRegistry& registry);
    ~UiModule();

    UiModule(const UiModule&) = delete;
    UiModule& operator=(const UiModule&) = delete;

    // The VM of the program that uses the module (the handlers, the timers and the events run in it) and the thread of
    // the application (windows, timers, `ui::run()`; nullptr: a VM without an application, whose scripts make items but
    // no windows). On the VM thread, before the program runs.
    void attach(embed::Vm& vm, VmThread* thread);
    // Before the VM goes: the windows and the timers are released.
    void detach();
    // U37: runs the program in that VM: its top level is work of the first frame.
    [[nodiscard]] embed::Result<embed::Value> run(const embed::Program& program);
    [[nodiscard]] embed::Vm* vm() const
    {
        return m_vm;
    }
    [[nodiscard]] VmThread* thread() const
    {
        return m_thread;
    }

    // The runtime errors of the handlers and of the timers, with their stack traces; by default the log of the thread.
    void setOnError(std::function<void(const embed::Error&)> onError)
    {
        m_onError = std::move(onError);
    }
    void reportError(const embed::Error& error) const;

    // The instance of the item in the script, made when it has none (an item made in C++ that a script reaches).
    [[nodiscard]] core::common::Constant instanceOf(core::common::NativeContext& context,
                                                    const std::shared_ptr<Item>& item);
    // The same, for the host (the VM of attach()).
    [[nodiscard]] embed::Value valueOf(const std::shared_ptr<Item>& item);
    // The item of an instance of a ui::Item (or of a class of the script that extends one), nullptr otherwise.
    [[nodiscard]] static Item* itemOf(const core::common::Constant& value);
    [[nodiscard]] static Item* itemOf(const embed::Value& value);
    // The item of the instance a constructor made: it remembers the instance.
    [[nodiscard]] core::common::Constant adopt(core::common::NativeContext& context,
                                               const core::common::NativeClass& klass,
                                               const std::shared_ptr<Item>& item);

    // The window was closed (by the user or by the system): its object forgets it (Logic::event()).
    void windowClosed(WindowId window);
    // U24: the user asks to close the window: false when a handler of the program keeps it open.
    [[nodiscard]] bool closeRequested(WindowId window);
    // The windows open, by id.
    [[nodiscard]] std::vector<WindowId> windows() const;

    // U12: the test that runs (`ui::test`, testing/testsession.h), nullptr outside the tests. While there is one the
    // application does not run by itself: `ui::run()` returns at once and `ui::quit()` is only remembered.
    void setTesting(apptest::TestSession* session);
    [[nodiscard]] apptest::TestSession* testing() const
    {
        return m_testing;
    }
    // U12b: what drives the application from outside (`ikizama-gui drive`, testing/drivesession.h), or the driver of
    // the test: as in a test, `ui::run()` returns at once and `ui::quit()` is only remembered by it. nullptr: none.
    void setDriver(apptest::AppDriver* driver)
    {
        m_driver = driver;
    }

    // Calls a function of the script with the arguments, reporting a runtime error; false on error. U14: in a batch of
    // the graph: the handlers of the changes it makes run when it returns.
    // U37: owner and name say what it is in the profile of the frames (`Button.onClicked`).
    bool call(const embed::Value& function,
              std::vector<embed::Value> arguments,
              const Observable* owner = nullptr,
              const char* name = nullptr);
    // U14: the same for a function held by the module as a Constant, with Constants (embed::Vm::invokeConstant()).
    bool callConstant(const core::common::Constant& function,
                      std::span<const core::common::Constant> arguments,
                      WorkKind kind = WorkKind::Handler,
                      const Observable* owner = nullptr,
                      const PropertyKey* key = nullptr);
    // U37: the profile of the frames (module/frames.h), nullptr: none is recorded.
    void setFrames(std::shared_ptr<FrameRecorder> frames);
    // The functions of the program changed in place.
    void forgetFrames();
    [[nodiscard]] FrameRecorder* frames() const
    {
        return m_frames.get();
    }

    // U14: the reactive graph of the bindings and the handlers of changes of the scripts (docs/reactive.md): the one of
    // the thread, else one of the module (a VM without an application).
    [[nodiscard]] ReactiveGraph& graph();
    // U15: the clock of the animations (docs/animations.md): the one of the thread, else one of the module (whose time
    // does not pass).
    [[nodiscard]] Animator& animator();
    // U15: a running animation started by the program is held, with its object, until it stops (the program may drop it).
    void holdAnimation(const void* animation, embed::Value value);
    void releaseAnimation(const void* animation);
    // U20: how the application looks (`ui::appearance()`): the one of the thread, else one of the module.
    [[nodiscard]] Appearance& appearance();
    // U26: what the program asks of the system (the clipboards): the host of the thread, else one of the module (in
    // memory).
    [[nodiscard]] SceneHost& host();
    // U05: the folder of the program: a relative path of a resource (an image) is relative to it (the compiler made
    // the paths written in other folders relative to it, NativeParameter::resource); empty: the working folder.
    void setResourceFolder(std::string folder)
    {
        m_resourceFolder = std::move(folder);
    }
    [[nodiscard]] const std::string& resourceFolder() const
    {
        return m_resourceFolder;
    }
    // The folder of the main file of a program (absolute).
    void setResourceFolderOf(const std::filesystem::path& program);
    // The file of a resource: a built-in icon's name, an absolute path or a path with a scheme as it is, else in the
    // folder of the program.
    [[nodiscard]] std::string resolveResource(const std::string& source) const;

    // A runtime error of the GUI (gui/docs/errors.md) reported as the errors of the handlers are (reportError()).
    void reportGuiError(const std::string& code, const std::string& message) const;

    // U18: the objects of the repeaters and conditions being made, the innermost last (module/components.h).
    [[nodiscard]] std::vector<module::Making>& making()
    {
        return m_making;
    }
    // U18: an `onCompleted` handler waits for the end of the making of the outermost component; those kept since the mark
    // (their number then) run.
    void addCompleted(const core::common::Constant& handler);
    [[nodiscard]] std::size_t completedMark() const
    {
        return m_completed.size();
    }
    void complete(std::size_t mark);

    // U31: the hot reload (module/hotreload.h). While the events run (after the top level, or inside `ui::run()`), the
    // writes of the program to the values of its ui::Property are the state of the application (PropertyData::written),
    // which a rebuild carries to the new program.
    void setRecordingWrites(bool recording)
    {
        m_recordingWrites = recording;
    }
    [[nodiscard]] bool recordingWrites() const
    {
        return m_recordingWrites;
    }
    // U32: the design mode of the preview (DU15): the timers that the program starts never fire (`ui::after()`,
    // `ui::every()`), so that the component stays as its code made it.
    void setDesign(bool design)
    {
        m_design = design;
    }
    [[nodiscard]] bool design() const
    {
        return m_design;
    }
    // U31: the program is replaced by another one that runs in the same VM: its windows (by id, in the order they opened)
    // are forgotten without their handlers and returned, to be given to the new program (adoptWindows()); its timers stop,
    // its animations, what waits to complete and its dialogs are let go.
    [[nodiscard]] std::vector<WindowId> releaseProgram();
    // U31: the windows that the program makes next (ui::Window) are these ones, in order, instead of new ones: their title
    // and the rest are changed, not their sizes, which are only remembered (askedSize()) until finishAdopting(); it returns
    // the windows not taken.
    void adoptWindows(std::vector<WindowId> windows);
    [[nodiscard]] std::vector<WindowId> finishAdopting();
    // U31: called once, when the program starts to run the events itself (`ui::run()`), before the first one; nullptr:
    // nothing.
    void setBeforeEvents(std::function<void()> beforeEvents)
    {
        m_beforeEvents = std::move(beforeEvents);
    }
    // U31: the size the program asked for the window (made, or its width or height written), nullopt for another window.
    [[nodiscard]] std::optional<Size> askedSize(WindowId window) const;
    // U31: the object of the window in the script, nullptr for another window.
    [[nodiscard]] const embed::Value* windowObject(WindowId window) const;

    // The classes, enums and the state the files of the module share (module/*.cpp).
    struct Classes;
    [[nodiscard]] const Classes& classes() const
    {
        return *m_classes;
    }
    // U30: for the classes of items of an application in C++ (ikizama/gui.h, ItemType), declared after the module.
    [[nodiscard]] Classes& classes()
    {
        return *m_classes;
    }

private:
    friend struct UiModuleAccess;

    void addFunctions(core::common::NativeModule& ui);
    void addWindow(core::common::NativeModule& ui);
    void addTimer(core::common::NativeModule& ui);

    std::unique_ptr<Classes> m_classes;
    std::string m_resourceFolder;
    embed::Vm* m_vm = nullptr;
    VmThread* m_thread = nullptr;
    apptest::TestSession* m_testing = nullptr;
    apptest::AppDriver* m_driver = nullptr;
    std::function<void(const embed::Error&)> m_onError;
    // U37.
    std::shared_ptr<FrameRecorder> m_frames;
    // U14: the graph when there is no thread.
    std::unique_ptr<ReactiveGraph> m_ownGraph;
    std::unique_ptr<Animator> m_ownAnimator;
    std::unique_ptr<Appearance> m_ownAppearance;
    std::unique_ptr<SceneHost> m_ownHost;
    // The windows and the running timers, held while they are (a script may drop their objects).
    std::map<WindowId, embed::Value> m_windows;
    std::map<const void*, embed::Value> m_timers;
    // U15.
    std::map<const void*, embed::Value> m_animations;
    // U18.
    std::vector<module::Making> m_making;
    std::vector<embed::Value> m_completed;
    // U31.
    bool m_recordingWrites = false;
    bool m_design = false;
    std::function<void()> m_beforeEvents;
    std::vector<WindowId> m_adoptable;
    bool m_adopting = false;
};

// The part of the module ui attached to an item (Item::attachment()): its instance in the script and its handlers.
class ScriptItem final : public ItemAttachment
{
public:
    explicit ScriptItem(UiModule& module) : module(&module)
    {
    }

    // U12: the class of the script that the instance is of, when it extends an item.
    [[nodiscard]] std::string className() const override;
    [[nodiscard]] std::vector<std::string> sources() const override
    {
        return {origins.rbegin(), origins.rend()};
    }
    [[nodiscard]] std::string state() const override;
    bool keyPressed(Item& item, KeyEvent& event) override;
    bool keyReleased(Item& item, KeyEvent& event) override;
    bool contextMenu(Item& item, ContextMenuEvent& event) override;

    UiModule* module;
    // Traced by the class of the parent of the item (or of its window); the script's own references hold it too.
    core::common::TracedValue instance;
    // The handlers of the signals of the item (onClicked, ...), traced by the class of the item.
    std::vector<embed::Traced> handlers;
    embed::Traced onKeyPressed;
    embed::Traced onKeyReleased;
    // U25: the handler of the context menus, and the action of a menu item (module/menus.cpp).
    embed::Traced onContextMenu;
    core::common::TracedValue action;
    // U14: the bindings and the handlers of changes of its properties, and the handlers of signals it owns.
    module::Reactions reactions;
    // U18: the children that the components give it, once there is a repeater or a condition among them; where the item is
    // written in the components (`counter.ikui:12:5 Counter/Column/Text`): in its own file first, where it is used last.
    std::unique_ptr<module::ChildSlots> slots;
    std::vector<std::string> origins;
    // U23: of a view, its rows (module/views.h).
    std::shared_ptr<module::ScriptRows> rows;
    // U23: of a list, the functions of its sections (`(index) -> string`, `(section) -> ui::Item`); of a table, its columns.
    core::common::TracedValue section;
    core::common::TracedValue sectionHeader;
    std::vector<core::common::TracedValue> columns;
};

// The attachment of the module on the item (made when missing), and nullptr when it has none.
[[nodiscard]] ScriptItem& scriptOf(UiModule& module, Item& item);
[[nodiscard]] ScriptItem* scriptOf(const Item& item);

} // namespace ikizama::gui
