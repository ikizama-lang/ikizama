IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(query STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T67: the questions about a program (`ikizama-dev query`), without input and output: the type of an expression, where a
# name is declared and used, the declarations of a module.
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/query/query.h
    src/answers.h
    src/answers.cpp
    src/outline.h
    src/outline.cpp
    src/query.cpp
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::stdlib
    ikizama::compiler
    ikizama::driver
    ikizama::project
)
