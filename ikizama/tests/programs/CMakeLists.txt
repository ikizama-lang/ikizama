IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(programs TESTS OUT programtests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    programtests.cpp
    guidetests.cpp
    errorcatalogtests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::tests::global
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    __IKIZAMA_TESTS
    IKIZAMA_TEST_PROGRAMS_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    IKIZAMA_DOCS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../docs"
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
