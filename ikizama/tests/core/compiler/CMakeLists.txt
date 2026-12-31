IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(compiler TESTS OUT compilertests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    scannertests.cpp
    scannerreservedidentifierstests.cpp
    scannerstringescapetests.cpp
    stmtvisitormock.h
    astprintertests.cpp
    exprtests.cpp
    exprutilstests.cpp
    exprvisitormock.h
    parsertests.cpp
    stmttests.cpp
    spantests.cpp
    expressionanalyzertests.cpp
    chaintests.cpp
    componenttests.cpp
    suggestionstests.cpp
    compileroptionstests.cpp
    semanticmodelsupport.h
    semanticmodeltests.cpp
    semanticmodeltypestests.cpp
    scannercommenttests.cpp
    semanticcomponenttests.cpp
    semanticmodelfuzztests.cpp
    debuginfotests.cpp
    formattertests.cpp
    designertests.cpp
    examplestests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gmock
    ikizama::dep::gtest_main
    ikizama::dep::gmock_main
    ikizama::tests::global
    ikizama::common
    ikizama::compiler
)

target_include_directories(${TARGET_NAME} PRIVATE .)
target_compile_definitions(${TARGET_NAME} PRIVATE
    __IKIZAMA_TESTS
    IKIZAMA_TEST_PROGRAMS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../programs"
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME} --gtest_filter=-*SemanticModelFuzzTests.*)
# T50: the prefixes of tests/programs compiled with the semantic model (minutes in Debug), tests of their own, one per part of
# the programs (PARTS), so that they run in parallel.
foreach (part RANGE 3)
    add_test(NAME ${TARGET_NAME}_semantic_fuzz_${part}
        COMMAND ${TARGET_NAME} --gtest_filter=*SemanticModelFuzzTests.*/${part})
    # More than the limit of the presets on a slow computer, with the sanitizers or with MSVC in Debug.
    set_tests_properties(${TARGET_NAME}_semantic_fuzz_${part} PROPERTIES TIMEOUT 1500)
endforeach()
