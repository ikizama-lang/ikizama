#include <ikizama/mcp/server.h>

#include <ikizama/core/common/version.h>
#include <ikizama/core/driver/driver.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <iterator>
#include <thread>
#include <utility>

namespace common = ::ikizama::core::common;
namespace driver = ::ikizama::core::driver;
namespace json = ::ikizama::core::common::json;
using namespace ::ikizama::mcp;

namespace {

constexpr std::string_view INSTRUCTIONS =
    "Ikizama is a statically typed interpreted language that is not in your training data: before writing any, read the "
    "tool `reference`, and do not guess what it does not say (`outline` and `reference` with a topic describe the "
    "libraries, `query` a name of a program). Then `check` a program, `run` it, `test` it; most errors come with a fix that "
    "`fix` applies, and `explain` tells more about a code. `debug` shows the variables of a program that is wrong without "
    "changing it. A program is given as a `file` or, when it stands alone, as `code`.";

struct Document
{
    std::string_view uri;
    std::string_view name;
    std::string_view title;
    std::string_view description;
    const std::string& (*text)();
};

constexpr Document DOCUMENTS[] = {
    {"ikizama://reference",
     "reference",
     "The language in a few pages",
     "The syntax, what surprises who comes from other languages, the signatures of the standard library",
     driver::languageReference},
    {"ikizama://stdlib",
     "stdlib",
     "The standard library",
     "Every library with the description of its functions",
     driver::libraryReference},
    {"ikizama://errors",
     "errors",
     "The catalog of the errors",
     "Every error and warning of the tools with its code, an explanation and examples",
     driver::errorCatalog},
};

constexpr std::string_view PROMPT = "write-program";

json::Value capabilities()
{
    return json::Value::makeObject({{"tools", json::Value::makeObject()},
                                    {"resources", json::Value::makeObject()},
                                    {"prompts", json::Value::makeObject()}});
}

json::Value serverInfo()
{
    return json::Value::makeObject({{"name", "ikizama"}, {"title", "Ikizama"}, {"version", common::IKIZAMA_VERSION}});
}

json::Value resources()
{
    auto list = json::Value::makeArray();

    for (const auto& document : DOCUMENTS) {
        list.push(json::Value::makeObject({{"uri", document.uri},
                                           {"name", document.name},
                                           {"title", document.title},
                                           {"description", document.description},
                                           {"mimeType", "text/markdown"}}));
    }

    return json::Value::makeObject({{"resources", std::move(list)}});
}

json::Value readResource(const json::Value& parameters)
{
    const auto& uri = parameters["uri"].asString();
    const auto document = std::find_if(
        std::begin(DOCUMENTS), std::end(DOCUMENTS), [&](const Document& known) { return known.uri == uri; });

    if (document == std::end(DOCUMENTS)) {
        throw ProtocolError{INVALID_PARAMS, "there is no resource `" + uri + "`"};
    }

    return json::Value::makeObject(
        {{"contents",
          json::Value::makeArray({json::Value::makeObject(
              {{"uri", document->uri}, {"mimeType", "text/markdown"}, {"text", document->text()}})})}});
}

json::Value prompts()
{
    return json::Value::makeObject(
        {{"prompts",
          json::Value::makeArray({json::Value::makeObject(
              {{"name", PROMPT},
               {"title", "Write an Ikizama program"},
               {"description", "The reference of the language and how to work with the tools, then what to write"},
               {"arguments",
                json::Value::makeArray({json::Value::makeObject(
                    {{"name", "task"}, {"description", "what the program does"}, {"required", true}})})}})})}});
}

json::Value prompt(const json::Value& parameters)
{
    if (parameters["name"].asString() != PROMPT) {
        throw ProtocolError{INVALID_PARAMS, "there is no prompt `" + parameters["name"].asString() + "`"};
    }

    const auto& task = parameters["arguments"]["task"].asString();

    if (task.empty()) {
        throw ProtocolError{INVALID_PARAMS, "the prompt `" + std::string(PROMPT) + "` needs the argument `task`"};
    }

    const auto text =
        "Write a program in Ikizama:\n\n" + task +
        "\n\nIkizama is not in your training data: use only what is in the reference below, or what the "
        "tools `outline` and `reference` tell of a library. Check the program with `check` and correct it "
        "until there are no errors and no warnings, then run it with `run`; write `#[test]` functions for "
        "what can go wrong and run them with `test`.\n\n" +
        driver::languageReference();
    return json::Value::makeObject(
        {{"messages",
          json::Value::makeArray({json::Value::makeObject(
              {{"role", "user"}, {"content", json::Value::makeObject({{"type", "text"}, {"text", text}})}})})}});
}

} // namespace

Server::Server(ToolboxOptions options)
    : Protocol({serverInfo(), capabilities(), std::string(INSTRUCTIONS)})
    , m_toolbox(std::move(options))
{
}

json::Value Server::call(const json::Value& id, const json::Value& parameters)
{
    const auto [name, arguments] = toolCall(parameters);
    auto result = m_toolbox.call(name, arguments, [&] { return isCancelled(id); });

    if (!result) {
        throw unknownTool(name);
    }

    return json::Value::makeObject(
        {{"content",
          json::Value::makeArray({json::Value::makeObject({{"type", "text"}, {"text", std::move(result->text)}})})},
         {"isError", result->failed}});
}

std::optional<Protocol::Result> Server::request(const std::string& method,
                                                const json::Value& id,
                                                const json::Value& parameters)
{
    if (method == "tools/list") {
        return Result{json::Value::makeObject({{"tools", m_toolbox.describe()}})};
    }

    if (method == "tools/call") {
        return Result{call(id, parameters), false};
    }

    if (method == "resources/list") {
        return Result{resources()};
    }

    if (method == "resources/templates/list") {
        return Result{json::Value::makeObject({{"resourceTemplates", json::Value::makeArray()}})};
    }

    if (method == "resources/read") {
        return Result{readResource(parameters)};
    }

    if (method == "prompts/list") {
        return Result{prompts()};
    }

    if (method == "prompts/get") {
        return Result{prompt(parameters), false};
    }

    return std::nullopt;
}

void Server::serve(std::istream& in, std::ostream& out)
{
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<std::string> waiting;
    bool ended = false;

    std::thread reader([&] {
        std::string line;

        while (std::getline(in, line)) {
            if (line.find_first_not_of(" \t\r") == std::string::npos) {
                continue;
            }

            // Not behind the request that it cancels.
            if (line.find("notifications/cancelled") != std::string::npos) {
                try {
                    if (cancel(json::parse(line))) {
                        continue;
                    }
                } catch (const json::ParseError&) {
                    // Told by the other thread.
                }
            }

            const std::lock_guard lock(mutex);
            waiting.push_back(std::move(line));
            changed.notify_one();
        }

        const std::lock_guard lock(mutex);
        ended = true;
        changed.notify_one();
    });

    for (;;) {
        std::unique_lock lock(mutex);
        changed.wait(lock, [&] { return ended || !waiting.empty(); });

        if (waiting.empty()) {
            break;
        }

        const auto line = std::move(waiting.front());
        waiting.pop_front();
        lock.unlock();
        std::optional<json::Value> answer;

        try {
            answer = handle(json::parse(line));
        } catch (const json::ParseError& e) {
            answer = notJson(e.what());
        }

        if (answer) {
            out << answer->dump() << "\n" << std::flush;
        }
    }

    reader.join();
}
