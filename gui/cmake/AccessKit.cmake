# U28: AccessKit (https://github.com/AccessKit/accesskit-c), the bridge between the accessibility tree of the windows and
# the screen readers of the systems (UI Automation on Windows, NSAccessibility on macOS, AT-SPI on Linux; DU10). There is no
# port of vcpkg: CMake downloads the release (its version and hash pinned here) and links its prebuilt static library, the
# same on every machine, without Rust. The release has Windows (MSVC: x64, arm64, x86), macOS (arm64, x86_64) and Linux
# (x86_64, x86); elsewhere (Linux arm64) the option is off: the tree is built and tested, but no screen reader sees it.
#
# Gives the imported target ikizama::accesskit, and IKIZAMA_GUI_ACCESSKIT_ENABLED. Only platform/accessibility.cpp includes
# accesskit.h. Updating: change the version and the hash, read its CHANGELOG.md (the C API breaks between minor versions).

option(IKIZAMA_GUI_ACCESSKIT "Expose the windows to the screen readers through AccessKit (a prebuilt library, downloaded)" ON)

set(IKIZAMA_GUI_ACCESSKIT_VERSION 0.24.0)
set(IKIZAMA_GUI_ACCESSKIT_SHA256 648da01c966ad94aef91d15b3af3ffb1f988c137368608b441e3ca4e949cc186)
set(IKIZAMA_GUI_ACCESSKIT_ENABLED OFF)

function(_ikizama_gui_accesskit_platform _OS _ARCH _TOOLCHAIN)
    set(_os "")
    set(_toolchain "")
    if (APPLE)
        set(_os macos)
    elseif (WIN32)
        set(_os windows)
        if (MSVC)
            set(_toolchain msvc)
        else()
            set(_toolchain mingw)
        endif()
    elseif (UNIX)
        set(_os linux)
    endif()

    set(_processor ${CMAKE_SYSTEM_PROCESSOR})
    if (APPLE AND CMAKE_OSX_ARCHITECTURES)
        set(_processor ${CMAKE_OSX_ARCHITECTURES})
    elseif (CMAKE_GENERATOR_PLATFORM)
        set(_processor ${CMAKE_GENERATOR_PLATFORM})
    endif()
    string(TOLOWER "${_processor}" _processor)
    set(_arch "")
    if (_processor MATCHES "^(amd64|x86_64|x64)$")
        set(_arch x86_64)
    elseif (_processor MATCHES "^(arm64|aarch64)$")
        set(_arch arm64)
    elseif (_processor MATCHES "^(x86|i686|i386|win32)$")
        set(_arch x86)
    endif()
    set(${_OS} ${_os} PARENT_SCOPE)
    set(${_ARCH} ${_arch} PARENT_SCOPE)
    set(${_TOOLCHAIN} ${_toolchain} PARENT_SCOPE)
endfunction()

if (IKIZAMA_GUI_ACCESSKIT)
    _ikizama_gui_accesskit_platform(_ACCESSKIT_OS _ACCESSKIT_ARCH _ACCESSKIT_TOOLCHAIN)
    set(_ACCESSKIT_AVAILABLE FALSE)
    if (_ACCESSKIT_OS STREQUAL "linux" AND _ACCESSKIT_ARCH MATCHES "^(x86_64|x86)$")
        set(_ACCESSKIT_AVAILABLE TRUE)
    elseif (_ACCESSKIT_OS STREQUAL "macos" AND _ACCESSKIT_ARCH MATCHES "^(x86_64|arm64)$")
        set(_ACCESSKIT_AVAILABLE TRUE)
    elseif (_ACCESSKIT_OS STREQUAL "windows" AND _ACCESSKIT_TOOLCHAIN STREQUAL "msvc" AND _ACCESSKIT_ARCH)
        set(_ACCESSKIT_AVAILABLE TRUE)
    endif()

    if (NOT _ACCESSKIT_AVAILABLE)
        message(STATUS "AccessKit: no prebuilt library for ${_ACCESSKIT_OS} ${_ACCESSKIT_ARCH}: the screen readers will not "
            "see the windows")
    else()
        include(FetchContent)
        # The archive has a CMakeLists.txt that builds AccessKit from its sources with cargo: SOURCE_SUBDIR names a folder
        # without one, so that only the download and the extraction happen.
        FetchContent_Declare(accesskit
            URL https://github.com/AccessKit/accesskit-c/releases/download/${IKIZAMA_GUI_ACCESSKIT_VERSION}/accesskit-c-${IKIZAMA_GUI_ACCESSKIT_VERSION}.zip
            URL_HASH SHA256=${IKIZAMA_GUI_ACCESSKIT_SHA256}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            SOURCE_SUBDIR prebuilt
        )
        FetchContent_MakeAvailable(accesskit)

        set(_ACCESSKIT_LIBRARY_DIR ${accesskit_SOURCE_DIR}/lib/${_ACCESSKIT_OS}/${_ACCESSKIT_ARCH})
        if (_ACCESSKIT_TOOLCHAIN)
            string(APPEND _ACCESSKIT_LIBRARY_DIR /${_ACCESSKIT_TOOLCHAIN})
        endif()
        if (WIN32)
            set(IKIZAMA_GUI_ACCESSKIT_LIBRARY ${_ACCESSKIT_LIBRARY_DIR}/static/accesskit.lib)
            # What the library uses of the system, as its accesskit-config.cmake says.
            set(IKIZAMA_GUI_ACCESSKIT_LINKS bcrypt ntdll propsys runtimeobject uiautomationcore userenv ws2_32)
        else()
            set(IKIZAMA_GUI_ACCESSKIT_LIBRARY ${_ACCESSKIT_LIBRARY_DIR}/static/libaccesskit.a)
            if (APPLE)
                set(IKIZAMA_GUI_ACCESSKIT_LINKS "-framework AppKit" "-framework Foundation" "-framework CoreFoundation"
                    objc c++)
            else()
                set(IKIZAMA_GUI_ACCESSKIT_LINKS m dl Threads::Threads)
            endif()
        endif()
        set(IKIZAMA_GUI_ACCESSKIT_INCLUDE_DIR ${accesskit_SOURCE_DIR}/include)
        set(IKIZAMA_GUI_ACCESSKIT_LICENSES ${accesskit_SOURCE_DIR}/LICENSE-MIT ${accesskit_SOURCE_DIR}/LICENSE-APACHE
            ${accesskit_SOURCE_DIR}/LICENSE.chromium)

        if (NOT EXISTS ${IKIZAMA_GUI_ACCESSKIT_LIBRARY})
            message(FATAL_ERROR "AccessKit: ${IKIZAMA_GUI_ACCESSKIT_LIBRARY} is not in the release")
        endif()

        find_package(Threads REQUIRED)
        add_library(ikizama::accesskit STATIC IMPORTED GLOBAL)
        set_target_properties(ikizama::accesskit PROPERTIES
            IMPORTED_LOCATION ${IKIZAMA_GUI_ACCESSKIT_LIBRARY}
            INTERFACE_INCLUDE_DIRECTORIES ${IKIZAMA_GUI_ACCESSKIT_INCLUDE_DIR}
            INTERFACE_LINK_LIBRARIES "${IKIZAMA_GUI_ACCESSKIT_LINKS}"
        )
        set(IKIZAMA_GUI_ACCESSKIT_ENABLED ON)
        message(STATUS "AccessKit ${IKIZAMA_GUI_ACCESSKIT_VERSION}: ${IKIZAMA_GUI_ACCESSKIT_LIBRARY}")
    endif()
endif()
