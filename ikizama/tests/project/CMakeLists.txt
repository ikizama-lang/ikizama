IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(project TESTS OUT projecttests)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T77: the project files and the incremental builds (the tool is tested in tests/e2e).
target_sources(${TARGET_NAME} PRIVATE
    projecttests.cpp
    dependencytests.cpp
)
# T77b: the versions and the archives are internal to the library; the archives are read again by CMake.
target_include_directories(${TARGET_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/src/project/src)
target_compile_definitions(${TARGET_NAME} PRIVATE "IKIZAMA_CMAKE_COMMAND=\"${CMAKE_COMMAND}\"")

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::dep::gtest
    ikizama::dep::gtest_main
    ikizama::project
)

add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
