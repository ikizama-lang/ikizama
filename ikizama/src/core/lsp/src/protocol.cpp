#include <ikizama/core/lsp/protocol.h>

#include <ikizama/core/common/fileuri.h>

#include <cctype>
#include <cstdint>
#include <algorithm>
#include <istream>
#include <limits>
#include <ostream>
#include <stdexcept>

namespace ikizama {
namespace core {
namespace lsp {

namespace {

int hexValue(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }

    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }

    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }

    return -1;
}

std::filesystem::path fromUtf8(const std::string& text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

// The length in bytes of the UTF-8 sequence that starts with c (1 for an invalid byte).
std::size_t sequenceLength(unsigned char c)
{
    if (c >= 0xF0 && c < 0xF8) {
        return 4;
    }

    if (c >= 0xE0) {
        return 3;
    }

    if (c >= 0xC0) {
        return 2;
    }

    return 1;
}

} // namespace

std::optional<std::filesystem::path> uriToPath(const std::string& uri)
{
    constexpr std::string_view scheme = "file://";

    if (uri.size() < scheme.size() || uri.compare(0, scheme.size(), scheme) != 0) {
        return std::nullopt;
    }

    std::string decoded;

    for (std::size_t i = scheme.size(); i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size() && hexValue(uri[i + 1]) >= 0 && hexValue(uri[i + 2]) >= 0) {
            decoded += static_cast<char>(hexValue(uri[i + 1]) * 16 + hexValue(uri[i + 2]));
            i += 2;
        }
        else {
            decoded += uri[i];
        }
    }

    if (!decoded.empty() && decoded.front() != '/') {
        decoded = "//" + decoded; // a host: a UNC path
    }

    // `/c:/x`: a drive letter.
    if (decoded.size() >= 3 && decoded[0] == '/' && std::isalpha(static_cast<unsigned char>(decoded[1])) &&
        decoded[2] == ':') {
        decoded.erase(0, 1);
    }

    return fromUtf8(decoded);
}

std::string pathToUri(const std::filesystem::path& path)
{
    return ::ikizama::core::common::fileUri(path);
}

int positionNumber(const ::ikizama::core::common::json::Value& value, int missing)
{
    return static_cast<int>(std::clamp<std::int64_t>(value.asInteger(missing), 0, std::numeric_limits<int>::max()));
}

std::size_t utf8Offset(const std::string& text, int line, int character)
{
    std::size_t offset = 0;

    for (int current = 0; current < line; ++current) {
        const auto end = text.find('\n', offset);

        if (end == std::string::npos) {
            return text.size();
        }

        offset = end + 1;
    }

    // Up to the line terminator (`\n` or `\r\n`).
    const auto atEnd = [&](std::size_t at) {
        return at >= text.size() || text[at] == '\n' ||
               (text[at] == '\r' && at + 1 < text.size() && text[at + 1] == '\n');
    };
    int units = 0;

    while (!atEnd(offset) && units < character) {
        const auto length = sequenceLength(static_cast<unsigned char>(text[offset]));
        units += length == 4 ? 2 : 1; // outside of the BMP: a surrogate pair
        offset = std::min(text.size(), offset + length);
    }

    return offset;
}

std::optional<std::string> readMessage(std::istream& in)
{
    std::optional<std::size_t> length;
    std::string line;

    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.empty()) {
            if (!length) {
                continue; // empty lines between messages
            }

            std::string body(*length, '\0');
            in.read(body.data(), static_cast<std::streamsize>(body.size()));

            if (static_cast<std::size_t>(in.gcount()) != body.size()) {
                return std::nullopt; // the input ended in the middle of a message
            }

            return body;
        }

        const auto colon = line.find(':');

        if (colon == std::string::npos) {
            throw std::runtime_error("malformed header: " + line);
        }

        auto name = line.substr(0, colon);

        for (auto& c : name) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }

        if (name == "content-length") {
            try {
                length = static_cast<std::size_t>(std::stoull(line.substr(colon + 1)));
            } catch (const std::exception&) {
                throw std::runtime_error("malformed Content-Length: " + line);
            }
        }
    }

    return std::nullopt;
}

void writeMessage(std::ostream& out, const std::string& body)
{
    out << "Content-Length: " << body.size() << "\r\n\r\n" << body;
    out.flush();
}

} // namespace lsp
} // namespace core
} // namespace ikizama
