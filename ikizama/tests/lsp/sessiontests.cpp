// T51: sessions of the language server. Every sessions/<name>.session holds the messages of a client, one JSON
// message per line (lines starting with `#` are comments); `${ROOT}` is the URI of the directory workspace/, and the
// line `open <file>` opens a file of workspace/ with its text. After each message the changed documents are compiled
// (as after a pause of the typing). The messages of the server, one per line with the URI of workspace/ written
// `${ROOT}`, are compared with sessions/<name>.expected; IKIZAMA_BLESS=1 rewrites it (review the diff). T80: when
// sessions/<name>.natives.json exists, the server knows the native modules it declares (`ikizama-lsp --natives`). U19: the
// sessions components*.session have the module `ui` of the tests (componentsmodule.h). T77c: the sessions project*.session
// work in the directory project/, a project (docs/projects.md).

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/json.h>
#include <ikizama/core/common/nativedeclarations.h>
#include <ikizama/core/compiler/pipeline.h>
#include <ikizama/core/lsp/protocol.h>
#include <ikizama/core/lsp/server.h>
#include <ikizama/core/stdlib/stdlib.h>
#include <ikizama/tests/global/componentsmodule.h>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace json = ikizama::core::common::json;
using ikizama::core::lsp::Server;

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

    for (const auto& entry : fs::directory_iterator(fs::path(IKIZAMA_LSP_TESTS_DIR) / "sessions")) {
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

} // namespace

TEST_P(SessionTests, run)
{
    const auto* folder = GetParam().stem().string().starts_with("project") ? "project" : "workspace";
    const auto workspace = fs::weakly_canonical(fs::path(IKIZAMA_LSP_TESTS_DIR) / folder);
    auto root = ikizama::core::lsp::pathToUri(workspace);

    // T80: the declared native modules of the session.
    Server::Options options;
    ikizama::core::common::NativeRegistry natives;

    if (auto declarations = fs::path(GetParam()).replace_extension(".natives.json"); fs::exists(declarations)) {
        ikizama::core::stdlib::addStandardLibrary(natives);
        ikizama::core::common::readNativeDeclarations(read(declarations), natives, "session.natives.json");
        options.natives = &natives;
    }

    if (GetParam().stem().string().starts_with("components")) {
        options.natives = &ikizama::tests::componentsRegistry();
    }

    std::string output;
    Server server(
        [&](const json::Value& message) {
            auto copy = message;

            // The version changes with every release.
            if (message["result"]["serverInfo"].isObject()) {
                auto result = message["result"];
                auto info = result["serverInfo"];
                info.set("version", "${VERSION}");
                result.set("serverInfo", info);
                copy.set("result", result);
            }

            auto text = copy.dump();
            replaceAll(text, root, "${ROOT}");
            output += text + "\n";
        },
        options);

    std::istringstream lines(read(GetParam()));
    std::string line;
    int number = 0;

    while (std::getline(lines, line)) {
        ++number;

        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.empty() || line.starts_with("#")) {
            continue;
        }

        json::Value message;

        if (line.starts_with("open ")) {
            const auto file = line.substr(5);
            message = json::Value::makeObject(
                {{"jsonrpc", "2.0"},
                 {"method", "textDocument/didOpen"},
                 {"params",
                  json::Value::makeObject({{"textDocument",
                                            json::Value::makeObject({{"uri", root + "/" + file},
                                                                     {"languageId", "ikizama"},
                                                                     {"version", 1},
                                                                     {"text", read(workspace / file)}})}})}});
        }
        else {
            replaceAll(line, "${ROOT}", root);

            try {
                message = json::parse(line);
            } catch (const json::ParseError& error) {
                FAIL() << GetParam().filename().string() << ":" << number << ": " << error.what();
            }
        }

        server.handle(message);

        if (server.hasPendingChanges()) {
            server.compilePending();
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

// The files of the workspace typed one character at a time (incremental changes), with the requests of an editor at
// every keystroke: no internal error, no error in the log.
TEST(TypingTests, EveryKeystroke)
{
    const auto workspace = fs::weakly_canonical(fs::path(IKIZAMA_LSP_TESTS_DIR) / "workspace");
    std::vector<std::string> failures;
    Server::Options options;
    options.natives = &ikizama::tests::componentsRegistry();
    Server server(
        [&](const json::Value& message) {
            const auto& error = message["error"];

            if ((error.isObject() && error["code"].asInteger() == -32603) ||
                (message["method"].asString() == "window/logMessage" && message["params"]["type"].asInteger() == 1)) {
                failures.push_back(message.dump());
            }
        },
        options);
    server.handle(json::parse(
        R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":{"capabilities":{"textDocument":{"completion":{"completionItem":{"snippetSupport":true}}}}}})"));

    std::int64_t id = 1;

    for (const auto* name : {"main.iki", "geo.iki", "card.ikui"}) {
        const auto text = read(workspace / name);
        const auto uri = ikizama::core::lsp::pathToUri(workspace / ("typed_" + std::string(name)));
        server.handle(json::Value::makeObject(
            {{"jsonrpc", "2.0"},
             {"method", "textDocument/didOpen"},
             {"params",
              json::Value::makeObject(
                  {{"textDocument",
                    json::Value::makeObject(
                        {{"uri", uri}, {"languageId", "ikizama"}, {"version", 0}, {"text", ""}})}})}}));
        int line = 0;
        int character = 0;

        for (std::size_t i = 0; i < text.size(); ++i) {
            const auto position = json::Value::makeObject({{"line", line}, {"character", character}});
            const auto range = json::Value::makeObject({{"start", position}, {"end", position}});
            server.handle(json::Value::makeObject(
                {{"jsonrpc", "2.0"},
                 {"method", "textDocument/didChange"},
                 {"params",
                  json::Value::makeObject(
                      {{"textDocument",
                        json::Value::makeObject({{"uri", uri}, {"version", static_cast<std::int64_t>(i + 1)}})},
                       {"contentChanges",
                        json::Value::makeArray(
                            {json::Value::makeObject({{"range", range}, {"text", std::string(1, text[i])}})})}})}}));
            if (text[i] == '\n') {
                ++line;
                character = 0;
            }
            else if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
                ++character; // the workspace files have only characters of the BMP
            }

            const auto at = json::Value::makeObject({{"line", line}, {"character", character}});

            for (const auto* method : {"textDocument/completion",
                                       "textDocument/hover",
                                       "textDocument/signatureHelp",
                                       "textDocument/documentHighlight"}) {
                server.handle(json::Value::makeObject(
                    {{"jsonrpc", "2.0"},
                     {"id", id++},
                     {"method", method},
                     {"params",
                      json::Value::makeObject(
                          {{"textDocument", json::Value::makeObject({{"uri", uri}})}, {"position", at}})}}));
            }

            if (text[i] == '\n') {
                for (const auto* method : {"textDocument/semanticTokens/full", "textDocument/documentSymbol"}) {
                    server.handle(json::Value::makeObject(
                        {{"jsonrpc", "2.0"},
                         {"id", id++},
                         {"method", method},
                         {"params",
                          json::Value::makeObject({{"textDocument", json::Value::makeObject({{"uri", uri}})}})}}));
                }
            }
        }
    }

    EXPECT_TRUE(failures.empty()) << failures.size() << " failures, the first: " << failures.front();
}

// U19: the end-to-end tests of the VS Code extension read the declarations of the module `ui` of the tests from a file of
// their workspace; IKIZAMA_BLESS=1 rewrites it.
TEST(ExtensionTests, DeclarationsOfTheWorkspace)
{
    const auto path = fs::path(IKIZAMA_LSP_TESTS_DIR) / "../../editors/vscode/test/workspace/natives/ui.json";
    const auto text = ikizama::core::common::writeNativeDeclarations(ikizama::tests::componentsRegistry(), {"ui"});

    if (const char* bless = std::getenv("IKIZAMA_BLESS"); bless && std::string(bless) == "1") {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
        return;
    }

    EXPECT_EQ(text, read(path));
}

// A compiled library next to the file that imports it is found without a search path.
TEST(LibraryTests, NextToTheFile)
{
    const auto directory = fs::temp_directory_path() / "ikizama-lsp-library-test";
    fs::remove_all(directory);
    fs::create_directories(directory);
    {
        ikizama::core::compiler::CompilationOptions options;
        options.libraryName = "nearby";
        const auto compilation =
            ikizama::core::compiler::compileProgram("nearby.iki",
                                                    "nearby.iki",
                                                    "export fun twice(x : int) : int { return 2 * x; }",
                                                    ikizama::core::compiler::MemoryModuleLoader{},
                                                    options);
        ASSERT_TRUE(compilation.succeeded());
        ikizama::core::common::BytecodeWriter::Options writer{
            true, "nearby.iki", {}, ikizama::core::common::LibraryInfo{"nearby", "1.0.0"}};
        const auto bytes = ikizama::core::common::BytecodeWriter(writer).write(*compilation.script);
        std::ofstream out(directory / "nearby.ikl", std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    std::vector<std::string> diagnostics;
    const auto uri = ikizama::core::lsp::pathToUri(directory / "main.iki");
    Server server([&](const json::Value& message) {
        if (message["method"].asString() == "textDocument/publishDiagnostics" &&
            message["params"]["uri"].asString() == uri) {
            for (const auto& diagnostic : message["params"]["diagnostics"].asArray()) {
                diagnostics.push_back(diagnostic["message"].asString());
            }
        }
    });
    server.handle(json::parse(R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":{"capabilities":{}}})"));
    server.handle(json::Value::makeObject(
        {{"jsonrpc", "2.0"},
         {"method", "textDocument/didOpen"},
         {"params",
          json::Value::makeObject(
              {{"textDocument",
                json::Value::makeObject({{"uri", uri},
                                         {"languageId", "ikizama"},
                                         {"version", 0},
                                         {"text", "import nearby;\nconst x = nearby::twice(21);\nx;\n"}})}})}}));
    server.compilePending();
    EXPECT_TRUE(diagnostics.empty()) << diagnostics.front();
    fs::remove_all(directory);
}
