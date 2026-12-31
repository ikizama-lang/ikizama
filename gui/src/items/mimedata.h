#pragma once

// U26: data in several formats, named by their MIME types (Qt's QMimeData): what the clipboard holds, what a drag carries.
// The formats keep their order, the first one the best (a receiver takes the first it understands). A value of the data:
// copied, compared; plain bytes for every format, with helpers for the usual ones:
// - text: "text/plain;charset=utf-8" (read also from the other names of the systems: "text/plain", "UTF8_STRING", ...);
// - HTML: "text/html";
// - files and links: "text/uri-list" (RFC 2483: one URI per line, `file://` for the files, percent-encoded);
// - images: "image/png" (the bytes of a PNG file).
// No SDL here: the main thread turns it into the clipboard of the system (window/application.cpp).
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ikizama::gui {

namespace formats {
inline constexpr std::string_view Text = "text/plain;charset=utf-8";
inline constexpr std::string_view Html = "text/html";
inline constexpr std::string_view UriList = "text/uri-list";
inline constexpr std::string_view Png = "image/png";
} // namespace formats

class MimeData
{
public:
    MimeData() = default;

    // The data of the format, replacing the one it had (the format keeps its place), or added at the end.
    void set(std::string_view format, std::string bytes);
    void remove(std::string_view format);
    // The bytes of the format, nullptr when there are none. A name of the text of the systems ("text/plain",
    // "UTF8_STRING", "TEXT", "STRING") finds the text, as the text finds them.
    [[nodiscard]] const std::string* get(std::string_view format) const;
    [[nodiscard]] bool has(std::string_view format) const
    {
        return get(format) != nullptr;
    }
    // The formats, in order.
    [[nodiscard]] std::vector<std::string> formats() const;
    [[nodiscard]] bool empty() const
    {
        return m_entries.empty();
    }
    [[nodiscard]] std::size_t size() const
    {
        return m_entries.size();
    }

    [[nodiscard]] std::optional<std::string> text() const;
    void setText(std::string text);
    [[nodiscard]] std::optional<std::string> html() const;
    void setHtml(std::string html);
    // The URIs of text/uri-list, as written (the lines that start with # are comments).
    [[nodiscard]] std::vector<std::string> uris() const;
    void setUris(const std::vector<std::string>& uris);
    // The paths of the `file://` URIs (decoded; on Windows `file:///C:/x` is `C:/x`), the others left out.
    [[nodiscard]] std::vector<std::string> files() const;
    // Writes text/uri-list with the paths as `file://` URIs (absolute paths: a relative one is made absolute from the
    // working folder).
    void setFiles(const std::vector<std::string>& paths);
    [[nodiscard]] const std::string* png() const
    {
        return get(formats::Png);
    }

    // The names of the text in the clipboards of the systems, which a receiver may ask for: offered for the text.
    [[nodiscard]] static const std::vector<std::string>& textAliases();
    // The format is one of the text (formats::Text or an alias).
    [[nodiscard]] static bool isText(std::string_view format);
    // A format given by a program: a MIME type (`type/subtype`, parameters allowed) or one of the aliases of the text.
    [[nodiscard]] static bool isValidFormat(std::string_view format);

    // The URI of a path (`file:///home/a%20b.txt`) and back (nullopt for another URI).
    [[nodiscard]] static std::string fileUri(std::string_view path);
    [[nodiscard]] static std::optional<std::string> filePath(std::string_view uri);

    friend bool operator==(const MimeData&, const MimeData&) = default;

private:
    std::vector<std::pair<std::string, std::string>> m_entries;
};

} // namespace ikizama::gui
