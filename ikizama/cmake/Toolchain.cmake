# -----------------------------------------------------------------------------------------
# Platform detection
# -----------------------------------------------------------------------------------------
set(IKIZAMA_PLATFORM_WIN32 OFF)
set(IKIZAMA_PLATFORM_LINUX OFF)
set(IKIZAMA_PLATFORM_MACOS OFF)

if (WIN32)
    set(IKIZAMA_PLATFORM_WIN32 ON)
    set(IKIZAMA_PLATFORM "win32")
    set(IKIZAMA_PLATFORM_LIB_EXTENSION "dll")
    set(IKIZAMA_PLATFORM_LIB_PREFIX "")
elseif (APPLE)
    set(IKIZAMA_PLATFORM_MACOS ON)
    set(IKIZAMA_PLATFORM "macos")
    set(IKIZAMA_PLATFORM_LIB_EXTENSION "dylib")
    set(IKIZAMA_PLATFORM_LIB_PREFIX "lib")
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(IKIZAMA_PLATFORM_LINUX ON)
    set(IKIZAMA_PLATFORM "linux")
    set(IKIZAMA_PLATFORM_LIB_EXTENSION "so")
    set(IKIZAMA_PLATFORM_LIB_PREFIX "lib")
else()
    message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: Unsupported platform '${CMAKE_SYSTEM_NAME}'")
endif()

# -----------------------------------------------------------------------------------------
# Architecture detection
# -----------------------------------------------------------------------------------------
set(IKIZAMA_ARCHITECTURE_X86 OFF)
set(IKIZAMA_ARCHITECTURE_X64 OFF)
set(IKIZAMA_ARCHITECTURE_ARM64 OFF)

if (CMAKE_OSX_ARCHITECTURES)
    set(_IKIZAMA_PROCESSOR "${CMAKE_OSX_ARCHITECTURES}")
elseif (CMAKE_GENERATOR_PLATFORM)
    set(_IKIZAMA_PROCESSOR "${CMAKE_GENERATOR_PLATFORM}")
else()
    set(_IKIZAMA_PROCESSOR "${CMAKE_SYSTEM_PROCESSOR}")
endif()
string(TOLOWER "${_IKIZAMA_PROCESSOR}" _IKIZAMA_PROCESSOR)

if (CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(IKIZAMA_ARCHITECTURE "x86")
    set(IKIZAMA_ARCHITECTURE_X86 ON)
elseif (_IKIZAMA_PROCESSOR MATCHES "^(arm64|aarch64)")
    set(IKIZAMA_ARCHITECTURE "arm64")
    set(IKIZAMA_ARCHITECTURE_ARM64 ON)
elseif (_IKIZAMA_PROCESSOR MATCHES "^(x64|x86_64|amd64)")
    set(IKIZAMA_ARCHITECTURE "x64")
    set(IKIZAMA_ARCHITECTURE_X64 ON)
else()
    message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: Unsupported architecture '${_IKIZAMA_PROCESSOR}'")
endif()

# -----------------------------------------------------------------------------------------
# Compiler environment
# -----------------------------------------------------------------------------------------
set(IKIZAMA_ENV_MSVC OFF)

if (MSVC)
    set(IKIZAMA_ENV_MSVC ON)
endif()
