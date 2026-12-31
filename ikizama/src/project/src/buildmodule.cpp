#include "buildmodule.h"

#include "dependencies.h"

#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/library.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/core/stdlib/stdlib.h>

#include <algorithm>
#include <map>
#include <string_view>
#include <system_error>
#include <utility>

namespace common = ::ikizama::core::common;
namespace driver = ::ikizama::core::driver;
namespace fs = std::filesystem;

using namespace ::ikizama::project;
using ::ikizama::embed::Constant;
using ::ikizama::embed::NativeContext;
using ::ikizama::embed::NativeError;
using ::ikizama::embed::Type;
using ::ikizama::embed::VariableType;
using ::ikizama::embed::Variant;

namespace {

using Args = std::span<const Constant>;

[[noreturn]] void invalid(const std::string& message)
{
    throw NativeError("E0800", message);
}

const std::string& text(const Constant& value)
{
    return *value.p.data.as.ikiObject->toRawStringPtr();
}

bool isNone(const Constant& value)
{
    return value.p.data.type == common::ConstantType::IkiNone;
}

const std::vector<Constant>& items(const Constant& value)
{
    return static_cast<const common::ListObject*>(value.p.data.as.ikiObject)->items();
}

std::shared_ptr<TargetData> targetOf(const Constant& value)
{
    return std::static_pointer_cast<TargetData>(common::hostInstanceOf(value)->data());
}

std::shared_ptr<const Dependencies::Loaded> dependencyOf(const Constant& value)
{
    return std::static_pointer_cast<const Dependencies::Loaded>(common::hostInstanceOf(value)->data());
}

std::optional<std::string> optionalText(const Constant& value)
{
    return isNone(value) ? std::nullopt : std::optional(text(value));
}

std::vector<std::string> split(std::string_view path)
{
    std::vector<std::string> parts;
    std::size_t start = 0;

    while (start <= path.size()) {
        const auto end = std::min(path.find('/', start), path.size());

        if (end > start) {
            parts.emplace_back(path.substr(start, end - start));
        }

        start = end + 1;
    }

    return parts;
}

// A path or a pattern inside the project: relative, with `/`, without `..`; returned without `.` and empty elements.
std::string insideProject(const std::string& path, const std::string& what)
{
    if (path.find('\\') != std::string::npos) {
        invalid(what + " `" + path + "` has a `\\`: the paths of a project are written with `/` on every platform");
    }

    if (path.starts_with('/') || driver::pathFromUtf8(path).is_absolute() ||
        driver::pathFromUtf8(path).has_root_name()) {
        invalid(what + " `" + path + "` is absolute: it must be relative to the folder of the project");
    }

    std::string result;

    for (const auto& part : split(path)) {
        if (part == "..") {
            invalid(what + " `" + path + "` leaves the folder of the project (`..`)");
        }

        if (part != ".") {
            result += (result.empty() ? "" : "/") + part;
        }
    }

    if (result.empty()) {
        invalid(what + " is empty");
    }

    return result;
}

// Whether a name matches an element of a pattern: `*` any characters, `?` one character.
bool matchesName(std::string_view pattern, std::string_view name)
{
    std::size_t p = 0;
    std::size_t n = 0;
    auto star = std::string_view::npos;
    std::size_t retry = 0;
    // The length of the UTF-8 character at a position.
    const auto next = [&](std::size_t i) {
        do {
            ++i;
        } while (i < name.size() && (static_cast<unsigned char>(name[i]) & 0xC0) == 0x80);

        return i;
    };

    while (n < name.size()) {
        if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            retry = n;
        }
        else if (p < pattern.size() && pattern[p] == '?') {
            ++p;
            n = next(n);
        }
        else if (p < pattern.size() && pattern[p] == name[n]) {
            ++p;
            ++n;
        }
        else if (star != std::string_view::npos) {
            p = star + 1;
            retry = next(retry);
            n = retry;
        }
        else {
            return false;
        }
    }

    return pattern.find_first_not_of('*', p) == std::string_view::npos;
}

// Whether the elements of a path match the ones of a pattern: `**` is any number of folders, also none. The table of
// the prefixes, so that no pattern takes exponential time.
bool matchesPath(const std::vector<std::string>& pattern, const std::vector<std::string>& path)
{
    std::vector<bool> reached(path.size() + 1, false);
    reached[0] = true;

    for (const auto& element : pattern) {
        std::vector<bool> following(path.size() + 1, false);

        for (std::size_t i = 0; i <= path.size(); ++i) {
            if (element == "**") {
                following[i] = reached[i] || (i > 0 && following[i - 1]);
            }
            else {
                following[i] = i > 0 && reached[i - 1] && matchesName(element, path[i - 1]);
            }
        }

        reached = std::move(following);
    }

    return reached[path.size()];
}

// The files below a folder, relative to the root: not the hidden ones, nor the outputs, nor through links to folders.
void listFiles(const fs::path& folder, const std::string& prefix, std::vector<std::string>& files)
{
    std::error_code error;

    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const auto name = driver::pathToUtf8(it->path().filename());
        std::error_code ignored;

        if (name.starts_with('.') || (prefix.empty() && name == OUTPUT_FOLDER)) {
            continue;
        }

        if (it->is_directory(ignored)) {
            if (!it->is_symlink(ignored)) {
                listFiles(it->path(), prefix + name + "/", files);
            }
        }
        else if (it->is_regular_file(ignored)) {
            files.push_back(prefix + name);
        }
    }

    if (error) {
        invalid("cannot read the folder `" + (prefix.empty() ? "." : prefix) + "`: " + error.message());
    }
}

std::vector<std::string> filesOf(const fs::path& root, const std::string& pattern, const Constant& exclude)
{
    const auto wanted = split(insideProject(pattern, "the pattern"));
    std::vector<std::string> unwanted;

    if (!isNone(exclude)) {
        unwanted = split(insideProject(text(exclude), "the pattern"));
    }

    std::vector<std::string> files;
    listFiles(root, "", files);
    std::erase_if(files, [&](const std::string& file) {
        const auto path = split(file);
        return !matchesPath(wanted, path) || (!unwanted.empty() && matchesPath(unwanted, path));
    });
    // The same order on every platform.
    std::sort(files.begin(), files.end());
    return files;
}

std::string sourceOf(const fs::path& root, const std::string& target, const std::string& path)
{
    auto source = insideProject(path, "the source of `" + target + "`");
    std::error_code error;

    if (!fs::is_regular_file(root / driver::pathFromUtf8(source), error)) {
        invalid("the source `" + source + "` of `" + target + "` is not a file of the project");
    }

    if (!source.ends_with(".iki") && !source.ends_with(".ikui")) {
        invalid("the source `" + source + "` of `" + target + "` is not an Ikizama file (`.iki`, `.ikui`)");
    }

    return source;
}

// The sources of a library or of a test: at least one, each one once.
std::vector<std::string> sourcesOf(const fs::path& root, const std::string& target, const Constant& value)
{
    std::vector<std::string> sources;

    for (const auto& item : items(value)) {
        auto source = sourceOf(root, target, text(item));

        if (std::find(sources.begin(), sources.end(), source) != sources.end()) {
            invalid("`" + target + "` has the source `" + source + "` twice");
        }

        sources.push_back(std::move(source));
    }

    if (sources.empty()) {
        invalid("`" + target + "` has no sources");
    }

    return sources;
}

void checkLibraryName(const std::string& name)
{
    if (!common::isLibraryName(name)) {
        invalid("`" + name +
                "` cannot be the name of a library: it is the name of its `import`, written like a variable");
    }

    const auto modules = ::ikizama::core::stdlib::standardLibraryModules();

    if (std::find(modules.begin(), modules.end(), name) != modules.end()) {
        invalid("`" + name + "` cannot be the name of a library: `import " + name +
                ";` is the module of the standard library");
    }
}

// The name of an executable or of a test: the name of a file and of an argument of the command line.
void checkTargetName(const std::string& name)
{
    const auto valid = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
               static_cast<unsigned char>(c) >= 0x80;
    };

    if (name.empty() || name.starts_with('-') || !std::all_of(name.begin(), name.end(), valid)) {
        invalid("`" + name +
                "` cannot be the name of a target: it is made of letters, digits, `_` and `-`, and does not "
                "start with `-`");
    }
}

std::vector<std::shared_ptr<TargetData>> librariesOf(const Constant& value)
{
    std::vector<std::shared_ptr<TargetData>> libraries;

    if (!isNone(value)) {
        for (const auto& item : items(value)) {
            libraries.push_back(targetOf(item));
        }
    }

    return libraries;
}

// The targets listed, with the libraries they use before them.
class Collector
{
public:
    explicit Collector(const Evaluation& evaluation) : m_evaluation(evaluation)
    {
    }

    std::size_t add(const std::shared_ptr<TargetData>& data)
    {
        if (const auto it = m_indexes.find(data.get()); it != m_indexes.end()) {
            return it->second;
        }

        auto target = data->target;

        for (const auto& library : data->libraries) {
            const auto index = add(library);

            if (std::find(target.libraries.begin(), target.libraries.end(), index) == target.libraries.end()) {
                target.libraries.push_back(index);
            }
        }

        if (const auto [other, added] = m_names.emplace(target.name, target.root); !added) {
            // T77b: a library is imported by its name, whatever project it comes from.
            const auto both = other->second == target.root
                                  ? std::string()
                                  : ": " + ownerOf(other->second) + " and " + ownerOf(target.root);
            throw NativeError("E0801", "two targets of the project have the name `" + target.name + "`" + both);
        }

        targets.push_back(std::move(target));
        all.push_back(data);
        return m_indexes[data.get()] = targets.size() - 1;
    }

    std::vector<Target> targets;
    std::vector<std::shared_ptr<TargetData>> all;

private:
    [[nodiscard]] std::string ownerOf(const fs::path& root) const
    {
        const auto* dependency = m_evaluation.dependencies->findByRoot(root);
        return dependency ? "one of `" + dependency->info.source + "`" : "one of this project";
    }

    const Evaluation& m_evaluation;
    std::map<const TargetData*, std::size_t> m_indexes;
    // The names, with the roots of their projects.
    std::map<std::string, fs::path> m_names;
};

} // namespace

void ikizama::project::addBuildModule(embed::NativeRegistry& registry, Evaluation& evaluation)
{
    const Type stringType(VariableType::String);
    const Type noneType(VariableType::None);
    const auto strings = Type::list(stringType);
    auto& build = registry.module("build");
    auto& target = build.addClass("Target");
    target.property("name", stringType, [](NativeContext& context, Args args) {
        return context.makeString(targetOf(args[0])->target.name);
    });
    auto& library = build.addClass("Library");
    library.base(target);
    auto& executable = build.addClass("Executable");
    executable.base(target);
    auto& test = build.addClass("Test");
    test.base(target);
    const auto libraries = Type::unionOf({Type::list(library.type()), noneType});

    build.add("files",
              Type::function({stringType, Type::unionOf({stringType, noneType})}, strings),
              [&evaluation](NativeContext& context, Args args) {
                  std::vector<Constant> files;

                  for (auto& file : filesOf(evaluation.root, text(args[0]), args[1])) {
                      files.push_back(context.makeString(std::move(file)));
                  }

                  return context.makeList(std::move(files));
              },
              {"pattern", {"exclude", Variant()}});
    build.add("library",
              Type::function({stringType, strings, stringType, libraries}, library.type()),
              [&evaluation, &library](NativeContext& context, Args args) {
                  const auto& name = text(args[0]);
                  checkLibraryName(name);
                  auto data = std::make_shared<TargetData>();
                  data->target.kind = Target::Kind::Library;
                  data->target.name = name;
                  data->target.version = text(args[2]);
                  data->target.root = evaluation.root;
                  data->target.sources = sourcesOf(evaluation.root, name, args[1]);
                  data->libraries = librariesOf(args[3]);
                  return context.makeInstance(library, std::move(data));
              },
              {"name", "sources", {"version", Variant(common::RawString("0.0.0"))}, {"libraries", Variant()}});
    build.add("executable",
              Type::function({stringType, stringType, libraries}, executable.type()),
              [&evaluation, &executable](NativeContext& context, Args args) {
                  const auto& name = text(args[0]);
                  checkTargetName(name);
                  auto data = std::make_shared<TargetData>();
                  data->target.kind = Target::Kind::Executable;
                  data->target.name = name;
                  data->target.root = evaluation.root;
                  data->target.sources = {sourceOf(evaluation.root, name, text(args[1]))};
                  data->libraries = librariesOf(args[2]);
                  return context.makeInstance(executable, std::move(data));
              },
              {"name", "main", {"libraries", Variant()}});
    build.add("test",
              Type::function({stringType, strings, libraries}, test.type()),
              [&evaluation, &test](NativeContext& context, Args args) {
                  const auto& name = text(args[0]);
                  checkTargetName(name);
                  auto data = std::make_shared<TargetData>();
                  data->target.kind = Target::Kind::Test;
                  data->target.name = name;
                  data->target.root = evaluation.root;
                  data->target.sources = sourcesOf(evaluation.root, name, args[1]);
                  data->libraries = librariesOf(args[2]);
                  return context.makeInstance(test, std::move(data));
              },
              {"name", "sources", {"libraries", Variant()}});
    build.add("project",
              Type::function({stringType, Type::list(target.type()), stringType, Type::unionOf({strings, noneType})},
                             noneType),
              [&evaluation](NativeContext&, Args args) {
                  if (evaluation.project) {
                      throw NativeError("E0802",
                                        "the project is declared twice: build::project() is called once in a project "
                                        "file");
                  }

                  if (text(args[0]).empty()) {
                      invalid("the project has no name");
                  }

                  Collector collector(evaluation);

                  for (const auto& item : items(args[1])) {
                      collector.add(targetOf(item));
                  }

                  if (collector.targets.empty()) {
                      invalid("the project `" + text(args[0]) + "` has no targets");
                  }

                  Project project;
                  project.name = text(args[0]);
                  project.version = text(args[2]);
                  project.root = evaluation.root;
                  project.targets = std::move(collector.targets);

                  if (!isNone(args[3])) {
                      for (const auto& item : items(args[3])) {
                          auto file = insideProject(text(item), "the file");
                          std::error_code error;

                          if (!fs::is_regular_file(evaluation.root / driver::pathFromUtf8(file), error)) {
                              invalid("the file `" + file + "` is not a file of the project");
                          }

                          project.files.push_back(std::move(file));
                      }
                  }

                  evaluation.targets = std::move(collector.all);

                  for (auto& target : project.targets) {
                      const auto all = evaluation.dependencies->dependencies();

                      for (std::size_t i = 0; i < all.size(); ++i) {
                          if (all[i].root == target.root) {
                              target.dependency = i;
                          }
                      }
                  }

                  evaluation.project = std::move(project);
                  return common::createConstant();
              },
              {"name", "targets", {"version", Variant(common::RawString("0.0.0"))}, {"files", Variant()}});

    // T77b: other projects.
    const auto noneableString = Type::unionOf({stringType, noneType});
    auto& dependency = build.addClass("Dependency");
    dependency.property("name", stringType, [](NativeContext& context, Args args) {
        return context.makeString(dependencyOf(args[0])->info.name);
    });
    dependency.property("version", stringType, [](NativeContext& context, Args args) {
        return context.makeString(dependencyOf(args[0])->info.version);
    });
    dependency.method(
        "library",
        Type::function({stringType}, library.type()),
        [&library](NativeContext& context, Args args) {
            const auto loaded = dependencyOf(args[0]);
            std::string names;

            for (const auto& data : loaded->targets) {
                // Not the ones that it takes from other projects.
                if (data->target.kind != Target::Kind::Library || data->target.root != loaded->info.root) {
                    continue;
                }

                if (data->target.name == text(args[1])) {
                    return context.makeInstance(library, data);
                }

                names += (names.empty() ? "`" : ", `") + data->target.name + "`";
            }

            throw NativeError("E0804",
                              "the project `" + loaded->info.name + "` has no library `" + text(args[1]) +
                                  "`: it has " + (names.empty() ? "none" : names));
        },
        {"name"});
    build.add("path",
              Type::function({stringType, noneableString}, dependency.type()),
              [&evaluation, &dependency](NativeContext& context, Args args) {
                  const auto loaded = evaluation.dependencies->path(evaluation, text(args[0]), optionalText(args[1]));
                  return context.makeInstance(dependency, std::const_pointer_cast<Dependencies::Loaded>(loaded));
              },
              {"path", {"version", Variant()}});
    build.add(
        "git",
        Type::function({stringType, noneableString, noneableString, noneableString, noneableString}, dependency.type()),
        [&evaluation, &dependency](NativeContext& context, Args args) {
            using Kind = Dependencies::Request::Kind;
            std::optional<Dependencies::Request> request;

            for (const auto kind : {Kind::Tag, Kind::Version, Kind::Branch, Kind::Commit}) {
                if (const auto value = optionalText(args[1 + static_cast<std::size_t>(kind)])) {
                    if (request) {
                        request.reset();
                        break;
                    }

                    request = Dependencies::Request{kind, *value, {}};
                }
            }

            if (!request) {
                throw NativeError("E0804", "build::git() takes one of `tag`, `version`, `branch` and `commit`");
            }

            const auto loaded = evaluation.dependencies->git(evaluation, text(args[0]), std::move(*request));
            return context.makeInstance(dependency, std::const_pointer_cast<Dependencies::Loaded>(loaded));
        },
        {"url", {"tag", Variant()}, {"version", Variant()}, {"branch", Variant()}, {"commit", Variant()}});

    build.document("", "The declarations of a project file (`project.iki`): its targets and the project itself.")
        .document("Target", "A target of the project: a library, an executable or a test.")
        .document("Library", "A library of the project, made by `build::library()`.")
        .document("Executable", "An executable of the project, made by `build::executable()`.")
        .document("Test", "Tests of the project, made by `build::test()`.")
        .document("files",
                  "The files of the project that match a pattern, sorted: `*` is any characters of a name, `?` one "
                  "character, `**` any number of folders. The hidden files and the folder `build` are left out.")
        .document("library",
                  "A library compiled into `build/lib/<name>.ikl`, imported with `import <name>;` by the targets that "
                  "list it in their `libraries`. Its sources are one module.")
        .document("executable", "A program compiled into `build/bin/<name>.ikb` from its main file.")
        .document("test", "The `#[test]` functions of some files, run by `ikizama-build test`.")
        .document("project",
                  "Declares the project, once, with its targets; `files` are put in its packages (data, a license).")
        .document("Dependency", "Another project, made by `build::path()` or `build::git()`.")
        .document("path", "The project in another folder of this machine, relative to this one (`../geometry`).")
        .document(
            "git",
            "The project of a git repository, downloaded once: at a `tag`, at the highest tag in a range of "
            "versions (`version: \">=1.2, <2\"`), at the end of a `branch` or at a `commit`. `project.lock` keeps "
            "the commit.");
    dependency.document("name", "The name of the project.")
        .document("version", "The version of the project.")
        .document("library", "One of its libraries, for the `libraries` of a target.");
    target.document("name", "The name of the target.");
}
