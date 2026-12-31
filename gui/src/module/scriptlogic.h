#pragma once

// U10: the logic of an application written in Ikizama: on the VM thread it compiles the script with the module ui and
// the standard library (U11: or loads its .ikb file), runs its top level (which opens the windows and makes the items,
// and may run the events itself with `ui::run()`), then the handlers run from the events. A script that ends with no
// window open quits the application; a compile error or a runtime error of the top level is logged and quits it with the
// exit code of the tools (U11: driver/exitcodes.h: 1 compile error, 2 runtime error, 3 invalid .ikb file, 4 a library
// missing; the code of os::exit); a runtime error of a handler or of a timer is logged and the application goes on.
//
// U31: with `watch` the files of the program are watched (module/hotreload.h): a change is applied to the windows open, a
// program that does not compile goes on as it was with its errors over its windows (at the start: none open until it
// compiles).
//
//     auto logic = std::make_unique<ScriptLogic>(ScriptOptions{.path = "counter.iki"});
//     options.vm.natives = &logic->natives();
//     Application application(options, std::move(logic));
#include "items/treedump.h"
#include "module/hotreload.h"
#include "module/natives.h"
#include "module/uimodule.h"
#include "window/vmthread.h"

#include <ikizama/embed.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui {

struct ScriptOptions
{
    // A file of the disk, with the modules it imports (U11: a .ikb file is loaded, not compiled); or, when path is
    // empty, the source (named name in the messages).
    std::filesystem::path path;
    std::string source;
    std::string name = "<input>";
    // os::args() of the script.
    std::vector<std::string> arguments;
    // The runtime errors of the handlers and of the timers (default: the log of the application, as an error).
    std::function<void(const embed::Error&)> onError;
    // U11: the textual tree of each window when it goes (DU14: `ikizama-gui --dump-tree`): closed by the user, or open
    // when the application ends; on the VM thread, laid out first.
    std::function<void(WindowId, const std::string&)> onTree;
    TreeDumpOptions treeOptions;
    // U12b: the input of the windows before their routers, and the events of the thread (`ikizama-gui --record`).
    std::function<void(VmThread&, WindowId, const InputEvent&)> beforeInput;
    std::function<void(VmThread&, const Event&)> onEvent;
    // U31: the hot reload (`ikizama-gui --watch`), for a program compiled from its sources: the files read again every
    // watchInterval seconds; the files are read through loader (nullptr: the disk). onReload has the report of each
    // reload (default: the errors to the log, the summary as information).
    bool watch = false;
    double watchInterval = 0.2;
    const core::compiler::ModuleLoader* loader = nullptr;
    std::function<void(const ReloadReport&)> onReload;
    // U30: the natives of the VM, with the modules of an application in C++ (ikizama/gui.h); nullptr: the standard library
    // and the module ui, made by the logic.
    std::shared_ptr<Natives> natives;
    // U37: the profile of the program from its start (embed::Vm::startProfile()), given to onProfile on the VM thread when
    // the application ends, before the VM goes; and the profile of the frames (module/frames.h), which is also the
    // ApplicationOptions::profile.watch of the application.
    std::optional<embed::ProfileOptions> profile;
    std::function<void(const embed::Profile&)> onProfile;
    std::shared_ptr<FrameRecorder> frames;
    // Every how many seconds the frames of an application that waits are told (FrameRecorder::setOnProgress()); 0: no
    // one follows them.
    double framesInterval = 0;
};

class ScriptLogic : public Logic
{
public:
    explicit ScriptLogic(ScriptOptions options);

    // The natives of the VM (ApplicationOptions::vm.natives): the standard library, the module ui (U30: and the modules
    // of the application).
    [[nodiscard]] const core::common::NativeRegistry& natives() const
    {
        return m_natives->registry();
    }
    [[nodiscard]] UiModule& module()
    {
        return m_module;
    }

    void start(VmThread& thread) override;
    // U31: the hot reload, while the program runs with `watch` (on the VM thread); nullptr otherwise.
    [[nodiscard]] HotReload* hotReload()
    {
        return m_reload.get();
    }
    void event(VmThread& thread, const Event& event) override;
    void beforeInput(VmThread& thread, WindowId window, const InputEvent& input) override;
    void closeRequested(VmThread& thread, WindowId window) override;
    void stop(VmThread& thread) override;

private:
    void writeTree(VmThread& thread, WindowId window) const;
    void watched(VmThread& thread);
    void reported(VmThread& thread, const ReloadReport& report) const;

    ScriptOptions m_options;
    std::shared_ptr<Natives> m_natives;
    UiModule& m_module;
    std::unique_ptr<HotReload> m_reload;
    // U37: a program that does not compile has no profile.
    bool m_ran = false;
};

} // namespace ikizama::gui
