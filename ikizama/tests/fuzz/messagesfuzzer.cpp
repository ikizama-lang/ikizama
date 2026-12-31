// libFuzzer target (T91, preset linux-clang-fuzz): the messages of a client to the servers of the tools. The first line
// says which one, `lsp`, `dap` or `mcp`; the others are the lines of a session of tests/lsp, tests/dap or tests/mcp (a JSON
// message each; `${ROOT}`; `open <file>`; `call <tool> <json>`), and `cancel`: the next compilation of the language server
// is cancelled at once. A message in any order and with any value is answered, never with an internal error.
//
// The mutator changes the lines of a session (repeated, moved, removed, with the values of the others), so that most of
// them are still messages.
//
// Nothing outside is touched: the program debugged has no permissions (the messages that would give them, or build a
// project, are skipped), and the tools of the MCP server run a command that does nothing.

#include <ikizama/core/common/json.h>
#include <ikizama/core/lsp/protocol.h>
#include <ikizama/core/lsp/server.h>
#include <ikizama/dap/session.h>
#include <ikizama/mcp/server.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
namespace json = ikizama::core::common::json;

extern "C" std::size_t LLVMFuzzerMutate(std::uint8_t* data, std::size_t size, std::size_t maximum);

namespace {

const fs::path TESTS = IKIZAMA_FUZZ_TESTS_DIR;

std::string read(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<std::string> linesOf(const std::string& text)
{
    std::vector<std::string> lines;
    std::istringstream in(text);

    for (std::string line; std::getline(in, line);) {
        lines.push_back(std::move(line));
    }

    return lines;
}

std::optional<json::Value> messageOf(std::string line, const std::string& root)
{
    for (auto at = line.find("${ROOT}"); at != std::string::npos; at = line.find("${ROOT}", at + root.size())) {
        line.replace(at, 7, root);
    }

    try {
        return json::parse(line);
    } catch (const json::ParseError&) {
        return std::nullopt;
    }
}

[[noreturn]] void fail(const std::string& what)
{
    std::cerr << what << "\n";
    std::abort();
}

void languageServer(const std::vector<std::string>& lines)
{
    static const auto workspace = TESTS / "lsp" / "workspace";
    static const auto root = ikizama::core::lsp::pathToUri(workspace);
    ikizama::core::lsp::Server server([](const json::Value& message) {
        const auto& error = message["error"];

        if ((error.isObject() && error["code"].asInteger() == -32603) ||
            (message["method"].asString() == "window/logMessage" && message["params"]["type"].asInteger() == 1)) {
            fail("internal error of the language server: " + message.dump());
        }
    });
    std::atomic<bool> cancel = false;

    for (std::size_t i = 1; i < lines.size() && !server.exitRequested(); ++i) {
        if (lines[i] == "cancel") {
            cancel = true;
            continue;
        }

        if (lines[i].starts_with("open ")) {
            const auto name = lines[i].substr(5);

            if (name.find('/') != std::string::npos || !fs::is_regular_file(workspace / name)) {
                continue;
            }

            const auto document = json::Value::makeObject({{"uri", root + "/" + name},
                                                           {"languageId", "ikizama"},
                                                           {"version", 1},
                                                           {"text", read(workspace / name)}});
            server.handle(json::Value::makeObject({{"jsonrpc", "2.0"},
                                                   {"method", "textDocument/didOpen"},
                                                   {"params", json::Value::makeObject({{"textDocument", document}})}}));
        }
        else if (const auto message = messageOf(lines[i], root)) {
            server.handle(*message);
        }

        if (server.hasPendingChanges()) {
            server.compilePending(&cancel);
            cancel = false;
        }
    }
}

void debugAdapter(const std::vector<std::string>& lines)
{
    static const auto root = (TESTS / "dap" / "workspace").string();
    ikizama::dap::Session session([](const json::Value& message) {
        if (message["message"].asString().starts_with("internal error")) {
            fail("internal error of the debug adapter: " + message.dump());
        }
    });
    std::int64_t sequence = 0;

    for (std::size_t i = 1; i < lines.size() && !session.finished(); ++i) {
        const auto message = messageOf(lines[i], root);

        if (!message || !message->isObject()) {
            continue;
        }

        auto request = *message;
        request.set("seq", ++sequence);
        request.set("type", "request");

        if (request["command"].asString() == "launch" && request["arguments"].isObject()) {
            auto arguments = request["arguments"];
            const auto& program = arguments["program"].asString();

            if (!arguments["permissions"].isNull() || !arguments["target"].isNull() || !arguments["project"].isNull() ||
                !program.starts_with(root) || program.find("..") != std::string::npos) {
                continue;
            }

            arguments.set("maxSteps", 100000);
            request.set("arguments", arguments);
        }

        session.handle(request);
        session.waitQuiet();
    }
}

void assistantServer(const std::vector<std::string>& lines)
{
    static const auto folder = fs::canonical(TESTS / "mcp" / "workspace");
    // The server wants it as the current folder; libFuzzer looks for its files in the one where it started.
    static const auto start = fs::current_path();
    const struct Moved
    {
        Moved()
        {
            fs::current_path(folder);
        }
        ~Moved()
        {
            fs::current_path(start);
        }
    } moved;
    ikizama::mcp::ToolboxOptions options;
    options.tool = "/bin/true";
    options.folders = {folder};
    ikizama::mcp::Server server(options);

    for (std::size_t i = 1; i < lines.size(); ++i) {
        auto line = lines[i];

        if (line.starts_with("call ")) {
            const auto space = line.find(' ', 5);

            if (space == std::string::npos) {
                continue;
            }

            line = R"({"jsonrpc":"2.0","id":)" + std::to_string(i) + R"(,"method":"tools/call","params":{"name":)" +
                   json::quote(line.substr(5, space - 5)) + R"(,"arguments":)" + line.substr(space + 1) + "}}";
        }

        const auto message = messageOf(line, folder.string());

        if (!message) {
            continue;
        }

        std::ignore = server.cancel(*message);
        const auto answer = server.handle(*message);

        if (answer && (*answer)["error"]["code"].asInteger() == -32603) {
            fail("internal error of the MCP server: " + answer->dump());
        }
    }
}

// The JSON tokens of a line that can be replaced by others: the strings and the numbers.
std::vector<std::pair<std::size_t, std::size_t>> valuesOf(std::string_view line)
{
    std::vector<std::pair<std::size_t, std::size_t>> values;

    for (std::size_t i = 0; i < line.size(); ++i) {
        const auto start = i;

        if (line[i] == '"') {
            for (++i; i < line.size() && line[i] != '"'; ++i) {
                i += line[i] == '\\' ? 1 : 0;
            }

            if (i < line.size()) {
                values.emplace_back(start, i + 1 - start);
            }
        }
        else if (line[i] >= '0' && line[i] <= '9') {
            while (i + 1 < line.size() && line[i + 1] >= '0' && line[i + 1] <= '9') {
                ++i;
            }

            values.emplace_back(start, i + 1 - start);
        }
    }

    return values;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    const auto lines = linesOf({reinterpret_cast<const char*>(data), size});

    if (lines.empty()) {
        return -1;
    }

    if (lines[0] == "lsp") {
        languageServer(lines);
    }
    else if (lines[0] == "dap") {
        debugAdapter(lines);
    }
    else if (lines[0] == "mcp") {
        assistantServer(lines);
    }
    else {
        return -1;
    }

    return 0;
}

extern "C" std::size_t LLVMFuzzerCustomMutator(std::uint8_t* data,
                                               std::size_t size,
                                               std::size_t maximum,
                                               unsigned int seed)
{
    std::minstd_rand random(seed);
    const auto pick = [&](std::size_t count) {
        return static_cast<std::size_t>(random()) % count;
    };
    auto lines = linesOf({reinterpret_cast<const char*>(data), size});

    if (lines.size() < 2 || pick(8) == 0) {
        return LLVMFuzzerMutate(data, size, maximum);
    }

    // The first line says the server.
    const auto pickLine = [&] {
        return 1 + pick(lines.size() - 1);
    };

    switch (pick(7)) {
        case 0:
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(pickLine()), lines[pickLine()]);
            break;
        case 1:
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(pickLine()));
            break;
        case 2:
            std::swap(lines[pickLine()], lines[pickLine()]);
            break;
        case 3:
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(pickLine()), "cancel");
            break;
        default: {
            // A value of a line becomes another one: of another line, or near it, or at a limit.
            auto& line = lines[pickLine()];
            const auto values = valuesOf(line);

            if (values.empty()) {
                break;
            }

            const auto [start, length] = values[pick(values.size())];
            const auto& other = lines[pickLine()];
            const auto others = valuesOf(other);
            std::string value;

            if (!others.empty() && pick(2) == 0) {
                const auto [from, count] = others[pick(others.size())];
                value = other.substr(from, count);
            }
            else {
                static const std::vector<std::string> VALUES = {"0",
                                                                "1",
                                                                "-1",
                                                                "7",
                                                                "28",
                                                                "2147483647",
                                                                "9223372036854775807",
                                                                "1.5",
                                                                "\"\"",
                                                                "null",
                                                                "true",
                                                                "[]",
                                                                "{}",
                                                                "\"\\u0000\"",
                                                                "\"p.\"",
                                                                "\"\\n\"",
                                                                "\"x::\"",
                                                                "\"\\\"\"",
                                                                "\"(\"",
                                                                "\"\\ud83d\\ude00\""};
                value = VALUES[pick(VALUES.size())];
            }

            line.replace(start, length, value);
        }
    }

    std::string text;

    for (const auto& line : lines) {
        text += line + "\n";
    }

    const auto count = std::min(text.size(), maximum);
    std::memcpy(data, text.data(), count);
    return count;
}
