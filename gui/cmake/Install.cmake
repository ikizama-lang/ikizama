# U30: the component gui of the CMake package of Ikizama (ikizama/cmake/Install.cmake, gui/docs/embedding.md): `cmake
# --install <build>` installs the libraries of the GUI (ikizama::gui: the library with its controls embedded), their
# headers (include/ikizama/gui.h and those of the implementation, in include/ikizama/gui) and ikizama_gui_natives(); the
# runner, the declarations of ui (share/ikizama/natives/ui.json) and the controls (lib/ikizama/controls.ikl) are
# installed by their own directories.
#
#     find_package(ikizama CONFIG REQUIRED COMPONENTS gui)
#     target_link_libraries(app PRIVATE ikizama::gui)

set(IKIZAMA_GUI_PACKAGE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/ikizama)

# ikizama::gui is the library with its controls, as in this project.
set_target_properties(gui PROPERTIES EXPORT_NAME gui-library)
set_target_properties(gui-controls PROPERTIES EXPORT_NAME gui-controls)
set_target_properties(gui-with-controls PROPERTIES EXPORT_NAME gui)
install(TARGETS gui gui-controls gui-with-controls
    EXPORT ikizamaGuiTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
install(DIRECTORY ${CMAKE_CURRENT_LIST_DIR}/../src/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ikizama/gui
    FILES_MATCHING PATTERN "*.h"
)
install(DIRECTORY ${CMAKE_CURRENT_LIST_DIR}/../include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT ikizamaGuiTargets NAMESPACE ikizama:: DESTINATION ${IKIZAMA_GUI_PACKAGE_DIR})
install(FILES
    ${CMAKE_CURRENT_LIST_DIR}/IkizamaGuiNatives.cmake
    ${CMAKE_CURRENT_LIST_DIR}/natives-gui-main.cpp.in
    DESTINATION ${IKIZAMA_GUI_PACKAGE_DIR}
)
# The licenses of what is inside the library, also for the archives of the tools (the component tools). They are apart from the
# ones of the VM (share/ikizama/licenses), which `ikizama-build package` puts beside every program: a program of the terminal has
# nothing of the GUI. Those of the ports of vcpkg are added by ikizama/cmake/package-tools.cmake.
set(_ASSETS ${CMAKE_CURRENT_LIST_DIR}/../assets)
set(_LICENSES ${CMAKE_INSTALL_DATADIR}/ikizama/licenses-gui)
install(FILES ${_ASSETS}/licenses/README.txt DESTINATION ${_LICENSES} COMPONENT tools)
install(FILES ${_ASSETS}/fonts/OFL-Inter.txt DESTINATION ${_LICENSES} RENAME inter.txt COMPONENT tools)
install(FILES ${_ASSETS}/icons/LICENSE DESTINATION ${_LICENSES} RENAME lucide.txt COMPONENT tools)
# U28: the library of AccessKit is linked by the application with ikizama::gui (static): it is installed next to the
# libraries of the GUI, and the package defines ikizama::accesskit again from there (ikizamaGuiAccessKit.cmake).
if (IKIZAMA_GUI_ACCESSKIT_ENABLED)
    get_filename_component(_ACCESSKIT_FILE ${IKIZAMA_GUI_ACCESSKIT_LIBRARY} NAME)
    install(FILES ${IKIZAMA_GUI_ACCESSKIT_LIBRARY} DESTINATION ${CMAKE_INSTALL_LIBDIR}/ikizama/accesskit)
    install(FILES ${IKIZAMA_GUI_ACCESSKIT_LICENSES} ${_ASSETS}/licenses/accesskit-crates.txt
        DESTINATION ${_LICENSES}/accesskit COMPONENT tools)
    file(RELATIVE_PATH _ACCESSKIT_FROM_PACKAGE ${CMAKE_INSTALL_PREFIX}/${IKIZAMA_GUI_PACKAGE_DIR}
        ${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/ikizama/accesskit/${_ACCESSKIT_FILE})
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/ikizamaGuiAccessKit.cmake
        "# U28: AccessKit ${IKIZAMA_GUI_ACCESSKIT_VERSION}, linked by the applications of the GUI (gui/cmake/AccessKit.cmake).\n"
        "if (NOT TARGET ikizama::accesskit)\n"
        "    find_package(Threads)\n"
        "    add_library(ikizama::accesskit STATIC IMPORTED)\n"
        "    set_target_properties(ikizama::accesskit PROPERTIES\n"
        "        IMPORTED_LOCATION \${CMAKE_CURRENT_LIST_DIR}/${_ACCESSKIT_FROM_PACKAGE}\n"
        "        INTERFACE_LINK_LIBRARIES \"${IKIZAMA_GUI_ACCESSKIT_LINKS}\")\n"
        "endif()\n")
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ikizamaGuiAccessKit.cmake DESTINATION ${IKIZAMA_GUI_PACKAGE_DIR})
endif()
