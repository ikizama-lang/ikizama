// T53: sessions of the debug adapter. Every sessions/<name>.session holds the requests of a client, one per line
// (lines starting with `#` are comments): `{"command": ..., "arguments": ...}`, the `type` and the `seq` are added;
// `${ROOT}` is the directory workspace/. After each request the session waits until the program is paused, has ended
// or has not started, so the messages always come in the same order (after a line `nowait <request>` only until its
// response comes: for a program that runs until it is paused; then a line `output <text>` waits until the program
// writes the text). The messages of the adapter, one per line with the directory workspace/ written
// `${ROOT}`, are compared with sessions/<name>.expected; IKIZAMA_BLESS=1 rewrites it (review the diff). T53b: a line
// `copy <from> <to>` copies a file (a program that changes while it runs: `${WORK}` is a directory of the build). T77c: a line `project` copies the
// project of project/ into ${WORK}/project.

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/json.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/dap/session.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace json = ikizama::core::common::json;
using ikizama::dap::Session;

namespace {

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    for (auto position = text.find(from); position != std::string::npos;
         position = text.find(from, position + to.size())) {
        text.replace(position, from.size(), to);
    }
}

std::vector<fs::path> sessions()
{
    std::vector<fs::path> paths;

    for (const auto& entry : fs::directory_iterator(fs::path(IKIZAMA_DAP_TESTS_DIR) / "sessions")) {
        if (entry.path().extension() == ".session") {
            paths.push_back(entry.path());
        }
    }

    std::sort(paths.begin(), paths.end());
    return paths;
}

class SessionTests : public testing::TestWithParam<fs::path>
{
};

// The compiled library of the sessions: workspace/lib/geo.iki into a directory of the build, with its source root
// (relative to that directory), so that the debugger finds its source. Returns that directory.
fs::path compileLibraries(const fs::path& workspace)
{
    const auto directory = fs::path(IKIZAMA_DAP_LIBRARIES_DIR);
    fs::create_directories(directory);
    namespace compiler = ikizama::core::compiler;
    namespace common = ikizama::core::common;
    compiler::CompilationOptions options;
    options.natives = &ikizama::core::stdlib::standardLibrary();
    options.libraryName = "geo";
    const auto compilation = compiler::compileProgram("geo.iki",
                                                      workspace / "lib" / "geo.iki",
                                                      read(workspace / "lib" / "geo.iki"),
                                                      compiler::FileModuleLoader{},
                                                      options);
    EXPECT_TRUE(compilation.succeeded());

    if (compilation.succeeded()) {
        common::BytecodeWriter::Options writer{true, "geo.iki", {}, common::LibraryInfo{"geo", "1.0.0"}};
        // Relative to the directory of the library, as ikizamac writes it.
        const auto root = (workspace / "lib").lexically_relative(fs::weakly_canonical(directory)).generic_u8string();
        writer.sourceRoot = std::string(root.begin(), root.end());
        common::writeBytecodeFile(directory / "geo.ikl", common::BytecodeWriter(writer).write(*compilation.script));
    }

    return directory;
}

} // namespace

TEST_P(SessionTests, run)
{
    const auto workspace = fs::weakly_canonical(fs::path(IKIZAMA_DAP_TESTS_DIR) / "workspace");
    const auto rootText = workspace.u8string();
    // The directory as it is written in a JSON string.
    auto root = json::quote(std::string(rootText.begin(), rootText.end()));
    root = root.substr(1, root.size() - 2);
    fs::create_directories(fs::path(IKIZAMA_DAP_WORK_DIR));
    const auto workDirectory = fs::weakly_canonical(fs::path(IKIZAMA_DAP_WORK_DIR));
    const auto workText = workDirectory.u8string();
    auto work = json::quote(std::string(workText.begin(), workText.end()));
    work = work.substr(1, work.size() - 2);

    std::string output;
    std::mutex outputMutex;
    std::condition_variable responded;
    std::int64_t lastResponse = 0;
    {
        Session session(
            [&](const json::Value& message) {
                auto text = message.dump();
                replaceAll(text, root, "${ROOT}");
                replaceAll(text, work, "${WORK}");
#ifdef _WIN32
                // The messages of the compiler and the stack traces have `/` on every platform.
                replaceAll(text, workspace.generic_string(), "${ROOT}");
                replaceAll(text, workDirectory.generic_string(), "${WORK}");
                replaceAll(text, "\\\\", "/");
#endif
                const std::lock_guard lock(outputMutex);
                output += text + "\n";

                if (message["type"].asString() == "response") {
                    lastResponse = message["request_seq"].asInteger();
                }

                responded.notify_all();
            },
            Session::Options{{compileLibraries(workspace)},
                             {},
                             // `terminate` and `disconnect` of a running program: waits until it has reacted to the
                             // interrupt, so that a stop for an error ("interrupted by the host", the interrupt seen
                             // before the session knew it was terminating) would always be in the messages.
                             [&] {
                                 std::unique_lock lock(outputMutex);
                                 responded.wait(lock, [&] {
                                     return output.find(R"("event":"exited")") != std::string::npos ||
                                            output.find(R"("reason":"exception")") != std::string::npos;
                                 });
                             }});

        std::istringstream lines(read(GetParam()));
        std::string line;
        int number = 0;
        std::int64_t sequence = 0;

        while (std::getline(lines, line)) {
            ++number;

            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            if (line.empty() || line.starts_with("#")) {
                continue;
            }

            if (line.starts_with("output ")) {
                std::unique_lock lock(outputMutex);
                responded.wait(lock, [&] { return output.find(line.substr(7)) != std::string::npos; });
                continue;
            }

            if (line.starts_with("copy ")) {
                std::istringstream words(line.substr(5));
                std::string from;
                std::string to;
                words >> from >> to;
                replaceAll(from, "${ROOT}", rootText.empty() ? "" : std::string(rootText.begin(), rootText.end()));
                replaceAll(to, "${WORK}", std::string(workText.begin(), workText.end()));
                fs::copy_file(fs::path(std::u8string(from.begin(), from.end())),
                              fs::path(std::u8string(to.begin(), to.end())),
                              fs::copy_options::overwrite_existing);
                continue;
            }

            // T77c: the project of project/, not built, in ${WORK}/project.
            if (line == "project") {
                fs::remove_all(workDirectory / "project");
                fs::copy(fs::path(IKIZAMA_DAP_TESTS_DIR) / "project",
                         workDirectory / "project",
                         fs::copy_options::recursive);
                continue;
            }

            const bool wait = !line.starts_with("nowait ");

            if (!wait) {
                line = line.substr(7);
            }

            replaceAll(line, "${ROOT}", root);
            replaceAll(line, "${WORK}", work);
            json::Value message;

            try {
                message = json::parse(line);
            } catch (const json::ParseError& error) {
                FAIL() << GetParam().filename().string() << ":" << number << ": " << error.what();
            }

            if (!message.find("type")) {
                message.set("type", "request");
            }

            message.set("seq", ++sequence);
            session.handle(message);

            if (wait) {
                session.waitQuiet();
            }
            else {
                std::unique_lock lock(outputMutex);
                responded.wait(lock, [&] { return lastResponse == sequence; });
            }
        }
    }

    auto expectedPath = GetParam();
    expectedPath.replace_extension(".expected");

    if (const char* bless = std::getenv("IKIZAMA_BLESS"); bless && std::string(bless) == "1") {
        std::ofstream(expectedPath, std::ios::binary) << output;
        return;
    }

    ASSERT_TRUE(fs::exists(expectedPath)) << "missing " << expectedPath << " (run with IKIZAMA_BLESS=1)";
    EXPECT_EQ(output, read(expectedPath)) << GetParam().filename().string();
}

INSTANTIATE_TEST_SUITE_P(Sessions,
                         SessionTests,
                         testing::ValuesIn(sessions()),
                         [](const testing::TestParamInfo<fs::path>& info) { return info.param.stem().string(); });

// T80: the session as the debug adapter of a runner of the host (`ikizama-gui --dap`): the program imports a module of
// the host, runs on a thread that the host gives (Options::run), stops at a breakpoint and goes on.
TEST(HostRunnerTests, programRunsOnTheThreadOfTheHostWithItsModules)
{
    using namespace ::ikizama::core::common;
    NativeRegistry registry;
    ::ikizama::core::stdlib::addStandardLibrary(registry);
    std::thread::id nativeThread;
    registry.module("host").add("tick",
                                Type::function({Type(VariableType::Int)}, Type(VariableType::Int)),
                                [&nativeThread](NativeContext&, std::span<const Constant> args) {
                                    nativeThread = std::this_thread::get_id();
                                    GarbageObjectsListType unused;
                                    return createConstant(args[0].p.data.as.ikiInt64 + 1, unused);
                                });

    const auto directory = fs::path(IKIZAMA_DAP_WORK_DIR) / "host-runner";
    fs::create_directories(directory);
    const auto program = directory / "main.iki";
    std::ofstream(program, std::ios::binary)
        << "import host;\nimport io;\nconst t = host::tick(41);\nio::println(t);\n";

    std::mutex mutex;
    std::vector<json::Value> messages;
    std::thread hostThread;
    Session::Options options;
    options.natives = &registry;
    options.run = [&hostThread](std::function<void()> run) {
        hostThread = std::thread(std::move(run));
    };
    {
        Session session(
            [&](const json::Value& message) {
                const std::lock_guard lock(mutex);
                messages.push_back(message);
            },
            options);
        std::int64_t sequence = 0;
        const auto request = [&](const std::string& command, json::Value arguments = json::Value::makeObject()) {
            session.handle(json::Value::makeObject(
                {{"type", "request"}, {"seq", ++sequence}, {"command", command}, {"arguments", std::move(arguments)}}));
            session.waitQuiet();
        };
        const auto path = program.u8string();
        const std::string programPath(path.begin(), path.end());
        request("initialize");
        request("launch", json::Value::makeObject({{"program", programPath}}));
        request("setBreakpoints",
                json::Value::makeObject(
                    {{"source", json::Value::makeObject({{"path", programPath}})},
                     {"breakpoints", json::Value::makeArray({json::Value::makeObject({{"line", 4}})})}}));
        request("configurationDone");
        {
            const std::lock_guard lock(mutex);
            ASSERT_TRUE(std::any_of(messages.begin(), messages.end(), [](const json::Value& m) {
                return m["event"].asString() == "stopped" && m["body"]["reason"].asString() == "breakpoint";
            }));
        }
        request("continue", json::Value::makeObject({{"threadId", 1}}));
        request("disconnect");
    }
    const auto hostId = hostThread.get_id();
    hostThread.join();
    EXPECT_EQ(nativeThread, hostId);
    std::string output;
    bool exited = false;

    for (const auto& message : messages) {
        if (message["event"].asString() == "output") {
            output += message["body"]["output"].asString();
        }

        exited = exited || message["event"].asString() == "exited";
        EXPECT_FALSE(message["type"].asString() == "response" && !message["success"].asBool()) << message.dump();
    }

    EXPECT_EQ(output, "42\n");
    EXPECT_TRUE(exited);
}

// T94: `"memory": true`: the memory in events while the program runs, the objects in use while it is stopped, the whole
// profile at the end.
TEST(MemoryTests, theMemoryOfAProgramThatIsDebugged)
{
    const auto directory = fs::path(IKIZAMA_DAP_WORK_DIR) / "memory";
    fs::create_directories(directory);
    const auto program = directory / "main.iki";
    std::ofstream(program, std::ios::binary) << R"(class Point {
    public var x : int = 0;
}
var all : list<Point> = [];
for (_i in range(0, 20000)) {
    all.push(Point());
}
const count = all.length();
)";
    std::mutex mutex;
    std::vector<json::Value> messages;
    {
        Session session([&](const json::Value& message) {
            const std::lock_guard lock(mutex);
            messages.push_back(message);
        });
        std::int64_t sequence = 0;
        const auto request = [&](const std::string& command, json::Value arguments = json::Value::makeObject()) {
            session.handle(json::Value::makeObject(
                {{"type", "request"}, {"seq", ++sequence}, {"command", command}, {"arguments", std::move(arguments)}}));
            session.waitQuiet();
        };
        const auto path = program.u8string();
        const std::string programPath(path.begin(), path.end());
        request("initialize");
        request("launch", json::Value::makeObject({{"program", programPath}, {"memory", true}}));
        request("setBreakpoints",
                json::Value::makeObject(
                    {{"source", json::Value::makeObject({{"path", programPath}})},
                     {"breakpoints", json::Value::makeArray({json::Value::makeObject({{"line", 8}})})}}));
        request("configurationDone");
        request("memory");
        request("continue", json::Value::makeObject({{"threadId", 1}}));
        request("disconnect");
    }

    std::int64_t allocated = 0;
    bool stopped = false;
    bool objects = false;
    bool profile = false;

    for (const auto& message : messages) {
        const auto& body = message["body"];

        if (message["event"].asString() == "stopped") {
            // What happened up to here has been told.
            stopped = true;
            EXPECT_GT(allocated, 1000000);
        }
        else if (message["event"].asString() == "ikizama/memory" && body.find("profile")) {
            EXPECT_TRUE(stopped);
            profile = true;
            EXPECT_EQ(body["profile"]["byLine"].asArray().front()["line"].asInteger(), 6);
        }
        else if (message["event"].asString() == "ikizama/memory") {
            for (const auto& bytes : body["points"]["allocated"].asArray()) {
                allocated += bytes.asInteger();
            }
        }
        else if (message["command"].asString() == "memory") {
            for (const auto& type : body["types"].asArray()) {
                if (type["type"].asString() == "Point") {
                    objects = true;
                    EXPECT_EQ(type["objects"].asInteger(), 20000);
                }
            }
        }

        EXPECT_FALSE(message["type"].asString() == "response" && !message["success"].asBool()) << message.dump();
    }

    EXPECT_TRUE(stopped);
    EXPECT_TRUE(objects);
    EXPECT_TRUE(profile);
}
