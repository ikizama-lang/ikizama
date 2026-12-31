# The GPU driver of the tests: the reference images are drawn with lavapipe, the software Vulkan of Mesa, and other
# drivers differ from them by a few pixels. Where it is installed (Linux) the tests always use it, whatever the GPU of the
# machine; -DIKIZAMA_GUI_TEST_DRIVER= (empty) gives them the driver of the system.
if (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT DEFINED IKIZAMA_GUI_TEST_DRIVER)
    file(GLOB drivers /usr/share/vulkan/icd.d/lvp_icd*.json)
    set(driver "")
    if (drivers)
        list(GET drivers 0 driver)
        # The cache only when found: a driver installed later is found by the next configure.
        set(IKIZAMA_GUI_TEST_DRIVER "${driver}" CACHE STRING "Vulkan driver (its .json) of the tests of the GUI")
    else()
        message(STATUS "lavapipe not found: the tests of the GUI use the GPU driver of the system")
    endif()
endif()

# Gives the driver to every test of the current directory: to be called after they are added.
function(ikizama_gui_use_test_driver)
    if (IKIZAMA_GUI_TEST_DRIVER)
        get_property(tests DIRECTORY PROPERTY TESTS)
        if (tests)
            set_property(TEST ${tests} APPEND PROPERTY ENVIRONMENT "VK_DRIVER_FILES=${IKIZAMA_GUI_TEST_DRIVER}")
        endif()
    endif()
endfunction()
