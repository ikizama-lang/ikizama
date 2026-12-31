#pragma once

// Helpers shared by the modules of the standard library (internal).

#include <ikizama/core/common/constant.h>
#include <ikizama/core/common/containerobjects.h>
#include <ikizama/core/common/determinism.h>
#include <ikizama/core/common/native.h>
#include <ikizama/core/common/types.h>

#include <unicode/locid.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <vector>

namespace ikizama {
namespace core {
namespace stdlib {
namespace support {

using ::ikizama::core::common::Constant;
using ::ikizama::core::common::NativeContext;
using ::ikizama::core::common::RawString;
using ::ikizama::core::common::Type;
using ::ikizama::core::common::VariableType;

using Args = std::span<const Constant>;

inline const Type NONE{VariableType::None};
inline const Type BOOL{VariableType::Bool};
inline const Type INT{VariableType::Int};
inline const Type REAL{VariableType::Real};
inline const Type STRING{VariableType::String};
inline const Type INT_LIST = Type::list(INT);
inline const Type STRING_LIST = Type::list(STRING);
// T63: `string?`.
inline const Type OPTIONAL_STRING = Type::unionOf({STRING, NONE});
// T82: `int?`, `real?`.
inline const Type OPTIONAL_INT = Type::unionOf({INT, NONE});
inline const Type OPTIONAL_REAL = Type::unionOf({REAL, NONE});
// T44b.
inline const Type BYTES{VariableType::Bytes};
inline const Type ERROR{VariableType::Error};

// T44b: `T | error`, the result of a function that can fail.
inline Type orError(const Type& type)
{
    return Type::unionOf({type, ERROR});
}

inline bool isNone(const Constant& c)
{
    return c.p.data.type == ::ikizama::core::common::ConstantType::IkiNone;
}

inline Type fn(std::vector<Type> parameters, const Type& returnType)
{
    return Type::function(std::move(parameters), returnType);
}

inline Constant none()
{
    return ::ikizama::core::common::createConstant();
}

// Scalar results own no object: the list is never used.
template <typename T>
Constant scalar(T value)
{
    ::ikizama::core::common::GarbageObjectsListType unused;
    return ::ikizama::core::common::createConstant(value, unused);
}

inline ikiint64_t asInt(const Constant& c)
{
    return c.p.data.as.ikiInt64;
}

inline bool asBool(const Constant& c)
{
    return c.p.data.as.ikiBool;
}

inline ikireal64_t asReal(const Constant& c)
{
    return c.p.data.as.ikiReal64;
}

// T33b: an int (not a real) among the values of a `T : numeric`.
inline bool isInt(const Constant& c)
{
    return c.p.data.type == ::ikizama::core::common::ConstantType::IkiInt64;
}

// T33b: `a < b` and `a <= b` for two values of one `ordered` type (int, real, string, an enum), as the operators.
bool less(const Constant& a, const Constant& b);
bool lessOrEqual(const Constant& a, const Constant& b);

inline const RawString& asString(const Constant& c)
{
    return *c.p.data.as.ikiObject->toRawStringPtr();
}

inline const std::vector<Constant>& asList(const Constant& c)
{
    return static_cast<const ::ikizama::core::common::ListObject*>(c.p.data.as.ikiObject)->items();
}

// A `list<string>` of the VM.
inline Constant makeStringList(NativeContext& context, const std::vector<RawString>& texts)
{
    std::vector<Constant> items;
    items.reserve(texts.size());

    for (const auto& text : texts) {
        items.push_back(context.makeString(text));
    }

    return context.makeList(std::move(items));
}

// E0505: an argument outside of the values a library function accepts.
[[noreturn]] inline void invalidArgument(const std::string& message)
{
    throw ::ikizama::core::common::NativeError("E0505", message);
}

// The user-perceived characters of a text (extended grapheme clusters, utf8.cpp).
std::vector<RawString> graphemesOf(const RawString& text);

// "\"text\"" for the messages, shortened when it is long.
std::string quote(const RawString& text);

// The locale of a language tag (BCP 47: "tr", "ja-JP"); E0505 in the name of the function when it is not well formed.
icu::Locale localeOf(const std::string& function, const RawString& tag);

// The longest string a function of the library builds (bytes): an error instead of exhausting the memory.
constexpr std::size_t MAX_STRING_BYTES = std::size_t{1} << 28;
// The longest list a function of the library builds.
constexpr ikiint64_t MAX_LIST_LENGTH = ikiint64_t{1} << 24;

// T44b: an integer as strings::parseInt reads it (an optional sign, decimal digits), a real as strings::parseReal;
// nullopt when the text is not one, outOfRange set when it is out of the range of the type.
// T82: in a base from 2 to 36, its letters lowercase or uppercase.
std::optional<ikiint64_t> parseInteger(const std::string& text, bool& outOfRange, int base = 10);
std::optional<ikireal64_t> parseNumber(const std::string& text, bool& outOfRange);

// T44b: a path of the scripts (UTF-8) for the file system, and back.
inline std::filesystem::path pathOf(const RawString& text)
{
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

inline std::string utf8Of(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

// The clock of the system (time.cpp), or the time of a deterministic run (T71): every function of the library that asks what
// time it is goes through here.
// In units of 100 nanoseconds, the ones of the UUIDs: the nanoseconds of some clocks end in 2262, `--now` in 9999.
using SystemTime = std::chrono::sys_time<std::chrono::duration<std::int64_t, std::ratio<1, 10'000'000>>>;
[[nodiscard]] SystemTime systemTime(NativeContext& context);

void addArgs(::ikizama::core::common::NativeRegistry& registry);
void addBytes(::ikizama::core::common::NativeRegistry& registry);
void addDebug(::ikizama::core::common::NativeRegistry& registry);
void addEncoding(::ikizama::core::common::NativeRegistry& registry);
void addFs(::ikizama::core::common::NativeRegistry& registry);
void addHash(::ikizama::core::common::NativeRegistry& registry);
void addIo(::ikizama::core::common::NativeRegistry& registry);
void addJson(::ikizama::core::common::NativeRegistry& registry);
void addOs(::ikizama::core::common::NativeRegistry& registry);
void addPath(::ikizama::core::common::NativeRegistry& registry);
void addMath(::ikizama::core::common::NativeRegistry& registry);
void addRegex(::ikizama::core::common::NativeRegistry& registry);
void addStrings(::ikizama::core::common::NativeRegistry& registry);
void addTest(::ikizama::core::common::NativeRegistry& registry);
void addTime(::ikizama::core::common::NativeRegistry& registry);
void addUtf8(::ikizama::core::common::NativeRegistry& registry);
void addUuid(::ikizama::core::common::NativeRegistry& registry);

} // namespace support
} // namespace stdlib
} // namespace core
} // namespace ikizama
