#pragma once

// U31: the hot reload of an application (docs/tools.md "Hot reload"): a change of the files of the program is seen in
// the windows that are open, without losing what the user did.
//
// The files are those that the compilation read (also those it looked for and did not find), remembered by the loader
// they are read through; watch() reads them again on a timer of the VM thread. A change is applied in one of three ways:
// - Patched (DU15, the fast way): in the files of components (`.ikui`) only literal values of properties changed
//   (`width: 120.0;`, `text: "Save";`): the objects made from those places are given the new values at once, with
//   nothing compiled nor made again; the compilation follows a moment later and confirms it (in place).
// - InPlace: only the bodies of functions of the scripts (`.iki`) changed: the functions get their new code (T53b,
//   embed::Vm::reload()) and every value of the program lives on; the bindings are computed again (their functions may
//   call the new code).
// - Rebuilt: anything else (a component changed, the top-level code, a change that T53b refuses): the new program runs in
//   the same VM and in the same windows (the n-th window it opens is the n-th that was open, with its size and place), and
//   its objects get back, found by their place in the tree (`Counter/Column/Button[2]`), what the user did: the values of
//   the properties of the components written while the events ran (by the input or the handlers, not by bindings) when
//   they are simple values (numbers, text, true/false, enums, colors and the other immutable values of the host) of the
//   same kind, the positions of the scrolling, the focus. The variables of the program and its models start again.
// A program that does not compile goes on as it was: its errors are shown over its windows (the overlay of the scenes)
// until it compiles again.
//
// On the VM thread, between the events: not while the program runs a handler. A program inside `ui::run()` is rebuilt
// when it returns (the event loop is left: the code after it runs first).
#include "items/item.h"
#include "render/geometry.h"
#include "window/vmthread.h"

#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/embed.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui {

class UiModule;

// What a reload did.
struct ReloadReport
{
    enum class Kind : std::uint8_t {
        // Nothing changed.
        None,
        // DU15: literal values written into the objects.
        Patched,
        // The functions got their new code: everything kept.
        InPlace,
        // The program ran again in the same windows, with the state of the user carried over.
        Rebuilt,
        // The program does not compile (or its top level failed when it ran again): the errors are in `errors`.
        Failed,
    };
    Kind kind = Kind::None;
    // The files that changed, as the messages name them.
    std::vector<std::string> files;
    // InPlace: the functions given new code; Patched: the values written (`Counter/Column/Text.fontSize = 40.0`).
    std::vector<std::string> changes;
    // Patched: how many objects were written; Rebuilt: how many values of the user were carried over.
    std::size_t count = 0;
    // Rebuilt: why it was not applied in place.
    std::string reason;
    // Failed: the diagnostics, rendered.
    std::string errors;

    // One line: `reloaded counter.ikui: rebuilt (a component changed), 2 values kept`.
    [[nodiscard]] std::string summary() const;
};

class HotReload
{
public:
    struct Options
    {
        // The main file; its name in the messages (empty: the path).
        std::filesystem::path path;
        std::string name;
        // Where the files are read; nullptr: the disk.
        const core::compiler::ModuleLoader* loader = nullptr;
    };

    HotReload(UiModule& module, VmThread& thread, Options options);
    ~HotReload();

    HotReload(const HotReload&) = delete;
    HotReload& operator=(const HotReload&) = delete;

    // The program, compiled from the files of the loader: the files it read are remembered.
    [[nodiscard]] embed::Result<embed::Program> compile();
    // The program ran (its top level returned, or it runs the events in `ui::run()`): its changes are watched from now on.
    // ran: false when its top level stopped with an error (the next change runs it again).
    void started(const embed::Program& program, bool ran = true);

    // U32: the text of a file to use instead of the loader's (the text of an editor, not saved); nullopt: the loader's
    // again. Applied by the next reload().
    void setText(const std::filesystem::path& path, std::optional<std::string> text);
    // U32: the text of a file as the next compilation reads it (the one given by setText(), else the loader's).
    [[nodiscard]] std::optional<std::string> textOf(const std::filesystem::path& path) const;
    // The files read by the last compilation whose text is not the same any more.
    [[nodiscard]] std::vector<std::filesystem::path> changedFiles() const;
    // Applies the changes of the files (force: compiles and rebuilds even when none changed).
    ReloadReport reload(bool force = false);

    // Reads the files again every interval (seconds, the clock of the frames, a timer of the thread that keeps nothing
    // waiting) and reloads when they changed; the report of each reload to the function.
    void watch(double interval, std::function<void(const ReloadReport&)> onReload);
    void stopWatching();
    // U32: the function of the reports without the timer (those of the reloads it does by itself: the confirmations).
    void setOnReload(std::function<void(const ReloadReport&)> onReload)
    {
        m_onReload = std::move(onReload);
    }

    // A rebuild waits for the end of the event loop (it was seen inside an event, or the program is in `ui::run()`): the
    // loop was left, the logic calls rebuild() then.
    [[nodiscard]] bool rebuildPending() const
    {
        return m_pending != nullptr;
    }
    ReloadReport rebuild();

    // DU15: after values written the fast way, the compilation that confirms them waits a moment (a value dragged in the
    // visual editor changes at every frame); confirm() does it now (`drive`). Its report is empty when the program
    // compiled again is the one that runs (else it is rebuilt or failed).
    static constexpr double CONFIRM_DELAY = 0.3;
    [[nodiscard]] bool confirmPending() const
    {
        return m_confirmTimer != 0;
    }
    ReloadReport confirm();

    // The program that runs.
    [[nodiscard]] const embed::Program* program() const
    {
        return m_program.get();
    }

    // The overlay of the errors over the windows (shown by a failed reload, gone after a good one); empty: none.
    [[nodiscard]] const std::string& shownErrors() const
    {
        return m_shownErrors;
    }

private:
    class Loader;
    struct Pending;

    [[nodiscard]] std::string shownName(const std::filesystem::path& path) const;
    ReloadReport apply(embed::Program program, ReloadReport report);
    ReloadReport rebuildWith(embed::Program program, ReloadReport report);
    [[nodiscard]] std::optional<ReloadReport> patch(const std::vector<std::filesystem::path>& changed);
    void confirmLater();
    ReloadReport failed(ReloadReport report, std::string errors);
    void showErrors(const std::string& text);
    void hideErrors();
    void poll();

    UiModule& m_module;
    VmThread& m_thread;
    Options m_options;
    std::unique_ptr<core::compiler::FileModuleLoader> m_files;
    // The texts given instead of the loader's, by path.
    std::map<std::filesystem::path, std::string> m_texts;
    // What the last compilation read of each file (nullopt: not found), and the program that runs.
    std::map<std::filesystem::path, std::optional<std::string>> m_read;
    std::unique_ptr<embed::Program> m_program;
    // The top level of the last rebuild failed: the next change rebuilds again.
    bool m_broken = false;
    TimerId m_confirmTimer = 0;
    std::unique_ptr<Pending> m_pending;
    TimerId m_watchTimer = 0;
    std::function<void(const ReloadReport&)> m_onReload;
    std::string m_shownErrors;
    std::vector<std::pair<WindowId, std::shared_ptr<Item>>> m_overlays;
};

} // namespace ikizama::gui
