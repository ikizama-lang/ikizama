include(FetchContent)
FetchContent_Declare(vcpkg
    GIT_REPOSITORY https://github.com/microsoft/vcpkg/
    GIT_TAG 2026.06.01
)
FetchContent_MakeAvailable(vcpkg)

# The manifest (vcpkg.json, vcpkg-configuration.json) is at the root of the repository, shared by the language and
# the GUI; also when ikizama/ is configured on its own.
if (NOT DEFINED VCPKG_MANIFEST_DIR)
    get_filename_component(_IKIZAMA_REPOSITORY_DIR ${CMAKE_CURRENT_LIST_DIR}/../../.. ABSOLUTE)
    set(VCPKG_MANIFEST_DIR ${_IKIZAMA_REPOSITORY_DIR} CACHE PATH "The directory of vcpkg.json")
endif()

set(CMAKE_TOOLCHAIN_FILE ${vcpkg_SOURCE_DIR}/scripts/buildsystems/vcpkg.cmake CACHE STRING "Vcpkg toolchain file" FORCE)
