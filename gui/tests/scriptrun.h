#pragma once

// U10: a script run headless by the application (ScriptLogic) for the tests of the module ui: what it prints, its errors,
// its tree at every frame, the input posted as the windows of the system would (moduletests.cpp, bindingtests.cpp).
#include "items/scene.h"
#include "items/treedump.h"
#include "module/libraries.h"
#include "module/scriptlogic.h"
#include "window/application.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace ikizama::gui::tests {

// The logic of a script that also writes the tree of its windows at every frame (on the VM thread, read by the test).
class RecordingLogic : public ScriptLogic
{
public:
    using ScriptLogic::ScriptLogic;

    // Called at the end of every frame, on the VM thread.
    std::function<void(VmThread&)> onFrame;

    void frame(VmThread& thread, const FrameTime& time) override
    {
        ScriptLogic::frame(thread, time);
        std::string text;

        for (const WindowId id : module().windows()) {
            if (Scene* scene = thread.scene(id); scene != nullptr) {
                scene->updateLayout();
                text += dumpTree(scene->root(), {.properties = true});
            }
        }

        {
            std::lock_guard lock(m_mutex);
            m_tree = std::move(text);
        }

        if (onFrame) {
            onFrame(thread);
        }
    }

    [[nodiscard]] std::string tree()
    {
        std::lock_guard lock(m_mutex);
        return m_tree;
    }

private:
    std::mutex m_mutex;
    std::string m_tree;
};

// A script run headless: what it prints, its errors (the log's and those of its handlers), its tree.
class ScriptRun
{
public:
    // `adjust` changes the options of the application before it is made.
    explicit ScriptRun(ScriptOptions script,
                       bool gpu = false,
                       float scale = 1,
                       const std::function<void(ApplicationOptions&)>& adjust = {})
    {
        script.onError = [this](const embed::Error& error) {
            std::lock_guard lock(m_mutex);
            m_handlerErrors.push_back(error.message);
            m_handlerCodes.push_back(error.code);
        };
        auto logic = std::make_unique<RecordingLogic>(std::move(script));
        m_logic = logic.get();
        ApplicationOptions options;
        options.headless = true;
        options.gpu = gpu;
        options.headlessScale = scale;
        options.fonts.systemFonts = false;
        options.vm.natives = &logic->natives();
        m_libraries = std::make_unique<GuiLibraryLoader>(std::vector<std::filesystem::path>{}, &logic->natives());
        options.vm.libraries = m_libraries.get();
        options.vm.onOutput = [this](std::string_view text) {
            std::lock_guard lock(m_mutex);
            m_output += text;
        };
        options.log = [this](LogLevel level, std::string_view message) {
            std::lock_guard lock(m_mutex);

            if (level == LogLevel::Error) {
                m_errors.emplace_back(message);
            }
            else if (level == LogLevel::Warning) {
                m_warnings.emplace_back(message);
            }
        };

        if (adjust) {
            adjust(options);
        }

        m_application = std::make_unique<Application>(std::move(options), std::move(logic));
    }

    static ScriptOptions source(std::string text)
    {
        ScriptOptions options;
        options.source = std::move(text);
        options.name = "test.iki";
        return options;
    }

    ~ScriptRun()
    {
        m_application->shutdown();
    }

    bool start()
    {
        std::string error;
        const bool started = m_application->start(error);
        EXPECT_TRUE(started) << error;
        return started;
    }

    // Some iterations (a tick each, 1/60 s of virtual time); false when the application is done.
    bool iterate(int count = 1)
    {
        for (int index = 0; index < count; ++index) {
            if (!m_application->iterate()) {
                return false;
            }
        }

        return true;
    }

    // Runs until the application quits (at most the iterations); its exit code, -1 when it did not quit.
    int runToEnd(int limit = 600)
    {
        for (int index = 0; index < limit; ++index) {
            if (!m_application->iterate()) {
                return m_application->exitCode();
            }
        }

        return -1;
    }

    // A click of the left button at the position of the first window, then some frames to see what it did.
    void click(float x, float y)
    {
        const WindowId window = firstWindow();
        PointerInput input;
        input.position = {x, y};
        m_application->postInput(window, input);
        input.kind = PointerInput::Kind::Press;
        input.button = buttons::Left;
        input.buttons = buttons::Left;
        m_application->postInput(window, input);
        input.kind = PointerInput::Kind::Release;
        input.buttons = buttons::None;
        m_application->postInput(window, input);
        // Far enough apart that two clicks are never a double click.
        iterate(40);
    }

    [[nodiscard]] WindowId firstWindow() const
    {
        const auto ids = m_application->windowIds();
        EXPECT_FALSE(ids.empty());
        return ids.empty() ? 0 : ids.front();
    }

    [[nodiscard]] std::string output()
    {
        std::lock_guard lock(m_mutex);
        return m_output;
    }
    [[nodiscard]] std::vector<std::string> errors()
    {
        std::lock_guard lock(m_mutex);
        return m_errors;
    }
    // U05: the warnings of the log (an image that cannot be loaded).
    [[nodiscard]] std::vector<std::string> warnings()
    {
        std::lock_guard lock(m_mutex);
        return m_warnings;
    }
    [[nodiscard]] std::vector<std::string> handlerErrors()
    {
        std::lock_guard lock(m_mutex);
        return m_handlerErrors;
    }
    // U14: their codes.
    [[nodiscard]] std::vector<std::string> handlerCodes()
    {
        std::lock_guard lock(m_mutex);
        return m_handlerCodes;
    }
    [[nodiscard]] std::string tree()
    {
        return m_logic->tree();
    }
    [[nodiscard]] Application& application()
    {
        return *m_application;
    }
    [[nodiscard]] RecordingLogic& logic()
    {
        return *m_logic;
    }

private:
    std::mutex m_mutex;
    std::string m_output;
    std::vector<std::string> m_errors;
    std::vector<std::string> m_warnings;
    std::vector<std::string> m_handlerErrors;
    std::vector<std::string> m_handlerCodes;
    RecordingLogic* m_logic = nullptr;
    std::unique_ptr<GuiLibraryLoader> m_libraries;
    std::unique_ptr<Application> m_application;
};

inline std::filesystem::path example(const std::string& name)
{
    return std::filesystem::path(IKIZAMA_GUI_EXAMPLES_DIR) / name;
}

inline std::string joined(const std::vector<std::string>& lines)
{
    std::string text;

    for (const auto& line : lines) {
        text += line + "\n";
    }

    return text;
}

} // namespace ikizama::gui::tests
