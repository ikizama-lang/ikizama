# Tests of the GUI (U01); label "gui" (`ctest -L gui`). The GPU tests draw offscreen and are skipped without a device.
add_executable(guitests)
ikizama_gui_target_options(guitests)
target_sources(guitests PRIVATE
    gputest.h
    rendertest.h
    textfonts.h
    animationscripttests.cpp
    animationtests.cpp
    applicationtests.cpp
    accessibilitytests.cpp
    apptestingtests.cpp
    batchertests.cpp
    bindingtests.cpp
    commandlinetests.cpp
    componenttests.cpp
    controlstests.cpp
    designertests.cpp
    debugrunnertests.cpp
    dependenciestests.cpp
    doctests.cpp
    drivetests.cpp
    embeddingtests.cpp
    eventqueuetests.cpp
    fonttests.cpp
    frametests.cpp
    gputests.cpp
    inputtests.cpp
    itemrendertests.cpp
    itemtests.cpp
    layoutsolvertests.cpp
    layoutrendertests.cpp
    layouttests.cpp
    desktoptests.cpp
    dragdroptests.cpp
    menutests.cpp
    hotreloadtests.cpp
    previewtests.cpp
    profiletests.cpp
    moduletests.cpp
    performancetests.cpp
    popuptests.cpp
    reactivetests.cpp
    imageitemtests.cpp
    imagerendertests.cpp
    renderertests.cpp
    scenegraphtests.cpp
    statetests.cpp
    texteditor.h
    textdocumenttests.cpp
    textedittests.cpp
    textstylestests.cpp
    toolstests.cpp
    viewscripttests.cpp
    treescripttests.cpp
    viewtests.cpp
    textlayouttests.cpp
    texttests.cpp
)
target_link_libraries(guitests PRIVATE
    ikizama::gui
    # U06: the counter of the allocations (it replaces the global operator new of the tests).
    gui-allocation-counter
    SDL3_image::SDL3_image
    # U35: the language server, for the requests of the visual editor.
    ikizama::lsp
    ikizama::dep::gtest
    ikizama::dep::gtest_main
)
target_compile_definitions(guitests PRIVATE
    IKIZAMA_GUI_TEST_DIR="${CMAKE_CURRENT_BINARY_DIR}/output"
    IKIZAMA_GUI_REFERENCES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/references"
    IKIZAMA_GUI_TEST_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts"
    IKIZAMA_GUI_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../examples"
    IKIZAMA_GUI_DOCS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../docs"
    IKIZAMA_GUI_APPS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/apps"
    IKIZAMA_GUI_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../src"
    IKIZAMA_GUI_TESTS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    # U35: where the controls are compiled (controls.ikl), for the language server.
    IKIZAMA_GUI_LIBRARY_DIR="$<TARGET_PROPERTY:gui-with-controls,IKIZAMA_LIBRARY_PATH>"
)
if (IKIZAMA_GUI_TEST_DRIVER)
    # Also when guitests is run by itself (gputests.cpp).
    target_compile_definitions(guitests PRIVATE IKIZAMA_GUI_TEST_DRIVER="${IKIZAMA_GUI_TEST_DRIVER}")
endif()
# U04: the tests see FreeType and HarfBuzz (text/fontimpl.h).
target_link_libraries(guitests PRIVATE Freetype::Freetype harfbuzz::harfbuzz)
add_test(NAME gui_guitests COMMAND guitests)
set_tests_properties(gui_guitests PROPERTIES LABELS gui)
# U12: the tests of the applications of apps/, run by `ikizama-gui test` (docs/testing.md); their snapshots are next to them
# (IKIZAMA_BLESS=1 writes them), also with a step of the GC after every allocation.
# The limit of each test, in seconds of real time, is for a loop that never ends: far from what a slow computer needs.
set(_TEST_SECONDS 300)
if (IKIZAMA_ENABLE_SANITIZERS)
    set(_TEST_SECONDS 900)
endif()
add_test(NAME gui_app_tests COMMAND gui-runner test --timeout ${_TEST_SECONDS} apps
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME gui_app_tests_gcstress COMMAND gui-runner test --timeout ${_TEST_SECONDS} --no-gpu apps
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
# One after the other: a failure writes its files in the same folder.
set_tests_properties(gui_app_tests gui_app_tests_gcstress PROPERTIES LABELS gui RESOURCE_LOCK gui_app_tests
    # Minutes in a Debug build: more than the limit of the presets on a computer that does something else too.
    TIMEOUT 3600)
set_tests_properties(gui_app_tests_gcstress PROPERTIES ENVIRONMENT "IKIZAMA_GC_STRESS=1")
# T91: random input to the examples (random/random_input.py); skipped without Python.
find_package(Python3 COMPONENTS Interpreter QUIET)
if (Python3_Interpreter_FOUND)
    add_test(NAME gui_random_input COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/random/random_input.py
             --runner $<TARGET_FILE:gui-runner> --keep ${CMAKE_CURRENT_BINARY_DIR}/random)
    set_tests_properties(gui_random_input PROPERTIES LABELS "gui;long" TIMEOUT 1500
                         ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1")
endif()
ikizama_gui_use_test_driver()
add_subdirectory(e2e)
