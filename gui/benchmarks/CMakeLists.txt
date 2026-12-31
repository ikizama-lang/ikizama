# U06: the benchmark of the GUI, ikizama-gui-bench (docs/performance.md): the scenarios of scenarios/ run headless through
# the whole stack. Built with the GUI, never installed; the CI runs it (`--quick`) only to see that it works.

# The counter of the allocations of each thread (replaces the global operator new of the program that links it): the
# benchmark and the tests of the GUI.
add_library(gui-allocation-counter OBJECT allocationcounter.h allocationcounter.cpp)
ikizama_gui_target_options(gui-allocation-counter)
target_include_directories(gui-allocation-counter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(gui-bench main.cpp)
ikizama_gui_target_options(gui-bench)
set_target_properties(gui-bench PROPERTIES OUTPUT_NAME ikizama-gui-bench)
target_link_libraries(gui-bench PRIVATE ikizama::gui ikizama::common gui-allocation-counter)
target_compile_definitions(gui-bench PRIVATE
    IKIZAMA_GUI_BENCH_SCENARIOS="${CMAKE_CURRENT_SOURCE_DIR}/scenarios"
    IKIZAMA_GUI_BENCH_EXAMPLES="${CMAKE_CURRENT_SOURCE_DIR}/../examples"
    IKIZAMA_GUI_BENCH_RUNNER="$<TARGET_FILE:gui-runner>"
)
# The scenarios in the IDEs.
target_sources(gui-bench PRIVATE
    scenarios/animate.ikui
    scenarios/animations.ikui
    scenarios/animations-vm.ikui
    scenarios/boxes.iki
    scenarios/empty.iki
    scenarios/images.iki
    scenarios/list.ikui
    scenarios/list-pages.ikui
    scenarios/scroll.iki
    scenarios/table.ikui
    scenarios/texts.iki
    scenarios/tree.ikui
)
set_source_files_properties(
    scenarios/animate.ikui scenarios/animations.ikui scenarios/animations-vm.ikui scenarios/boxes.iki scenarios/empty.iki
    scenarios/images.iki scenarios/list.ikui scenarios/list-pages.ikui scenarios/scroll.iki scenarios/table.ikui
    scenarios/texts.iki scenarios/tree.ikui
    PROPERTIES HEADER_FILE_ONLY ON
)

if (IKIZAMA_BUILD_TESTS)
    add_test(NAME gui_bench COMMAND gui-bench --quick --offscreen)
    set_tests_properties(gui_bench PROPERTIES LABELS gui)
    ikizama_gui_use_test_driver()
endif()
