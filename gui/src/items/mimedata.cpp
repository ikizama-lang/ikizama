#include "items/mimedata.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>

namespace ikizama::gui {

namespace {

// The text is kept under its own name, whatever name it was given.
std::string_view canonical(std::string_view format)
{
    return MimeData::isText(format) ? formats::Text : format;
}

bool unreserved(unsigned char c)
{
    return std::isalnum(c) != 0 || c == '-' || c == '.' || c == '_' || c == '~' || c == '/' || c == ':';
}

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

} // namespace

void MimeData::set(std::string_view format, std::string bytes)
{
    const std::string_view name = canonical(format);

    for (auto& [entryFormat, entryBytes] : m_entries) {
        if (entryFormat == name) {
            entryBytes = std::move(bytes);
            return;
        }
    }

    m_entries.emplace_back(std::string(name), std::move(bytes));
}

void MimeData::remove(std::string_view format)
{
    const std::string_view name = canonical(format);
    std::erase_if(m_entries, [name](const auto& entry) { return entry.first == name; });
}

const std::string* MimeData::get(std::string_view format) const
{
    const std::string_view name = canonical(format);

    for (const auto& [entryFormat, entryBytes] : m_entries) {
        if (entryFormat == name) {
            return &entryBytes;
        }
    }

    return nullptr;
}

std::vector<std::string> MimeData::formats() const
{
    std::vector<std::string> result;
    result.reserve(m_entries.size());

    for (const auto& entry : m_entries) {
        result.push_back(entry.first);
    }

    return result;
}

std::optional<std::string> MimeData::text() const
{
    const std::string* bytes = get(formats::Text);
    return bytes != nullptr ? std::optional(*bytes) : std::nullopt;
}

void MimeData::setText(std::string text)
{
    set(formats::Text, std::move(text));
}

std::optional<std::string> MimeData::html() const
{
    const std::string* bytes = get(formats::Html);
    return bytes != nullptr ? std::optional(*bytes) : std::nullopt;
}

void MimeData::setHtml(std::string html)
{
    set(formats::Html, std::move(html));
}

std::vector<std::string> MimeData::uris() const
{
    std::vector<std::string> result;
    const std::string* bytes = get(formats::UriList);

    if (bytes == nullptr) {
        return result;
    }

    std::string_view rest = *bytes;

    while (!rest.empty()) {
        const std::size_t end = rest.find('\n');
        std::string_view line = rest.substr(0, end);
        rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);

        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.remove_suffix(1);
        }

        while (!line.empty() && line.front() == ' ') {
            line.remove_prefix(1);
        }

        if (!line.empty() && line.front() != '#') {
            result.emplace_back(line);
        }
    }

    return result;
}

void MimeData::setUris(const std::vector<std::string>& uris)
{
    std::string bytes;

    for (const std::string& uri : uris) {
        bytes += uri;
        bytes += "\r\n";
    }

    set(formats::UriList, std::move(bytes));
}

std::vector<std::string> MimeData::files() const
{
    std::vector<std::string> result;

    for (const std::string& uri : uris()) {
        if (auto path = filePath(uri)) {
            result.push_back(std::move(*path));
        }
    }

    return result;
}

void MimeData::setFiles(const std::vector<std::string>& paths)
{
    std::vector<std::string> uris;
    uris.reserve(paths.size());

    for (const std::string& path : paths) {
        uris.push_back(fileUri(path));
    }

    setUris(uris);
}

const std::vector<std::string>& MimeData::textAliases()
{
    // The names of SDL's text on X11 and Wayland, which other applications ask for.
    static const std::vector<std::string> aliases = {
        std::string(formats::Text), "text/plain", "UTF8_STRING", "TEXT", "STRING"};
    return aliases;
}

bool MimeData::isText(std::string_view format)
{
    const auto& aliases = textAliases();
    return std::find(aliases.begin(), aliases.end(), format) != aliases.end();
}

bool MimeData::isValidFormat(std::string_view format)
{
    if (isText(format)) {
        return true;
    }

    const std::size_t slash = format.find('/');

    if (slash == 0 || slash == std::string_view::npos || slash + 1 >= format.size()) {
        return false;
    }

    return std::all_of(format.begin(), format.end(), [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        return byte > ' ' && byte < 0x7f;
    });
}

std::string MimeData::fileUri(std::string_view path)
{
    std::error_code error;
    std::filesystem::path absolute = std::filesystem::absolute(
        std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(path.data()), path.size())), error);
    if (error) {
        absolute = std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(path.data()), path.size()));
    }

    const std::u8string generic = absolute.generic_u8string();
    std::string uri = "file://";

    if (generic.empty() || generic.front() != u8'/') {
        // C:/x → file:///C:/x
        uri += '/';
    }

    static constexpr char Hex[] = "0123456789ABCDEF";

    for (const char8_t c : generic) {
        const auto byte = static_cast<unsigned char>(c);

        if (unreserved(byte)) {
            uri += char(byte);
        }
        else {
            uri += '%';
            uri += Hex[byte >> 4];
            uri += Hex[byte & 15];
        }
    }

    return uri;
}

std::optional<std::string> MimeData::filePath(std::string_view uri)
{
    constexpr std::string_view Scheme = "file://";

    if (uri.size() < Scheme.size() || !std::equal(Scheme.begin(), Scheme.end(), uri.begin(), [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
        })) {
        return std::nullopt;
    }

    uri.remove_prefix(Scheme.size());
    // The host: empty or localhost (file://localhost/x).
    const std::size_t slash = uri.find('/');

    if (slash == std::string_view::npos) {
        return std::nullopt;
    }

    const std::string_view host = uri.substr(0, slash);

    if (!host.empty() && host != "localhost") {
        return std::nullopt;
    }

    uri.remove_prefix(slash);
    std::string path;

    for (std::size_t i = 0; i < uri.size(); ++i) {
        if (uri[i] == '%' && i + 2 < uri.size() && hexValue(uri[i + 1]) >= 0 && hexValue(uri[i + 2]) >= 0) {
            path += char(hexValue(uri[i + 1]) * 16 + hexValue(uri[i + 2]));
            i += 2;
        }
        else {
            path += uri[i];
        }
    }

    // file:///C:/x → C:/x
    if (path.size() >= 3 && path[0] == '/' && std::isalpha(static_cast<unsigned char>(path[1])) != 0 &&
        path[2] == ':') {
        path.erase(0, 1);
    }

    // As the system writes it, and as its dialogs and the library `path` give it: `C:\x` on Windows. Not through a
    // std::filesystem::path, which there refuses the bytes that are not UTF-8.
    if constexpr (std::filesystem::path::preferred_separator != '/') {
        std::replace(path.begin(), path.end(), '/', char(std::filesystem::path::preferred_separator));
    }

    return path;
}

} // namespace ikizama::gui
