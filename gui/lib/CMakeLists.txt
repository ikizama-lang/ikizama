# The controls (U20, gui/docs/controls.md): the library `controls` in Ikizama (`import controls;`), compiled by ikizamac
# into controls.ikl, installed into lib/ikizama (where the tools of the language find it) and embedded in the programs
# that link ikizama::gui (module/libraries.h), so that ikizama-gui alone has it.

# The files of the library, in the order their top level runs: the theme first.
set(IKIZAMA_GUI_CONTROLS
    theme.ikui
    window.ikui
    label.ikui
    control.ikui
    button.ikui
    check.ikui
    slider.ikui
    progress.ikui
    textfield.ikui
    spinbox.ikui
    panes.ikui
    tabs.ikui
    list.ikui
    table.ikui
    popups.ikui
    menus.ikui
    dialogs.ikui
)
list(TRANSFORM IKIZAMA_GUI_CONTROLS PREPEND ${CMAKE_CURRENT_LIST_DIR}/)

# The declarations of the module ui (T80), written by a tool of the build since ikizama-gui needs the library: for the
# compilation of the controls and for the tools (next to ikizama-gui in natives/ui.json: the setting ikizama.natives of the
# editor, `--natives` of ikizamac), installed into share/ikizama/natives, where the installed tools find them.
add_executable(gui-declarations)
ikizama_gui_target_options(gui-declarations)
target_sources(gui-declarations PRIVATE declarations.cpp)
target_link_libraries(gui-declarations PRIVATE gui)
set(IKIZAMA_GUI_NATIVES ${CMAKE_CURRENT_BINARY_DIR}/../apps/ikizama-gui/natives/ui.json)
cmake_path(NORMAL_PATH IKIZAMA_GUI_NATIVES)
get_filename_component(_NATIVES_DIRECTORY ${IKIZAMA_GUI_NATIVES} DIRECTORY)
add_custom_command(
    OUTPUT ${IKIZAMA_GUI_NATIVES}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_NATIVES_DIRECTORY}
    COMMAND gui-declarations ${IKIZAMA_GUI_NATIVES}
    DEPENDS gui-declarations
    COMMENT "Writing the declarations of the module ui"
    VERBATIM)
install(FILES ${IKIZAMA_GUI_NATIVES} DESTINATION share/ikizama/natives COMPONENT tools)

# The version of Ikizama (ikizama/CMakeLists.txt) is the one of the library.
get_directory_property(_IKIZAMA_VERSION DIRECTORY ${ikizama_SOURCE_DIR} DEFINITION PROJECT_VERSION)
set(IKIZAMA_GUI_CONTROLS_LIBRARY ${CMAKE_CURRENT_BINARY_DIR}/ikizama/controls.ikl)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/ikizama)
add_custom_command(
    OUTPUT ${IKIZAMA_GUI_CONTROLS_LIBRARY}
    COMMAND ikizamac --natives ${IKIZAMA_GUI_NATIVES} --lib controls --lib-version ${_IKIZAMA_VERSION} -W error
        -o ${IKIZAMA_GUI_CONTROLS_LIBRARY} ${IKIZAMA_GUI_CONTROLS}
    DEPENDS ikizamac ${IKIZAMA_GUI_NATIVES} ${IKIZAMA_GUI_CONTROLS}
    COMMENT "Compiling the controls of the GUI"
    VERBATIM)
install(FILES ${IKIZAMA_GUI_CONTROLS_LIBRARY} DESTINATION lib/ikizama COMPONENT tools)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/libraries.cpp
    COMMAND ${CMAKE_COMMAND} -DFILES=${IKIZAMA_GUI_CONTROLS_LIBRARY}
        -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/generated/libraries.cpp
        -P ${CMAKE_CURRENT_LIST_DIR}/../cmake/embed-libraries.cmake
    DEPENDS ${IKIZAMA_GUI_CONTROLS_LIBRARY} ${CMAKE_CURRENT_LIST_DIR}/../cmake/embed-libraries.cmake
    COMMENT "Embedding the controls of the GUI"
    VERBATIM)
add_library(gui-controls STATIC)
ikizama_gui_target_options(gui-controls)
target_sources(gui-controls PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated/libraries.cpp)
target_include_directories(gui-controls PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../src)
target_link_libraries(gui-controls PUBLIC ikizama::common)

# What the applications link: the library with its controls.
add_library(gui-with-controls INTERFACE)
target_link_libraries(gui-with-controls INTERFACE gui gui-controls)
set_target_properties(gui-with-controls PROPERTIES
    IKIZAMA_NATIVES_FILE ${IKIZAMA_GUI_NATIVES}
    IKIZAMA_LIBRARY_PATH ${CMAKE_CURRENT_BINARY_DIR}/ikizama
)
add_library(ikizama::gui ALIAS gui-with-controls)
