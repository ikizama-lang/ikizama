IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(testing STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# The reports of the tests of the scripts (T44f), shared by the runners `ikizama-dev test` and `ikizama-gui test` (U12).
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/testing/testreport.h
    src/testreport.cpp
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::embed
    ikizama::driver
)
