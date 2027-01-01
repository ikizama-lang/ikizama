cmake_minimum_required(VERSION 3.20)

cmake_policy(SET CMP0135 NEW)

# The vcpkg toolchain must be set before the first project(): by the super-project of the repository when the
# language is built as part of it, here when ikizama/ is configured on its own.
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(${CMAKE_CURRENT_LIST_DIR}/cmake/dependencies/vcpkg.cmake)
endif()

# The version of Ikizama (T81): the only place where it is written. It becomes IKIZAMA_VERSION (common/version.h, generated
# from src/core/common/version.h.in), the version of the CMake package and of the tools; the VS Code extension
# (editors/vscode/package.json) must have the same one, checked by the CTest editors_vscode.
project(ikizama VERSION 0.9.1 LANGUAGES CXX)

# Headers generated at configure time, installed with the others (cmake/Install.cmake).
set(IKIZAMA_GENERATED_INCLUDE ${CMAKE_CURRENT_BINARY_DIR}/generated/include)
configure_file(${CMAKE_CURRENT_LIST_DIR}/src/core/common/version.h.in
    ${IKIZAMA_GENERATED_INCLUDE}/ikizama/core/common/version.h @ONLY)

include(${CMAKE_CURRENT_LIST_DIR}/cmake/Config.cmake)

add_custom_target(ikizama-config ALL SOURCES
    ${CMAKE_CURRENT_LIST_DIR}/README.md
)

add_subdirectory(src)
include(${CMAKE_CURRENT_LIST_DIR}/cmake/Install.cmake)
# T80: ikizama_natives(), also for the projects that add this one with add_subdirectory().
include(${CMAKE_CURRENT_LIST_DIR}/cmake/IkizamaNatives.cmake)
if (IKIZAMA_BUILD_EXAMPLES)
    add_subdirectory(examples/embedding)
endif()
if (IKIZAMA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
