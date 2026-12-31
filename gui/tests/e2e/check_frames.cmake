# U37: the member `frames` of a .cpuprofile (docs/tools.md): the frames in columns, a slow one with its work and its calls.
file(READ "${FILE}" text)
string(JSON budget GET "${text}" ikizama frames budget)
string(JSON frames LENGTH "${text}" ikizama frames time)
string(JSON costs LENGTH "${text}" ikizama frames vm)
string(JSON slow LENGTH "${text}" ikizama frames slow)

if (NOT budget EQUAL 16666 OR frames LESS 2 OR NOT frames EQUAL costs OR slow LESS 1)
    message(FATAL_ERROR "wrong frames in ${FILE}: budget ${budget}, ${frames} frames, ${costs} costs, ${slow} slow")
endif()

set(found FALSE)
math(EXPR last "${slow} - 1")

foreach (index RANGE ${last})
    string(JSON works LENGTH "${text}" ikizama frames slow ${index} work)
    string(JSON calls LENGTH "${text}" ikizama frames slow ${index} calls)

    if (works GREATER 0 AND calls GREATER 0)
        string(JSON name GET "${text}" ikizama frames slow ${index} work 0 name)

        if (name STREQUAL "Text.text")
            set(found TRUE)
        endif()
    endif()
endforeach()

if (NOT found)
    message(FATAL_ERROR "no slow frame of the binding Text.text in ${FILE}")
endif()
