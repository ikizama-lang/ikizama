# T80: the declarations of the native modules of an application that embeds Ikizama, generated at build time.
#
# The tools (ikizamac, ikizama-dev, ikizama-lsp, the VS Code extension) know only the standard library: to compile,
# check and complete the scripts of an application they read a JSON file with the signatures of its modules
# (docs/embedding.md, "Declarations of the native modules"). ikizama_natives() writes that file from the function that the
# application already has to fill its registry, with no change to its code:
#
#     find_package(ikizama CONFIG REQUIRED)       # or this project, add_subdirectory()
#     add_library(game-natives STATIC natives.cpp)  # void addGameModules(ikizama::embed::NativeRegistry&)
#     target_link_libraries(game-natives PUBLIC ikizama::embed)
#     ikizama_natives(game
#         FUNCTION addGameModules
#         HEADER natives.h
#         LIBRARIES game-natives
#         TARGET game                            # building the game writes the declarations too
#         INSTALL_DESTINATION ${CMAKE_INSTALL_DATADIR}/ikizama/natives)
#
# ikizama_natives(<name>
#     FUNCTION <function>          the C++ function that adds the modules to a registry: called as `<function>(registry)`
#                                  with an ikizama::embed::NativeRegistry& (what it returns is ignored); a qualified
#                                  name (`game::addModules`) needs its HEADER
#     [HEADER <file>...]           where the function is declared (relative to the current source directory); without
#                                  it the function is declared as `void <function>(ikizama::embed::NativeRegistry&);`
#     [SOURCES <file>...]          sources compiled into the generator (the function and what it needs), when they are
#                                  not in a library
#     [LIBRARIES <target>...]      libraries linked to the generator (the one with the function)
#     [MODULES <module>...]        the modules written (default: every module the function adds, except the ones of
#                                  the standard library)
#     [OUTPUT <file>]              default: <current binary directory>/<name>.natives.json
#     [TARGET <target>...]         targets that depend on the declarations (built with them)
#     [INSTALL_DESTINATION <dir>]  install the file there with `cmake --install`; `${CMAKE_INSTALL_DATADIR}/ikizama/natives`
#                                  is where the tools of the same installation prefix find it by themselves)
#
# It makes the executable <name>-natives-generator, which runs at build time (through CMAKE_CROSSCOMPILING_EMULATOR when
# cross-compiling), and the target <name>-natives, built by `all`. The path of the file is in the property
# IKIZAMA_NATIVES_FILE of <name>-natives.

set(_IKIZAMA_NATIVES_TEMPLATE ${CMAKE_CURRENT_LIST_DIR}/natives-main.cpp.in)

function(ikizama_natives NAME)
    cmake_parse_arguments(ARG "" "FUNCTION;OUTPUT;INSTALL_DESTINATION" "HEADER;SOURCES;LIBRARIES;MODULES;TARGET"
        ${ARGN})
    if (ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "ikizama_natives(${NAME}): unknown arguments ${ARG_UNPARSED_ARGUMENTS}")
    endif()
    if (NOT ARG_FUNCTION)
        message(FATAL_ERROR "ikizama_natives(${NAME}): FUNCTION is required (the function that fills the registry)")
    endif()
    if (NOT ARG_OUTPUT)
        set(ARG_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${NAME}.natives.json)
    endif()
    cmake_path(ABSOLUTE_PATH ARG_OUTPUT BASE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

    set(IKIZAMA_NATIVES_INCLUDES "")
    foreach (header ${ARG_HEADER})
        cmake_path(ABSOLUTE_PATH header BASE_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        string(APPEND IKIZAMA_NATIVES_INCLUDES "#include \"${header}\"\n")
    endforeach()
    if (ARG_HEADER)
        set(IKIZAMA_NATIVES_DECLARATION "")
    else()
        set(IKIZAMA_NATIVES_DECLARATION "void ${ARG_FUNCTION}(ikizama::embed::NativeRegistry& registry);")
    endif()
    set(IKIZAMA_NATIVES_FUNCTION ${ARG_FUNCTION})
    set(IKIZAMA_NATIVES_MODULES "")
    foreach (module ${ARG_MODULES})
        string(APPEND IKIZAMA_NATIVES_MODULES "\"${module}\", ")
    endforeach()

    set(generated ${CMAKE_CURRENT_BINARY_DIR}/${NAME}-natives-generator.cpp)
    configure_file(${_IKIZAMA_NATIVES_TEMPLATE} ${generated} @ONLY)
    add_executable(${NAME}-natives-generator ${generated} ${ARG_SOURCES})
    target_link_libraries(${NAME}-natives-generator PRIVATE ikizama::embed ${ARG_LIBRARIES})
    target_compile_features(${NAME}-natives-generator PRIVATE cxx_std_20)

    add_custom_command(
        OUTPUT ${ARG_OUTPUT}
        COMMAND ${NAME}-natives-generator ${ARG_OUTPUT}
        DEPENDS ${NAME}-natives-generator
        COMMENT "Writing the declarations of the native modules ${NAME}"
        VERBATIM
    )
    add_custom_target(${NAME}-natives ALL DEPENDS ${ARG_OUTPUT})
    set_target_properties(${NAME}-natives PROPERTIES IKIZAMA_NATIVES_FILE ${ARG_OUTPUT})
    foreach (target ${ARG_TARGET})
        add_dependencies(${target} ${NAME}-natives)
    endforeach()
    if (ARG_INSTALL_DESTINATION)
        install(FILES ${ARG_OUTPUT} DESTINATION ${ARG_INSTALL_DESTINATION})
    endif()
endfunction()
