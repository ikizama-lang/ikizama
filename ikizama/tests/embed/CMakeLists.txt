IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(embed TESTS OUT embedtests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T45: the embedding API (ikizama/embed.h), used as an application would.
target_sources(${TARGET_NAME} PRIVATE
    embedtests.cpp
    debuggertests.cpp
    reloadtests.cpp
    hostreferencetests.cpp
    nativedeclarationstests.cpp
    permissiontests.cpp
    systemlibrarytests.cpp
    testrunnertests.cpp
    deterministictests.cpp
    profiletests.cpp
    memoryprofiletests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::embed
    # U32: the module of items of the tests of the components.
    ikizama::tests::global
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    __IKIZAMA_TESTS
    # T53b: every program reloaded with itself.
    IKIZAMA_PROGRAMS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../programs"
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
