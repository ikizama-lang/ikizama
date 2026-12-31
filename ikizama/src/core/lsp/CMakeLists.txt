IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(lsp STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# The language server (T51), without its input and output: the executable ikizama-lsp and the tests use it.
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/core/lsp/protocol.h
    include/ikizama/core/lsp/server.h
    src/designer.cpp
    src/designer.h
    src/protocol.cpp
    src/server.cpp
    src/serverimpl.h
    src/documents.cpp
    src/completion.cpp
    src/navigation.cpp
    src/refactoring.cpp
    src/tools.cpp
    src/textedits.cpp
    src/textedits.h
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::stdlib
    ikizama::compiler
    ikizama::driver
    ikizama::project
)
