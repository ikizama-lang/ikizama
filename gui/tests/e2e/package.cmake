# U30: the example of the embedding built against the installed CMake package, as an application would be (CTest
# gui_e2e_embedding_package): the build is installed into a folder of its own, the example (gui/examples/embedding) is
# configured as a project of its own with find_package(ikizama COMPONENTS gui) and the toolchain of vcpkg of the build
# (its ports already installed: VCPKG_MANIFEST_MODE=OFF), built, and run headless; its tree is the expected one.
#
#     cmake -DBUILD=<build dir> -DCONFIG=<config> -DEXAMPLE=<gui/examples/embedding> -DWORK=<work dir>
#           -DGENERATOR=<generator> [-DPLATFORM=<platform>] -DCXX=<compiler> -DTOOLCHAIN=<vcpkg.cmake> -DVCPKG_INSTALLED=<dir> -DTRIPLET=<triplet>
#           -DEXPECTED=<tree> -P package.cmake

function(run)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if (NOT result EQUAL 0)
        list(JOIN ARGN " " command)
        message(FATAL_ERROR "failed (${result}): ${command}\n${output}")
    endif()
endfunction()

file(REMOVE_RECURSE ${WORK})
file(MAKE_DIRECTORY ${WORK})
set(prefix ${WORK}/install)

run(${CMAKE_COMMAND} --install ${BUILD} --prefix ${prefix} --config ${CONFIG})
foreach (installed include/ikizama/gui.h include/ikizama/gui/items/item.h lib/cmake/ikizama/ikizamaGuiTargets.cmake
    lib/ikizama/controls.ikl share/ikizama/natives/ui.json)
    if (NOT EXISTS ${prefix}/${installed})
        message(FATAL_ERROR "not installed: ${installed}")
    endif()
endforeach()

set(build ${WORK}/build)
# The generators of Visual Studio choose their compiler and need the platform.
if (GENERATOR MATCHES "^Visual Studio")
    # Only the configuration installed: the toolchain of vcpkg gives the others the libraries of Release.
    set(compiler -DCMAKE_CONFIGURATION_TYPES=${CONFIG})
    if (PLATFORM)
        list(APPEND compiler -A ${PLATFORM})
    endif()
else()
    set(compiler -DCMAKE_CXX_COMPILER=${CXX})
endif()
run(${CMAKE_COMMAND} -S ${EXAMPLE} -B ${build} -G ${GENERATOR} ${compiler}
    -DCMAKE_BUILD_TYPE=${CONFIG}
    -DCMAKE_PREFIX_PATH=${prefix}
    -DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN}
    -DVCPKG_MANIFEST_MODE=OFF
    -DVCPKG_INSTALLED_DIR=${VCPKG_INSTALLED}
    -DVCPKG_TARGET_TRIPLET=${TRIPLET})
run(${CMAKE_COMMAND} --build ${build} --config ${CONFIG})

# The executable (in a folder of the configuration with the generators of Visual Studio).
file(GLOB_RECURSE executables ${build}/gui-embedding-example ${build}/gui-embedding-example.exe)
if (NOT executables)
    message(FATAL_ERROR "the example was not built")
endif()
list(GET executables 0 executable)
if (NOT EXISTS ${build}/meters.natives.json)
    message(FATAL_ERROR "the declarations of the module meters were not written")
endif()
execute_process(COMMAND ${executable} --headless --frames 10 --dump-tree ${EXAMPLE}/dashboard.ikui
    RESULT_VARIABLE result OUTPUT_VARIABLE tree ERROR_VARIABLE errors)
if (NOT result EQUAL 0)
    message(FATAL_ERROR "the example failed (${result}):\n${errors}")
endif()
string(REPLACE "\r\n" "\n" tree "${tree}")
file(READ ${EXPECTED} expected)
if (NOT tree STREQUAL expected)
    message(FATAL_ERROR "the tree of the example differs from ${EXPECTED}:\n${tree}")
endif()
file(REMOVE_RECURSE ${WORK})
