# Installation of the embedding API (T45): `cmake --install <build>` installs the libraries ikizama::common, stdlib,
# compiler, vm and embed, their headers and a CMake package, used with
#
#     find_package(ikizama CONFIG REQUIRED)
#     target_link_libraries(app PRIVATE ikizama::embed)
#
# (the application needs ICU and magic_enum, found by the package; with vcpkg, the same ports as this project). T80: the
# package gives ikizama_natives() too (cmake/IkizamaNatives.cmake), which writes the declarations of the native modules
# of the application for the tools. U30: also ikizama::driver, ikizama::project, ikizama::dap, ikizama::testing and
# ikizama::mcp (what the GUI uses: the exit codes of the tools, the debug adapter of the applications with the projects, the
# reports of their tests, the protocol of its MCP server); with the GUI (IKIZAMA_BUILD_GUI) the component gui, gui/cmake/Install.cmake:
#
#     find_package(ikizama CONFIG REQUIRED COMPONENTS gui)
#     target_link_libraries(app PRIVATE ikizama::gui)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(IKIZAMA_INSTALLED_LIBRARIES common stdlib compiler vm embed driver project dap testing mcp)
set(IKIZAMA_INSTALLED_HEADERS
    ${PROJECT_SOURCE_DIR}/src/core/common/include/
    ${PROJECT_SOURCE_DIR}/src/core/stdlib/include/
    ${PROJECT_SOURCE_DIR}/src/core/compiler/include/
    ${PROJECT_SOURCE_DIR}/src/core/vm/include/
    ${PROJECT_SOURCE_DIR}/src/embed/include/
    ${PROJECT_SOURCE_DIR}/src/core/driver/include/
    ${PROJECT_SOURCE_DIR}/src/project/include/
    ${PROJECT_SOURCE_DIR}/src/dap/include/
    ${PROJECT_SOURCE_DIR}/src/testing/include/
    ${PROJECT_SOURCE_DIR}/src/mcp/include/
    ${IKIZAMA_GENERATED_INCLUDE}/
)

foreach (library ${IKIZAMA_INSTALLED_LIBRARIES})
    set_target_properties(${library} PROPERTIES EXPORT_NAME ${library})
endforeach()

install(TARGETS ${IKIZAMA_INSTALLED_LIBRARIES}
    EXPORT ikizamaTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
foreach (headers ${IKIZAMA_INSTALLED_HEADERS})
    install(DIRECTORY ${headers} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endforeach()

set(IKIZAMA_PACKAGE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/ikizama)
# The license and the attribution that go with every copy (Apache License 2.0, section 4).
install(FILES
    ${CMAKE_CURRENT_LIST_DIR}/../../LICENSE
    ${CMAKE_CURRENT_LIST_DIR}/../../NOTICE
    DESTINATION ${CMAKE_INSTALL_DATADIR}/ikizama/licenses/ikizama
)
install(EXPORT ikizamaTargets NAMESPACE ikizama:: DESTINATION ${IKIZAMA_PACKAGE_DIR})
# U30: where the component gui finds the declarations of ui and the controls.
set(IKIZAMA_INSTALL_DATADIR ${CMAKE_INSTALL_DATADIR})
set(IKIZAMA_INSTALL_LIBDIR ${CMAKE_INSTALL_LIBDIR})
configure_package_config_file(${CMAKE_CURRENT_LIST_DIR}/ikizamaConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/ikizamaConfig.cmake
    INSTALL_DESTINATION ${IKIZAMA_PACKAGE_DIR}
    PATH_VARS IKIZAMA_INSTALL_DATADIR IKIZAMA_INSTALL_LIBDIR
)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ikizamaConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    # Until the 1.0 a minor version can change the API; from the 1.0 on: SameMajorVersion (docs/compatibility.md).
    COMPATIBILITY SameMinorVersion
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/ikizamaConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/ikizamaConfigVersion.cmake
    # T80: ikizama_natives().
    ${CMAKE_CURRENT_LIST_DIR}/IkizamaNatives.cmake
    ${CMAKE_CURRENT_LIST_DIR}/natives-main.cpp.in
    DESTINATION ${IKIZAMA_PACKAGE_DIR}
)
