IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(global STATIC TESTS)

if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/tests/global/componentsmodule.h
    include/ikizama/tests/global/printer.h
    include/ikizama/tests/global/runner.h
    src/componentsmodule.cpp
    src/printer.cpp
    src/runner.cpp
)

target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::common
    ikizama::compiler
    ikizama::stdlib
    ikizama::vm
    ikizama::driver
)

target_include_directories(${TARGET_NAME} PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include)
target_compile_definitions(${TARGET_NAME} PRIVATE __IKIZAMA_TESTS)
