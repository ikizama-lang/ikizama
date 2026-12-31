IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(mcp STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T87: the server of the Model Context Protocol, without its standard input and output: `ikizama-mcp`, `ikizama-dev mcp` and
# the tests use it. The protocol alone (protocol.h) is also the one of `ikizama-gui mcp`.
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/mcp/protocol.h
    include/ikizama/mcp/server.h
    include/ikizama/mcp/toolbox.h
    src/protocol.cpp
    src/server.cpp
    src/toolbox.cpp
)

find_package(Threads REQUIRED)
target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::driver
    Threads::Threads
)
