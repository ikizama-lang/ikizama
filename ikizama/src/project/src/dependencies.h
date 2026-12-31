#pragma once

// T77b: the projects that a project uses (`build::path()`, `build::git()`): one version of each one for the whole project,
// whoever asks for it, and the lock file that keeps the choice (docs/projects.md, "Dependencies").

#include "buildmodule.h"

#include <ikizama/project/project.h>

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ikizama {
namespace project {

// The same projects for the evaluations of all the project files of a build. When a project file asks for something that
// the version chosen before does not satisfy, another version is chosen and the whole evaluation starts again
// (takeRestart()).
class Dependencies
{
public:
    // What `build::git()` asks for.
    struct Request
    {
        enum class Kind {
            Tag,
            Version,
            Branch,
            Commit
        };
        Kind kind = Kind::Tag;
        std::string value;
        // The project that asks, for the messages.
        std::string from;

        // "tag v1.0.0", "version >=1.2, <2".
        [[nodiscard]] std::string text() const;
    };

    struct Loaded
    {
        Dependency info;
        // Every target of the project.
        std::vector<std::shared_ptr<TargetData>> targets;
    };

    Dependencies(std::filesystem::path root, const LoadOptions& options);

    // Both throw NativeError (E0804, E0805, E0806).
    std::shared_ptr<const Loaded> path(Evaluation& from,
                                       const std::string& path,
                                       const std::optional<std::string>& version);
    std::shared_ptr<const Loaded> git(Evaluation& from, const std::string& url, Request request);

    // The dependency whose folder is this one, or nullptr.
    [[nodiscard]] const Loaded* findByRoot(const std::filesystem::path& root) const;

    // Whether the evaluation must start again: the projects read are forgotten, the versions chosen stay.
    [[nodiscard]] bool takeRestart();

    // The projects used, the ones that a project uses before it.
    [[nodiscard]] std::vector<Dependency> dependencies() const;
    // The lock file for the versions chosen.
    [[nodiscard]] std::vector<LockedDependency> locked() const;

private:
    struct Choice
    {
        // "tag v1.2.0", "branch main", "commit 0123...".
        std::string reference;
        std::string commit;
        // Of the content; empty until it is known.
        std::string sha256;
        std::filesystem::path folder;
    };

    [[nodiscard]] static bool satisfies(const Choice& choice, const Request& request);
    [[nodiscard]] std::filesystem::path cache() const;
    [[nodiscard]] Choice choose(const std::string& url);
    // The content of a commit in the cache, downloaded when it is not there.
    void fetch(const std::string& url, Choice& choice);
    [[nodiscard]] const std::map<std::string, std::string>& references(const std::string& url);
    std::shared_ptr<const Loaded> load(Evaluation& from, Dependency info, const std::filesystem::path& gitRoot);

    std::filesystem::path m_root;
    const LoadOptions& m_options;
    std::vector<LockedDependency> m_lock;
    // By URL.
    std::map<std::string, std::vector<Request>> m_requests;
    std::map<std::string, Choice> m_choices;
    std::map<std::string, std::map<std::string, std::string>> m_references;
    // The projects being read, from the first one: a project found here uses itself.
    std::vector<std::pair<std::filesystem::path, std::string>> m_reading;
    std::vector<std::shared_ptr<const Loaded>> m_loaded;
    bool m_restart = false;
    int m_restarts = 0;
};

} // namespace project
} // namespace ikizama
