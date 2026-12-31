#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace ikizama {
namespace core {
namespace common {
namespace json {

// T51: a JSON value (RFC 8259), for the language server and the tools. Objects keep the order of their members (the
// output is deterministic, the tests compare it as text). Numbers are integers when written without fraction and
// exponent and they fit in 64 bits, else doubles.
class Value
{
public:
    enum class Kind {
        Null,
        Bool,
        Integer,
        Double,
        String,
        Array,
        Object
    };

    using Array = std::vector<Value>;
    using Member = std::pair<std::string, Value>;
    using Object = std::vector<Member>;

    Value() = default;
    Value(std::nullptr_t)
    {
    }
    Value(bool value) : m_value(value)
    {
    }
    Value(int value) : m_value(static_cast<std::int64_t>(value))
    {
    }
    Value(std::int64_t value) : m_value(value)
    {
    }
    Value(std::size_t value) : m_value(static_cast<std::int64_t>(value))
    {
    }
    Value(double value) : m_value(value)
    {
    }
    Value(std::string value) : m_value(std::move(value))
    {
    }
    Value(std::string_view value) : m_value(std::string(value))
    {
    }
    Value(const char* value) : m_value(std::string(value))
    {
    }
    Value(Array value) : m_value(std::move(value))
    {
    }
    Value(Object value) : m_value(std::move(value))
    {
    }

    // `{"a": 1, "b": 2}` written as makeObject({{"a", 1}, {"b", 2}}).
    [[nodiscard]] static Value makeObject(std::initializer_list<Member> members = {})
    {
        return Value(Object(members));
    }
    [[nodiscard]] static Value makeArray(std::initializer_list<Value> values = {})
    {
        return Value(Array(values));
    }

    [[nodiscard]] Kind kind() const
    {
        return static_cast<Kind>(m_value.index());
    }
    [[nodiscard]] bool isNull() const
    {
        return kind() == Kind::Null;
    }
    [[nodiscard]] bool isBool() const
    {
        return kind() == Kind::Bool;
    }
    [[nodiscard]] bool isNumber() const
    {
        return kind() == Kind::Integer || kind() == Kind::Double;
    }
    [[nodiscard]] bool isString() const
    {
        return kind() == Kind::String;
    }
    [[nodiscard]] bool isArray() const
    {
        return kind() == Kind::Array;
    }
    [[nodiscard]] bool isObject() const
    {
        return kind() == Kind::Object;
    }

    // The value, or the fallback for another kind.
    [[nodiscard]] bool asBool(bool fallback = false) const;
    [[nodiscard]] std::int64_t asInteger(std::int64_t fallback = 0) const;
    [[nodiscard]] double asDouble(double fallback = 0) const;
    [[nodiscard]] const std::string& asString() const;
    [[nodiscard]] const Array& asArray() const;
    [[nodiscard]] const Object& asObject() const;

    // Arrays and objects, changed in place (the value becomes one when it is null).
    Array& array();
    Object& object();
    void push(Value value);
    // Sets a member of an object (replacing a member with the same name); returns this value.
    Value& set(std::string key, Value value);

    // The member of an object, or nullptr (also when the value is not an object).
    [[nodiscard]] const Value* find(std::string_view key) const;
    // The member of an object, or a null value.
    [[nodiscard]] const Value& operator[](std::string_view key) const;
    // The element of an array, or a null value.
    [[nodiscard]] const Value& operator[](std::size_t index) const;

    // Compact JSON text.
    [[nodiscard]] std::string dump() const;
    void dump(std::string& out) const;

    bool operator==(const Value& other) const = default;

private:
    std::variant<std::monostate, bool, std::int64_t, double, std::string, Array, Object> m_value;
};

class ParseError : public std::runtime_error
{
public:
    ParseError(const std::string& message, std::size_t position)
        : std::runtime_error(message + " at offset " + std::to_string(position))
        , m_position(position)
    {
    }

    [[nodiscard]] std::size_t position() const
    {
        return m_position;
    }

private:
    std::size_t m_position;
};

// Parses a JSON text (UTF-8); throws ParseError. Nesting is limited (512 levels).
[[nodiscard]] Value parse(std::string_view text);

// A JSON string literal (with the quotes) of a UTF-8 text.
[[nodiscard]] std::string quote(std::string_view text);

} // namespace json
} // namespace common
} // namespace core
} // namespace ikizama
