// U31: the hot reload of an application (module/hotreload.h), headless: the files are in memory and change while the
// application runs; its timer finds the change. The functions of a script change in place, a component is made again with
// what the user did, a literal is written into the objects at once, a program that does not compile goes on with its
// errors over its windows, a program inside `ui::run()` is rebuilt when the loop is left.
#include "scriptrun.h"
#include "items/scene.h"
#include "module/hotreload.h"

#include <ikizama/core/compiler/pipeline.h>

#include <gtest/gtest.h>

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

namespace {

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// Files in memory that the test changes while the VM thread reads them.
class Files final : public core::compiler::ModuleLoader
{
public:
    void set(const std::filesystem::path& path, std::string text)
    {
        const std::lock_guard lock(m_mutex);
        m_files[path.lexically_normal().generic_string()] = std::move(text);
    }

    [[nodiscard]] std::optional<std::string> read(const std::filesystem::path& path) const override
    {
        const std::lock_guard lock(m_mutex);
        const auto found = m_files.find(path.lexically_normal().generic_string());
        return found == m_files.end() ? std::nullopt : std::optional(found->second);
    }

private:
    mutable std::mutex m_mutex;
    std::map<std::string, std::string> m_files;
};

// An application with its files watched, and the reports of its reloads.
class ReloadRun
{
public:
    ReloadRun(const std::string& main, std::string text, std::map<std::string, std::string> others = {})
    {
        m_files.set(main, std::move(text));

        for (auto& [path, other] : others) {
            m_files.set(path, std::move(other));
        }

        ScriptOptions options;
        options.path = main;
        options.watch = true;
        options.watchInterval = 0.1;
        options.loader = &m_files;
        options.onReload = [this](const ReloadReport& report) {
            const std::lock_guard lock(m_mutex);
            m_reports.push_back(report);
        };
        m_run = std::make_unique<ScriptRun>(std::move(options));
        // The overlay of the errors, which the textual tree leaves out.
        m_run->logic().onFrame = [this](VmThread& thread) {
            std::size_t panels = 0;

            for (const WindowState& window : thread.windows()) {
                if (window.scene != nullptr) {
                    panels += window.scene->overlay().children().size();
                }
            }

            m_overlays = panels;
        };
    }

    ScriptRun& run()
    {
        return *m_run;
    }
    void change(const std::string& path, std::string text)
    {
        m_files.set(path, std::move(text));
    }
    // Frames until a reload is reported (at most limit), and two more for it to be drawn.
    std::optional<ReloadReport> next(int limit = 60)
    {
        for (int frame = 0; frame < limit; ++frame) {
            m_run->iterate(1);
            const std::lock_guard lock(m_mutex);

            if (m_reports.size() > m_seen) {
                const ReloadReport report = m_reports[m_seen++];
                m_mutex.unlock();
                m_run->iterate(2);
                m_mutex.lock();
                return report;
            }
        }

        return std::nullopt;
    }
    [[nodiscard]] std::size_t overlays() const
    {
        return m_overlays;
    }

private:
    Files m_files;
    std::mutex m_mutex;
    std::vector<ReloadReport> m_reports;
    std::size_t m_seen = 0;
    std::atomic<std::size_t> m_overlays = 0;
    std::unique_ptr<ScriptRun> m_run;
};

const char* const scriptSource = R"ikizama(
import ui;

fun caption(n : int) : string {
    return $"clicks: {n}";
}

var clicks = 0;
const window = ui::Window(title: "Reload", width: 200.0, height: 100.0);
const count = ui::Property(0, name: "count");
const label = ui::Text(name: "label");
label.properties.text.bind(() => caption(count.get()));
const area = ui::MouseArea(width: 200.0, height: 100.0);
area.onClicked(fun (_event) {
    clicks += 1;
    count.set(clicks);
});
window.content.add(label);
window.content.add(area);
)ikizama";

std::string replaced(std::string text, const std::string& from, const std::string& to)
{
    const auto at = text.find(from);
    EXPECT_NE(at, std::string::npos) << from;

    if (at != std::string::npos) {
        text.replace(at, from.size(), to);
    }

    return text;
}

} // namespace

TEST(HotReloadTests, FunctionsChangeInPlace)
{
    ReloadRun reload("app/main.iki", scriptSource);
    ScriptRun& run = reload.run();
    ASSERT_TRUE(run.start());
    run.iterate(3);
    run.click(100, 50);
    run.click(100, 50);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"clicks: 2\"")) << run.tree();
    const WindowId window = run.firstWindow();

    reload.change("app/main.iki", replaced(scriptSource, "$\"clicks: {n}\"", "$\"taps: {n}\""));
    const auto report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::InPlace) << report->summary();
    EXPECT_EQ(report->changes, std::vector<std::string>{"caption"});
    EXPECT_EQ(report->summary(), "reloaded app/main.iki: in place (caption)");
    // The binding calls the new code; the variables of the program live on.
    EXPECT_TRUE(contains(run.tree(), "Text #label \"taps: 2\"")) << run.tree();
    run.click(100, 50);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"taps: 3\"")) << run.tree();
    EXPECT_EQ(run.firstWindow(), window);
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

namespace {

const char* const componentSource = R"ikizama(
import ui;

component Chip : ui::Rectangle {
    width: 30.0;
    height: 10.0;
}

export component Main : ui::Window {
    property count : int = 0;
    property twice : int = 0;
    property note : string = "none";

    title: "Counter";
    width: 200.0;
    height: 120.0;

    ui::Text { id: label; text: $"count {count} {note}"; }
    ui::Text { id: other; y: 20.0; text: $"twice {twice}"; }
    ui::MouseArea {
        y: 40.0;
        width: 200.0;
        height: 80.0;

        onClicked {
            count += 1;
            twice = count * 2;
            note = "clicked";
        }
    }
    ui::Row {
        y: 100.0;

        Chip { id: first; }
        Chip { id: second; width: 60.0; }
    }
}
)ikizama";

} // namespace

TEST(HotReloadTests, ComponentsAreRebuiltWithWhatTheUserDid)
{
    ReloadRun reload("app/main.ikui", componentSource);
    ScriptRun& run = reload.run();
    ASSERT_TRUE(run.start());
    run.iterate(3);

    for (int click = 0; click < 3; ++click) {
        run.click(100, 80);
    }

    EXPECT_TRUE(contains(run.tree(), "Text #label \"count 3 clicked\"")) << run.tree();
    EXPECT_TRUE(contains(run.tree(), "Text #other \"twice 6\"")) << run.tree();
    const WindowId window = run.firstWindow();

    // A new object, another text; `twice` bound now, `note` of another type: neither carried.
    std::string changed = replaced(componentSource, "$\"count {count} {note}\"", "$\"total {count} {note}\"");
    changed = replaced(changed, "property twice : int = 0;", "property twice : int = count * 10;");
    changed = replaced(changed, "property note : string = \"none\";", "property note : int = 5;");
    changed = replaced(changed, "            twice = count * 2;\n            note = \"clicked\";\n", "");
    changed = replaced(changed, "    ui::Row {", "    ui::Text { id: added; y: 60.0; text: \"new\"; }\n    ui::Row {");
    reload.change("app/main.ikui", changed);
    auto report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    EXPECT_EQ(report->reason, "a component changed");
    EXPECT_EQ(report->count, 1u);
    EXPECT_EQ(report->summary(), "reloaded app/main.ikui: rebuilt (a component changed), 1 value kept");
    std::string tree = run.tree();
    EXPECT_TRUE(contains(tree, "Text #label \"total 3 5\"")) << tree;
    EXPECT_TRUE(contains(tree, "Text #other \"twice 30\"")) << tree;
    EXPECT_TRUE(contains(tree, "Text #added \"new\"")) << tree;
    // The same window.
    EXPECT_EQ(run.application().windowIds(), std::vector<WindowId>{window});
    run.click(100, 80);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"total 4 5\"")) << run.tree();
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(HotReloadTests, LiteralsAreWrittenAtOnce)
{
    ReloadRun reload("app/main.ikui", componentSource);
    ScriptRun& run = reload.run();
    ASSERT_TRUE(run.start());
    run.iterate(3);
    run.click(100, 80);
    EXPECT_TRUE(contains(run.tree(), "Chip #first [0,100 30x10]")) << run.tree();
    EXPECT_TRUE(contains(run.tree(), "Chip #second [30,100 60x10]")) << run.tree();

    // The width of the chips: the second one has its own.
    std::string changed = replaced(componentSource, "    width: 30.0;", "    width: 45.0;");
    changed = replaced(changed, "    width: 200.0;\n    height: 120.0;", "    width: 200.0;\n    height: 130.0;");
    changed = replaced(changed, "text: $\"twice {twice}\"", "text: $\"twice {twice}\"; x: -4.0");
    reload.change("app/main.ikui", changed);
    // Not a literal of its own (a new assignment): compiled.
    auto report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();

    // Only literals now.
    changed = replaced(changed, "    width: 45.0;", "    width: 50.0;");
    changed = replaced(changed, "x: -4.0", "x: -8.0");
    reload.change("app/main.ikui", changed);
    report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Patched) << report->summary();
    EXPECT_EQ(report->count, 2u);
    EXPECT_EQ(report->changes, (std::vector<std::string>{"Chip.width = 50.0", "Main/Text#2.x = -8.0"}));
    const std::string tree = run.tree();
    EXPECT_TRUE(contains(tree, "Chip #first [0,100 50x10]")) << tree;
    EXPECT_TRUE(contains(tree, "Chip #second [50,100 60x10]")) << tree;
    EXPECT_TRUE(contains(tree, "Text #other \"twice 2\" [-8,20")) << tree;
    // The compilation confirms it, with nothing more to tell.
    EXPECT_FALSE(reload.next(40));
    // T90: a literal without decimals is a real too.
    changed = replaced(changed, "    width: 50.0;", "    width: 55;");
    changed = replaced(changed, "x: -8.0", "x: -6");
    reload.change("app/main.ikui", changed);
    report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Patched) << report->summary();
    EXPECT_TRUE(contains(run.tree(), "Chip #first [0,100 55x10]")) << run.tree();
    EXPECT_TRUE(contains(run.tree(), "Text #other \"twice 2\" [-6,20")) << run.tree();
    EXPECT_FALSE(reload.next(40));
    changed = replaced(changed, "    width: 55;", "    width: 50.0;");
    // A component made later has the new values.
    reload.change("app/main.ikui", replaced(changed, "Chip { id: second; width: 60.0; }", "Chip { id: second; }"));
    report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    EXPECT_TRUE(contains(run.tree(), "Chip #second [50,100 50x10]")) << run.tree();
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(HotReloadTests, ErrorsAreShownUntilTheProgramCompiles)
{
    ReloadRun reload("app/main.ikui", componentSource);
    ScriptRun& run = reload.run();
    ASSERT_TRUE(run.start());
    run.iterate(3);
    run.click(100, 80);
    EXPECT_EQ(reload.overlays(), 0u);

    reload.change("app/main.ikui", replaced(componentSource, "count += 1;", "count += \"one\";"));
    auto report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Failed) << report->summary();
    EXPECT_TRUE(contains(report->errors, "error[E0")) << report->errors;
    EXPECT_EQ(reload.overlays(), 1u);
    // The application goes on as it was.
    run.click(100, 80);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"count 2 clicked\"")) << run.tree();

    reload.change("app/main.ikui", replaced(componentSource, "count += 1;", "count += 10;"));
    report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    EXPECT_EQ(reload.overlays(), 0u);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"count 2 clicked\"")) << run.tree();
    run.click(100, 80);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"count 12 clicked\"")) << run.tree();
}

TEST(HotReloadTests, TheTopLevelRunsAgain)
{
    // A change that T53b refuses (a new variable), and one of the top-level code.
    ReloadRun reload("app/main.iki", scriptSource, {{"app/more.iki", "export const more = \"!\";\n"}});
    ScriptRun& run = reload.run();
    ASSERT_TRUE(run.start());
    run.iterate(3);
    run.click(100, 50);

    std::string changed = replaced(scriptSource, "var clicks = 0;", "var clicks = 0;\nvar extra = 1;");
    reload.change("app/main.iki", changed);
    auto report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    EXPECT_TRUE(contains(report->reason, "top-level")) << report->reason;
    // Nothing of the script was written while the events ran: the variables start again.
    EXPECT_EQ(report->count, 0u);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"clicks: 0\"")) << run.tree();

    changed = replaced(changed, "title: \"Reload\"", "title: \"Again\"");
    changed = replaced(changed, "import ui;", "import ui;\nimport \"more.iki\" as more;");
    changed = replaced(changed, "return $\"clicks: {n}\";", "return $\"clicks: {n}{more::more}\";");
    reload.change("app/main.iki", changed);
    report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    EXPECT_TRUE(contains(run.tree(), "Text #label \"clicks: 0!\"")) << run.tree();
    // The module it imports is watched too.
    reload.change("app/more.iki", "export const more = \"?\";\n");
    report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->files, std::vector<std::string>{"more.iki"});
    EXPECT_TRUE(contains(run.tree(), "Text #label \"clicks: 0?\"")) << run.tree();
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
}

TEST(HotReloadTests, TheEventLoopOfTheProgramIsLeft)
{
    const std::string source = std::string(scriptSource) + "ui::run();\n";
    ReloadRun reload("app/main.iki", source);
    ScriptRun& run = reload.run();
    ASSERT_TRUE(run.start());
    run.iterate(3);
    run.click(100, 50);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"clicks: 1\"")) << run.tree();

    reload.change("app/main.iki", replaced(source, "title: \"Reload\"", "title: \"Again\""));
    auto report = reload.next();
    ASSERT_TRUE(report) << joined(run.errors()) << joined(run.handlerErrors()) << run.tree();
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    EXPECT_EQ(report->reason, "the top-level code changed");
    EXPECT_TRUE(contains(run.tree(), "Text #label \"clicks: 0\"")) << run.tree();
    // The new program runs its events, and is rebuilt again.
    run.click(100, 50);
    EXPECT_TRUE(contains(run.tree(), "Text #label \"clicks: 1\"")) << run.tree();
    reload.change("app/main.iki", replaced(source, "title: \"Reload\"", "title: \"Once more\""));
    report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    EXPECT_EQ(run.application().windowIds().size(), 1u);
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
    EXPECT_TRUE(run.handlerErrors().empty()) << joined(run.handlerErrors());
}

TEST(HotReloadTests, ScrollingIsKept)
{
    const std::string source = R"ikizama(
import ui;

export component Main : ui::Window {
    width: 200.0;
    height: 100.0;

    ui::Flickable {
        id: list;
        width: 200.0;
        height: 100.0;
        contentHeight: 1000.0;

        ui::Rectangle { width: 200.0; height: 1000.0; color: ui::color("tan"); }
    }

    onCompleted { ui::after(50, fun () { list.contentY = 300.0; }); }
}
)ikizama";
    ReloadRun reload("app/main.ikui", source);
    ScriptRun& run = reload.run();
    ASSERT_TRUE(run.start());
    run.iterate(10);
    EXPECT_TRUE(contains(run.tree(), "contentY=300")) << run.tree();
    reload.change("app/main.ikui", replaced(source, "list.contentY = 300.0;", "list.contentY = list.contentY;"));
    const auto report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    run.iterate(10);
    EXPECT_TRUE(contains(run.tree(), "contentY=300")) << run.tree();
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
}

TEST(HotReloadTests, TheWindowAndTheFocusAreKept)
{
    const std::string source = R"ikizama(
import ui;

export component Main : ui::Window {
    width: 200.0;
    height: 100.0;

    ui::MouseArea { id: first; width: 10.0; height: 10.0; focusPolicy: ui::FocusPolicy::Strong; }
    ui::MouseArea { id: second; y: 20.0; width: 10.0; height: 10.0; focusPolicy: ui::FocusPolicy::Strong; }

    onCompleted { ui::after(50, fun () { second.forceActiveFocus(); }); }
}
)ikizama";
    ReloadRun reload("app/main.ikui", source);
    ScriptRun& run = reload.run();
    ASSERT_TRUE(run.start());
    run.iterate(10);
    // The user makes the window larger.
    const WindowId window = run.firstWindow();
    run.application().resizeHeadless(window, 300, 150);
    run.iterate(3);
    EXPECT_TRUE(contains(run.tree(), "@1 Item [0,0 300x150]")) << run.tree();

    std::string changed = replaced(source, "second.forceActiveFocus();", "");
    changed = replaced(
        changed, "ui::MouseArea { id: first;", "ui::MouseArea { id: third; x: 50.0; }\n    ui::MouseArea { id: first;");
    reload.change("app/main.ikui", changed);
    auto report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->kind, ReloadReport::Kind::Rebuilt) << report->summary();
    std::string tree = run.tree();
    EXPECT_TRUE(contains(tree, "[0,0 300x150]")) << tree;
    EXPECT_TRUE(contains(tree, "MouseArea #second [0,20 10x10] focused")) << tree;
    EXPECT_TRUE(contains(tree, "MouseArea #third")) << tree;

    // The program asks another size: it has it.
    reload.change("app/main.ikui", replaced(changed, "    height: 100.0;", "    height: 120.0;"));
    report = reload.next();
    ASSERT_TRUE(report);
    EXPECT_EQ(report->summary(), "reloaded app/main.ikui: 1 object given the new values");
    run.iterate(3);
    EXPECT_TRUE(contains(run.tree(), "@4 Item [0,0 300x120]")) << run.tree();
    EXPECT_EQ(run.application().windowIds(), std::vector<WindowId>{window});
    EXPECT_TRUE(run.errors().empty()) << joined(run.errors());
}

} // namespace ikizama::gui::tests
