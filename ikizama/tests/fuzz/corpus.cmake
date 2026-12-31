# The seed corpus of the fuzzers (target ikizama-fuzz-corpus, CTest fuzz_corpus): CORPUS/compiler holds the programs of
# tests/programs and examples (one file each, the path flattened into the name), CORPUS/bytecode their .ikb files
# (compiled with IKIZAMAC; the programs that do not compile give none), CORPUS/library a text for each part of
# library.iki, CORPUS/project the project files of tests/e2e, CORPUS/messages the sessions of the servers of the tools.
cmake_minimum_required(VERSION 3.21)

foreach (_VARIABLE IKIZAMAC SOURCE_DIR CORPUS)
    if (NOT ${_VARIABLE})
        message(FATAL_ERROR "${_VARIABLE} is not set")
    endif()
endforeach()

file(REMOVE_RECURSE "${CORPUS}")
file(MAKE_DIRECTORY "${CORPUS}/compiler" "${CORPUS}/bytecode" "${CORPUS}/library" "${CORPUS}/project"
     "${CORPUS}/messages")
file(GLOB_RECURSE _PROGRAMS RELATIVE "${SOURCE_DIR}" "${SOURCE_DIR}/tests/programs/*.iki" "${SOURCE_DIR}/examples/*.iki")
# U17: the files of components, with the byte that makes the fuzzer read them as such.
file(GLOB_RECURSE _COMPONENTS RELATIVE "${SOURCE_DIR}" "${SOURCE_DIR}/tests/programs/*.ikui")
string(ASCII 4 _COMPONENT_FLAG)
foreach (_PROGRAM IN LISTS _COMPONENTS)
    string(REGEX REPLACE "[/\\\\]" "_" _NAME "${_PROGRAM}")
    file(READ "${SOURCE_DIR}/${_PROGRAM}" _TEXT)
    file(WRITE "${CORPUS}/compiler/${_NAME}" "${_COMPONENT_FLAG}${_TEXT}")
endforeach()
set(_COUNT 0)
foreach (_PROGRAM IN LISTS _PROGRAMS)
    string(REGEX REPLACE "[/\\\\]" "_" _NAME "${_PROGRAM}")
    file(COPY_FILE "${SOURCE_DIR}/${_PROGRAM}" "${CORPUS}/compiler/${_NAME}")
    string(REGEX REPLACE "\\.iki$" ".ikb" _BYTECODE "${CORPUS}/bytecode/${_NAME}")
    execute_process(COMMAND "${IKIZAMAC}" "${SOURCE_DIR}/${_PROGRAM}" -o "${_BYTECODE}" OUTPUT_QUIET ERROR_QUIET)
    math(EXPR _COUNT "${_COUNT} + 1")
endforeach()
file(GLOB _COMPILED "${CORPUS}/bytecode/*.ikb")
list(LENGTH _COMPILED _COMPILED_COUNT)
message(STATUS "${_COUNT} programs, ${_COMPILED_COUNT} compiled")

# T91: the part of library.iki, then the text: its first line is the pattern of the parts that have one.
set(_TEXTS
    [[0{"name": "Ada", "tags": ["a", "\u00e9\ud83d\ude00"], "n": [1, -2.5e-3, 9223372036854775807, true, null], "o": {}}]]
    "1(?<word>\\w+)|\\d{2,}?\nab 12 è😀\nx"
    "1^(a|b*)+?[^c-e]\nabba"
    "2dd/MM/yyyy\n2026-11-27"
    "2EEEE d MMMM yyyy HH:mm:ss.SSS zzz\n2026-11-27T14:30:00.123+01:00"
    "2h\n-1d 2h 5m 90s 7ms"
    "3aGVsbG8_d29ybGQ="
    "3NBSWY3DPEB3W64TMMQ======"
    "3deadBEEF"
    "3a%20b%C3%A8+c"
    "3urn:uuid:f81d4fae-7dec-11d0-a765-00a0c91e6bf6"
    "4, \na, b, 👨‍👩‍👧, è"
    "4x\n-9223372036854775808"
    "4x\n1.7976931348623157e308"
    "5src/**/*.{iki,ikui}\n/a/./b/../c//d.iki"
    "6--verbose\n--output=a.txt\n-n\n3\n-i\nx\n--\nfile"
    "7{0:>8.2} {{}} {0}\nabc")
set(_COUNT 0)
foreach (_TEXT IN LISTS _TEXTS)
    math(EXPR _COUNT "${_COUNT} + 1")
    file(WRITE "${CORPUS}/library/${_COUNT}" "${_TEXT}")
endforeach()

file(GLOB_RECURSE _PROJECTS RELATIVE "${SOURCE_DIR}/tests/e2e/projects" "${SOURCE_DIR}/tests/e2e/projects/project.iki")
foreach (_PROJECT IN LISTS _PROJECTS)
    string(REGEX REPLACE "[/\\\\]" "_" _NAME "${_PROJECT}")
    file(COPY_FILE "${SOURCE_DIR}/tests/e2e/projects/${_PROJECT}" "${CORPUS}/project/${_NAME}")
endforeach()

foreach (_SERVER lsp dap mcp)
    file(GLOB _SESSIONS "${SOURCE_DIR}/tests/${_SERVER}/sessions/*.session")
    foreach (_SESSION IN LISTS _SESSIONS)
        get_filename_component(_NAME "${_SESSION}" NAME_WE)
        file(READ "${_SESSION}" _TEXT)
        file(WRITE "${CORPUS}/messages/${_SERVER}_${_NAME}" "${_SERVER}\n${_TEXT}")
    endforeach()
endforeach()
