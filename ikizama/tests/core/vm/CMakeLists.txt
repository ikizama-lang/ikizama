IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(vm TESTS OUT vmtests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    vmtests.cpp
    bytecoderobustnesstests.cpp
    hostclasstests.cpp
    hostpropertytests.cpp
    resourcetests.cpp
    hostgenerictests.cpp
    hostsubclasstests.cpp
    librarytests.cpp
    operatortests.cpp
    debughookstests.cpp
    gctests.cpp
    limitstests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::tests::global
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    __IKIZAMA_TESTS
    IKIZAMA_TEST_LIBRARIES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/libraries"
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
