# Configuration of the targets of the GUI (U01).

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The warnings, sanitizers and optimizations of the language (IKIZAMA_ENABLE_SANITIZERS, IKIZAMA_WARNINGS_AS_ERRORS,
# ...), applied to a target of the GUI.
function(ikizama_gui_target_options _TARGET)
    _IKIZAMA_FUN_APPLY_BUILD_OPTIONS(${_TARGET})
    if (IKIZAMA_PLATFORM_WIN32)
        set_target_properties(${_TARGET} PROPERTIES FOLDER gui)
    endif()
endfunction()
