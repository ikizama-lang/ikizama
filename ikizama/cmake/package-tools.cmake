# T59: the archive of Ikizama for one platform, from a Release build: the tools of the language (ikizamac, ikizama, ikizama-dev,
# ikizama-build, ikizama-lsp, ikizama-dap, ikizama-mcp) and, when the build has the GUI (IKIZAMA_BUILD_GUI), ikizama-gui:
#
#   cmake -DBUILD=<build directory> -DPLATFORM=<platform> -DPORTS=<vcpkg_installed>/<triplet>/share [-DCONFIG=Release]
#         [-DLIBRARIES=<file>;...] [-DOUTPUT=<directory>] -P ikizama/cmake/package-tools.cmake
#
# writes ikizama-<version>-<platform>.tar.gz (.zip for Windows) into OUTPUT (default: the current directory), with a folder of
# the same name:
#   bin/                          the executables, stripped, and the shared libraries next to them (LIBRARIES: the DLLs of Windows)
#   lib/ikizama/                  the controls of the GUI, for the compiler
#   share/ikizama/natives/        the declarations of the module ui, for the compiler
#   share/ikizama/licenses/       Ikizama and the libraries of the VM: where `ikizama-build package` looks for the licenses that
#                                 go with every program that has the VM in it
#   share/ikizama/licenses-gui/   what ikizama-gui has more
#   doc/                          the documents and the examples (tools/packagedocs.py, which needs Python)
#   README.md, CHANGELOG.md, LICENSE, NOTICE
# The licenses of the ports of vcpkg are their files `copyright`, in PORTS; each is written as <port>.txt.

cmake_minimum_required(VERSION 3.21)

if (NOT BUILD OR NOT PLATFORM OR NOT PORTS)
    message(FATAL_ERROR
        "usage: cmake -DBUILD=<build directory> -DPLATFORM=<platform> -DPORTS=<directory> -P package-tools.cmake")
endif()
if (NOT CONFIG)
    set(CONFIG Release)
endif()
if (NOT OUTPUT)
    set(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}")
endif()
get_filename_component(BUILD "${BUILD}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
get_filename_component(PORTS "${PORTS}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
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

set(gui FALSE)
if (EXISTS "${folder}/bin/ikizama-gui" OR EXISTS "${folder}/bin/ikizama-gui.exe")
    set(gui TRUE)
endif()

# licenses(<folder> <port>...)
function(licenses destination)
    foreach (port ${ARGN})
        if (NOT EXISTS "${PORTS}/${port}/copyright")
            message(FATAL_ERROR "no license of ${port} in ${PORTS}")
        endif()
        configure_file("${PORTS}/${port}/copyright" "${destination}/${port}.txt" COPYONLY)
    endforeach()
endfunction()

licenses("${licenses}" icu magic-enum)
if (gui)
    licenses("${folder}/share/ikizama/licenses-gui"
        sdl3 sdl3-image libpng zlib libjpeg-turbo libwebp freetype harfbuzz lunasvg plutovg)
endif()

file(COPY "${repository}/LICENSE" "${repository}/NOTICE" DESTINATION "${licenses}/ikizama")
file(COPY "${ikizama}/CHANGELOG.md" "${repository}/LICENSE" "${repository}/NOTICE" DESTINATION "${folder}")

find_program(PYTHON NAMES python3 python REQUIRED)
execute_process(COMMAND "${PYTHON}" "${repository}/tools/packagedocs.py" "${folder}/doc" COMMAND_ERROR_IS_FATAL ANY)

set(gui_tool "")
set(gui_documents "")
if (gui)
    set(gui_tool "- `ikizama-gui`: runs, tests and previews the applications with windows
")
    set(gui_documents "- [the GUI](doc/gui/docs/guide.md), and [its examples](doc/gui/examples):
  `ikizama-gui doc/gui/examples/gallery.ikui` shows all the controls
")
endif()
file(WRITE "${folder}/README.md" "# Ikizama ${version}

The language Ikizama for ${PLATFORM}. Add the folder `bin` to the `PATH`, then:

    ikizama-dev --version
    ikizama-dev run doc/ikizama/examples/hello.iki

- `ikizama-dev`: runs, tests, formats and asks about the programs
- `ikizamac`, `ikizama`: the compiler and the virtual machine
- `ikizama-build`: projects and packages
${gui_tool}- `ikizama-lsp`, `ikizama-dap`, `ikizama-mcp`: for the editors and the AI assistants

To read, here in `doc` or on https://github.com/ikizama-lang/ikizama:

- [getting started](doc/ikizama/docs/getting-started.md), from the first program on
- [the guide](doc/ikizama/docs/guide.md) and [the examples](doc/ikizama/examples) of the language
${gui_documents}
The extension of VS Code is in the same release: `code --install-extension` with the `.vsix` file of this platform.

Ikizama has the Apache License 2.0 ([LICENSE](LICENSE)); the licenses of the libraries inside the executables are in
`share/ikizama`.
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
