#pragma once

#include <ikizama/core/common/char.h>

#include <unicode/unistr.h>
#include <unicode/msgfmt.h>

#include <magic_enum/magic_enum.hpp>

#include <vector>
#include <iostream>

namespace ikizama {
namespace core {
namespace common {

typedef icu::UnicodeString UnicodeString;
typedef icu::Formattable UnicodeFormattable;
typedef std::string RawString;

UnicodeString stringFormat(const UnicodeString& str, const std::vector<UnicodeFormattable>& args);

template <typename T>
RawString enumToRawString(T v)
{
    return RawString(std::string(magic_enum::enum_name<T>(v)).c_str());
}

template <typename T>
UnicodeString enumToUnicodeString(T v)
{
    return UnicodeString::fromUTF8(std::string(magic_enum::enum_name<T>(v)).c_str());
}

inline std::vector<std::string> split(const std::string& str, const std::string& delimiter)
{
    std::vector<std::string> tokens;

    if (delimiter.empty()) {
        tokens.push_back(str);
        return tokens;
    }

    size_t start = 0;
    size_t end = str.find(delimiter);

    while (end != std::string::npos) {
        tokens.push_back(str.substr(start, end - start));
        start = end + delimiter.length();
        end = str.find(delimiter, start);
    }

    tokens.push_back(str.substr(start));

    return tokens;
}

} // namespace common
} // namespace core
} // namespace ikizama

std::ostream& operator<<(std::ostream& os, const ::ikizama::core::common::UnicodeString& obj);
