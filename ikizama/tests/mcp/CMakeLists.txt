IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(mcp TESTS OUT mcptests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T87: the server of the tools for the assistants. sessiontests.cpp replays the sessions of sessions/ (the requests of a
# client, the expected answers; IKIZAMA_BLESS=1 rewrites them) on a copy of workspace/, with the real `ikizama-dev`.
target_sources(${TARGET_NAME} PRIVATE
    sessiontests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::mcp
)
add_dependencies(${TARGET_NAME} ikizamadev)

target_compile_definitions(${TARGET_NAME} PRIVATE
    __IKIZAMA_TESTS
    IKIZAMA_MCP_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    IKIZAMA_MCP_WORK_DIR="${CMAKE_CURRENT_BINARY_DIR}/work"
    IKIZAMA_MCP_TOOL="$<TARGET_FILE:ikizamadev>"
    IKIZAMA_DOCS_DIR="${PROJECT_SOURCE_DIR}/docs"
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
