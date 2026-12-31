// The `encoding` and `hash` modules of the standard library (T44b): docs/stdlib.md. Base64 (RFC 4648, also its URL
// alphabet), base32, hexadecimal and percent-encoding; CRC-32 (the one of the .ikb format), the digests and HMAC. Each function takes bytes
// or a string (its bytes in UTF-8).

#include "support.h"

#include <ikizama/core/common/bytecode.h>
#include <ikizama/core/common/bytes.h>
#include <ikizama/core/common/md5.h>
#include <ikizama/core/common/sha1.h>
#include <ikizama/core/common/sha256.h>
#include <ikizama/core/common/sha512.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

using namespace ikizama::core::common;
using namespace ikizama::core::stdlib::support;

namespace {

std::string_view view(const Constant& c)
{
    return asString(c);
}

constexpr char BASE64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
constexpr char BASE64_URL[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string base64Encode(std::string_view data, bool url)
{
    const char* alphabet = url ? BASE64_URL : BASE64;
    std::string text;
    text.reserve((data.size() + 2) / 3 * 4);
    std::size_t i = 0;

    for (; i + 3 <= data.size(); i += 3) {
        const auto n = (std::uint32_t{static_cast<std::uint8_t>(data[i])} << 16) |
                       (std::uint32_t{static_cast<std::uint8_t>(data[i + 1])} << 8) |
                       std::uint32_t{static_cast<std::uint8_t>(data[i + 2])};
        text += alphabet[(n >> 18) & 63];
        text += alphabet[(n >> 12) & 63];
        text += alphabet[(n >> 6) & 63];
        text += alphabet[n & 63];
    }

    const auto rest = data.size() - i;

    if (rest > 0) {
        auto n = std::uint32_t{static_cast<std::uint8_t>(data[i])} << 16;

        if (rest == 2) {
            n |= std::uint32_t{static_cast<std::uint8_t>(data[i + 1])} << 8;
        }

        text += alphabet[(n >> 18) & 63];
        text += alphabet[(n >> 12) & 63];

        if (rest == 2) {
            text += alphabet[(n >> 6) & 63];
        }

        // The URL alphabet goes without padding (RFC 4648, section 5, as JSON Web Tokens use it).
        if (!url) {
            text.append(rest == 1 ? "==" : "=");
        }
    }

    return text;
}

// The value of a character of the alphabet, -1 for another one.
int base64Value(char c, bool url)
{
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }

    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
    }

    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }

    if (c == (url ? '-' : '+')) {
        return 62;
    }

    if (c == (url ? '_' : '/')) {
        return 63;
    }

    return -1;
}

// The bytes, or the error message. The padding is optional; when written it must be right.
std::string base64Decode(std::string_view text, bool url, std::string& error)
{
    auto length = text.size();
    std::size_t padding = 0;

    while (length > 0 && text[length - 1] == '=' && padding < 2) {
        --length;
        ++padding;
    }

    if (padding > 0 && text.size() % 4 != 0) {
        error = "the padding `=` of the base64 text is wrong";
        return {};
    }

    if (length % 4 == 1) {
        error = "the base64 text has a wrong length (" + std::to_string(text.size()) + " characters)";
        return {};
    }

    std::string data;
    data.reserve(length / 4 * 3 + 2);
    std::uint32_t buffer = 0;
    int bits = 0;

    for (std::size_t i = 0; i < length; ++i) {
        const auto value = base64Value(text[i], url);

        if (value < 0) {
            error = "invalid character in the base64 text at position " + std::to_string(i);
            return {};
        }

        buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
        bits += 6;

        if (bits >= 8) {
            bits -= 8;
            data += static_cast<char>((buffer >> bits) & 0xFF);
        }
    }

    // The bits left over must be 0 (a canonical encoding: one text per bytes).
    if (bits > 0 && (buffer & ((1u << bits) - 1)) != 0) {
        error = "the last character of the base64 text has bits that are not 0";
        return {};
    }

    return data;
}

std::string hexEncode(std::string_view data)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string text;
    text.reserve(data.size() * 2);

    for (const auto c : data) {
        const auto byte = static_cast<std::uint8_t>(c);
        text += digits[byte >> 4];
        text += digits[byte & 0xF];
    }

    return text;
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

std::string hexDecode(std::string_view text, std::string& error)
{
    if (text.size() % 2 != 0) {
        error = "the hexadecimal text has an odd length (" + std::to_string(text.size()) + " characters)";
        return {};
    }

    std::string data;
    data.reserve(text.size() / 2);

    for (std::size_t i = 0; i < text.size(); i += 2) {
        const auto high = hexValue(text[i]);
        const auto low = hexValue(text[i + 1]);

        if (high < 0 || low < 0) {
            error = "invalid character in the hexadecimal text at position " + std::to_string(high < 0 ? i : i + 1);
            return {};
        }

        data += static_cast<char>((high << 4) | low);
    }

    return data;
}

// T82: base32 (RFC 4648), five bits per character.
std::string base32Encode(std::string_view data)
{
    static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    std::string text;
    text.reserve((data.size() + 4) / 5 * 8);
    std::uint32_t buffer = 0;
    int bits = 0;

    for (const auto c : data) {
        buffer = (buffer << 8) | static_cast<std::uint8_t>(c);
        bits += 8;

        while (bits >= 5) {
            bits -= 5;
            text += alphabet[(buffer >> bits) & 31];
        }
    }

    if (bits > 0) {
        text += alphabet[(buffer << (5 - bits)) & 31];
    }

    text.append((8 - text.size() % 8) % 8, '=');
    return text;
}

int base32Value(char c)
{
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }

    if (c >= 'a' && c <= 'z') {
        return c - 'a';
    }

    if (c >= '2' && c <= '7') {
        return c - '2' + 26;
    }

    return -1;
}

std::string base32Decode(std::string_view text, std::string& error)
{
    auto length = text.size();

    while (length > 0 && text[length - 1] == '=') {
        --length;
    }

    if (length != text.size() && (text.size() % 8 != 0 || text.size() - length >= 8)) {
        error = "the padding `=` of the base32 text is wrong";
        return {};
    }

    std::string data;
    data.reserve(length / 8 * 5 + 4);
    std::uint32_t buffer = 0;
    int bits = 0;

    for (std::size_t i = 0; i < length; ++i) {
        const auto value = base32Value(text[i]);

        if (value < 0) {
            error = "invalid character in the base32 text at position " + std::to_string(i);
            return {};
        }

        buffer = (buffer << 5) | static_cast<std::uint32_t>(value);
        bits += 5;

        if (bits >= 8) {
            bits -= 8;
            data += static_cast<char>((buffer >> bits) & 0xFF);
        }
    }

    // 1, 3 or 6 characters in the last group are not whole bytes.
    if (length % 8 == 1 || length % 8 == 3 || length % 8 == 6) {
        error = "the base32 text has a wrong length (" + std::to_string(text.size()) + " characters)";
        return {};
    }

    if ((buffer & ((1u << bits) - 1)) != 0) {
        error = "the last character of the base32 text has bits that are not 0";
        return {};
    }

    return data;
}

// T82: percent-encoding (RFC 3986): every byte but the unreserved characters.
std::string urlEncode(std::string_view text)
{
    static constexpr char digits[] = "0123456789ABCDEF";
    std::string out;

    for (const auto c : text) {
        const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                                c == '-' || c == '.' || c == '_' || c == '~';

        if (unreserved) {
            out += c;
            continue;
        }

        const auto byte = static_cast<std::uint8_t>(c);
        out += '%';
        out += digits[byte >> 4];
        out += digits[byte & 0xF];
    }

    return out;
}

std::string urlDecode(std::string_view text, std::string& error)
{
    std::string out;
    out.reserve(text.size());

    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '%') {
            out += text[i];
            continue;
        }

        const auto high = i + 1 < text.size() ? hexValue(text[i + 1]) : -1;
        const auto low = i + 2 < text.size() ? hexValue(text[i + 2]) : -1;

        if (high < 0 || low < 0) {
            error =
                "the `%` of the URL text at byte " + std::to_string(i) + " is not followed by two hexadecimal digits";
            return {};
        }

        out += static_cast<char>((high << 4) | low);
        i += 2;
    }

    if (const auto invalid = invalidUtf8(out)) {
        error = "the bytes of the URL text are not UTF-8 (byte " + std::to_string(*invalid) + " of the decoded text)";
        return {};
    }

    return out;
}

// T82: HMAC (RFC 2104) with SHA-256, whose blocks have 64 bytes.
std::string hmacSha256(std::string_view key, std::string_view data)
{
    std::string block(key.size() > 64 ? sha256(key) : std::string(key));
    block.resize(64, '\0');
    std::string inner;
    std::string outer;
    inner.reserve(block.size() + data.size());

    for (const auto c : block) {
        inner += static_cast<char>(c ^ 0x36);
        outer += static_cast<char>(c ^ 0x5C);
    }

    inner += data;
    return sha256(outer + sha256(inner));
}

// T82: every byte is compared, whatever the ones before (`volatile`: the compiler may not stop early).
bool sameDigest(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) {
        return false;
    }

    volatile unsigned difference = 0;

    for (std::size_t i = 0; i < a.size(); ++i) {
        difference =
            difference | static_cast<unsigned>(static_cast<std::uint8_t>(a[i]) ^ static_cast<std::uint8_t>(b[i]));
    }

    return difference == 0;
}

// The result of a decoding: the bytes, or the `error` E0524.
Constant decoded(NativeContext& context, const std::string& data, const std::string& error)
{
    if (!error.empty()) {
        return context.makeError("E0524", error);
    }

    return context.makeBytes(data);
}

} // namespace

void ikizama::core::stdlib::support::addEncoding(NativeRegistry& registry)
{
    auto& encoding = registry.module("encoding");

    for (const auto& type : {BYTES, STRING}) {
        encoding.add("base64Encode",
                     fn({type, BOOL}, STRING),
                     [](NativeContext& context, Args args) {
                         return context.makeString(base64Encode(view(args[0]), asBool(args[1])));
                     },
                     {"data", {"url", Variant(false)}});
        encoding.add("base32Encode",
                     fn({type}, STRING),
                     [](NativeContext& context, Args args) { return context.makeString(base32Encode(view(args[0]))); },
                     {"data"});
        encoding.add("hexEncode",
                     fn({type}, STRING),
                     [](NativeContext& context, Args args) { return context.makeString(hexEncode(view(args[0]))); },
                     {"data"});
    }

    encoding.add("base64Decode",
                 fn({STRING, BOOL}, orError(BYTES)),
                 [](NativeContext& context, Args args) {
                     std::string error;
                     const auto data = base64Decode(view(args[0]), asBool(args[1]), error);
                     return decoded(context, data, error);
                 },
                 {"text", {"url", Variant(false)}});
    encoding.add("base32Decode",
                 fn({STRING}, orError(BYTES)),
                 [](NativeContext& context, Args args) {
                     std::string error;
                     const auto data = base32Decode(view(args[0]), error);
                     return decoded(context, data, error);
                 },
                 {"text"});
    encoding.add("urlEncode",
                 fn({STRING}, STRING),
                 [](NativeContext& context, Args args) { return context.makeString(urlEncode(view(args[0]))); },
                 {"text"});
    encoding.add("urlDecode",
                 fn({STRING}, orError(STRING)),
                 [](NativeContext& context, Args args) {
                     std::string error;
                     const auto text = urlDecode(view(args[0]), error);
                     return error.empty() ? context.makeString(text) : context.makeError("E0524", error);
                 },
                 {"text"});
    encoding.add("hexDecode",
                 fn({STRING}, orError(BYTES)),
                 [](NativeContext& context, Args args) {
                     std::string error;
                     const auto data = hexDecode(view(args[0]), error);
                     return decoded(context, data, error);
                 },
                 {"text"});
}

void ikizama::core::stdlib::support::addHash(NativeRegistry& registry)
{
    auto& hash = registry.module("hash");

    for (const auto& type : {BYTES, STRING}) {
        hash.add("crc32",
                 fn({type}, INT),
                 [](NativeContext&, Args args) {
                     const auto data = view(args[0]);
                     return scalar(static_cast<ikiint64_t>(crc32(
                         std::span<const std::byte>(reinterpret_cast<const std::byte*>(data.data()), data.size()))));
                 },
                 {"data"});

        const std::pair<const char*, std::string (*)(std::string_view)> digests[] = {
            {"md5", md5}, {"sha1", sha1}, {"sha256", sha256}, {"sha512", sha512}};

        for (const auto& [name, digest] : digests) {
            hash.add(name,
                     fn({type}, BYTES),
                     [digest = digest](NativeContext& context, Args args) {
                         return context.makeBytes(digest(view(args[0])));
                     },
                     {"data"});
        }

        for (const auto& key : {BYTES, STRING}) {
            hash.add("hmacSha256",
                     fn({key, type}, BYTES),
                     [](NativeContext& context, Args args) {
                         return context.makeBytes(hmacSha256(view(args[0]), view(args[1])));
                     },
                     {"key", "data"});
        }
    }

    hash.add("sameDigest",
             fn({BYTES, BYTES}, BOOL),
             [](NativeContext&, Args args) {
                 return scalar(static_cast<ikibool_t>(sameDigest(view(args[0]), view(args[1]))));
             },
             {"a", "b"});
}
