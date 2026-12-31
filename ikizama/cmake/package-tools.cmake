# T59: the archive of the tools of Ikizama for one platform (ikizamac, ikizama, ikizama-dev, ikizama-build, ikizama-lsp,
# ikizama-dap, ikizama-mcp), from a Release build:
#
#   cmake -DBUILD=<build directory> -DPLATFORM=<platform> [-DCONFIG=Release] [-DLIBRARIES=<file>;...] [-DLICENSES=<file>;...]
#         [-DOUTPUT=<directory>] -P ikizama/cmake/package-tools.cmake
#
# writes ikizama-<version>-<platform>.tar.gz (.zip for Windows) into OUTPUT (default: the current directory), with a folder of
# the same name: bin/ (stripped), share/ikizama/licenses/, README.md, CHANGELOG.md. LIBRARIES: the shared libraries that the tools need next to
# them (the ICU DLLs of Windows). LICENSES: the `copyright` files of the vcpkg ports linked into the tools, kept as
# <port>.txt (the name of their directory). They are where `ikizama-build package` looks for them: they go with every
# program that has the VM in it.

cmake_minimum_required(VERSION 3.21)

if (NOT BUILD OR NOT PLATFORM)
    message(FATAL_ERROR "usage: cmake -DBUILD=<build directory> -DPLATFORM=<platform> -P package-tools.cmake")
endif()
if (NOT CONFIG)
    set(CONFIG Release)
endif()
if (NOT OUTPUT)
    set(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}")
endif()
get_filename_component(BUILD "${BUILD}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
get_filename_component(OUTPUT "${OUTPUT}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
get_filename_component(ikizama "${CMAKE_CURRENT_LIST_DIR}" DIRECTORY)
get_filename_component(repository "${ikizama}" DIRECTORY)

file(STRINGS "${ikizama}/CMakeLists.txt" project REGEX "^project\\(ikizama VERSION [0-9.]+")
string(REGEX REPLACE "^project\\(ikizama VERSION ([0-9.]+).*" "\\1" version "${project}")
if (NOT version MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "no version in ${ikizama}/CMakeLists.txt")
endif()

set(name "ikizama-${version}-${PLATFORM}")
set(stage "${OUTPUT}/.stage-${PLATFORM}")
set(folder "${stage}/${name}")
file(REMOVE_RECURSE "${stage}")
set(licenses "${folder}/share/ikizama/licenses")
file(MAKE_DIRECTORY "${licenses}")

execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BUILD}" --config "${CONFIG}" --component tools --strip --prefix "${folder}"
    COMMAND_ERROR_IS_FATAL ANY
    OUTPUT_QUIET
)

foreach (tool ikizama ikizamac ikizama-dev ikizama-build ikizama-lsp ikizama-dap ikizama-mcp)
    if (NOT EXISTS "${folder}/bin/${tool}" AND NOT EXISTS "${folder}/bin/${tool}.exe")
        message(FATAL_ERROR "the build has not installed ${tool}")
    endif()
endforeach()

foreach (library ${LIBRARIES})
    file(COPY "${library}" DESTINATION "${folder}/bin")
endforeach()

foreach (license ${LICENSES})
    get_filename_component(port "${license}" DIRECTORY)
    get_filename_component(port "${port}" NAME)
    configure_file("${license}" "${licenses}/${port}.txt" COPYONLY)
endforeach()

file(COPY "${repository}/LICENSE" "${repository}/NOTICE" DESTINATION "${licenses}/ikizama")
file(COPY "${ikizama}/CHANGELOG.md" DESTINATION "${folder}")
file(WRITE "${folder}/README.md" "# Ikizama ${version}

The tools of the language Ikizama for ${PLATFORM}. Add the folder `bin` to the `PATH`, then:

    ikizama-dev --version
    ikizama-dev run hello.iki

- `ikizama-dev`: runs, tests, formats and asks about the programs
- `ikizamac`, `ikizama`: the compiler and the virtual machine
- `ikizama-build`: projects and packages
- `ikizama-lsp`, `ikizama-dap`, `ikizama-mcp`: for the editors and the AI assistants

The documentation, from the first program on: https://github.com/ikizama-lang/ikizama/blob/main/ikizama/docs/getting-started.md

The licenses, of Ikizama and of the libraries in it, are in `share/ikizama/licenses`.
")

if (PLATFORM MATCHES "^win")
    set(archive "${OUTPUT}/${name}.zip")
    set(options cf "${archive}" --format=zip)
else()
    set(archive "${OUTPUT}/${name}.tar.gz")
    set(options czf "${archive}" --format=gnutar)
endif()
file(REMOVE "${archive}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E tar ${options} "${name}"
    WORKING_DIRECTORY "${stage}" COMMAND_ERROR_IS_FATAL ANY)
file(REMOVE_RECURSE "${stage}")
file(SIZE "${archive}" size)
math(EXPR megabytes "${size} / 1000000")
message(STATUS "written ${archive} (${megabytes} MB)")
