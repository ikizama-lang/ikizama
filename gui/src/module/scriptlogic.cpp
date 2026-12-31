#include "module/scriptlogic.h"

#include "items/scene.h"
#include "module/frames.h"

#include <ikizama/core/common/diagnosticrenderer.h>
#include <ikizama/core/driver/exitcodes.h>

#include <chrono>
#include <cstdint>
#include <utility>
#include <variant>

namespace ikizama::gui {

namespace {

namespace driver = core::driver;

// U11: the exit code of the tools for an error of the program (driver/exitcodes.h).
int exitCodeOf(const embed::Error& error)
{
    switch (error.kind) {
        case embed::Error::Kind::Compile:
            return driver::EXIT_COMPILE_ERROR;
        case embed::Error::Kind::Load:
            return driver::EXIT_INVALID_BYTECODE;
        case embed::Error::Kind::Link:
            return driver::EXIT_LINK_ERROR;
        case embed::Error::Kind::Exit:
            return error.exitCode;
        default:
            return driver::EXIT_RUNTIME_ERROR;
    }
}

// The warnings of a compilation as `ikizama-dev run` renders them, with their sources and the summary.
std::string renderWarnings(const embed::Program& program)
{
    std::vector<const core::common::SourceFile*> sources;

    for (const auto& source : program.sources()) {
        sources.push_back(&source);
    }

    if (sources.empty()) {
        std::string text;

        for (const auto& warning : program.warnings()) {
            text += "warning[" + warning.code + "]: " + warning.message + "\n";
        }

        return text;
    }

    core::common::DiagnosticBag bag;

    for (const auto& warning : program.warnings()) {
        bag.add(warning);
    }

    return core::common::DiagnosticRenderer(sources, {}).render(bag);
}

} // namespace

ScriptLogic::ScriptLogic(ScriptOptions options)
    : m_options(std::move(options))
    , m_natives(m_options.natives ? m_options.natives : std::make_shared<Natives>())
    , m_module(m_natives->ui())
{
}

void ScriptLogic::start(VmThread& thread)
{
    embed::Vm& vm = thread.vm();
    m_module.setFrames(m_options.frames);
    m_module.attach(vm, &thread);

    if (m_options.profile) {
        vm.startProfile(*m_options.profile);
    }

    if (m_options.framesInterval > 0) {
        // The last frames before a wait are told when the thread wakes: it does, now and then.
        thread.startTimer(m_options.framesInterval, [] {}, true, true);

        if (m_options.frames && m_options.profile) {
            m_options.frames->setOnProgress([&vm] { vm.profileProgress(); },
                                            std::chrono::milliseconds(std::int64_t(m_options.framesInterval * 1000)));
        }
    }

    if (!m_options.path.empty()) {
        m_module.setResourceFolderOf(m_options.path);
    }

    if (m_options.onError) {
        m_module.setOnError(m_options.onError);
    }

    vm.setArguments(m_options.arguments);

    if (m_options.watch && !m_options.path.empty() && m_options.path.extension() != ".ikb") {
        watched(thread);
        return;
    }

    auto program = m_options.path.empty()                 ? vm.compile(m_options.source, m_options.name)
                   : m_options.path.extension() == ".ikb" ? vm.loadFile(m_options.path)
                                                          : vm.compileFile(m_options.path);
    if (!program.ok()) {
        thread.log(LogLevel::Error, program.error().text);
        thread.quit(exitCodeOf(program.error()));
        return;
    }

    if (!program.value().warnings().empty()) {
        thread.log(LogLevel::Warning, renderWarnings(program.value()));
    }

    m_ran = true;
    auto result = m_module.run(program.value());

    if (!result.ok()) {
        const auto& error = result.error();

        if (error.kind != embed::Error::Kind::Exit) {
            thread.log(LogLevel::Error, error.text);
        }

        thread.quit(exitCodeOf(error));
        return;
    }

    // Nothing more to do: no window to handle the events of (U27: nor a tray icon).
    if (!thread.stopped() && m_module.windows().empty() && thread.trays().empty()) {
        thread.quit(0);
    }
}

// U31: the program with its files watched. The events are handled here, so that a rebuild runs the program again when
// the loop is left (never inside an event: a program may run the events itself, `ui::run()`).
void ScriptLogic::watched(VmThread& thread)
{
    m_reload = std::make_unique<HotReload>(
        m_module,
        thread,
        HotReload::Options{.path = m_options.path,
                           .name = m_options.name == "<input>" ? std::string() : m_options.name,
                           .loader = m_options.loader});
    m_reload->watch(m_options.watchInterval, [this, &thread](const ReloadReport& report) { reported(thread, report); });
    auto program = m_reload->compile();

    if (!program.ok()) {
        // Nothing runs until it compiles.
        thread.log(LogLevel::Error, program.error().text);
    }
    else {
        if (!program.value().warnings().empty()) {
            thread.log(LogLevel::Warning, renderWarnings(program.value()));
        }

        const embed::Program& compiled = program.value();
        m_module.setBeforeEvents([this, &compiled] { m_reload->started(compiled); });
        m_ran = true;
        auto result = m_module.run(compiled);
        m_module.setBeforeEvents(nullptr);

        if (!result.ok()) {
            const auto& error = result.error();

            if (error.kind == embed::Error::Kind::Exit) {
                thread.quit(error.exitCode);
                return;
            }

            // Fixed by a change of the files.
            thread.log(LogLevel::Error, error.text);
        }

        m_reload->started(compiled, result.ok());

        if (result.ok() && !thread.stopped() && m_module.windows().empty() && thread.trays().empty() &&
            !m_reload->rebuildPending()) {
            thread.quit(0);
            return;
        }
    }

    while (!thread.stopped()) {
        if (!m_reload->rebuildPending()) {
            thread.runEventLoop();
        }

        if (!m_reload->rebuildPending()) {
            break;
        }

        m_ran = true;
        reported(thread, m_reload->rebuild());
    }
}

void ScriptLogic::reported(VmThread& thread, const ReloadReport& report) const
{
    if (report.kind == ReloadReport::Kind::None) {
        return;
    }

    if (m_options.onReload) {
        m_options.onReload(report);
        return;
    }

    if (report.kind == ReloadReport::Kind::Failed) {
        thread.log(LogLevel::Error, report.errors);
    }

    if (const auto summary = report.summary(); !summary.empty()) {
        thread.log(LogLevel::Info, summary);
    }
}

void ScriptLogic::beforeInput(VmThread& thread, WindowId window, const InputEvent& input)
{
    if (m_options.beforeInput) {
        m_options.beforeInput(thread, window, input);
    }
}

void ScriptLogic::event(VmThread& thread, const Event& event)
{
    if (m_options.onEvent) {
        m_options.onEvent(thread, event);
    }

    if (const auto* closed = std::get_if<events::WindowClosed>(&event); closed != nullptr) {
        m_module.windowClosed(closed->window);
    }
}

void ScriptLogic::closeRequested(VmThread& thread, WindowId window)
{
    if (!m_module.closeRequested(window)) {
        return;
    }

    writeTree(thread, window);
    thread.closeWindow(window);
}

void ScriptLogic::stop(VmThread& thread)
{
    m_reload.reset();

    for (const WindowId window : m_module.windows()) {
        writeTree(thread, window);
    }

    if (m_options.profile) {
        const auto profile = thread.vm().stopProfile();

        if (m_options.frames) {
            m_options.frames->setOnProgress(nullptr, {});
        }

        if (m_options.onProfile && m_ran) {
            m_options.onProfile(profile);
        }
    }

    m_module.detach();
}

void ScriptLogic::writeTree(VmThread& thread, WindowId window) const
{
    if (!m_options.onTree) {
        return;
    }

    if (Scene* scene = thread.scene(window); scene != nullptr) {
        scene->updateLayout();
        m_options.onTree(window, gui::dumpTree(scene->root(), m_options.treeOptions));
    }
}

} // namespace ikizama::gui
