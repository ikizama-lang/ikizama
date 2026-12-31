IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(dap STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# The debug adapter (T53), without its input and output: the executable ikizama-dap and the tests use it.
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/dap/session.h
    src/session.cpp
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
find_package(Threads REQUIRED)
target_link_libraries(${TARGET_NAME} PUBLIC
    Threads::Threads
    ikizama::common
    ikizama::embed
    ikizama::driver
    ikizama::project
)
