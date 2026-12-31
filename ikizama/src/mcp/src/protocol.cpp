#include <ikizama/mcp/protocol.h>

#include <algorithm>
#include <iterator>
#include <utility>

namespace json = ::ikizama::core::common::json;
using namespace ::ikizama::mcp;

namespace {

// The version whose requests carry their own version, then the ones that begin with `initialize`, the newest first.
constexpr std::string_view MODERN_VERSION = "2026-07-28";
constexpr std::string_view LEGACY_VERSIONS[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

json::Value errorMessage(const json::Value& id, const ProtocolError& error)
{
    auto body = json::Value::makeObject({{"code", error.code}, {"message", error.message}});

    if (!error.data.isNull()) {
        body.set("data", error.data);
    }

    return json::Value::makeObject({{"jsonrpc", "2.0"}, {"id", id}, {"error", std::move(body)}});
}

json::Value supportedVersions()
{
    auto versions = json::Value::makeArray({MODERN_VERSION});

    for (const auto& version : LEGACY_VERSIONS) {
        versions.push(version);
    }

    return versions;
}

} // namespace

json::Value ikizama::mcp::notJson(std::string_view what)
{
    return errorMessage({}, {PARSE_ERROR, "not JSON: " + std::string(what)});
}

Protocol::Protocol(Description description) : m_description(std::move(description))
{
}

bool Protocol::cancel(const json::Value& message)
{
    if (!message.isObject() || message["method"].asString() != "notifications/cancelled") {
        return false;
    }

    if (const auto& id = message["params"]["requestId"]; !id.isNull()) {
        const std::lock_guard lock(m_mutex);
        m_cancelled.insert(id.dump());
    }

    return true;
}

bool Protocol::isCancelled(const json::Value& id)
{
    const auto key = id.dump();
    const std::lock_guard lock(m_mutex);
    return m_cancelled.contains(key);
}

Protocol::ToolCall Protocol::toolCall(const json::Value& parameters)
{
    const auto& name = parameters["name"];

    if (!name.isString()) {
        throw ProtocolError{INVALID_PARAMS, "tools/call needs the `name` of a tool"};
    }

    const auto& arguments = parameters["arguments"];

    if (!arguments.isNull() && !arguments.isObject()) {
        throw ProtocolError{INVALID_PARAMS, "the `arguments` of a tool are an object"};
    }

    return {name.asString(), arguments.isNull() ? json::Value::makeObject() : arguments};
}

ProtocolError Protocol::unknownTool(const std::string& name)
{
    return {INVALID_PARAMS, "there is no tool `" + name + "`"};
}

json::Value Protocol::initialize(const json::Value& parameters) const
{
    const auto& asked = parameters["protocolVersion"].asString();
    const auto known = std::find(std::begin(LEGACY_VERSIONS), std::end(LEGACY_VERSIONS), asked);
    return json::Value::makeObject(
        {{"protocolVersion", known == std::end(LEGACY_VERSIONS) ? LEGACY_VERSIONS[0] : *known},
         {"capabilities", m_description.capabilities},
         {"serverInfo", m_description.info},
         {"instructions", m_description.instructions}});
}

Protocol::Result Protocol::answer(const std::string& method,
                                  const json::Value& id,
                                  const json::Value& parameters,
                                  bool modern)
{
    if (method == "server/discover") {
        if (!modern) {
            throw ProtocolError{INVALID_PARAMS, "`_meta` needs `io.modelcontextprotocol/protocolVersion`"};
        }

        return {json::Value::makeObject({{"supportedVersions", supportedVersions()},
                                         {"capabilities", m_description.capabilities},
                                         {"instructions", m_description.instructions}})};
    }

    if (method == "initialize" && !modern) {
        return {initialize(parameters)};
    }

    if (method == "ping" && !modern) {
        return {json::Value::makeObject()};
    }

    if (auto result = request(method, id, parameters)) {
        return *std::move(result);
    }

    throw ProtocolError{METHOD_NOT_FOUND, "unknown method `" + method + "`"};
}

std::optional<json::Value> Protocol::handleOne(const json::Value& message)
{
    if (!message.isObject()) {
        return errorMessage({}, {INVALID_REQUEST, "a message is an object"});
    }

    const auto* id = message.find("id");
    const auto& method = message["method"].asString();

    if (id == nullptr) {
        // A notification: of a cancellation too, for a request that is waiting in the same batch.
        cancel(message);
        return std::nullopt;
    }

    if (method.empty()) {
        // An answer of the client: the servers ask nothing.
        if (message.find("result") != nullptr || message.find("error") != nullptr) {
            return std::nullopt;
        }

        return errorMessage(*id, {INVALID_REQUEST, "a request has a `method`"});
    }

    std::optional<json::Value> written;

    try {
        const auto& parameters = message["params"];
        const auto& meta = parameters["_meta"];
        const auto* version = meta.find("io.modelcontextprotocol/protocolVersion");
        const bool modern = version != nullptr;

        if (modern && version->asString() != MODERN_VERSION) {
            throw ProtocolError{UNSUPPORTED_VERSION,
                                "unsupported protocol version",
                                json::Value::makeObject({{"supported", supportedVersions()}, {"requested", *version}})};
        }

        if (modern && !meta["io.modelcontextprotocol/clientCapabilities"].isObject()) {
            throw ProtocolError{INVALID_PARAMS,
                                "`_meta` needs `io.modelcontextprotocol/clientCapabilities`, an object"};
        }

        auto [value, cacheable] = answer(method, *id, parameters, modern);

        if (modern) {
            value.set("resultType", "complete");
            value.set("_meta", json::Value::makeObject({{"io.modelcontextprotocol/serverInfo", m_description.info}}));

            // How long the answer stays true: as long as the server.
            if (cacheable) {
                value.set("ttlMs", 3'600'000);
                value.set("cacheScope", "public");
            }
        }

        written = json::Value::makeObject({{"jsonrpc", "2.0"}, {"id", *id}, {"result", std::move(value)}});
    } catch (const ProtocolError& error) {
        written = errorMessage(*id, error);
    }

    const std::lock_guard lock(m_mutex);
    return m_cancelled.erase(id->dump()) != 0 ? std::nullopt : std::move(written);
}

std::optional<json::Value> Protocol::handle(const json::Value& message)
{
    if (!message.isArray()) {
        return handleOne(message);
    }

    if (message.asArray().empty()) {
        return errorMessage({}, {INVALID_REQUEST, "an empty batch"});
    }

    // Of the version 2025-03-26: the answers in one array.
    auto answers = json::Value::makeArray();

    for (const auto& item : message.asArray()) {
        if (auto one = handleOne(item)) {
            answers.push(*std::move(one));
        }
    }

    return answers.asArray().empty() ? std::nullopt : std::optional(std::move(answers));
}
