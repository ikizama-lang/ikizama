IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(stdlib STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# The native standard library (T27): the signatures for the compiler, the implementations for the VM.
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/core/stdlib/stdlib.h
    src/stdlib.cpp
    src/args.cpp
    src/bytes.cpp
    src/debug.cpp
    src/encoding.cpp
    src/fs.cpp
    src/io.cpp
    src/json.cpp
    src/os.cpp
    src/path.cpp
    src/pathpattern.cpp
    src/paths.h
    src/random.h
    src/regex.cpp
    src/support.h
    src/math.cpp
    src/strings.cpp
    src/test.cpp
    src/time.cpp
    src/timevalues.h
    src/calendar.cpp
    src/timetext.cpp
    src/utf8.cpp
    src/uuid.cpp
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
)
