IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(probe TESTS OUT probetests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T86: the debugger driven by options (`ikizama-dev run --break ...`); the command itself is tested in tests/e2e.
target_sources(${TARGET_NAME} PRIVATE
    probetests.cpp
)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::probe
)

target_compile_definitions(${TARGET_NAME} PRIVATE __IKIZAMA_TESTS)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
