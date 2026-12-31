#include <ikizama/core/common/fileuri.h>

#include <cctype>

namespace ikizama {
namespace core {
namespace common {

std::string fileUri(const std::filesystem::path& path)
{
    const auto written = path.generic_u8string();
    std::string text(written.begin(), written.end());

    if (text.size() >= 2 && std::isalpha(static_cast<unsigned char>(text[0])) && text[1] == ':') {
        text = "/" + text; // a drive letter
    }

    std::string uri = "file://";
    if (text.starts_with("//")) {
        text.erase(0, 2); // a UNC path: the host is the authority
    }
    static const char* digits = "0123456789ABCDEF";

    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);

        if (std::isalnum(byte) || c == '/' || c == '-' || c == '.' || c == '_' || c == '~' || c == ':') {
            uri += c;
        }
        else {
            uri += '%';
            uri += digits[byte >> 4];
            uri += digits[byte & 0xF];
        }
    }

    return uri;
}

} // namespace common
} // namespace core
} // namespace ikizama
