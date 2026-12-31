#include "testing/testsession.h"

#include "render/imagefile.h"
#include "testing/imagecompare.h"

#include <ikizama/core/driver/driver.h>

#include <algorithm>
#include <fstream>
#include <system_error>
#include <utility>

namespace ikizama::gui::apptest {

namespace {

namespace driver = core::driver;

constexpr std::string_view ActualSuffix = ".actual.png";
constexpr std::string_view DifferenceSuffix = ".difference.png";

// The files of a failure: only these are ever removed.
bool isArtifact(const std::string& file)
{
    return file == "tree.txt" || file == "log.txt" || (file.starts_with("screenshot") && file.ends_with(".png")) ||
           file.ends_with(ActualSuffix) || file.ends_with(DifferenceSuffix);
}

} // namespace

TestSession::TestSession(VmThread& thread, Options options) : m_driver(thread), m_options(std::move(options))
{
}

void TestSession::compareImage(const std::string& name, const std::optional<Found>& target)
{
    using Kind = DriveError::Kind;
    embed::SnapshotFiles* snapshots = m_options.snapshots.get();

    if (snapshots == nullptr) {
        throw DriveError(Kind::Usage, "there is nowhere to keep the snapshot `" + name + "`");
    }

    if (!snapshots->claim(name + ".png")) {
        throw DriveError(Kind::Usage, "the snapshot `" + name + "` is compared twice: give each snapshot its own name");
    }

    // What the test has just done is drawn too.
    m_driver.frame();
    const auto windows = m_driver.windows();

    if (windows.empty()) {
        throw DriveError(Kind::Failure,
                         "no window is open: there is nothing to compare with the snapshot `" + name + "`");
    }

    const Image actual = target ? m_driver.capture(*target) : m_driver.capture(windows.front().id);

    if (actual.empty()) {
        m_notes.push_back("image `" + name + "` not compared: no GPU device");
        return;
    }

    const auto path = snapshots->directory() / driver::pathFromUtf8(name + ".png");
    const std::string where = snapshots->shownDirectory() + name + ".png";
    std::string error;
    const std::optional<Image> expected = readPng(driver::pathToUtf8(path), error);
    const ImageComparison comparison = expected ? compareImages(*expected, actual) : ImageComparison{};

    if (comparison.same) {
        return;
    }

    if (snapshots->updates()) {
        std::error_code ignored;
        std::filesystem::create_directories(snapshots->directory(), ignored);

        if (!writePng(actual, driver::pathToUtf8(path), error)) {
            throw DriveError(Kind::Usage, "cannot write the snapshot " + where + ": " + error);
        }

        snapshots->addWritten(name + ".png");
        return;
    }

    saveImage(name + std::string(ActualSuffix), actual);

    if (!expected) {
        std::error_code ignored;

        if (std::filesystem::exists(path, ignored)) {
            throw DriveError(Kind::Failure, "cannot read the snapshot " + where + ": " + error);
        }

        throw DriveError(Kind::Failure,
                         "the snapshot `" + name + "` is new (" + where + "): look at the image drawn (" +
                             m_options.shownArtifacts + name + std::string(ActualSuffix) + "), then write it with `" +
                             snapshots->updateCommand() + "`");
    }

    saveImage(name + std::string(DifferenceSuffix), differenceImage(*expected, actual));
    std::string difference;

    if (comparison.sizesDiffer) {
        difference = "it is " + std::to_string(actual.width) + "x" + std::to_string(actual.height) + " pixels, not " +
                     std::to_string(expected->width) + "x" + std::to_string(expected->height);
    }
    else {
        difference = std::to_string(comparison.differentPixels) + " pixels differ (by up to " +
                     std::to_string(comparison.largestDifference) + " of 255)";
    }

    throw DriveError(Kind::Failure,
                     "the image differs from the snapshot " + where + ": " + difference +
                         "\n  drawn: " + m_options.shownArtifacts + name + std::string(ActualSuffix) +
                         "\n  difference, in red: " + m_options.shownArtifacts + name + std::string(DifferenceSuffix));
}

void TestSession::removeArtifacts() const
{
    if (m_options.artifacts.empty()) {
        return;
    }

    std::error_code error;
    std::vector<std::filesystem::path> files;

    for (std::filesystem::directory_iterator it(m_options.artifacts, error), end; !error && it != end;
         it.increment(error)) {
        if (isArtifact(driver::pathToUtf8(it->path().filename()))) {
            files.push_back(it->path());
        }
    }

    for (const auto& file : files) {
        std::filesystem::remove(file, error);
    }

    // The folders, when nothing else is in them (a folder that is not empty stays).
    std::filesystem::remove(m_options.artifacts, error);
    std::filesystem::remove(m_options.artifacts.parent_path(), error);
}

void TestSession::saveFailure(std::string_view log)
{
    if (m_options.artifacts.empty()) {
        return;
    }

    saveText("tree.txt", m_driver.tree());
    const auto windows = m_driver.windows();

    try {
        // The state the tree shows, drawn.
        m_driver.frame();
    } catch (const DriveError&) {
        // Another error of the application after the one that failed the test.
    }

    for (std::size_t index = 0; index < windows.size(); ++index) {
        saveImage(index == 0 ? "screenshot.png" : "screenshot-" + std::to_string(index + 1) + ".png",
                  m_driver.capture(windows[index].id));
    }

    if (!log.empty()) {
        saveText("log.txt", log);
    }
}

void TestSession::saveImage(const std::string& file, const Image& image)
{
    if (image.empty() || m_options.artifacts.empty()) {
        return;
    }

    std::error_code ignored;
    std::filesystem::create_directories(m_options.artifacts, ignored);
    std::string error;

    if (writePng(image, driver::pathToUtf8(m_options.artifacts / driver::pathFromUtf8(file)), error)) {
        m_artifacts.push_back(m_options.shownArtifacts + file);
    }
    else {
        m_notes.push_back("cannot write " + m_options.shownArtifacts + file + ": " + error);
    }
}

void TestSession::saveText(const std::string& file, std::string_view text)
{
    std::error_code ignored;
    std::filesystem::create_directories(m_options.artifacts, ignored);
    std::ofstream out(m_options.artifacts / driver::pathFromUtf8(file), std::ios::binary | std::ios::trunc);
    out << text;

    if (out) {
        m_artifacts.push_back(m_options.shownArtifacts + file);
    }
    else {
        m_notes.push_back("cannot write " + m_options.shownArtifacts + file);
    }
}

} // namespace ikizama::gui::apptest
