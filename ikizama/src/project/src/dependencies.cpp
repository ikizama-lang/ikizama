#include "dependencies.h"

#include "versions.h"

#include <ikizama/core/common/json.h>
#include <ikizama/core/common/platform.h>
#include <ikizama/core/common/sha256.h>
#include <ikizama/core/driver/driver.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace common = ::ikizama::core::common;
namespace driver = ::ikizama::core::driver;
namespace json = ::ikizama::core::common::json;
namespace platform = ::ikizama::core::common::platform;
namespace fs = std::filesystem;

using namespace ::ikizama::project;
using ::ikizama::embed::NativeError;

namespace {

constexpr int LOCK_VERSION = 1;
// Far more than any project: they stop the projects made to never end.
constexpr std::size_t DEPTH_LIMIT = 64;
constexpr int RESTART_LIMIT = 100;

[[noreturn]] void invalid(const std::string& message)
{
    throw NativeError("E0804", message);
}

[[noreturn]] void conflict(const std::string& message)
{
    throw NativeError("E0805", message);
}

[[noreturn]] void unavailable(const std::string& message)
{
    throw NativeError("E0806", message);
}

std::string pathWithSlashes(const fs::path& path)
{
    const auto text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

std::string readFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

bool isCommit(const std::string& text)
{
    return (text.size() == 40 || text.size() == 64) && text.find_first_not_of("0123456789abcdef") == std::string::npos;
}

// The URL of a repository without what does not change it, so that it is the same project whoever writes it.
std::string repositoryUrl(std::string url)
{
    static const std::vector<std::string> schemes{"https://", "http://", "ssh://", "git://", "file://"};
    const auto scheme = std::find_if(
        schemes.begin(), schemes.end(), [&](const std::string& prefix) { return url.starts_with(prefix); });
    const auto colon = url.find(':');
    const auto at = url.find('@');
    // `git@host:path`: not `host::address`, which runs a program (a remote helper of git).
    const auto short_ = scheme == schemes.end() && at != std::string::npos && at > 0 && colon != std::string::npos &&
                        at < colon && url.find('/') > colon && url.find("::") == std::string::npos;
    const auto blank = std::any_of(url.begin(), url.end(), [](char c) { return static_cast<unsigned char>(c) <= ' '; });

    if (blank || url.starts_with('-') || (scheme == schemes.end() && !short_)) {
        invalid("`" + url +
                "` is not the URL of a git repository: `https://...`, `ssh://...`, `file://...` or `user@host:path`");
    }

    if (scheme != schemes.end()) {
        const auto host = url.substr(scheme->size(), url.find('/', scheme->size()) - scheme->size());

        if (const auto user = host.rfind('@'); user != std::string::npos && host.find(':') < user) {
            // Not repeated in the message.
            invalid(
                "the URL of a repository has a password, which would be written in the lock file: git asks for it, "
                "or a credential helper of git keeps it");
        }
    }

    while (url.ends_with('/')) {
        url.pop_back();
    }

    if (url.ends_with(".git")) {
        url.resize(url.size() - 4);
    }

    return url;
}

// A folder that is removed at the end.
class TemporaryFolder
{
public:
    explicit TemporaryFolder(const fs::path& parent)
        : path(parent / (".new-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
    {
        std::error_code error;
        fs::create_directories(path, error);

        if (error) {
            unavailable("cannot write in the cache `" + driver::pathToUtf8(parent) + "`: " + error.message());
        }
    }
    ~TemporaryFolder()
    {
        remove(path);
    }
    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;

    static void remove(const fs::path& folder)
    {
        std::error_code ignored;

        // git makes read-only files, which Windows does not remove.
        for (fs::recursive_directory_iterator it(folder, ignored), end; !ignored && it != end; it.increment(ignored)) {
            std::error_code unchanged;

            if (!it->is_symlink(unchanged)) {
                fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, unchanged);
            }
        }

        fs::remove_all(folder, ignored);
    }

    fs::path path;
};

// Runs git; returns its output, or empty (with the reason in error) when it fails.
std::optional<std::string> git(const fs::path& folder, std::vector<std::string> arguments, std::string& error)
{
    // When a hook of git runs the build, these name the repository of the user.
    static const std::vector<std::string> without{"GIT_DIR",
                                                  "GIT_WORK_TREE",
                                                  "GIT_INDEX_FILE",
                                                  "GIT_COMMON_DIR",
                                                  "GIT_OBJECT_DIRECTORY",
                                                  "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                                                  "GIT_NAMESPACE",
                                                  "GIT_PREFIX"};
    arguments.insert(arguments.begin(),
                     {"git",
                      // The same files on every machine, and nothing of the repository is run.
                      "-c",
                      "core.autocrlf=false",
                      "-c",
                      "core.eol=lf",
                      "-c",
                      "core.symlinks=false",
                      "-c",
                      "core.longpaths=true",
                      "-c",
                      "core.hooksPath=" + driver::pathToUtf8(folder / "no-hooks"),
                      "-c",
                      "protocol.ext.allow=never",
                      "-c",
                      "filter.lfs.smudge=",
                      "-c",
                      "filter.lfs.process=",
                      "-c",
                      "filter.lfs.required=false"});
    const auto code =
        platform::runProcess(arguments, folder / "output", folder / "errors", {.withoutVariables = without});

    if (!code) {
        error = "the command `git` was not found: install git (https://git-scm.com)";
        return std::nullopt;
    }

    if (*code != 0) {
        error = readFile(folder / "errors");

        while (error.ends_with('\n') || error.ends_with('\r')) {
            error.pop_back();
        }

        if (error.empty()) {
            error = "git ended with the code " + std::to_string(*code);
        }

        return std::nullopt;
    }

    return readFile(folder / "output");
}

// The fingerprint of the files of a folder: their names and their bytes.
std::string contentOf(const fs::path& folder)
{
    std::vector<std::string> files;
    std::error_code error;

    for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        std::error_code ignored;

        if (!it->is_directory(ignored) || it->is_symlink(ignored)) {
            const auto name = it->path().lexically_relative(folder).generic_u8string();
            files.emplace_back(name.begin(), name.end());
        }
    }

    if (error) {
        return {};
    }

    std::sort(files.begin(), files.end());
    std::string text;

    for (const auto& file : files) {
        text += common::sha256Hex(readFile(folder / driver::pathFromUtf8(file))) + " " + file + "\n";
    }

    return common::sha256Hex(text);
}

} // namespace

fs::path ikizama::project::lockPath(const fs::path& root)
{
    return root / LOCK_FILE;
}

std::vector<LockedDependency> ikizama::project::readLock(const fs::path& root)
{
    std::error_code error;

    if (!fs::exists(lockPath(root), error)) {
        return {};
    }

    const auto wrong = [](const std::string& reason) {
        throw std::runtime_error(std::string("`") + LOCK_FILE + "` " + reason +
                                 ": `ikizama-build update` writes it again");
    };
    std::vector<LockedDependency> locked;

    try {
        const auto document = json::parse(driver::readTextFile(lockPath(root)));

        if (document["version"].asInteger() != LOCK_VERSION) {
            wrong("is of another version of ikizama-build");
        }

        for (const auto& value : document["dependencies"].asArray()) {
            LockedDependency dependency{value["name"].asString(),
                                        value["url"].asString(),
                                        value["reference"].asString(),
                                        value["commit"].asString(),
                                        value["sha256"].asString()};

            // The commit is the name of a folder and an argument of git.
            if (dependency.url.empty() || !isCommit(dependency.commit)) {
                wrong("is not valid");
            }

            locked.push_back(std::move(dependency));
        }
    } catch (const json::ParseError&) {
        wrong("is not valid (a merge left in it?)");
    }

    return locked;
}

bool ikizama::project::writeLock(const Project& project)
{
    const auto path = lockPath(project.root);
    std::error_code error;

    if (project.lock.empty()) {
        // Only one of ours is removed: another one was an error of readLock().
        return fs::remove(path, error);
    }

    // One dependency per line, by URL: few conflicts in a merge.
    std::string text = "{\"version\":" + std::to_string(LOCK_VERSION) + ",\"dependencies\":[\n";

    for (std::size_t i = 0; i < project.lock.size(); ++i) {
        const auto& dependency = project.lock[i];
        text += "  " +
                json::Value::makeObject({{"name", dependency.name},
                                         {"url", dependency.url},
                                         {"reference", dependency.reference},
                                         {"commit", dependency.commit},
                                         {"sha256", dependency.sha256}})
                    .dump() +
                (i + 1 < project.lock.size() ? ",\n" : "\n");
    }

    text += "]}\n";

    if (fs::exists(path, error) && readFile(path) == text) {
        return false;
    }

    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();

    if (!out) {
        throw std::runtime_error(std::string("cannot write `") + LOCK_FILE + "`");
    }

    return true;
}

std::string Dependencies::Request::text() const
{
    static const char* const kinds[] = {"tag ", "version ", "branch ", "commit "};
    return kinds[static_cast<int>(kind)] + value;
}

Dependencies::Dependencies(fs::path root, const LoadOptions& options) : m_root(std::move(root)), m_options(options)
{
    // The whole lock file is made again, also when it cannot be read.
    if (options.update && options.update->empty()) {
        return;
    }

    m_lock = readLock(m_root);

    for (const auto& name : options.update.value_or(std::vector<std::string>{})) {
        if (std::erase_if(m_lock, [&](const LockedDependency& locked) { return locked.name == name; }) == 0) {
            throw driver::UsageError("the lock file has no dependency '" + name + "'");
        }
    }
}

bool Dependencies::takeRestart()
{
    m_reading.clear();

    if (!std::exchange(m_restart, false)) {
        return false;
    }

    m_loaded.clear();
    return true;
}

const Dependencies::Loaded* Dependencies::findByRoot(const fs::path& root) const
{
    const auto it =
        std::find_if(m_loaded.begin(), m_loaded.end(), [&](const auto& loaded) { return loaded->info.root == root; });
    return it == m_loaded.end() ? nullptr : it->get();
}

std::vector<Dependency> Dependencies::dependencies() const
{
    std::vector<Dependency> result;

    for (const auto& loaded : m_loaded) {
        result.push_back(loaded->info);
    }

    return result;
}

std::vector<LockedDependency> Dependencies::locked() const
{
    std::vector<LockedDependency> result;

    for (const auto& loaded : m_loaded) {
        if (!loaded->info.url.empty()) {
            const auto& choice = m_choices.at(loaded->info.url);
            result.push_back({loaded->info.name, loaded->info.url, choice.reference, choice.commit, choice.sha256});
        }
    }

    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.url < b.url; });
    return result;
}

std::shared_ptr<const Dependencies::Loaded> Dependencies::path(Evaluation& from,
                                                               const std::string& path,
                                                               const std::optional<std::string>& version)
{
    const auto written = driver::pathFromUtf8(path);

    if (path.empty() || path.find('\\') != std::string::npos || path.starts_with('/') || written.is_absolute() ||
        written.has_root_name()) {
        invalid("the path of the project `" + path +
                "` must be relative to the folder of this one and written with `/`");
    }

    std::optional<VersionRange> range;

    if (version) {
        range = VersionRange::parse(*version);

        if (!range) {
            invalid("`" + *version + "` is not a range of versions: write `>=1.2, <2` or `=1.2.3`");
        }
    }

    std::error_code error;
    const auto root = fs::weakly_canonical(from.root / written, error);

    if (!from.gitRoot.empty()) {
        const auto inside = root.lexically_relative(from.gitRoot);

        if (error || inside.empty() || *inside.begin() == "..") {
            invalid("the project `" + path + "` is outside the repository of the project that uses it");
        }
    }

    if (error || !fs::is_regular_file(root / PROJECT_FILE, error)) {
        invalid("there is no project in `" + path + "` (no file `" + PROJECT_FILE + "`)");
    }

    Dependency info;
    info.root = root;
    info.source = path;
    info.remote = !from.gitRoot.empty();
    auto loaded = load(from, std::move(info), from.gitRoot);

    if (range) {
        const auto found = Version::parse(loaded->info.version);

        if (!found || !range->contains(*found)) {
            conflict("the project `" + loaded->info.name + "` in `" + path + "` has the version " +
                     loaded->info.version + ", not `" + *version + "`");
        }
    }

    return loaded;
}

std::shared_ptr<const Dependencies::Loaded> Dependencies::git(Evaluation& from,
                                                              const std::string& written,
                                                              Request request)
{
    const auto url = repositoryUrl(written);
    const auto valid = [&] {
        switch (request.kind) {
            case Request::Kind::Version:
                return VersionRange::parse(request.value).has_value();
            case Request::Kind::Commit:
                return isCommit(request.value);
            default:
                return !request.value.empty();
        }
    }();

    if (!valid) {
        invalid(request.kind == Request::Kind::Version
                    ? "`" + request.value + "` is not a range of versions: write `>=1.2, <2` or `=1.2.3`"
                : request.kind == Request::Kind::Commit
                    ? "`" + request.value + "` is not a commit: write all its 40 characters"
                    : "the name of the tag or of the branch of `" + url + "` is empty");
    }

    request.from = from.file;
    auto& requests = m_requests[url];

    if (std::none_of(requests.begin(), requests.end(), [&](const Request& other) {
            return other.text() == request.text() && other.from == request.from;
        })) {
        requests.push_back(request);
    }

    auto choice = m_choices.find(url);

    if (choice != m_choices.end() && !satisfies(choice->second, request)) {
        choice->second = choose(url);

        // The projects read with the version before it are not the right ones.
        if (++m_restarts > RESTART_LIMIT) {
            conflict("no version of `" + url + "` was found for the projects that use it");
        }

        m_restart = true;
        conflict("another version of `" + url + "` is needed");
    }

    if (choice == m_choices.end()) {
        choice = m_choices.emplace(url, choose(url)).first;
    }

    if (choice->second.folder.empty()) {
        fetch(url, choice->second);
    }

    Dependency info;
    info.root = choice->second.folder;
    info.source = url;
    info.url = url;
    info.reference = choice->second.reference;
    info.commit = choice->second.commit;
    info.remote = true;

    if (std::error_code error; !fs::is_regular_file(info.root / PROJECT_FILE, error)) {
        invalid("the repository `" + url + "` is not a project: it has no `" + PROJECT_FILE + "` (" + info.reference +
                ")");
    }

    return load(from, info, info.root);
}

bool Dependencies::satisfies(const Choice& choice, const Request& request)
{
    switch (request.kind) {
        case Request::Kind::Version: {
            const auto version =
                choice.reference.starts_with("tag ") ? Version::ofTag(choice.reference.substr(4)) : std::nullopt;
            return version && VersionRange::parse(request.value)->contains(*version);
        }
        case Request::Kind::Commit:
            return choice.commit == request.value;
        default:
            return choice.reference == request.text();
    }
}

Dependencies::Choice Dependencies::choose(const std::string& url)
{
    const auto& requests = m_requests.at(url);
    const auto good = [&](const Choice& choice) {
        return std::all_of(
            requests.begin(), requests.end(), [&](const Request& request) { return satisfies(choice, request); });
    };

    for (const auto& locked : m_lock) {
        const Choice choice{locked.reference, locked.commit, locked.sha256, {}};

        if (locked.url == url && good(choice)) {
            return choice;
        }
    }

    // What is asked for by name; without names, the highest version that everyone accepts.
    const auto named = std::find_if(requests.begin(), requests.end(), [](const Request& request) {
        return request.kind != Request::Kind::Version;
    });
    std::optional<Choice> best;

    if (named != requests.end() && named->kind == Request::Kind::Commit) {
        best = Choice{named->text(), named->value, {}, {}};
    }
    else if (named != requests.end()) {
        const auto& all = references(url);
        const auto it = all.find(named->text());

        if (it == all.end()) {
            unavailable("the repository `" + url + "` has no " + named->text());
        }

        best = Choice{named->text(), it->second, {}, {}};
    }
    else {
        std::optional<Version> highest;

        for (const auto& [reference, commit] : references(url)) {
            const Choice choice{reference, commit, {}, {}};

            if (!reference.starts_with("tag ") || !good(choice)) {
                continue;
            }

            if (const auto version = Version::ofTag(reference.substr(4)); !highest || *version > *highest) {
                highest = version;
                best = choice;
            }
        }
    }

    if (!best || !good(*best)) {
        std::string who;

        for (const auto& request : requests) {
            who += "\n  `" + request.from + "` asks for " + request.text();
        }

        conflict("no version of `" + url + "` is the one asked for:" + who);
    }

    return *best;
}

const std::map<std::string, std::string>& Dependencies::references(const std::string& url)
{
    if (const auto it = m_references.find(url); it != m_references.end()) {
        return it->second;
    }

    if (m_options.offline) {
        unavailable("the versions of `" + url + "` are not known yet: `ikizama-build` reads them");
    }

    if (m_options.onDownload) {
        m_options.onDownload("reading the versions of " + url);
    }

    const TemporaryFolder folder(cache() / "git");
    std::string error;
    const auto output = ::git(folder.path, {"ls-remote", "--tags", "--heads", "--", url}, error);

    if (!output) {
        unavailable("cannot read the repository `" + url + "`: " + error);
    }

    std::map<std::string, std::string> found;
    std::istringstream lines(*output);

    for (std::string line; std::getline(lines, line);) {
        const auto tab = line.find('\t');

        if (tab == std::string::npos || !isCommit(line.substr(0, tab))) {
            continue;
        }

        auto name = line.substr(tab + 1);

        if (name.starts_with("refs/heads/")) {
            found["branch " + name.substr(11)] = line.substr(0, tab);
        }
        else if (name.starts_with("refs/tags/")) {
            // After an annotated tag comes the commit it is of: `v1.0.0^{}`.
            if (name.ends_with("^{}")) {
                name.resize(name.size() - 3);
            }

            found["tag " + name.substr(10)] = line.substr(0, tab);
        }
    }

    return m_references[url] = std::move(found);
}

fs::path Dependencies::cache() const
{
    auto folder = m_options.cache;

    if (folder.empty()) {
        if (const auto variable = platform::environmentVariableUtf8("IKIZAMA_CACHE"); variable && !variable->empty()) {
            std::error_code error;
            folder = fs::absolute(driver::pathFromUtf8(*variable), error);
        }
        else {
            folder = platform::cacheFolder();
        }
    }

    if (folder.empty()) {
        unavailable("no folder for the projects downloaded: set the variable IKIZAMA_CACHE");
    }

    return folder;
}

void Dependencies::fetch(const std::string& url, Choice& choice)
{
    const auto parent = cache() / "git" / common::sha256Hex(url).substr(0, 16);
    const auto folder = parent / choice.commit;
    // Beside the folder, what was downloaded: a file changed by mistake is found.
    const auto record = parent / (choice.commit + ".sha256");
    std::error_code error;
    std::string content;

    if (fs::is_directory(folder, error)) {
        content = contentOf(folder);

        if (content.empty() || content != readFile(record)) {
            content.clear();
        }
    }

    if (content.empty()) {
        if (m_options.offline) {
            unavailable("`" + url + "` (" + choice.reference + ") is not downloaded yet: `ikizama-build` does it");
        }

        if (m_options.onDownload) {
            m_options.onDownload("downloading " + url + " (" + choice.reference + ")");
        }

        const TemporaryFolder temporary(parent);
        const auto repository = "--git-dir=" + driver::pathToUtf8(temporary.path / "repository");
        const auto files = temporary.path / "files";
        fs::create_directories(files, error);
        std::string reason;
        const auto run = [&](std::vector<std::string> arguments) {
            arguments.insert(arguments.begin(), repository);
            return ::git(temporary.path, std::move(arguments), reason).has_value();
        };
        // Only the commit; the servers that do not give one by its name, everything.
        const auto done =
            run({"init", "--quiet", "--bare"}) &&
            (run({"fetch", "--quiet", "--depth=1", "--no-tags", "--", url, choice.commit}) ||
             run({"fetch", "--quiet", "--", url, "+refs/heads/*:refs/remotes/origin/*", "+refs/tags/*:refs/tags/*"})) &&
            run({"--work-tree=" + driver::pathToUtf8(files),
                 "checkout",
                 "--quiet",
                 "--force",
                 choice.commit,
                 "--",
                 "."});

        if (!done) {
            unavailable("cannot download `" + url + "` (" + choice.reference + ", commit " + choice.commit +
                        "): " + reason);
        }

        content = contentOf(files);
        TemporaryFolder::remove(folder);
        fs::rename(files, folder, error);

        // Another build may have made it in the meantime.
        if (error && contentOf(folder) != content) {
            unavailable("cannot write in the cache `" + driver::pathToUtf8(folder) + "`: " + error.message());
        }

        std::ofstream(record, std::ios::binary) << content;
    }

    if (!choice.sha256.empty() && choice.sha256 != content) {
        unavailable("the content of `" + url + "` (commit " + choice.commit + ") is not the one of the lock file");
    }

    choice.sha256 = content;
    choice.folder = fs::weakly_canonical(folder, error);
}

std::shared_ptr<const Dependencies::Loaded> Dependencies::load(Evaluation& from,
                                                               Dependency info,
                                                               const fs::path& gitRoot)
{
    if (const auto it = std::find_if(
            m_loaded.begin(), m_loaded.end(), [&](const auto& loaded) { return loaded->info.root == info.root; });
        it != m_loaded.end()) {
        return *it;
    }

    if (m_reading.empty()) {
        std::error_code error;
        m_reading.emplace_back(fs::weakly_canonical(m_root, error), PROJECT_FILE);
    }

    // The project files, named from the first one.
    std::string file;

    if (info.url.empty()) {
        const auto base = gitRoot.empty() ? m_reading.front().first : gitRoot;
        const auto relative = (info.root / PROJECT_FILE).lexically_relative(base);
        file = pathWithSlashes(relative.empty() ? info.root / PROJECT_FILE : relative);
    }
    else {
        file = info.url + "/" + PROJECT_FILE;
    }

    const auto cycle = std::find_if(
        m_reading.begin(), m_reading.end(), [&](const auto& reading) { return reading.first == info.root; });

    if (cycle != m_reading.end() || m_reading.size() > DEPTH_LIMIT) {
        std::string names;

        for (auto it = cycle == m_reading.end() ? m_reading.begin() : cycle; it != m_reading.end(); ++it) {
            names += "`" + it->second + "` uses ";
        }

        invalid("the projects use each other: " + names + "`" + file + "`");
    }

    m_reading.emplace_back(info.root, file);
    Evaluation evaluation;
    evaluation.root = info.root;
    evaluation.file = file;
    evaluation.gitRoot = gitRoot;
    evaluation.dependencies = this;
    const auto error = evaluate(info.root / PROJECT_FILE, evaluation, m_options);
    m_reading.pop_back();

    // Not of its project file: the versions asked for by several projects, a download.
    if (error && (error->code == "E0805" || error->code == "E0806")) {
        throw NativeError(error->code, error->message);
    }

    if (error) {
        from.dependencyErrors += error->text;
        invalid("the project `" + info.source + "` cannot be used: its project file has errors");
    }

    auto loaded = std::make_shared<Loaded>();
    info.name = evaluation.project->name;
    info.version = evaluation.project->version;
    loaded->info = std::move(info);
    loaded->targets = std::move(evaluation.targets);
    m_loaded.push_back(loaded);
    return loaded;
}
