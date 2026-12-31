cmake_minimum_required(VERSION 3.20)

cmake_policy(SET CMP0135 NEW)

# The widget GUI library of Ikizama (U01, plan in docs/GUI-PLAN.md): built by the super-project of the repository with
# IKIZAMA_BUILD_GUI=ON, or configured on its own (this directory as the source directory), in which case it adds the
# language itself.
option(IKIZAMA_GUI_SHADER_TOOLS "Build the shader compiler (SDL_shadercross) and the target ikizama-gui-shaders" OFF)
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    # The vcpkg manifest is the one at the root of the repository, with its feature "gui".
    list(APPEND VCPKG_MANIFEST_FEATURES gui)
    if (IKIZAMA_GUI_SHADER_TOOLS)
        list(APPEND VCPKG_MANIFEST_FEATURES shader-tools)
    endif()
    include(${CMAKE_CURRENT_LIST_DIR}/../ikizama/cmake/dependencies/vcpkg.cmake)
    project(ikizama-gui LANGUAGES CXX)
    enable_testing()
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/../ikizama ${CMAKE_CURRENT_BINARY_DIR}/ikizama)
endif()

include(GNUInstallDirs)
include(${CMAKE_CURRENT_LIST_DIR}/cmake/Config.cmake)

find_package(SDL3 CONFIG REQUIRED)
# Before SDL3_image, which has a Findwebp.cmake that does not work where the case of the files does not count (macOS, Windows):
# it does not look for WebP when its target is already there.
find_package(WebP CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)
find_package(Freetype REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
find_package(lunasvg CONFIG REQUIRED)
find_package(plutovg CONFIG REQUIRED)
# U28: AccessKit, the bridge to the screen readers (a prebuilt library downloaded at configure).
include(${CMAKE_CURRENT_LIST_DIR}/cmake/AccessKit.cmake)

add_custom_target(ikizama-gui-config ALL SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/README.md
    ${CMAKE_CURRENT_LIST_DIR}/LICENSES.md
)

include(${CMAKE_CURRENT_LIST_DIR}/cmake/TestDriver.cmake)

add_subdirectory(src)
add_subdirectory(lib)
# U30: the component gui of the CMake package, and ikizama_gui_natives() for the applications in C++.
include(${CMAKE_CURRENT_LIST_DIR}/cmake/Install.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/cmake/IkizamaGuiNatives.cmake)
add_subdirectory(apps/ikizama-gui)
add_subdirectory(benchmarks)
add_subdirectory(examples/embedding)
if (IKIZAMA_BUILD_TESTS)
    add_subdirectory(tests)
endif()
