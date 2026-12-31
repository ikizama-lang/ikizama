IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(probe STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T86: the debugger without a person in front of it (`ikizama-dev run --break ...`), without input and output: what the
# program does at the points asked for, as text or JSON.
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/probe/probe.h
    src/probe.cpp
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::compiler
    ikizama::embed
)
