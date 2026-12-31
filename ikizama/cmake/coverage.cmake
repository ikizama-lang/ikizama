# The code coverage of the language after the tests of the preset linux-clang-coverage (source-based coverage of Clang):
#
#   cmake --preset linux-clang-coverage
#   cmake --build --preset linux-clang-coverage
#   ctest --preset linux-clang-coverage            (writes the profiles into <build>/profiles)
#   cmake -P ikizama/cmake/coverage.cmake           (merges them, writes the report)
#
# Variables (-D before -P): BUILD_DIR (default out/build/linux-clang-coverage below the root of the repository).
# The profiles are merged and removed (the next run starts from nothing).
# Output in <build>/coverage: summary.txt (one line per source file, the totals at the end) and html/index.html (the
# sources with the count of every line and branch). Only the sources of ikizama/src are measured: not the tests, the
# examples or the dependencies.

cmake_minimum_required(VERSION 3.21)

get_filename_component(_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
if (NOT BUILD_DIR)
    set(BUILD_DIR "${_ROOT}/out/build/linux-clang-coverage")
endif()
get_filename_component(BUILD_DIR "${BUILD_DIR}" ABSOLUTE)
set(_PROFILES "${BUILD_DIR}/profiles")
set(_OUT "${BUILD_DIR}/coverage")

# The LLVM tools of the Clang that built the tree (Ubuntu installs them with the version as a suffix).
set(_CLANG "")
if (EXISTS "${BUILD_DIR}/CMakeCache.txt")
    file(STRINGS "${BUILD_DIR}/CMakeCache.txt" _LINE REGEX "^CMAKE_CXX_COMPILER:")
    string(REGEX REPLACE "^[^=]*=" "" _CLANG "${_LINE}")
endif()
set(_HINTS "")
set(_SUFFIXES "")
if (_CLANG)
    execute_process(COMMAND "${_CLANG}" --version OUTPUT_VARIABLE _VERSION)
    if (_VERSION MATCHES "clang version ([0-9]+)")
        set(_SUFFIXES "-${CMAKE_MATCH_1}")
        list(APPEND _HINTS "/usr/lib/llvm-${CMAKE_MATCH_1}/bin")
    endif()
    execute_process(COMMAND "${_CLANG}" -print-prog-name=llvm-profdata OUTPUT_VARIABLE _PROG
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    get_filename_component(_DIR "${_PROG}" DIRECTORY)
    if (_DIR)
        list(APPEND _HINTS "${_DIR}")
    endif()
endif()
find_program(LLVM_PROFDATA NAMES llvm-profdata${_SUFFIXES} llvm-profdata HINTS ${_HINTS})
find_program(LLVM_COV NAMES llvm-cov${_SUFFIXES} llvm-cov HINTS ${_HINTS})
if (NOT LLVM_PROFDATA OR NOT LLVM_COV)
    message(FATAL_ERROR "llvm-profdata and llvm-cov not found (the LLVM tools of the Clang of the build)")
endif()

file(GLOB _RAW "${_PROFILES}/*.profraw")
if (NOT _RAW)
    message(FATAL_ERROR "no profile in ${_PROFILES}: run `ctest --preset linux-clang-coverage` first")
endif()
file(MAKE_DIRECTORY "${_OUT}")
set(_MERGED "${_OUT}/ikizama.profdata")
# Through a response file: thousands of profiles (one per process) do not fit a command line.
list(JOIN _RAW "\n" _RAW_LINES)
file(WRITE "${_OUT}/profiles.txt" "${_RAW_LINES}\n")
execute_process(COMMAND "${LLVM_PROFDATA}" merge -sparse "--input-files=${_OUT}/profiles.txt" -o "${_MERGED}"
                RESULT_VARIABLE _RESULT)
if (NOT _RESULT EQUAL 0)
    message(FATAL_ERROR "llvm-profdata merge failed")
endif()
# The next run of the tests starts from nothing.
file(REMOVE ${_RAW} "${_OUT}/profiles.txt")

# The instrumented executables: the tests, the tools, the examples.
file(GLOB_RECURSE _CANDIDATES LIST_DIRECTORIES false "${BUILD_DIR}/ikizama/tests/*" "${BUILD_DIR}/ikizama/src/apps/*"
     "${BUILD_DIR}/ikizama/examples/*")
set(_OBJECTS "")
foreach (_FILE IN LISTS _CANDIDATES)
    get_filename_component(_NAME "${_FILE}" NAME)
    if (_NAME MATCHES "\\." OR IS_SYMLINK "${_FILE}")
        continue()
    endif()
    file(READ "${_FILE}" _MAGIC LIMIT 4 HEX)
    if (_MAGIC STREQUAL "7f454c46" OR _MAGIC STREQUAL "cffaedfe")
        if (_OBJECTS)
            list(APPEND _OBJECTS "-object")
        endif()
        list(APPEND _OBJECTS "${_FILE}")
    endif()
endforeach()
if (NOT _OBJECTS)
    message(FATAL_ERROR "no executable found in ${BUILD_DIR}")
endif()

set(_FILTER "-ignore-filename-regex=(/tests/|/examples/|/_deps/|/vcpkg_installed/|/out/)")
execute_process(COMMAND "${LLVM_COV}" report ${_OBJECTS} "-instr-profile=${_MERGED}" ${_FILTER}
                OUTPUT_FILE "${_OUT}/summary.txt" RESULT_VARIABLE _RESULT)
if (NOT _RESULT EQUAL 0)
    message(FATAL_ERROR "llvm-cov report failed")
endif()
execute_process(COMMAND "${LLVM_COV}" show ${_OBJECTS} "-instr-profile=${_MERGED}" ${_FILTER} -format=html
                        -show-branches=count -show-line-counts-or-regions "-output-dir=${_OUT}/html"
                RESULT_VARIABLE _RESULT)
if (NOT _RESULT EQUAL 0)
    message(FATAL_ERROR "llvm-cov show failed")
endif()

file(STRINGS "${_OUT}/summary.txt" _TOTAL REGEX "^TOTAL")
message(STATUS "${_TOTAL}")
message(STATUS "Report: ${_OUT}/summary.txt, ${_OUT}/html/index.html")
