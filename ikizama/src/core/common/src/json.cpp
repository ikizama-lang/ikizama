#include <ikizama/core/common/json.h>

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <locale>
#include <sstream>

using namespace ikizama::core::common::json;

namespace {

const Value& nullValue()
{
    static const Value value;
    return value;
}

void appendUtf8(std::string& out, std::uint32_t c)
{
    if (c < 0x80) {
        out += static_cast<char>(c);
    }
    else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
    else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
    else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

class Parser
{
public:
    explicit Parser(std::string_view text) : m_text(text)
    {
    }

    Value document()
    {
        auto value = parseValue(0);
        skipSpaces();

        if (m_position != m_text.size()) {
            fail("unexpected text after the value");
        }

        return value;
    }

private:
    static constexpr int MAX_DEPTH = 512;

    [[noreturn]] void fail(const std::string& message) const
    {
        throw ParseError(message, m_position);
    }

    void skipSpaces()
    {
        while (m_position < m_text.size() && (m_text[m_position] == ' ' || m_text[m_position] == '\t' ||
                                              m_text[m_position] == '\n' || m_text[m_position] == '\r')) {
            ++m_position;
        }
    }

    bool consume(std::string_view word)
    {
        if (m_text.substr(m_position, word.size()) == word) {
            m_position += word.size();
            return true;
        }

        return false;
    }

    Value parseValue(int depth)
    {
        if (depth > MAX_DEPTH) {
            fail("nested too deeply");
        }

        skipSpaces();

        if (m_position >= m_text.size()) {
            fail("unexpected end of the text");
        }

        const char c = m_text[m_position];

        if (c == '{') {
            return parseObject(depth);
        }

        if (c == '[') {
            return parseArray(depth);
        }

        if (c == '"') {
            return Value(parseString());
        }

        if (consume("true")) {
            return Value(true);
        }

        if (consume("false")) {
            return Value(false);
        }

        if (consume("null")) {
            return Value();
        }

        if (c == '-' || (c >= '0' && c <= '9')) {
            return parseNumber();
        }

        fail(std::string("unexpected character '") + c + "'");
    }

    Value parseObject(int depth)
    {
        ++m_position; // {
        Value::Object members;
        skipSpaces();

        if (consume("}")) {
            return Value(std::move(members));
        }

        while (true) {
            skipSpaces();

            if (m_position >= m_text.size() || m_text[m_position] != '"') {
                fail("expected a member name");
            }

            auto key = parseString();
            skipSpaces();

            if (!consume(":")) {
                fail("expected ':'");
            }

            auto value = parseValue(depth + 1);
            members.emplace_back(std::move(key), std::move(value));
            skipSpaces();

            if (consume(",")) {
                continue;
            }

            if (consume("}")) {
                return Value(std::move(members));
            }

            fail("expected ',' or '}'");
        }
    }

    Value parseArray(int depth)
    {
        ++m_position; // [
        Value::Array values;
        skipSpaces();

        if (consume("]")) {
            return Value(std::move(values));
        }

        while (true) {
            values.push_back(parseValue(depth + 1));
            skipSpaces();

            if (consume(",")) {
                continue;
            }

            if (consume("]")) {
                return Value(std::move(values));
            }

            fail("expected ',' or ']'");
        }
    }

    std::uint32_t hex4()
    {
        if (m_position + 4 > m_text.size()) {
            fail("incomplete \\u escape");
        }

        std::uint32_t value = 0;
        const auto* begin = m_text.data() + m_position;
        const auto [end, error] = std::from_chars(begin, begin + 4, value, 16);

        if (error != std::errc{} || end != begin + 4) {
            fail("invalid \\u escape");
        }

        m_position += 4;
        return value;
    }

    std::string parseString()
    {
        ++m_position; // "
        std::string out;

        while (true) {
            if (m_position >= m_text.size()) {
                fail("unterminated string");
            }

            const char c = m_text[m_position++];

            if (c == '"') {
                return out;
            }

            if (static_cast<unsigned char>(c) < 0x20) {
                --m_position; // at the character
                fail("control character in a string");
            }

            if (c != '\\') {
                out += c;
                continue;
            }

            if (m_position >= m_text.size()) {
                fail("unterminated string");
            }

            switch (m_text[m_position++]) {
                case '"':
                    out += '"';
                    break;
                case '\\':
                    out += '\\';
                    break;
                case '/':
                    out += '/';
                    break;
                case 'b':
                    out += '\b';
                    break;
                case 'f':
                    out += '\f';
                    break;
                case 'n':
                    out += '\n';
                    break;
                case 'r':
                    out += '\r';
                    break;
                case 't':
                    out += '\t';
                    break;
                case 'u': {
                    auto code = hex4();

                    if (code >= 0xD800 && code <= 0xDBFF && m_text.substr(m_position, 2) == "\\u") {
                        const auto saved = m_position;
                        m_position += 2;
                        const auto low = hex4();

                        if (low >= 0xDC00 && low <= 0xDFFF) {
                            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                        }
                        else {
                            m_position = saved;
                        }
                    }

                    if (code >= 0xD800 && code <= 0xDFFF) {
                        code = 0xFFFD; // a lone surrogate
                    }

                    appendUtf8(out, code);
                    break;
                }
                default:
                    m_position -= 2; // at the backslash
                    fail("invalid escape");
            }
        }
    }

    Value parseNumber()
    {
        const auto start = m_position;
        bool integral = true;

        if (m_text[m_position] == '-') {
            ++m_position;
        }

        const auto digits = [&] {
            const auto from = m_position;

            while (m_position < m_text.size() && m_text[m_position] >= '0' && m_text[m_position] <= '9') {
                ++m_position;
            }

            return m_position > from;
        };
        const auto integerStart = m_position;

        if (!digits()) {
            fail("invalid number");
        }

        // T44d: RFC 8259 has no leading zeros (`01`).
        if (m_text[integerStart] == '0' && m_position - integerStart > 1) {
            m_position = start;
            fail("invalid number (a leading zero)");
        }

        if (m_position < m_text.size() && m_text[m_position] == '.') {
            ++m_position;
            integral = false;

            if (!digits()) {
                fail("invalid number");
            }
        }

        if (m_position < m_text.size() && (m_text[m_position] == 'e' || m_text[m_position] == 'E')) {
            ++m_position;
            integral = false;

            if (m_position < m_text.size() && (m_text[m_position] == '+' || m_text[m_position] == '-')) {
                ++m_position;
            }

            if (!digits()) {
                fail("invalid number");
            }
        }

        const auto text = m_text.substr(start, m_position - start);

        if (integral) {
            std::int64_t value = 0;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);

            if (error == std::errc{} && end == text.data() + text.size()) {
                return Value(value);
            }
        }

        // Independent of the locale (std::from_chars has no floating-point overload on Apple libc++).
        std::istringstream stream{std::string(text)};
        stream.imbue(std::locale::classic());
        double value = 0;
        stream >> value;

        // T44d: beyond the range of a double (`1e999`).
        if (stream.fail() || !std::isfinite(value)) {
            m_position = start;
            fail("number out of range");
        }

        return Value(value);
    }

    std::string_view m_text;
    std::size_t m_position = 0;
};

} // namespace

bool Value::asBool(bool fallback) const
{
    return isBool() ? std::get<bool>(m_value) : fallback;
}

std::int64_t Value::asInteger(std::int64_t fallback) const
{
    if (kind() == Kind::Integer) {
        return std::get<std::int64_t>(m_value);
    }

    if (kind() == Kind::Double) {
        return static_cast<std::int64_t>(std::get<double>(m_value));
    }

    return fallback;
}

double Value::asDouble(double fallback) const
{
    if (kind() == Kind::Integer) {
        return static_cast<double>(std::get<std::int64_t>(m_value));
    }

    return kind() == Kind::Double ? std::get<double>(m_value) : fallback;
}

const std::string& Value::asString() const
{
    static const std::string empty;
    return isString() ? std::get<std::string>(m_value) : empty;
}

const Value::Array& Value::asArray() const
{
    static const Array empty;
    return isArray() ? std::get<Array>(m_value) : empty;
}

const Value::Object& Value::asObject() const
{
    static const Object empty;
    return isObject() ? std::get<Object>(m_value) : empty;
}

Value::Array& Value::array()
{
    if (!isArray()) {
        m_value = Array();
    }

    return std::get<Array>(m_value);
}

Value::Object& Value::object()
{
    if (!isObject()) {
        m_value = Object();
    }

    return std::get<Object>(m_value);
}

void Value::push(Value value)
{
    array().push_back(std::move(value));
}

Value& Value::set(std::string key, Value value)
{
    auto& members = object();

    for (auto& member : members) {
        if (member.first == key) {
            member.second = std::move(value);
            return *this;
        }
    }

    members.emplace_back(std::move(key), std::move(value));
    return *this;
}

const Value* Value::find(std::string_view key) const
{
    if (!isObject()) {
        return nullptr;
    }

    for (const auto& member : std::get<Object>(m_value)) {
        if (member.first == key) {
            return &member.second;
        }
    }

    return nullptr;
}

const Value& Value::operator[](std::string_view key) const
{
    const auto* value = find(key);
    return value ? *value : nullValue();
}

const Value& Value::operator[](std::size_t index) const
{
    return isArray() && index < std::get<Array>(m_value).size() ? std::get<Array>(m_value)[index] : nullValue();
}

std::string Value::dump() const
{
    std::string out;
    dump(out);
    return out;
}

void Value::dump(std::string& out) const
{
    switch (kind()) {
        case Kind::Null:
            out += "null";
            break;
        case Kind::Bool:
            out += std::get<bool>(m_value) ? "true" : "false";
            break;
        case Kind::Integer:
            out += std::to_string(std::get<std::int64_t>(m_value));
            break;
        case Kind::Double: {
            const auto value = std::get<double>(m_value);

            if (!std::isfinite(value)) {
                out += "null"; // not representable in JSON
                break;
            }

            std::ostringstream stream;
            stream.imbue(std::locale::classic());
            stream.precision(17);
            stream << value;
            const auto text = stream.str();
            out += text;

            // T80: a double is read back as a double (`1.0`, not `1`).
            if (text.find_first_of(".eE") == std::string::npos) {
                out += ".0";
            }

            break;
        }
        case Kind::String:
            out += quote(std::get<std::string>(m_value));
            break;
        case Kind::Array: {
            out += '[';
            bool first = true;

            for (const auto& value : std::get<Array>(m_value)) {
                if (!first) {
                    out += ',';
                }

                first = false;
                value.dump(out);
            }

            out += ']';
            break;
        }
        case Kind::Object: {
            out += '{';
            bool first = true;

            for (const auto& [key, value] : std::get<Object>(m_value)) {
                if (!first) {
                    out += ',';
                }

                first = false;
                out += quote(key);
                out += ':';
                value.dump(out);
            }

            out += '}';
            break;
        }
    }
}

Value ikizama::core::common::json::parse(std::string_view text)
{
    return Parser(text).document();
}

std::string ikizama::core::common::json::quote(std::string_view text)
{
    std::string result = "\"";

    for (const char c : text) {
        switch (c) {
            case '"':
                result += "\\\"";
                break;
            case '\\':
                result += "\\\\";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\r':
                result += "\\r";
                break;
            case '\t':
                result += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char escaped[8];
                    std::snprintf(escaped, sizeof(escaped), "\\u%04x", static_cast<unsigned>(c));
                    result += escaped;
                }
                else {
                    result += c; // UTF-8 is valid JSON text
                }
        }
    }

    return result + "\"";
}
