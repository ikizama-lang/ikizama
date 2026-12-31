// The tests of the MCP server (T87). A session (sessions/<name>.session) has a message per line, as a client sends them, or
// one of these (lines starting with `#` are comments):
//   server <options>     before the messages: `--allow-read=data`, `--timeout=1`
//   call <tool> <json>   the request `tools/call` with these arguments
//   show <file>          the text of a file of the workspace, as it is now
// The answers are compared with sessions/<name>.expected, where the text of a tool is written as text; IKIZAMA_BLESS=1
// rewrites it (review the diff). Each session has a copy of workspace/ of its own, the only folder granted.

#include <ikizama/core/common/json.h>
#include <ikizama/core/driver/driver.h>
#include <ikizama/mcp/server.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
namespace driver = ikizama::core::driver;
namespace json = ikizama::core::common::json;
namespace mcp = ikizama::mcp;

namespace {

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    return text;
}

// A copy of workspace/, which becomes the current folder.
fs::path workspace(const std::string& name)
{
    fs::create_directories(IKIZAMA_MCP_WORK_DIR);
    const auto folder = fs::canonical(IKIZAMA_MCP_WORK_DIR) / name;
    fs::current_path(folder.parent_path());
    fs::remove_all(folder);
    fs::copy(fs::path(IKIZAMA_MCP_TESTS_DIR) / "workspace", folder, fs::copy_options::recursive);
    fs::current_path(folder);
    return folder;
}

mcp::ToolboxOptions optionsFor(const fs::path& folder)
{
    mcp::ToolboxOptions options;
    options.tool = IKIZAMA_MCP_TOOL;
    options.folders = {folder};
    return options;
}

json::Value callOf(const json::Value& id, const std::string& tool, const std::string& arguments)
{
    return json::Value::makeObject(
        {{"jsonrpc", "2.0"},
         {"id", id},
         {"method", "tools/call"},
         {"params", json::Value::makeObject({{"name", tool}, {"arguments", json::parse(arguments)}})}});
}

std::string textOf(const json::Value& answer)
{
    return answer["result"]["content"][0]["text"].asString();
}

// An answer as the expectations write it.
std::string shown(const json::Value& answer, const fs::path& folder)
{
    std::string text;

    if (const auto& content = answer["result"]["content"]; content.isArray()) {
        text = answer["result"]["isError"].asBool() ? "failed:\n" + textOf(answer) : textOf(answer);
    }
    else {
        text = answer.dump() + "\n";
    }

    const auto path = driver::pathToUtf8(folder);

    for (auto at = text.find(path); at != std::string::npos; at = text.find(path)) {
        text.replace(at, path.size(), "${ROOT}");

        // The rest of the path, with the separators of Windows.
        for (auto i = at; i < text.size() && text[i] != ' ' && text[i] != '\n'; ++i) {
            if (text[i] == '\\') {
                text[i] = '/';
            }
        }
    }

    // The programs given as text are in the temporary folder: how far the root is from it is of the system.
    const std::string deeper = "../../../etc/passwd";

    for (auto at = text.find(deeper); at != std::string::npos; at = text.find(deeper)) {
        text.erase(at, 3);
    }

    return text;
}

std::vector<fs::path> sessions()
{
    std::vector<fs::path> result;

    for (const auto& entry : fs::directory_iterator(fs::path(IKIZAMA_MCP_TESTS_DIR) / "sessions")) {
        if (entry.path().extension() == ".session") {
            result.push_back(entry.path());
        }
    }

    std::sort(result.begin(), result.end());
    return result;
}

class SessionTests : public testing::TestWithParam<fs::path>
{
};

} // namespace

TEST_P(SessionTests, answersAreTheExpectedOnes)
{
    const auto folder = workspace(GetParam().stem().string());
    auto options = optionsFor(folder);
    std::unique_ptr<mcp::Server> server;
    std::istringstream lines(read(GetParam()));
    std::string output;
    int id = 0;

    for (std::string line; std::getline(lines, line);) {
        if (line.empty() || line.starts_with('#')) {
            continue;
        }

        if (line.starts_with("server ")) {
            std::istringstream words(line.substr(7));
            const std::vector<std::string> written{std::istream_iterator<std::string>(words), {}};

            for (std::size_t i = 0; i < written.size(); ++i) {
                ASSERT_TRUE(driver::parseLimitOption(written, i, options.limits) ||
                            driver::parsePermissionOption(written[i], options.permissions))
                    << written[i];
            }

            output += "> " + line + "\n\n";
            continue;
        }

        if (!server) {
            server = std::make_unique<mcp::Server>(options);
        }

        output += "> " + line + "\n";

        if (line.starts_with("show ")) {
            output += read(folder / line.substr(5)) + "\n";
            continue;
        }

        json::Value message;

        if (line.starts_with("call ")) {
            const auto end = line.find(' ', 5);
            message = callOf(++id, line.substr(5, end - 5), line.substr(end + 1));
        }
        else {
            message = json::parse(line);
        }

        const auto answer = server->handle(message);
        output += (answer ? shown(*answer, folder) : std::string("(no answer)\n")) + "\n";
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

// A program that never ends is stopped by the client, long before the limit of time, and nothing answers.
TEST(ServerTests, aCancellationEndsTheProgram)
{
    auto options = optionsFor(workspace("cancellation"));
    options.limits.time = std::chrono::seconds(60);
    mcp::Server server(options);
    const auto start = std::chrono::steady_clock::now();
    std::thread client([&server] {
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        EXPECT_FALSE(server.cancel(json::parse(R"({"method":"notifications/initialized"})")));
        EXPECT_TRUE(server.cancel(json::parse(R"({"method":"notifications/cancelled","params":{"requestId":"r"}})")));
    });
    const auto answer = server.handle(callOf("r", "run", R"({"code": "while (true) {}"})"));
    client.join();
    EXPECT_FALSE(answer.has_value());
    EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(20));

    // The next request is answered.
    EXPECT_TRUE(server.handle(callOf(2, "check", R"({"code": "1;"})")).has_value());
}

// A program that writes without an end is ended, and only a part of what it wrote is shown.
TEST(ServerTests, whatAProgramWritesHasALimit)
{
    auto options = optionsFor(workspace("flood"));
    options.limits.time = std::chrono::seconds(60);
    const mcp::Toolbox toolbox(options);
    const auto run = [&](const std::string& code) {
        return toolbox.call("run", json::Value::makeObject({{"code", code}}), {})->text;
    };
    const auto endless = run("import io;\nwhile (true) { io::println(\"é\".repeat(500)); }\n");
    EXPECT_LT(endless.size(), 30'000U);
    EXPECT_NE(endless.find("bytes left out"), std::string::npos);
    EXPECT_NE(endless.find("[the program was ended: it wrote more than 16 MB]"), std::string::npos);

    // The beginning and the end, cut between two lines.
    const auto lines = run("import io;\nfor (i in range(0, 20000)) { io::println($\"line {i}\"); }\n");
    EXPECT_TRUE(lines.starts_with("line 0\nline 1\n")) << lines.substr(0, 40);
    EXPECT_NE(lines.find("\nline 19999\n"), std::string::npos);
    EXPECT_EQ(lines.find("line 10000\n"), std::string::npos);
}

// The times change at every run: only what the summaries always have.
TEST(ServerTests, profilesTellWhereTheTimeAndTheMemoryGo)
{
    const mcp::Toolbox toolbox(optionsFor(workspace("profiles")));
    const auto time = toolbox.call("profile", json::parse(R"({"file": "work.iki"})"), {});
    ASSERT_TRUE(time.has_value());
    EXPECT_FALSE(time->failed) << time->text;
    EXPECT_NE(time->text.find("busy"), std::string::npos) << time->text;
    EXPECT_EQ(time->text.find("written to"), std::string::npos) << time->text;
    const auto memory = toolbox.call("profile", json::parse(R"({"file": "work.iki", "memory": true})"), {});
    EXPECT_NE(memory->text.find("garbage collector"), std::string::npos) << memory->text;
    // Nothing is left beside the program.
    EXPECT_FALSE(fs::exists("profile.cpuprofile"));
}

TEST(ServerTests, aMissingToolIsTold)
{
    auto options = optionsFor(workspace("missing_tool"));
    options.tool = fs::current_path() / "nothing";
    const auto result = mcp::Toolbox(options).call("check", json::parse(R"({"code": "1;"})"), {});
    EXPECT_TRUE(result->failed);
    EXPECT_NE(result->text.find("cannot run"), std::string::npos) << result->text;
}

// The message names the folders of the machine.
TEST(ServerTests, anUnknownLibraryIsTold)
{
    const auto result = mcp::Toolbox(optionsFor(workspace("unknown_library")))
                            .call("outline", json::parse(R"({"target": "nothing"})"), {});
    EXPECT_FALSE(result->failed);
    EXPECT_NE(result->text.find("no library `nothing`"), std::string::npos) << result->text;
}

// The messages as they arrive on the standard input: the answers in their order, also after a line that is not JSON.
TEST(ServerTests, messagesOfAStream)
{
    mcp::Server server(optionsFor(workspace("stream")));
    std::istringstream in(
        "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}\r\n\nnot JSON\n"
        "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n"
        "{\"jsonrpc\":\"2.0\",\"id\":\"b\",\"method\":\"ping\"}");
    std::ostringstream out;
    server.serve(in, out);
    std::istringstream lines(out.str());
    std::vector<json::Value> answers;

    for (std::string line; std::getline(lines, line);) {
        answers.push_back(json::parse(line));
    }

    ASSERT_EQ(answers.size(), 3U) << out.str();
    EXPECT_EQ(answers[0]["id"].asInteger(), 1);
    EXPECT_EQ(answers[1]["error"]["code"].asInteger(), -32700);
    EXPECT_EQ(answers[2]["id"].asString(), "b");
}

TEST(SectionTests, sectionsOfADocument)
{
    const std::string document = "# Title\n\n## One\n\ntext\n\n### Part\n\n```\n## not a title\n```\n\n## `two`\n\nend";
    EXPECT_EQ(mcp::sectionOf(document, "one"), "## One\n\ntext\n\n### Part\n\n```\n## not a title\n```\n\n");
    EXPECT_EQ(mcp::sectionOf(document, "Two"), "## `two`\n\nend");
    EXPECT_EQ(mcp::sectionOf(document, "Title"), "");
    EXPECT_EQ(mcp::sectionOf(document, "three"), "");
}

// docs/tools.md names every tool with its arguments.
TEST(DocumentationTests, everyToolIsDocumented)
{
    const auto text = mcp::sectionOf(read(fs::path(IKIZAMA_DOCS_DIR) / "tools.md"), "ikizama-mcp");
    ASSERT_FALSE(text.empty());
    const auto tools = mcp::Toolbox({}).describe();

    for (const auto& tool : tools.asArray()) {
        const auto& name = tool["name"].asString();
        const auto row = text.find("\n| `" + name + "` |");
        ASSERT_NE(row, std::string::npos) << name;
        const auto line = text.substr(row + 1, text.find('\n', row + 1) - row - 1);

        for (const auto& [parameter, schema] : tool["inputSchema"]["properties"].asObject()) {
            EXPECT_NE(line.find("`" + parameter + "`"), std::string::npos) << name << ": " << parameter;
        }
    }
}
