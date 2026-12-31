#pragma once

// U12: a test that runs in its application: the engine that drives it, the snapshots next to the file of the test and
// what a failure leaves for whoever reads it (DU14): `<file>.failures/<test>/` with the tree, the screenshot, the images
// that differ and the log. Made by the runner (testing/testrunner.h), used by `ui::test` (module/testing.cpp). On the VM
// thread.
#include "render/image.h"
#include "testing/appdriver.h"

#include <ikizama/embed.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama::gui::apptest {

class TestSession
{
public:
    struct Options
    {
        // The snapshots of the file, shared by its tests; nullptr: nowhere to keep them.
        std::shared_ptr<embed::SnapshotFiles> snapshots;
        // Where a failure leaves its files (empty: nowhere), and how the messages write it (with a `/` at the end).
        std::filesystem::path artifacts;
        std::string shownArtifacts;
    };

    TestSession(VmThread& thread, Options options);

    [[nodiscard]] AppDriver& driver()
    {
        return m_driver;
    }
    [[nodiscard]] embed::SnapshotFiles* snapshots() const
    {
        return m_options.snapshots.get();
    }

    // Compares the pixels with `<name>.png` of the snapshots; a DriveError when they differ or the snapshot is new.
    // Without a GPU device nothing is compared: a note tells it.
    void compareImage(const std::string& name, const std::optional<Found>& target);

    // Removes the files a failure of the test left in an earlier run.
    void removeArtifacts() const;
    // The test failed: the tree and the screenshot of each window, the log.
    void saveFailure(std::string_view log);

    // The files written, as the messages write them, and the remarks of the test.
    [[nodiscard]] const std::vector<std::string>& artifacts() const
    {
        return m_artifacts;
    }
    [[nodiscard]] const std::vector<std::string>& notes() const
    {
        return m_notes;
    }

private:
    void saveImage(const std::string& file, const Image& image);
    void saveText(const std::string& file, std::string_view text);

    AppDriver m_driver;
    Options m_options;
    std::vector<std::string> m_artifacts;
    std::vector<std::string> m_notes;
};

} // namespace ikizama::gui::apptest
