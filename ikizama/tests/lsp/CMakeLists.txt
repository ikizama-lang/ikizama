IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(lsp TESTS OUT lsptests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T51: the language server. sessiontests.cpp replays the sessions of sessions/ (the messages of a client, the expected
# messages of the server; IKIZAMA_BLESS=1 rewrites them) on the files of workspace/.
target_sources(${TARGET_NAME} PRIVATE
    protocoltests.cpp
    sessiontests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::tests::global
    ikizama::lsp
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    __IKIZAMA_TESTS
    IKIZAMA_LSP_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
