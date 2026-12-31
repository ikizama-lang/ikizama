// T44f: the tests of a program (`#[test]` functions), run by Vm::runTests(), and the snapshots of test::snapshot kept in
// files.

#include "internal.h"

#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/snapshots.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <system_error>

using namespace ikizama::embed;
namespace common = ::ikizama::core::common;
namespace vm = ::ikizama::core::vm;
using ::ikizama::embed::detail::runtimeError;

namespace {

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.generic_u8string();
    return std::string(text.begin(), text.end());
}

// The line breaks of a text as `\n`.
std::string normalized(std::string text)
{
    std::string result;
    result.reserve(text.size());

    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
            continue;
        }

        result += text[i];
    }

    return result;
}

// The snapshots of the VM while the tests run.
class SnapshotsScope
{
public:
    SnapshotsScope(vm::VirtualMachine& machine, common::Snapshots* snapshots) : m_machine(machine)
    {
        m_machine.setSnapshots(snapshots);
    }
    ~SnapshotsScope()
    {
        m_machine.setSnapshots(nullptr);
    }
    SnapshotsScope(const SnapshotsScope&) = delete;
    SnapshotsScope& operator=(const SnapshotsScope&) = delete;

private:
    vm::VirtualMachine& m_machine;
};

} // namespace

SnapshotFiles::SnapshotFiles(std::filesystem::path directory, std::string shownDirectory, bool update)
    : m_directory(std::move(directory))
    , m_shown(std::move(shownDirectory))
    , m_update(update)
{
}

std::shared_ptr<SnapshotFiles> SnapshotFiles::forProgram(const Program& program,
                                                         const std::filesystem::path& given,
                                                         bool update)
{
    auto directory = given;
    std::error_code exists;

    if (directory.empty() && !program.m_mainPath.empty() &&
        std::filesystem::is_regular_file(program.m_mainPath, exists)) {
        directory = program.m_mainPath.parent_path() /
                    std::filesystem::path(program.m_mainPath.stem().u8string() + u8".snapshots");
    }

    if (directory.empty()) {
        return nullptr;
    }

    // Shown as the main file is (`tests/math.snapshots/total.txt`).
    std::string shown = utf8(directory.filename()) + "/";

    if (!program.m_fileNames.empty() && !program.m_mainPath.empty() &&
        directory.parent_path() == program.m_mainPath.parent_path()) {
        const auto mainName = std::filesystem::path(
            std::u8string(program.m_fileNames.front().begin(), program.m_fileNames.front().end()));
        shown = utf8(mainName.parent_path() / directory.filename()) + "/";
    }

    return std::make_shared<SnapshotFiles>(directory, shown, update);
}

SnapshotFiles::Comparison SnapshotFiles::compare(const std::string& name, const std::string& value)
{
    Comparison result;
    result.where = m_shown + name + ".txt";

    if (!claim(name + ".txt")) {
        result.kind = Comparison::Kind::Repeated;
        return result;
    }

    const auto text = normalized(value);
    const auto path = m_directory / std::filesystem::path(std::u8string(name.begin(), name.end()) + u8".txt");
    std::error_code error;

    if (std::filesystem::is_regular_file(path, error)) {
        std::ifstream in(path, std::ios::binary);
        std::string saved{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        saved = normalized(std::move(saved));

        if (saved.ends_with('\n')) {
            saved.pop_back();
        }

        if (saved == text) {
            result.kind = Comparison::Kind::Matched;
            return result;
        }

        result.saved = std::move(saved);
        result.kind = Comparison::Kind::Different;
    }
    else {
        result.kind = Comparison::Kind::Missing;
    }

    if (m_update) {
        std::filesystem::create_directories(m_directory, error);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << text << '\n';

        if (!out) {
            throw common::NativeError("E0528", "cannot write the snapshot " + result.where);
        }

        result.kind = Comparison::Kind::Written;
        addWritten(name);
    }

    return result;
}

bool SnapshotFiles::claim(const std::string& file)
{
    return m_compared.insert(file).second;
}

void SnapshotFiles::addWritten(std::string name)
{
    m_written.push_back(std::move(name));
}

std::vector<std::string> SnapshotFiles::takeWritten()
{
    return std::exchange(m_written, {});
}

std::vector<std::string> SnapshotFiles::unused(const std::vector<std::string>& extensions) const
{
    std::vector<std::string> result;
    std::error_code error;

    for (std::filesystem::directory_iterator it(m_directory, error), end; !error && it != end; it.increment(error)) {
        if (!it->is_regular_file(error)) {
            continue;
        }

        const auto file = utf8(it->path().filename());

        if (m_compared.contains(file)) {
            continue;
        }

        const auto extension = utf8(it->path().extension());

        if (extension == ".txt") {
            result.push_back(utf8(it->path().stem()));
        }
        else if (std::ranges::find(extensions, extension) != extensions.end()) {
            result.push_back(file);
        }
    }

    std::sort(result.begin(), result.end());
    return result;
}

std::vector<TestCase> Program::tests() const
{
    std::vector<TestCase> result;

    if (!m_script || !m_script->layout()) {
        return result;
    }

    for (const auto& test : m_script->layout()->tests) {
        TestCase entry;
        entry.name = test.name;
        const auto& global = test.global;
        entry.function = global.starts_with("$") ? global.substr(global.find("::") + 2) : global;
        const auto file = static_cast<std::size_t>(std::max(test.span.fileId, 0));
        entry.file = file < m_fileNames.size() ? m_fileNames[file] : std::string();

        if (file < m_sources.size()) {
            const auto position = m_sources[file].position(test.span.start);
            entry.line = static_cast<int>(position.line) + 1;
            entry.column = static_cast<int>(position.column) + 1;
        }

        result.push_back(std::move(entry));
    }

    return result;
}

std::vector<ComponentDeclaration> Program::components() const
{
    std::vector<std::pair<std::size_t, ComponentDeclaration>> found;

    if (!m_script || !m_script->layout()) {
        return {};
    }

    const auto& layout = *m_script->layout();

    for (std::size_t index = 0; index < layout.classes.size(); ++index) {
        const auto& klass = layout.classes[index];
        const auto& span = index < layout.classSpans.size() ? layout.classSpans[index] : std::nullopt;

        if (!klass.isComponent || !span || span->fileId != 0) {
            continue;
        }

        ComponentDeclaration component;
        component.name = klass.shown;
        component.base = klass.base;
        component.exported = !klass.name.empty();
        component.attributes = klass.attributes;

        if (!m_sources.empty()) {
            const auto position = m_sources.front().position(span->start);
            component.line = static_cast<int>(position.line) + 1;
            component.column = static_cast<int>(position.column) + 1;
        }

        found.emplace_back(span->start, std::move(component));
    }

    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<ComponentDeclaration> result;

    for (auto& [start, component] : found) {
        result.push_back(std::move(component));
    }

    return result;
}

Result<TestReport> Vm::runTests(const Program& program, const TestOptions& options)
{
    if (!program.m_script || !program.m_script->layout()) {
        Error error;
        error.message = "the tests of a program are known only when it is compiled from its sources";
        error.text = "error: " + error.message + "\n";
        return error;
    }

    const auto& layout = *program.m_script->layout();

    // The snapshots: the host's, or in the directory given, or next to the main file.
    const auto snapshots = options.snapshots
                               ? options.snapshots
                               : SnapshotFiles::forProgram(program, options.snapshotDirectory, options.updateSnapshots);
    SnapshotsScope scope(*m_state->machine, snapshots.get());

    TestReport report;
    auto ran = run(program);

    if (!ran) {
        report.error = ran.error();
        return report;
    }

    auto& machine = *m_state->machine;
    const auto tests = program.tests();
    // T71: each test of a deterministic run starts from the time and the random numbers that the top level left, whatever
    // tests ran before it (`--only`).
    auto* determinism = machine.determinism();
    const auto afterTopLevel = determinism ? std::optional(*determinism) : std::nullopt;

    for (std::size_t i = 0; i < tests.size(); ++i) {
        const auto& test = tests[i];

        if (options.filter && !options.filter(test)) {
            ++report.skipped;
            continue;
        }

        if (options.onStart) {
            options.onStart(test);
        }

        if (determinism) {
            *determinism = *afterTopLevel;
        }

        TestResult result;
        result.test = test;
        const auto global = std::find_if(layout.globals.begin(), layout.globals.end(), [&](const auto& g) {
            return g.name == layout.tests[i].global;
        });

        try {
            if (global == layout.globals.end()) {
                throw std::out_of_range("the test `" + test.function + "` is not a function of the program");
            }

            const auto value = machine.call(machine.global(global->slot), {});
            // An error returned (`error?`).
            const auto& data = value.p.data;

            if (data.type == common::ConstantType::IkiObject && data.as.ikiObject &&
                data.as.ikiObject->type() == common::IkiObjectType::Error) {
                const auto& error = static_cast<const common::ErrorObject&>(*data.as.ikiObject);
                result.outcome = TestResult::Outcome::Error;

                if (const auto* origin = dynamic_cast<const vm::VirtualMachineException*>(error.origin().get())) {
                    result.error = runtimeError(*origin, program.m_sources, *m_state->machine);
                }
                else {
                    Error returned;
                    returned.kind = Error::Kind::Runtime;
                    returned.code = error.code();
                    returned.message = error.message();
                    returned.text = "error: " + returned.message + "\n";
                    result.error = std::move(returned);
                }

                result.error->message = "the test returned an error: " + result.error->message;
            }
        } catch (const vm::VirtualMachineException& e) {
            result.error = runtimeError(e, program.m_sources, *m_state->machine);
            const bool assertion =
                e.code() == "E0527" || std::find(options.failureCodes.begin(), options.failureCodes.end(), e.code()) !=
                                           options.failureCodes.end();
            result.outcome = assertion && !e.exitCode() ? TestResult::Outcome::Failed : TestResult::Outcome::Error;
        } catch (const vm::VirtualMachineCorruptedBinaryException& e) {
            Error error;
            error.kind = Error::Kind::Runtime;
            e.message().toUTF8String(error.message);
            error.text = "error: " + error.message + "\n";
            result.error = std::move(error);
            result.outcome = TestResult::Outcome::Error;
        } catch (const std::out_of_range& e) {
            Error error;
            error.message = e.what();
            error.text = "error: " + error.message + "\n";
            result.error = std::move(error);
            result.outcome = TestResult::Outcome::Error;
        }

        if (snapshots) {
            result.writtenSnapshots = snapshots->takeWritten();
        }

        if (options.onResult) {
            options.onResult(result);
        }

        report.results.push_back(std::move(result));
    }

    if (snapshots && !options.snapshots && report.skipped == 0) {
        report.unusedSnapshots = snapshots->unused();
    }

    return report;
}
