IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(ikizamadev OUT ikizama-dev)
if (NOT ${TARGET_DECLARED})
    return()
endif()

target_sources(${TARGET_NAME} PRIVATE
    main.cpp
    test.cpp
    test.h
    format.cpp
    format.h
    query.cpp
    query.h
    debug.cpp
    debug.h
    # T54: `ikizama-dev compile|lsp|dap|project|mcp`, the commands of the other tools (the one executable of the VS Code extension).
    ../ikizamac/ikizamac.cpp
    ../ikizamac/fix.cpp
    ../ikizama-lsp/languageserver.cpp
    ../ikizama-dap/debugadapter.cpp
    ../ikizama-build/projectcommand.cpp
    ../ikizama-mcp/mcpserver.cpp
)
target_include_directories(${TARGET_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
find_package(Threads REQUIRED)

target_link_libraries(${TARGET_NAME} PRIVATE
    ikizama::common
    ikizama::compiler
    ikizama::vm
    ikizama::driver
    ikizama::embed
    ikizama::lsp
    ikizama::dap
    ikizama::testing
    ikizama::project
    ikizama::query
    ikizama::probe
    ikizama::mcp
    Threads::Threads
)

set_target_properties(${TARGET_NAME} PROPERTIES WIN32_EXECUTABLE OFF)
install(TARGETS ${TARGET_NAME} RUNTIME DESTINATION bin COMPONENT tools)
