IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(query TESTS OUT querytests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T67: the questions about a program. The files of cases/ hold questions and their answers (IKIZAMA_BLESS=1 rewrites
# them), on the workspaces of the tests of the language server and on files/.
target_sources(${TARGET_NAME} PRIVATE
    querytests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::tests::global
    ikizama::lsp
    ikizama::query
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    __IKIZAMA_TESTS
    IKIZAMA_QUERY_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    IKIZAMA_DOCS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../docs"
    IKIZAMA_LSP_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../lsp"
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
