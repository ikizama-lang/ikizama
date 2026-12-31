#pragma once

// T87: the server of the Model Context Protocol (protocol.h) for the language: the tools of toolbox.h, the documents as
// resources, a prompt.

#include <ikizama/core/common/json.h>
#include <ikizama/mcp/protocol.h>
#include <ikizama/mcp/toolbox.h>

#include <istream>
#include <optional>
#include <ostream>
#include <string>

namespace ikizama {
namespace mcp {

class Server : public Protocol
{
public:
    explicit Server(ToolboxOptions options);

    // Answers the messages of in until it ends, one per line. They are read on a thread of their own, so that a cancellation
    // arrives while a tool works.
    void serve(std::istream& in, std::ostream& out);

protected:
    [[nodiscard]] std::optional<Result> request(const std::string& method,
                                                const core::common::json::Value& id,
                                                const core::common::json::Value& parameters) override;

private:
    [[nodiscard]] core::common::json::Value call(const core::common::json::Value& id,
                                                 const core::common::json::Value& parameters);

    Toolbox m_toolbox;
};

} // namespace mcp
} // namespace ikizama
