#pragma once

// T82: the text of the paths (path.cpp) and their patterns (pathpattern.cpp), shared by the modules `path` and `fs`.

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ikizama {
namespace core {
namespace stdlib {
namespace support {

// The root of a path written with `/`, "" for a relative one.
std::string pathRoot(std::string_view path);
// The elements after the root, without the empty ones.
std::vector<std::string_view> pathElements(std::string_view path);
std::string joinPaths(std::string_view base, std::string_view path);
std::string normalizePath(std::string_view path);

// Whether an element of a pattern matches by its text alone (no `*`, `?`, `[`).
bool isPlainElement(std::string_view element);

// The elements of a pattern (`src/**/*.iki`): `*` any characters of an element, `?` one character, `[a-z]` and `[!abc]`
// one of a set, `**` alone any number of elements (at least one at the end of the pattern). It is matched an element at a
// time, so that a walk of the folders enters only the ones where something can match: the states are the elements of the
// pattern that can come next, sorted; one equal to size() is a match.
class PathPattern
{
public:
    using States = std::vector<std::size_t>;

    // `.` elements are left out; E0505 in the name of the function for a `[` never closed or a range the wrong way round.
    PathPattern(const std::string& function, const std::vector<std::string_view>& elements);

    [[nodiscard]] States start() const;
    [[nodiscard]] States next(const States& states, std::string_view name) const;
    [[nodiscard]] bool matched(const States& states) const;
    // Whether something inside can still match.
    [[nodiscard]] bool goesOn(const States& states) const;

private:
    struct Token
    {
        enum class Kind {
            Character,
            Any,
            Many,
            Set
        };
        Kind kind = Kind::Character;
        char32_t character = 0;
        bool negated = false;
        std::vector<std::pair<char32_t, char32_t>> ranges;
    };
    struct Element
    {
        // `**`.
        bool anyDepth = false;
        std::string text;
        std::vector<Token> tokens;
    };

    void add(States& states, std::size_t state) const;
    [[nodiscard]] static bool matches(const std::vector<Token>& tokens, std::u32string_view name);

    std::vector<Element> m_elements;
};

} // namespace support
} // namespace stdlib
} // namespace core
} // namespace ikizama
