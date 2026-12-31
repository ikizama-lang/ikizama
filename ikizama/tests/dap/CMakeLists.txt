IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(dap TESTS OUT daptests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T53: the debug adapter. sessiontests.cpp replays the sessions of sessions/ (the requests of a client, the expected
# messages of the adapter; IKIZAMA_BLESS=1 rewrites them) on the programs of workspace/.
target_sources(${TARGET_NAME} PRIVATE
    sessiontests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::dap
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    __IKIZAMA_TESTS
    IKIZAMA_DAP_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    IKIZAMA_DAP_LIBRARIES_DIR="${CMAKE_CURRENT_BINARY_DIR}/libraries"
    IKIZAMA_DAP_WORK_DIR="${CMAKE_CURRENT_BINARY_DIR}/work"
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
