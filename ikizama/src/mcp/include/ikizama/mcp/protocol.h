#pragma once

// The Model Context Protocol without what a server offers: JSON-RPC 2.0, the versions, the batches, the cancellations. It is
// shared by the servers of the language (server.h) and of the GUI (`ikizama-gui mcp`). It speaks the version 2026-07-28, where
// every request says its version in `_meta` and `server/discover` tells what the server is, and the ones before it, which begin
// with `initialize`: each request is answered in the way in which it is written.

#include <ikizama/core/common/json.h>

#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace ikizama {
namespace mcp {

inline constexpr int PARSE_ERROR = -32700;
inline constexpr int INVALID_REQUEST = -32600;
inline constexpr int METHOD_NOT_FOUND = -32601;
inline constexpr int INVALID_PARAMS = -32602;
inline constexpr int UNSUPPORTED_VERSION = -32022;

// An error of the protocol, for the client.
struct ProtocolError
{
    int code;
    std::string message;
    core::common::json::Value data = {};
};

// The answer to a message that is not JSON (what: why).
[[nodiscard]] core::common::json::Value notJson(std::string_view what);

class Protocol
{
public:
    struct Description
    {
        // `name`, `title`, `version`.
        core::common::json::Value info;
        core::common::json::Value capabilities;
        std::string instructions;
    };

    explicit Protocol(Description description);
    virtual ~Protocol() = default;
    Protocol(const Protocol&) = delete;
    Protocol& operator=(const Protocol&) = delete;

    // The answer to a message (or to an array of them), nothing for a notification and for a request cancelled.
    [[nodiscard]] std::optional<core::common::json::Value> handle(const core::common::json::Value& message);

    // From any thread: notes a `notifications/cancelled`; false for another message.
    bool cancel(const core::common::json::Value& message);

protected:
    struct Result
    {
        core::common::json::Value value;
        // The answer stays true as long as the server.
        bool cacheable = true;
    };

    // The answer to a request that is not of the protocol itself; nullopt: the server does not have the method. It throws a
    // ProtocolError for wrong parameters.
    [[nodiscard]] virtual std::optional<Result> request(const std::string& method,
                                                        const core::common::json::Value& id,
                                                        const core::common::json::Value& parameters) = 0;

    // From any thread: whether the client cancelled the request with this id.
    [[nodiscard]] bool isCancelled(const core::common::json::Value& id);

    // The parameters of `tools/call`, checked.
    struct ToolCall
    {
        std::string name;
        // Always an object.
        core::common::json::Value arguments;
    };

    [[nodiscard]] static ToolCall toolCall(const core::common::json::Value& parameters);
    [[nodiscard]] static ProtocolError unknownTool(const std::string& name);

private:
    [[nodiscard]] std::optional<core::common::json::Value> handleOne(const core::common::json::Value& message);
    [[nodiscard]] Result answer(const std::string& method,
                                const core::common::json::Value& id,
                                const core::common::json::Value& parameters,
                                bool modern);
    [[nodiscard]] core::common::json::Value initialize(const core::common::json::Value& parameters) const;

    Description m_description;
    std::mutex m_mutex;
    // The ids (as JSON) of the requests cancelled and not met yet.
    std::set<std::string> m_cancelled;
};

} // namespace mcp
} // namespace ikizama
