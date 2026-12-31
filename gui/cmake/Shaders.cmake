# U03: the shaders of the GUI. The HLSL sources
# (shaders/*.<stage>.hlsl, stage vert or frag) are compiled offline by SDL_shadercross into shaders/compiled/
# (SPIR-V for Vulkan, MSL for Metal, DXIL for Direct3D 12, JSON with the resources of the shader), which is in the
# repository: the tool needs DXC, which vcpkg has only for Windows and Linux. Every build embeds the compiled files in
# the library (ikizama_gui_embed_shaders).
#
#   cmake --preset linux-gcc-debug -DIKIZAMA_BUILD_GUI=ON -DIKIZAMA_GUI_SHADER_TOOLS=ON
#   cmake --build --preset linux-gcc-debug --target ikizama-gui-shaders

set(IKIZAMA_GUI_SHADER_FORMATS spv msl dxil json)

function(ikizama_gui_shader_sources _DIRECTORY _OUT)
    file(GLOB _SOURCES CONFIGURE_DEPENDS ${_DIRECTORY}/*.vert.hlsl ${_DIRECTORY}/*.frag.hlsl)
    list(SORT _SOURCES)
    set(${_OUT} ${_SOURCES} PARENT_SCOPE)
endfunction()

# The target ikizama-gui-shaders, which rewrites the compiled shaders in the source tree.
function(ikizama_gui_add_shader_compiler _DIRECTORY)
    find_program(IKIZAMA_GUI_SHADERCROSS shadercross
        PATHS ${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/sdl3-shadercross
        NO_DEFAULT_PATH)
    if (NOT IKIZAMA_GUI_SHADERCROSS)
        message(FATAL_ERROR "IKIZAMA_GUI_SHADER_TOOLS: shadercross not found (the vcpkg feature shader-tools exists "
                            "only on Windows and Linux x64)")
    endif()
    ikizama_gui_shader_sources(${_DIRECTORY} _SOURCES)
    set(_COMMANDS)
    foreach (_SOURCE ${_SOURCES})
        get_filename_component(_NAME ${_SOURCE} NAME_WLE)
        foreach (_FORMAT ${IKIZAMA_GUI_SHADER_FORMATS})
            if (_FORMAT STREQUAL "spv")
                set(_DEST SPIRV)
            else()
                string(TOUPPER ${_FORMAT} _DEST)
            endif()
            list(APPEND _COMMANDS COMMAND ${IKIZAMA_GUI_SHADERCROSS} ${_SOURCE} -s HLSL -d ${_DEST}
                -o ${_DIRECTORY}/compiled/${_NAME}.${_FORMAT})
        endforeach()
    endforeach()
    add_custom_target(ikizama-gui-shaders
        COMMAND ${CMAKE_COMMAND} -E make_directory ${_DIRECTORY}/compiled
        ${_COMMANDS}
        COMMENT "Compiling the shaders of the GUI with SDL_shadercross"
        VERBATIM)
endfunction()

# Generates a C++ source with the compiled shaders of _DIRECTORY (ikizama::gui::shaders::find) and adds it to _TARGET.
function(ikizama_gui_embed_shaders _TARGET _DIRECTORY)
    ikizama_gui_shader_sources(${_DIRECTORY} _SOURCES)
    set(_NAMES)
    set(_INPUTS)
    foreach (_SOURCE ${_SOURCES})
        get_filename_component(_NAME ${_SOURCE} NAME_WLE)
        list(APPEND _NAMES ${_NAME})
        foreach (_FORMAT ${IKIZAMA_GUI_SHADER_FORMATS})
            set(_COMPILED ${_DIRECTORY}/compiled/${_NAME}.${_FORMAT})
            if (NOT EXISTS ${_COMPILED})
                # With the tools, a new shader is compiled by building ikizama-gui-shaders before the library.
                if (IKIZAMA_GUI_SHADER_TOOLS)
                    set(_LEVEL WARNING)
                else()
                    set(_LEVEL FATAL_ERROR)
                endif()
                message(${_LEVEL} "${_COMPILED} is missing: compile the shaders (-DIKIZAMA_GUI_SHADER_TOOLS=ON, target "
                                  "ikizama-gui-shaders, see gui/cmake/Shaders.cmake)")
            endif()
            list(APPEND _INPUTS ${_COMPILED})
        endforeach()
    endforeach()
    set(_OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/shaders.cpp)
    string(REPLACE ";" "," _NAMES_ARGUMENT "${_NAMES}")
    add_custom_command(
        OUTPUT ${_OUTPUT}
        COMMAND ${CMAKE_COMMAND} -DDIRECTORY=${_DIRECTORY}/compiled -DNAMES=${_NAMES_ARGUMENT} -DOUTPUT=${_OUTPUT}
            -P ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/embed-shaders.cmake
        DEPENDS ${_INPUTS} ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/embed-shaders.cmake
        COMMENT "Embedding the shaders of the GUI"
        VERBATIM)
    target_sources(${_TARGET} PRIVATE ${_OUTPUT} ${_SOURCES})
    # Only shown in the project: Visual Studio would compile them by itself, for an old model of shaders.
    set_source_files_properties(${_SOURCES} TARGET_DIRECTORY ${_TARGET} PROPERTIES VS_TOOL_OVERRIDE None)
endfunction()
