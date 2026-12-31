cmake_minimum_required(VERSION 3.20)

cmake_policy(SET CMP0135 NEW)

# The super-project of the repository: the language in ikizama/ (also buildable on its own) and, with IKIZAMA_BUILD_GUI,
# the widget GUI library in gui/ (U01, also buildable on its own). One vcpkg manifest for both (vcpkg.json, feature
# "gui").
option(IKIZAMA_BUILD_GUI "Build the widget GUI library (gui/): the library, its runner and its tests" OFF)
option(IKIZAMA_GUI_SHADER_TOOLS "Build the shader compiler of the GUI (SDL_shadercross) and the target ikizama-gui-shaders" OFF)
if (IKIZAMA_BUILD_GUI)
    list(APPEND VCPKG_MANIFEST_FEATURES gui)
    if (IKIZAMA_GUI_SHADER_TOOLS)
        list(APPEND VCPKG_MANIFEST_FEATURES shader-tools)
    endif()
endif()

include(${CMAKE_CURRENT_LIST_DIR}/ikizama/cmake/dependencies/vcpkg.cmake)

project(ikizama-workspace LANGUAGES CXX)

add_custom_target(config ALL SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/README.md
    ${CMAKE_CURRENT_LIST_DIR}/vcpkg.json
    ${CMAKE_CURRENT_LIST_DIR}/vcpkg-configuration.json
    ${CMAKE_CURRENT_LIST_DIR}/.clang-format
    ${CMAKE_CURRENT_LIST_DIR}/.gitignore
    ${CMAKE_CURRENT_LIST_DIR}/.gitattributes
    ${CMAKE_CURRENT_LIST_DIR}/CMakePresets.json
)

# Before the subprojects: ctest runs from the top of the build directory.
enable_testing()

add_subdirectory(ikizama)
if (IKIZAMA_BUILD_GUI)
    add_subdirectory(gui)
endif()
