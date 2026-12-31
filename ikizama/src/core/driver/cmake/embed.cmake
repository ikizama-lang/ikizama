# Writes the content of INPUT (a text file) in OUTPUT, a C++ source defining the function NAME, which returns it.
# The text is split in raw string literals of a few kilobytes (MSVC limits a literal to 16 KB), after a new line: the
# lengths are in bytes, and a cut inside a UTF-8 character would make literals that are not valid text.
file(READ "${INPUT}" content)
string(REPLACE "\r" "" content "${content}")
string(LENGTH "${content}" length)

set(pieces "")
set(offset 0)
while (offset LESS length)
    string(SUBSTRING "${content}" ${offset} 4000 piece)
    string(LENGTH "${piece}" size)
    math(EXPR end "${offset} + ${size}")
    if (end LESS length)
        string(FIND "${piece}" "\n" newline REVERSE)
        if (newline GREATER_EQUAL 0)
            math(EXPR size "${newline} + 1")
            string(SUBSTRING "${piece}" 0 ${size} piece)
        endif()
    endif()
    string(APPEND pieces "        R\"IKIZAMA(${piece})IKIZAMA\",\n")
    math(EXPR offset "${offset} + ${size}")
endwhile()

file(WRITE "${OUTPUT}.tmp"
"// Generated from ${INPUT} by embed.cmake: do not edit.
#include <string>
#include <string_view>

namespace ikizama::core::driver {

const std::string& ${NAME}()
{
    static const std::string text = [] {
        const std::string_view pieces[] = {
${pieces}        };
        std::string result;
        for (const auto piece : pieces) {
            result += piece;
        }
        return result;
    }();
    return text;
}

} // namespace ikizama::core::driver
")
configure_file("${OUTPUT}.tmp" "${OUTPUT}" COPYONLY)
file(REMOVE "${OUTPUT}.tmp")
