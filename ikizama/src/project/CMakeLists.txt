IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(project STATIC)

if (NOT ${TARGET_DECLARED})
    return()
endif()

# T77: the projects (docs/projects.md): the evaluation of a project file and the incremental build of its targets, used
# by `ikizama-build` and `ikizama-dev project`.
target_sources(${TARGET_NAME} PRIVATE
    include/ikizama/project/project.h
    include/ikizama/project/builder.h
    include/ikizama/project/package.h
    include/ikizama/project/sources.h
    include/ikizama/project/sourceproject.h
    src/buildmodule.h
    src/buildmodule.cpp
    src/project.cpp
    src/builder.cpp
    src/sources.cpp
    src/sourceproject.cpp
    src/versions.h
    src/versions.cpp
    src/dependencies.h
    src/dependencies.cpp
    src/archive.h
    src/archive.cpp
    src/dlls.h
    src/dlls.cpp
    src/package.cpp
)

target_include_directories(${TARGET_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(${TARGET_NAME} PUBLIC
    ikizama::common
    ikizama::stdlib
    ikizama::compiler
    ikizama::driver
    ikizama::embed
    ikizama::testing
)

# T77b: a package holds the whole VM, tens of megabytes to compress: too slow without optimizations.
if (NOT MSVC)
    set_source_files_properties(src/archive.cpp PROPERTIES COMPILE_OPTIONS "-O2")
endif()
