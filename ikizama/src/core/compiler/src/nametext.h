#pragma once

// The names in a text being typed.
#include <cstddef>
#include <string>

namespace ikizama::core::compiler {

inline bool isNameCharacter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// The length of the part of a name that ends the text (the name being typed).
inline std::size_t namePrefixLength(const std::string& text)
{
    std::size_t length = 0;

    while (length < text.size() && isNameCharacter(text[text.size() - 1 - length])) {
        ++length;
    }

    return length;
}

} // namespace ikizama::core::compiler
