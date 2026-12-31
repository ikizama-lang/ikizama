# U30: the declarations of the native modules of an application of the GUI in C++ (gui/docs/embedding.md), generated at
# build time, as ikizama_natives() of the language does (ikizama/cmake/IkizamaNatives.cmake) for an application that
# embeds only the language. The function of the application adds its modules to the natives of the GUI (the standard
# library and ui are there already), so that its classes of items extend those of ui:
#
#     find_package(ikizama CONFIG REQUIRED COMPONENTS gui)   # or the repository, add_subdirectory()
#     add_library(app-natives STATIC natives.cpp)          # void addAppModules(ikizama::gui::Natives&)
#     target_link_libraries(app-natives PUBLIC ikizama::gui)
#     ikizama_gui_natives(app
#         FUNCTION addAppModules
#         HEADER natives.h
#         LIBRARIES app-natives
#         TARGET app)
#
# ikizama_gui_natives(<name>
#     FUNCTION <function>          called as `<function>(natives)` with an ikizama::gui::Natives& (what it returns is
#                                  ignored); a qualified name needs its HEADER
#     [HEADER <file>...]           where the function is declared; without it:
#                                  `void <function>(ikizama::gui::Natives&);`
#     [SOURCES <file>...]          sources compiled into the generator
#     [LIBRARIES <target>...]      libraries linked to the generator
#     [MODULES <module>...]        the modules written (default: every module the function adds); ui is always written
#                                  too, before them: the file is enough for the tools
#     [OUTPUT <file>]              default: <current binary directory>/<name>.natives.json
#     [TARGET <target>...]         targets that depend on the declarations
#     [INSTALL_DESTINATION <dir>]  installed there by `cmake --install` (`${CMAKE_INSTALL_DATADIR}/ikizama/natives`: where
#                                  the tools of the same installation find it)
#
# It makes the executable <name>-natives-generator and the target <name>-natives (built by `all`), whose property
# IKIZAMA_NATIVES_FILE is the path of the file.

set(_IKIZAMA_GUI_NATIVES_TEMPLATE ${CMAKE_CURRENT_LIST_DIR}/natives-gui-main.cpp.in)

function(ikizama_gui_natives NAME)
    cmake_parse_arguments(ARG "" "FUNCTION;OUTPUT;INSTALL_DESTINATION" "HEADER;SOURCES;LIBRARIES;MODULES;TARGET"
        ${ARGN})
    if (ARG_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "ikizama_gui_natives(${NAME}): unknown arguments ${ARG_UNPARSED_ARGUMENTS}")
    endif()
    if (NOT ARG_FUNCTION)
        message(FATAL_ERROR "ikizama_gui_natives(${NAME}): FUNCTION is required (the function that adds the modules)")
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
        set(IKIZAMA_NATIVES_DECLARATION "void ${ARG_FUNCTION}(ikizama::gui::Natives& natives);")
    endif()
    set(IKIZAMA_NATIVES_FUNCTION ${ARG_FUNCTION})
    set(IKIZAMA_NATIVES_MODULES "")
    foreach (module ${ARG_MODULES})
        string(APPEND IKIZAMA_NATIVES_MODULES "\"${module}\", ")
    endforeach()

    set(generated ${CMAKE_CURRENT_BINARY_DIR}/${NAME}-natives-generator.cpp)
    configure_file(${_IKIZAMA_GUI_NATIVES_TEMPLATE} ${generated} @ONLY)
    add_executable(${NAME}-natives-generator ${generated} ${ARG_SOURCES})
    target_link_libraries(${NAME}-natives-generator PRIVATE ikizama::gui ${ARG_LIBRARIES})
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
