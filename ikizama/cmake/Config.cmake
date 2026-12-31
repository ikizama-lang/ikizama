include(${CMAKE_CURRENT_LIST_DIR}/Toolchain.cmake)

# -----------------------------------------------------------------------------------------
# Generic properties
# -----------------------------------------------------------------------------------------
set(CMAKE_VERBOSE_MAKEFILE OFF)
include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CONFIGURATION_TYPES "Debug;Release;RelWithDebInfo" CACHE STRING "" FORCE)

# -----------------------------------------------------------------------------------------
# Security compilation flags
# -----------------------------------------------------------------------------------------
if (IKIZAMA_ENV_MSVC)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} /guard:cf")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /guard:cf /DYNAMICBASE /NXCOMPAT")
    if (IKIZAMA_PLATFORM_WIN32 AND IKIZAMA_ARCHITECTURE_X86)
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /SAFESEH")
    endif()
endif()

# -----------------------------------------------------------------------------------------
# Windows specific configuration
# -----------------------------------------------------------------------------------------
if (IKIZAMA_PLATFORM_WIN32)
    add_compile_definitions($<IF:$<CONFIG:Debug>,_DEBUG,NDEBUG>)
    add_compile_definitions(IKIZAMA_PLATFORM_WIN32)
endif()

# -----------------------------------------------------------------------------------------
# Linux specific configuration
# -----------------------------------------------------------------------------------------
if (IKIZAMA_PLATFORM_LINUX)
    add_compile_definitions(IKIZAMA_PLATFORM_LINUX)
endif()

# -----------------------------------------------------------------------------------------
# macOS specific configuration
# -----------------------------------------------------------------------------------------
if (IKIZAMA_PLATFORM_MACOS)
    add_compile_definitions(IKIZAMA_PLATFORM_MACOS)
endif()

# -----------------------------------------------------------------------------------------
# Build options (T21), applied to every Ikizama target by the functions below (not to the dependencies)
# -----------------------------------------------------------------------------------------
option(IKIZAMA_ENABLE_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer (MSVC: ASan only)" OFF)
option(IKIZAMA_WARNINGS_AS_ERRORS "Treat the compiler warnings as errors" OFF)
option(IKIZAMA_BUILD_EXAMPLES "Build the C++ examples (examples/embedding, T45)" ON)
option(IKIZAMA_BUILD_TESTS "Build the tests (tests/, GoogleTest)" ON)
option(IKIZAMA_NATIVE_ARCH "Optimize for the CPU of the build machine (GCC/Clang -march=native: not portable)" OFF)
option(IKIZAMA_ENABLE_IPO "Link time optimization of the Release builds, when the toolchain has it" ON)
option(IKIZAMA_BUILD_FUZZERS "Build the libFuzzer targets of tests/fuzz (Clang; preset linux-clang-fuzz)" OFF)
option(IKIZAMA_ENABLE_COVERAGE "Build with the source-based code coverage of Clang (preset linux-clang-coverage)" OFF)

include(CheckIPOSupported)
check_ipo_supported(RESULT IKIZAMA_IPO_SUPPORTED OUTPUT _IKIZAMA_IPO_OUTPUT LANGUAGES CXX)

function(_IKIZAMA_FUN_APPLY_BUILD_OPTIONS _TARGET)
    if (MSVC)
        # /utf-8: the sources are UTF-8 (string literals with non-ASCII characters), also without a BOM.
        target_compile_options(${_TARGET} PRIVATE /W4 /permissive- /utf-8)
        # getenv() is of the standard.
        target_compile_definitions(${_TARGET} PRIVATE _CRT_SECURE_NO_WARNINGS)
        # The frames of a Debug build are several times the ones of a Release: the 8 MB of Linux instead of 1. Not in the
        # Release, whose tests say that 1 MB is enough.
        target_link_options(${_TARGET} PRIVATE $<$<CONFIG:Debug>:/STACK:8388608>)
        if (IKIZAMA_WARNINGS_AS_ERRORS)
            target_compile_options(${_TARGET} PRIVATE /WX)
        endif()
        if (IKIZAMA_ENABLE_SANITIZERS)
            target_compile_options(${_TARGET} PRIVATE /fsanitize=address)
        endif()
    else()
        # -Wno-missing-field-initializers: designated initializers that leave members to their default
        # (RunOptions{.disassemble = true}) are idiomatic, GCC warns about them.
        target_compile_options(${_TARGET} PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
        if (IKIZAMA_WARNINGS_AS_ERRORS)
            target_compile_options(${_TARGET} PRIVATE -Werror)
        endif()
        if (IKIZAMA_NATIVE_ARCH)
            target_compile_options(${_TARGET} PRIVATE $<$<CONFIG:Release>:-march=native>)
        endif()
        if (IKIZAMA_ENABLE_SANITIZERS)
            set(_SANITIZERS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
            target_compile_options(${_TARGET} PRIVATE ${_SANITIZERS})
            target_link_options(${_TARGET} PUBLIC -fsanitize=address,undefined)
        endif()
        if (IKIZAMA_BUILD_FUZZERS)
            if (NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
                message(FATAL_ERROR "IKIZAMA_BUILD_FUZZERS needs Clang (libFuzzer)")
            endif()
            # The coverage that guides libFuzzer, in every target; the fuzzers link -fsanitize=fuzzer (tests/fuzz).
            target_compile_options(${_TARGET} PRIVATE -fsanitize=fuzzer-no-link)
        endif()
        if (IKIZAMA_ENABLE_COVERAGE)
            if (NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
                message(FATAL_ERROR "IKIZAMA_ENABLE_COVERAGE needs Clang (source-based coverage)")
            endif()
            target_compile_options(${_TARGET} PRIVATE -fprofile-instr-generate -fcoverage-mapping)
            target_link_options(${_TARGET} PUBLIC -fprofile-instr-generate)
        endif()
    endif()

    # Optimization: the defaults of CMake for Release (-O3 with GCC/Clang, /O2 with MSVC) plus link time
    # optimization when the toolchain supports it.
    if (IKIZAMA_ENABLE_IPO AND IKIZAMA_IPO_SUPPORTED AND NOT IKIZAMA_ENABLE_SANITIZERS AND NOT IKIZAMA_ENABLE_COVERAGE)
        set_property(TARGET ${_TARGET} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
    endif()
endfunction()

set(_IKIZAMA_FUN_DECLARE_TARGET_TARGETS "" CACHE INTERNAL "" FORCE)
set(_IKIZAMA_FUN_DECLARE_TARGET_TARGETS_OUT "" CACHE INTERNAL "" FORCE)

# -----------------------------------------------------------------------------------------
# Functions
# -----------------------------------------------------------------------------------------
# --------------------------------------------------------------------------
# Use this function to create a library target. This function declare on the parent scope
# the variable TARGET_NAME, which contains the name of the target, and the variable TARGET_DECLARED
# which is a BOOL declared as TRUE if the TARGET has been declared.
# When TARGET_DECLARED is FALSE TARGET_NAME is empty.
#
# IKIZAMA_FUN_DECLARE_TARGET_LIBRARY(
#   <target name>
#   <STATIC|SHARED|MODULE|INTERFACE>
#   <DEV>
#   [OUT <output name>]
# )
#
# <target name>
#   The name of the target. Must be always specify as first argument
#
# <STATIC|SHARED|MODULE|INTERFACE>
#   STATIC, SHARED, MODULE or INTERFACE may be given to specify the type of library
#   to be created. STATIC libraries are archives of object files for use when linking other targets.
#   SHARED libraries are linked dynamically and loaded at runtime.
#   MODULE libraries are plugins that are not linked into other targets but may be loaded dynamically
#   at runtime using dlopen-like functionality.
#   An INTERFACE library target does not compile sources and does not produce a library artifact on disk.
#   However, it may have properties set on it and it may be installed and exported.
#
# <DEV|TESTS>
#   One of this parameter must be specify in order to associate the library to a specific
#   project. The target name of the library will be one of the following:
#
#   DEV                           : ikizama::dev::<target name>
#   TESTS                         : ikizama::tests::<target name>
#
# [OUT <output name>]
#   OUT may be given to specify a custom output name for the library. If not specified the name
#   of the output file is the <target name>
# --------------------------------------------------------------------------
function(IKIZAMA_FUN_DECLARE_TARGET_LIBRARY _TARGET)
    set(options_platforms)
    set(options_library_types STATIC SHARED MODULE INTERFACE)
    set(options_projects DEV TESTS)
    set(options
        ${options_platforms}
        ${options_library_types}
        ${options_projects}
        )
    set(oneValueArgs OUT)
    set(multiValueArgs)
    cmake_parse_arguments(FUN_ARGUMENTS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    # Declare TARGET_DECLARED and TARGET_NAME on the parent scope
    set(TARGET_DECLARED false PARENT_SCOPE)
    set(TARGET_NAME "" PARENT_SCOPE)

    # Check the project
    if (FUN_ARGUMENTS_DEV)
        set(GROUP_NAME dev)
        set(GROUP_NAME_NAMESPACE dev)
        set(FILTER_NAME dev)
    elseif (FUN_ARGUMENTS_TESTS)
        set(GROUP_NAME tests)
        set(GROUP_NAME_NAMESPACE tests)
        set(FILTER_NAME tests)
        set(TARGET_NAME_THIS ${_TARGET}tests)
    else()
        set(GROUP_NAME)
        set(GROUP_NAME_NAMESPACE)
        set(FILTER_NAME)
    endif()

    # Declare the name of the target without namespaces
    set(TARGET_NAME_THIS ${_TARGET})

    # Check the name of the target, must be unique in case of SHARED or MODULE library.
    # In all other cases if the name of the target already exists the GROUP_NAME
    # is append to generate an unique target name
    list(FIND _IKIZAMA_FUN_DECLARE_TARGET_TARGETS ${TARGET_NAME_THIS} _TARGET_INDEX)
    if (NOT "${_TARGET_INDEX}" STREQUAL "-1")
        if (FUN_ARGUMENTS_STATIC OR FUN_ARGUMENTS_INTERFACE)
            set(TARGET_NAME_THIS ${GROUP_NAME}${_TARGET})
            message(STATUS "The target ${_TARGET} already exists, ${TARGET_NAME_THIS} will be used")
        elseif (FUN_ARGUMENTS_SHARED OR FUN_ARGUMENTS_MODULE)
            if ("${FUN_ARGUMENTS_OUT}" STREQUAL "")
                message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: the target ${TARGET_NAME_THIS} already exists")
                return()
            else()
                list(FIND _IKIZAMA_FUN_DECLARE_TARGET_TARGETS_OUT ${FUN_ARGUMENTS_OUT} _TARGET_OUT_INDEX)
                if (NOT "${_TARGET_OUT_INDEX}" STREQUAL "-1")
                    message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: the target ${TARGET_NAME_THIS} (OUT ${FUN_ARGUMENTS_OUT}) already exists")
                    return()
                endif()

                set(TARGET_NAME_THIS ${GROUP_NAME}${_TARGET})
                message(STATUS "The target ${_TARGET} (OUT ${FUN_ARGUMENTS_OUT}) already exists, ${TARGET_NAME_THIS} will be used")
            endif()
        else()
            message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: IKIZAMA_FUN_DECLARE_TARGET_LIBRARY requires one of ${options_library_types}")
            return()
        endif()
    endif()

    # Append target to the list of all targets
    set(_TMP_VAR ${_IKIZAMA_FUN_DECLARE_TARGET_TARGETS})
    list(APPEND _TMP_VAR ${_TARGET})
    set(_IKIZAMA_FUN_DECLARE_TARGET_TARGETS ${_TMP_VAR} CACHE INTERNAL "" FORCE)

    # Append out to the list of all targets out
    if (NOT "${FUN_ARGUMENTS_OUT}" STREQUAL "")
        set(_TMP_VAR ${_IKIZAMA_FUN_DECLARE_TARGET_TARGETS_OUT})
        list(APPEND _TMP_VAR ${_TARGET})
        set(_IKIZAMA_FUN_DECLARE_TARGET_LIBRARY_OUT ${_TMP_VAR} CACHE INTERNAL "" FORCE)
    endif()
    
    # Check library type
    if (FUN_ARGUMENTS_STATIC)
        add_library(${TARGET_NAME_THIS} STATIC)
    elseif (FUN_ARGUMENTS_SHARED)
        add_library(${TARGET_NAME_THIS} SHARED)
    elseif (FUN_ARGUMENTS_MODULE)
        add_library(${TARGET_NAME_THIS} MODULE)
    elseif (FUN_ARGUMENTS_INTERFACE)
        add_library(${TARGET_NAME_THIS} INTERFACE)
    else()
        message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: IKIZAMA_FUN_DECLARE_TARGET_LIBRARY requires one of ${options_library_types}")
        return()
    endif()

    if (NOT FUN_ARGUMENTS_INTERFACE)
        _IKIZAMA_FUN_APPLY_BUILD_OPTIONS(${TARGET_NAME_THIS})
    endif()

    # Create the target
    if ("${GROUP_NAME_NAMESPACE}" STREQUAL "")
        set(TARGET_ALIAS ikizama::${_TARGET})
    else()
        set(TARGET_ALIAS ikizama::${GROUP_NAME_NAMESPACE}::${_TARGET})
    endif()

    if ("${FUN_ARGUMENTS_OUT}" STREQUAL "")
        add_library(${TARGET_ALIAS} ALIAS ${TARGET_NAME_THIS})
        if (NOT FUN_ARGUMENTS_INTERFACE)
            set_target_properties(${TARGET_NAME_THIS} PROPERTIES OUTPUT_NAME "${_TARGET}")
        endif()
    else()
        if (FUN_ARGUMENTS_INTERFACE)
            message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: IKIZAMA_FUN_DECLARE_TARGET_LIBRARY, you can not specify OUT for an INTERFACE library")
            return()
        else()
            add_library(${TARGET_ALIAS} ALIAS ${TARGET_NAME_THIS})
            set_target_properties(${TARGET_NAME_THIS} PROPERTIES OUTPUT_NAME "${FUN_ARGUMENTS_OUT}")
        endif()
    endif()

    if (IKIZAMA_PLATFORM_WIN32)
        set_target_properties(${TARGET_NAME_THIS} PROPERTIES FOLDER ikizama/${FILTER_NAME})
    endif()

    # Update the variables on the parent scope
    set(TARGET_NAME ${TARGET_NAME_THIS} PARENT_SCOPE)
    set(TARGET_DECLARED true PARENT_SCOPE)
endfunction()

# --------------------------------------------------------------------------
# Use this function to create an executable target. This function declare on the parent scope
# the variable TARGET_NAME, which contains the name of the target, and the variable TARGET_DECLARED
# which is a BOOL declared as TRUE if the TARGET has been declared.
# When TARGET_DECLARED is FALSE TARGET_NAME is empty.
#
# IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(
#   <target name>
#   <DEV>
#   [OUT <output name>]
# )
#
# <target name>
#   The name of the target. Must be always specify as first argument
#
# <DEV|TESTS>
#   One of this parameter must be specify in order to associate the executable to a specific
#   project. The target name of the executable will be one of the following:
#
#   DEV                   : ikizama::app::dev::<target name>
#   TESTS                 : ikizama::app::tests::<target name>
#
# [OUT <output name>]
#   OUT may be given to specify a custom output name for the executable. If not specified the name
#   of the output file is the <target name>
#
# [DEV_PREFIX <prefix name>]
#   DEV_PREFIX may be given to specify a prefix to use for a dev target. If not specified the
#   target name is ${_TARGET}dev, instead the target name will be ${_TARGET}<prefix name>dev
# --------------------------------------------------------------------------
function(IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE _TARGET)
    set(options_platforms)
    set(options_projects DEV TESTS)
    set(options
        ${options_platforms}
        ${options_projects})
    set(oneValueArgs OUT DEV_PREFIX)
    set(multiValueArgs)
    cmake_parse_arguments(FUN_ARGUMENTS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    # Declare TARGET_DECLARED and TARGET_NAME on the parent scope
    set(TARGET_DECLARED false PARENT_SCOPE)
    set(TARGET_NAME "" PARENT_SCOPE)

    # Declare the name of the target without namespaces
    set(TARGET_NAME_THIS ${_TARGET})

    # Check the project
    if (FUN_ARGUMENTS_DEV)
        set(GROUP_NAME dev)
        set(GROUP_NAME_NAMESPACE dev)
        set(FILTER_NAME dev)
        if ("${FUN_ARGUMENTS_DEV_PREFIX}" STREQUAL "")
            set(TARGET_NAME_THIS ${_TARGET}dev)
        else()
            set(TARGET_NAME_THIS ${_TARGET}${FUN_ARGUMENTS_DEV_PREFIX}dev)
        endif()
    elseif (FUN_ARGUMENTS_TESTS)
        set(GROUP_NAME tests)
        set(GROUP_NAME_NAMESPACE tests)
        set(FILTER_NAME tests)
        set(TARGET_NAME_THIS ${_TARGET}tests)
    else()
        set(GROUP_NAME)
        set(GROUP_NAME_NAMESPACE)
        set(FILTER_NAME)
    endif()

    # Check the name of the target, must be unique
    list(FIND _IKIZAMA_FUN_DECLARE_TARGET_TARGETS ${TARGET_NAME_THIS} _TARGET_INDEX)
    if (NOT "${_TARGET_INDEX}" STREQUAL "-1")
        if (NOT "${FUN_ARGUMENTS_OUT}" STREQUAL "")
            list(FIND _IKIZAMA_FUN_DECLARE_TARGET_TARGETS_OUT ${FUN_ARGUMENTS_OUT} _TARGET_OUT_INDEX)
            if (NOT "${_TARGET_OUT_INDEX}" STREQUAL "-1")
                message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: the target ${_TARGET} (OUT ${FUN_ARGUMENTS_OUT}) already exists")
                return()
            endif()
        else()
            message(FATAL_ERROR "${CMAKE_CURRENT_LIST_FILE}: the target ${_TARGET} already exists")
            return()
        endif()
    endif()

    # Append target to the list of all targets
    set(_TMP_VAR ${_IKIZAMA_FUN_DECLARE_TARGET_TARGETS})
    list(APPEND _TMP_VAR ${_TARGET})
    set(_IKIZAMA_FUN_DECLARE_TARGET_TARGETS ${_TMP_VAR} CACHE INTERNAL "" FORCE)

    # Append out to the list of all targets out
    if (NOT "${FUN_ARGUMENTS_OUT}" STREQUAL "")
        set(_TMP_VAR ${_IKIZAMA_FUN_DECLARE_TARGET_TARGETS_OUT})
        list(APPEND _TMP_VAR ${_TARGET})
        set(_IKIZAMA_FUN_DECLARE_TARGETE_TARGETS_OUT ${_TMP_VAR} CACHE INTERNAL "" FORCE)
    endif()

    # Declare executable
    if (IKIZAMA_PLATFORM_WIN32)
        add_executable(${TARGET_NAME_THIS})
        set(SUBSYSTEM_LINKER_OPTIONS /SUBSYSTEM:CONSOLE)
        #set(SUBSYSTEM_LINKER_OPTIONS /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
        target_link_options(${TARGET_NAME_THIS} PRIVATE ${SUBSYSTEM_LINKER_OPTIONS})
    else()
        add_executable(${TARGET_NAME_THIS})
    endif()

    _IKIZAMA_FUN_APPLY_BUILD_OPTIONS(${TARGET_NAME_THIS})
    add_executable(ikizama::${GROUP_NAME_NAMESPACE}::${_TARGET} ALIAS ${TARGET_NAME_THIS})

    if ("${FUN_ARGUMENTS_OUT}" STREQUAL "")
        set_target_properties(${TARGET_NAME_THIS} PROPERTIES OUTPUT_NAME "${TARGET_NAME_THIS}")
    else()
        set_target_properties(${TARGET_NAME_THIS} PROPERTIES OUTPUT_NAME "${FUN_ARGUMENTS_OUT}")
    endif()

    if (IKIZAMA_PLATFORM_WIN32 AND NOT "${FILTER_NAME}" STREQUAL "")
        set_target_properties(${TARGET_NAME_THIS} PROPERTIES FOLDER ${FILTER_NAME})
    endif()
	
    # Update the variables on the parent scope
    set(TARGET_DECLARED true PARENT_SCOPE)
    set(TARGET_NAME ${TARGET_NAME_THIS} PARENT_SCOPE)
endfunction()

# --------------------------------------------------------------------------
# Use this function to create a custom target associated to a parent.
# This function declare on the parent scope the variable CUSTOM_TARGET_NAME,
# which contains the name of the target.
#
# IKIZAMA_FUN_DECLARE_TARGET_CUSTOM(
#   <target name>
#   <custom target name>
# )
#
# <target name>
#   The name of the parent target. Must be always specify as first argument
# <custom target name>
#   The name of the custom target. Must be always specify as second argument
# --------------------------------------------------------------------------
function(IKIZAMA_FUN_DECLARE_TARGET_CUSTOM _TARGET _CUSTOM_TARGET)
    # Declare the name of the target without namespaces
    set(TARGET_NAME_THIS ${_TARGET}Custom${_CUSTOM_TARGET})
    add_custom_target(${TARGET_NAME_THIS})

    get_target_property(TARGET_FOLDER ${_TARGET} FOLDER)
    set_target_properties(${TARGET_NAME_THIS} PROPERTIES FOLDER ${TARGET_FOLDER})

    # Update the variables on the parent scope
    set(CUSTOM_TARGET_NAME ${TARGET_NAME_THIS} PARENT_SCOPE)
endfunction()

# --------------------------------------------------------------------------
# IKIZAMA_FUN_FINALIZE(_TARGET)
# --------------------------------------------------------------------------
function(IKIZAMA_FUN_FINALIZE _TARGET)
    set(options)
    set(oneValueArgs)
    set(multiValueArgs)
    cmake_parse_arguments(FUN_ARGUMENTS "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

endfunction()

if (IKIZAMA_BUILD_TESTS)
    include(${CMAKE_CURRENT_LIST_DIR}/dependencies/GoogleTest.cmake)
endif()
include(${CMAKE_CURRENT_LIST_DIR}/dependencies/magic_enum.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/dependencies/icu.cmake)
