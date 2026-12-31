IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(embed STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# The embedding API (T45): the header ikizama/embed.h, over the compiler, the VM and the standard library.
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/embed.h
    include/ikizama/debugger.h
    src/embed.cpp
    src/debugger.cpp
    src/debuggerimpl.h
    src/debuggerstops.cpp
    src/debuggervalues.cpp
    src/debuggerevaluation.cpp
    src/reload.cpp
    src/tests.cpp
    src/internal.h
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::stdlib
    ikizama::compiler
    ikizama::vm
)
