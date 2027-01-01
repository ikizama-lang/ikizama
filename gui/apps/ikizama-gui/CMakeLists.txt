# The runner of the applications of the GUI (U02: the windows, the threads and the frame loop with a demo; U10–U11: the
# programs written in Ikizama, the debug adapter). The executable is ikizama-gui (the library is libikizama-gui).
add_executable(gui-runner)
ikizama_gui_target_options(gui-runner)
set_target_properties(gui-runner PROPERTIES OUTPUT_NAME ikizama-gui)
target_sources(gui-runner PRIVATE
    demo.h
    demo.cpp
    inputdemo.h
    inputdemo.cpp
    layoutdemo.h
    layoutdemo.cpp
    main.cpp
)
target_link_libraries(gui-runner PRIVATE ikizama::gui ikizama::lsp)

install(TARGETS gui-runner RUNTIME DESTINATION bin COMPONENT tools)

if (IKIZAMA_BUILD_TESTS)
    # Headless works without a GPU device too (no pixels).
    add_test(NAME gui_runner_headless COMMAND gui-runner --headless --frames 10 --windows 2 --animate)
    set_tests_properties(gui_runner_headless PROPERTIES LABELS gui)
    add_test(NAME gui_runner_layout COMMAND gui-runner --headless --frames 10 --demo layout --rtl --animate)
    set_tests_properties(gui_runner_layout PROPERTIES LABELS gui PASS_REGULAR_EXPRESSION "RowLayout #body")
    add_test(NAME gui_runner_input COMMAND gui-runner --headless --frames 30 --demo input --animate --size 960x640)
    set_tests_properties(gui_runner_input PROPERTIES LABELS gui PASS_REGULAR_EXPRESSION "Flickable #list")
    ikizama_gui_use_test_driver()
endif()
