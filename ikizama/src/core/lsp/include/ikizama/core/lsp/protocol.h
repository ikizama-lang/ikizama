#pragma once

#include <ikizama/core/common/json.h>

#include <cstddef>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>

namespace ikizama {
namespace core {
namespace lsp {

// T51: the pieces of the Language Server Protocol that are not about Ikizama.

// The path of a `file:` URI (percent-decoded; `file:///c%3A/x` is `c:/x` on every platform); empty for another scheme.
[[nodiscard]] std::optional<std::filesystem::path> uriToPath(const std::string& uri);
// The `file:` URI of an absolute path.
[[nodiscard]] std::string pathToUri(const std::filesystem::path& path);

// A line or a character of a position (`uinteger`, at most 2^31 - 1), whatever number the client sends.
[[nodiscard]] int positionNumber(const ::ikizama::core::common::json::Value& value, int missing = 0);
// The byte offset in a UTF-8 text of an LSP position (0-based line, character in UTF-16 code units); positions past
// the end of a line are its end, lines past the end of the text are the end of the text.
[[nodiscard]] std::size_t utf8Offset(const std::string& text, int line, int character);

// JSON-RPC messages framed by `Content-Length: <n>` headers. A header block ends with an empty line ("\r\n", or "\n").
// The body of the next message; empty at the end of the input. Throws std::runtime_error for a malformed header.
[[nodiscard]] std::optional<std::string> readMessage(std::istream& in);
void writeMessage(std::ostream& out, const std::string& body);

} // namespace lsp
} // namespace core
} // namespace ikizama
