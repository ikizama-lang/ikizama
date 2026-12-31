# End-to-end tests of ikizama-gui (U11), as those of the language (ikizama/tests/e2e, whose check.cmake they use): each
# test runs one command and compares its exit code, stdout and stderr with the expected files of this directory
# (IKIZAMA_BLESS=1 rewrites them). The programs are copied into the build directory and run there with relative paths.
# Headless: no window of the system, virtual time; only the screenshot needs a GPU device (skipped without one).

set(GUI_E2E_DIR ${CMAKE_CURRENT_BINARY_DIR}/work)
file(MAKE_DIRECTORY ${GUI_E2E_DIR})
file(GLOB GUI_E2E_PROGRAMS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/*.iki
    ${CMAKE_CURRENT_LIST_DIR}/*.ikui ${CMAKE_CURRENT_LIST_DIR}/*.ikb ${CMAKE_CURRENT_LIST_DIR}/*.drive)
foreach (program ${GUI_E2E_PROGRAMS})
    configure_file(${CMAKE_CURRENT_LIST_DIR}/${program} ${GUI_E2E_DIR}/${program} COPYONLY)
endforeach()
foreach (example counter.iki counter.ikui stopwatch.ikui palette.ikui theme.ikui coffee.ikui gallery.ikui motion.ikui
    states.ikui library.ikui project.ikui dragdrop.ikui embedding/dashboard.ikui todo.ikui converter.ikui
    editor/editor.ikui editor/syntax.iki)
    configure_file(${CMAKE_CURRENT_LIST_DIR}/../../examples/${example} ${GUI_E2E_DIR}/${example} COPYONLY)
endforeach()
# U05: the images of the examples (the page of the images of the gallery).
file(GLOB GUI_E2E_IMAGES CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../../examples/images/*)
foreach (image ${GUI_E2E_IMAGES})
    get_filename_component(name ${image} NAME)
    configure_file(${image} ${GUI_E2E_DIR}/images/${name} COPYONLY)
endforeach()
# The showcase: the application, its core and the report on the terminal.
set(GUI_KAKEIBO_DIR ${CMAKE_CURRENT_LIST_DIR}/../../examples/kakeibo)
file(GLOB_RECURSE GUI_E2E_KAKEIBO CONFIGURE_DEPENDS RELATIVE ${GUI_KAKEIBO_DIR} ${GUI_KAKEIBO_DIR}/*.iki
    ${GUI_KAKEIBO_DIR}/*.ikui)
foreach (source ${GUI_E2E_KAKEIBO})
    configure_file(${GUI_KAKEIBO_DIR}/${source} ${GUI_E2E_DIR}/kakeibo/${source} COPYONLY)
endforeach()
set(GUI_E2E_CHECK ${CMAKE_CURRENT_LIST_DIR}/../../../ikizama/tests/e2e/check.cmake)

# gui_e2e(<name> EXIT <code> COMMAND <tool> <args>... [STDOUT <file>] [STDERR <file>] [STDOUT_REGEX <regex>]
#         [STDERR_REGEX <regex>] [SETUP <fixture>] [REQUIRES <fixture>] [INPUT <file>] [SKIP_REGEX <regex>] [LOCK <resource>])
# <tool> is ikizama-gui, ikizamac or ikizama-dev.
function(gui_e2e NAME)
    cmake_parse_arguments(E2E "" "EXIT;STDOUT;STDERR;STDOUT_REGEX;STDERR_REGEX;SETUP;INPUT;SKIP_REGEX;LOCK" "COMMAND;REQUIRES" ${ARGN})
    list(POP_FRONT E2E_COMMAND tool)
    if (tool STREQUAL "ikizama-gui")
        set(tool gui-runner)
    elseif (tool STREQUAL "ikizama-dev")
        set(tool ikizamadev)
    endif()
    string(JOIN "|" command "$<TARGET_FILE:${tool}>" ${E2E_COMMAND})
    foreach (stream STDOUT STDERR)
        if (E2E_${stream})
            set(E2E_${stream} ${CMAKE_CURRENT_LIST_DIR}/${E2E_${stream}})
        endif()
    endforeach()
    add_test(NAME gui_e2e_${NAME}
        COMMAND ${CMAKE_COMMAND}
            "-DCOMMAND=${command}"
            "-DWORKDIR=${GUI_E2E_DIR}"
            "-DEXIT=${E2E_EXIT}"
            "-DSTDOUT=${E2E_STDOUT}"
            "-DSTDERR=${E2E_STDERR}"
            "-DSTDOUT_REGEX=${E2E_STDOUT_REGEX}"
            "-DSTDERR_REGEX=${E2E_STDERR_REGEX}"
            "-DINPUT=$<$<BOOL:${E2E_INPUT}>:${CMAKE_CURRENT_LIST_DIR}/${E2E_INPUT}>"
            -P ${GUI_E2E_CHECK}
    )
    set_tests_properties(gui_e2e_${NAME} PROPERTIES LABELS gui)
    if (E2E_SETUP)
        set_tests_properties(gui_e2e_${NAME} PROPERTIES FIXTURES_SETUP ${E2E_SETUP})
    endif()
    if (E2E_REQUIRES)
        set_tests_properties(gui_e2e_${NAME} PROPERTIES FIXTURES_REQUIRED "${E2E_REQUIRES}")
    endif()
    if (E2E_LOCK)
        set_tests_properties(gui_e2e_${NAME} PROPERTIES RESOURCE_LOCK ${E2E_LOCK})
    endif()
    if (E2E_SKIP_REGEX)
        set_tests_properties(gui_e2e_${NAME} PROPERTIES SKIP_REGULAR_EXPRESSION ${E2E_SKIP_REGEX})
    endif()
endfunction()

# The command line.
gui_e2e(version EXIT 0 COMMAND ikizama-gui --version STDOUT_REGEX "^ikizama-gui [0-9]")
gui_e2e(help EXIT 0 COMMAND ikizama-gui --help STDOUT_REGEX "^Usage: ikizama-gui ")
gui_e2e(usage EXIT 64 COMMAND ikizama-gui --frames STDOUT_REGEX "^$")
gui_e2e(no_input EXIT 66 COMMAND ikizama-gui --headless missing.iki STDERR no_input.stderr)

# A program: its textual tree at the end, its arguments, its exit code, the declarations of the module.
gui_e2e(tree EXIT 0 COMMAND ikizama-gui --headless --frames 3 --dump-tree counter.iki
    STDOUT counter.tree STDERR empty.stderr)
gui_e2e(tree_properties EXIT 0 COMMAND ikizama-gui --headless --frames 3 --dump-tree=properties counter.iki
    STDOUT counter_properties.tree STDERR empty.stderr)
# U19: the examples and the controls have the layout of the formatter.
gui_e2e(formatted EXIT 0 COMMAND ikizama-dev fmt --check ${CMAKE_CURRENT_LIST_DIR}/../../examples
    ${CMAKE_CURRENT_LIST_DIR}/../../lib STDOUT_REGEX "^$")
# The examples of gui/examples run without warnings.
foreach (example stopwatch palette motion states)
    gui_e2e(example_${example} EXIT 0 COMMAND ikizama-gui --headless --frames 3 --dump-tree ${example}.ikui
        STDOUT ${example}.tree STDERR empty.stderr)
endforeach()
# U20: the controls, embedded in ikizama-gui: the page of the theme dark and compact from the command line; its appearance
# changed by `drive`; compiled by ikizamac with the library of the build, then run from its .ikb file.
gui_e2e(example_theme EXIT 0 COMMAND ikizama-gui --headless --frames 3 --appearance "dark compact" --dump-tree theme.ikui
    STDOUT theme.tree STDERR empty.stderr)
gui_e2e(appearance_usage EXIT 64 COMMAND ikizama-gui --headless --appearance darker theme.ikui STDOUT_REGEX "^$")
gui_e2e(appearance_drive EXIT 2 COMMAND ikizama-gui drive --no-gpu theme.ikui --script appearance.drive
    STDOUT appearance.transcript STDERR empty.stderr)
gui_e2e(controls_compile EXIT 0 COMMAND ikizamac
    --natives $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_NATIVES_FILE>
    --lib-path $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_LIBRARY_PATH> -o theme.ikb theme.ikui
    STDERR empty.stderr SETUP gui_theme_ikb)
gui_e2e(write_libraries EXIT 0 COMMAND ikizama-gui --write-libraries written STDERR empty.stderr SETUP gui_written)
gui_e2e(written_library EXIT 0 COMMAND ikizama-dev disasm
    --natives $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_NATIVES_FILE> written/controls.ikl
    STDOUT_REGEX "^== library controls [0-9]" REQUIRES gui_written)
gui_e2e(controls_run_ikb EXIT 0 COMMAND ikizama-gui --headless --frames 3 --appearance "dark compact" --dump-tree
    theme.ikb STDOUT theme.tree STDERR empty.stderr REQUIRES gui_theme_ikb)
# U21: the form made of the controls, driven; every page of the gallery runs without warnings.
gui_e2e(example_coffee EXIT 0 COMMAND ikizama-gui drive --no-gpu coffee.ikui --script coffee.drive
    STDOUT coffee.transcript STDERR empty.stderr)
gui_e2e(example_gallery EXIT 0 COMMAND ikizama-gui --headless --frames 3 --dump-tree gallery.ikui
    STDOUT_REGEX "^@1 Item \\[0,0 940x720\\]" STDERR empty.stderr)
# U21b: the tabs of the gallery that scroll in a narrow window, driven.
gui_e2e(gallery_tabs EXIT 0 COMMAND ikizama-gui drive --no-gpu gallery.ikui --script gallery_tabs.drive
    STDOUT gallery_tabs.transcript STDERR empty.stderr)
# U23: the lists, driven.
gui_e2e(example_library EXIT 0 COMMAND ikizama-gui drive --no-gpu library.ikui --script library.drive
    STDOUT library.transcript STDERR empty.stderr)
# U23b: the tree, driven.
gui_e2e(example_project EXIT 0 COMMAND ikizama-gui drive --no-gpu project.ikui --script project.drive
    STDOUT project.transcript STDERR empty.stderr)
# U24: the popups, the dialogs and the windows, driven.
gui_e2e(gallery_dialogs EXIT 2 COMMAND ikizama-gui drive --no-gpu gallery.ikui --script dialogs.drive
    STDOUT dialogs.transcript STDERR empty.stderr)
# U25: the actions and the menus, driven.
gui_e2e(gallery_menus EXIT 0 COMMAND ikizama-gui drive --no-gpu gallery.ikui --script menus.drive
    STDOUT menus.transcript STDERR empty.stderr)
# U26: drag and drop and the clipboard, driven.
gui_e2e(example_dragdrop EXIT 0 COMMAND ikizama-gui drive --no-gpu dragdrop.ikui --script dragdrop.drive
    STDOUT dragdrop.transcript STDERR empty.stderr)
# U29: the applications of the examples, driven as a person uses them; the pages of the gallery added for them.
gui_e2e(example_todo EXIT 0 COMMAND ikizama-gui drive --no-gpu todo.ikui --script todo.drive
    STDOUT todo.transcript STDERR empty.stderr)
gui_e2e(example_converter EXIT 0 COMMAND ikizama-gui drive --no-gpu converter.ikui --script converter.drive
    STDOUT converter.transcript STDERR empty.stderr)
gui_e2e(example_editor EXIT 0 COMMAND ikizama-gui drive --no-gpu editor/editor.ikui --script editor.drive
    STDOUT editor.transcript STDERR empty.stderr)
gui_e2e(gallery_desktop EXIT 0 COMMAND ikizama-gui drive --no-gpu gallery.ikui --script gallery_desktop.drive
    STDOUT gallery_desktop.transcript STDERR empty.stderr)
# U29: they start and show their first frame without warnings.
foreach (example todo converter)
    gui_e2e(example_${example}_start EXIT 0 COMMAND ikizama-gui --headless --frames 3 ${example}.ikui
        STDOUT empty.stderr STDERR empty.stderr)
endforeach()
gui_e2e(example_editor_start EXIT 0 COMMAND ikizama-gui --headless --frames 3 editor/editor.ikui
    STDOUT empty.stderr STDERR empty.stderr)
# The showcase (examples/kakeibo): driven and started as the others; the tests of its core and its report on the terminal,
# which need no window, by ikizama-dev.
# A command on more than 100,000 entries takes long in a build with the sanitizers.
gui_e2e(example_kakeibo EXIT 0 COMMAND ikizama-gui drive --no-gpu --timeout 600 kakeibo/kakeibo.ikui --script kakeibo.drive
    STDOUT kakeibo.transcript STDERR empty.stderr)
# Its frames: enough to make the sample ledger, a part at each one.
gui_e2e(example_kakeibo_start EXIT 0 COMMAND ikizama-gui --headless --frames 150 kakeibo/kakeibo.ikui
    STDOUT empty.stderr STDERR empty.stderr)
gui_e2e(example_kakeibo_core EXIT 0 COMMAND ikizama-dev test kakeibo/core/tests.iki STDOUT_REGEX "11 passed, 0 failed")
gui_e2e(example_kakeibo_report EXIT 0 COMMAND ikizama-dev run kakeibo/report.iki -- --sample --month 2026-10
    STDOUT kakeibo_report.stdout STDERR empty.stderr)
gui_e2e(container_catalog EXIT 0 COMMAND ikizama-dev components
    --natives $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_NATIVES_FILE>
    --lib-path $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_LIBRARY_PATH> gallery.ikui
    STDOUT_REGEX "\"container\":\"view\"" STDERR empty.stderr)
gui_e2e(example_counter EXIT 0 COMMAND ikizama-gui --headless --frames 3 --dump-tree counter.ikui
    STDOUT counter_component.tree STDERR empty.stderr)
# U18: a file of components: driven (with the places of its objects in the source), tested, described for the tools,
# compiled (without the places: --no-debug-info) and run from its .ikb file.
gui_e2e(component_drive EXIT 0 COMMAND ikizama-gui drive --no-gpu shelf.ikui --script shelf.drive
    STDOUT shelf.transcript STDERR empty.stderr)
gui_e2e(component_test EXIT 0 COMMAND ikizama-gui test --no-gpu shelf.ikui STDOUT_REGEX "ok +clicksACard")
gui_e2e(component_catalog EXIT 0 COMMAND ikizama-dev components
    --natives $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_NATIVES_FILE> shelf.ikui STDOUT shelf.json STDERR empty.stderr)
gui_e2e(component_compile EXIT 0 COMMAND ikizamac --natives $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_NATIVES_FILE>
    --no-debug-info -o shelf.ikb shelf.ikui SETUP gui_shelf_ikb)
gui_e2e(component_run_ikb EXIT 0 COMMAND ikizama-gui --headless --frames 3 --dump-tree=properties shelf.ikb
    STDOUT shelf.tree STDERR empty.stderr REQUIRES gui_shelf_ikb)
gui_e2e(component_error EXIT 1 COMMAND ikizama-gui --headless component_error.ikui STDERR component_error.stderr)
gui_e2e(arguments EXIT 0 COMMAND ikizama-gui --headless arguments.iki one "two words"
    STDOUT arguments.stdout STDERR empty.stderr)
gui_e2e(exit_code EXIT 5 COMMAND ikizama-gui --headless exit_code.iki STDERR empty.stderr)
gui_e2e(write_natives EXIT 0 COMMAND ikizama-gui --write-natives - STDOUT_REGEX "\"name\": \"ui\"")

# The errors, as ikizama-dev run prints them: compile (1), runtime of the top level (2), of a handler (the application
# goes on), a .ikb file that is not one (3).
gui_e2e(compile_error EXIT 1 COMMAND ikizama-gui --headless compile_error.iki STDERR compile_error.stderr)
gui_e2e(runtime_error EXIT 2 COMMAND ikizama-gui --headless runtime_error.iki STDERR runtime_error.stderr)
gui_e2e(handler_error EXIT 0 COMMAND ikizama-gui --headless handler_error.iki
    STDOUT handler_error.stdout STDERR handler_error.stderr)
gui_e2e(invalid_bytecode EXIT 3 COMMAND ikizama-gui --headless invalid.ikb)

# T80: compiled by ikizamac with the declarations the runner writes, then run from the .ikb file.
gui_e2e(compile_counter EXIT 0 COMMAND ikizamac --natives $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_NATIVES_FILE>
    -o counter.ikb counter.iki SETUP gui_counter_ikb)
gui_e2e(run_counter_ikb EXIT 0 COMMAND ikizama-gui --headless --frames 3 --dump-tree counter.ikb
    STDOUT counter.tree STDERR empty.stderr REQUIRES gui_counter_ikb)

# The pixels: skipped without a GPU device.
gui_e2e(screenshot EXIT 0 COMMAND ikizama-gui --headless --frames 3 --screenshot counter.png counter.iki
    STDERR empty.stderr SKIP_REGEX "no screenshot: no GPU device")

# The tests of an application (U12, ../apps has the ones that pass): the failures as text and JSON (--no-gpu: the same
# files on every machine), the list, the command line.
gui_e2e(test_failures EXIT 2 COMMAND ikizama-gui test --no-gpu failing_tests.iki
    STDOUT failing_tests.stdout STDERR empty.stderr LOCK gui_failing_tests)
gui_e2e(test_json EXIT 2 COMMAND ikizama-gui test --no-gpu --format=json --only passes --only severalItems
    failing_tests.iki STDOUT failing_tests.json STDERR empty.stderr LOCK gui_failing_tests)
gui_e2e(test_list EXIT 0 COMMAND ikizama-gui test --list failing_tests.iki STDOUT failing_tests.list)
gui_e2e(test_compile_error EXIT 1 COMMAND ikizama-gui test compile_error.iki STDOUT_REGEX "1 file did not run")
gui_e2e(test_help EXIT 0 COMMAND ikizama-gui test --help STDOUT_REGEX "^Usage: ikizama-gui test ")
gui_e2e(test_usage EXIT 64 COMMAND ikizama-gui test --only STDOUT_REGEX "^$")
gui_e2e(test_no_input EXIT 66 COMMAND ikizama-gui test missing.iki STDOUT_REGEX "^$")

# The debug adapter with its framing: a program that does not compile (its diagnostics in an output event), disconnect
# (DebugRunnerTests debug the programs).
gui_e2e(dap_session EXIT 0 COMMAND ikizama-gui --dap --headless INPUT dap_session.input STDERR empty.stderr
    STDOUT_REGEX "the program has errors")

# U32: the preview with the protocol of the editor on stdin and stdout: the components of the file, its tree, the object
# at a point, another component, a method that is not there; the end of the input ends it (PreviewTests try the rest).
# The options of the preview without it.
gui_e2e(preview_session EXIT 0 COMMAND ikizama-gui --preview --stdio --headless preview.ikui INPUT preview_session.input
    STDOUT_REGEX "\"kind\":\"started\".*\"shown\":\"Main\".*\"id\":1.*@2 Card .*\"path\":\"Main/Card\".*\"shown\":\"TwoCards\".*A title much too long.*\"code\":-32601")
gui_e2e(preview_usage EXIT 64 COMMAND ikizama-gui --design preview.ikui STDOUT_REGEX "^$")
# U36: the canvas of the visual editor, in design mode: a click selects the second card, the editor selects the two cards
# (their items in the answer), Esc selects the component, another size of the window.
gui_e2e(preview_design_session EXIT 0
    COMMAND ikizama-gui --preview --stdio --headless --design --component TwoCards preview.ikui
    INPUT preview_design_session.input
    STDOUT_REGEX "preview/selected.*\"path\":\"TwoCards/Card#2\".*\"paths\":.\"TwoCards/Card\",\"TwoCards/Card#2\".,\"items\".*\"id\":3.*preview/selected.*\"path\":\"TwoCards\".*\"id\":5")

# U37: the profile of an application: the slow binding with its place, the frames in the file; the lines while it runs;
# nothing for a program that does not compile.
gui_e2e(profile EXIT 0 COMMAND ikizama-gui --headless --frames 30 --profile gui_profile.cpuprofile
    --profile-memory gui_profile.heapprofile slow_frames.ikui
    STDERR_REGEX "^frames: [0-9]+, [0-9]+ slower than 16.7 ms\n.*ms  binding Text.text  slow_frames.ikui:21\n.*\nprofile: .*busy  slow_frames.ikui:6\n.*written to gui_profile.cpuprofile\n.*memory: .*written to gui_profile.heapprofile\n$"
    SETUP gui_profile)
add_test(NAME gui_e2e_profile_file COMMAND ${CMAKE_COMMAND} -DFILE=${GUI_E2E_DIR}/gui_profile.cpuprofile
    -P ${CMAKE_CURRENT_LIST_DIR}/check_frames.cmake)
set_tests_properties(gui_e2e_profile_file PROPERTIES LABELS gui FIXTURES_REQUIRED gui_profile)
gui_e2e(profile_compile_error EXIT 1 COMMAND ikizama-gui --headless --profile never.cpuprofile compile_error.iki
    STDERR compile_error.stderr)
gui_e2e(profile_not_writable EXIT 73 COMMAND ikizama-gui --headless --frames 3 --profile missing/p.cpuprofile counter.iki
    STDERR_REGEX "error: cannot write the profile 'missing/p.cpuprofile'\n$")
gui_e2e(profile_usage EXIT 64 COMMAND ikizama-gui --profile p.cpuprofile STDOUT_REGEX "^$")
gui_e2e(drive_frames EXIT 0 COMMAND ikizama-gui drive --no-gpu slow_frames.ikui --script slow_frames.drive
    STDOUT_REGEX "ok: frames: [0-9]+, [0-9]+ slower than 16.7 ms\n.*binding Text.text  slow_frames.ikui:21\n.*> frames\nok: frames: ")

# U12b: an application driven from outside. The transcripts of scripts (--no-gpu: the same on every machine), the
# answers as JSON, the commands that fail, the problems of a layout made wrong on purpose; a script written as a test
# (--to-test), which passes once its snapshot is written.
gui_e2e(drive_script EXIT 0 COMMAND ikizama-gui drive --no-gpu counter.iki --script drive_counter.drive
    STDOUT drive_counter.transcript STDERR empty.stderr)
gui_e2e(drive_stdin EXIT 0 COMMAND ikizama-gui drive --no-gpu counter.iki INPUT drive_counter.drive
    STDOUT drive_stdin.stdout STDERR empty.stderr)
gui_e2e(drive_errors EXIT 2 COMMAND ikizama-gui drive --no-gpu counter.iki --script drive_errors.drive
    STDOUT drive_errors.transcript STDERR empty.stderr)
gui_e2e(drive_json EXIT 0 COMMAND ikizama-gui drive --no-gpu --json counter.iki INPUT drive_json.input
    STDOUT drive_json.stdout STDERR empty.stderr)
gui_e2e(drive_layout EXIT 2 COMMAND ikizama-gui drive --no-gpu layout_wrong.iki --script layout_wrong.drive
    STDOUT layout_wrong.transcript STDERR empty.stderr)
gui_e2e(drive_to_test EXIT 0 COMMAND ikizama-gui drive --no-gpu counter.iki --script drive_record.drive
    --to-test counter_recorded.iki STDOUT_REGEX "> settle" STDERR empty.stderr SETUP gui_recorded_test)
gui_e2e(drive_recorded_bless EXIT 0 COMMAND ikizama-gui test --no-gpu --bless counter_recorded.iki
    STDOUT_REGEX "1 passed" REQUIRES gui_recorded_test SETUP gui_recorded_snapshot)
gui_e2e(drive_recorded EXIT 0 COMMAND ikizama-gui test --no-gpu counter_recorded.iki
    STDOUT_REGEX "1 passed" REQUIRES gui_recorded_test gui_recorded_snapshot)
gui_e2e(drive_help EXIT 0 COMMAND ikizama-gui drive --help STDOUT_REGEX "^Usage: ikizama-gui drive ")
gui_e2e(drive_usage EXIT 64 COMMAND ikizama-gui drive --to-test x.iki counter.iki STDOUT_REGEX "^$")
gui_e2e(drive_no_input EXIT 66 COMMAND ikizama-gui drive missing.iki STDOUT_REGEX "^$")
gui_e2e(drive_compile_error EXIT 1 COMMAND ikizama-gui drive compile_error.iki STDERR compile_error.stderr
    STDOUT_REGEX "^error\\[E0300\\]: mismatched types\nthe application ended with the exit code 1\n")
# The pixels, with the references of the items that take the mouse: skipped without a GPU device.
gui_e2e(drive_screenshot EXIT 0 COMMAND ikizama-gui drive counter.iki INPUT drive_screenshot.input
    STDOUT_REGEX "ok: 360x240 pixels\ndrive_screenshot.png\n3 items annotated\n.*ok: 16x28 pixels\ndrive_button.png"
    SKIP_REGEX "no GPU device")
gui_e2e(mcp_help EXIT 0 COMMAND ikizama-gui mcp --help STDOUT_REGEX "^Usage: ikizama-gui mcp ")
gui_e2e(mcp_usage EXIT 64 COMMAND ikizama-gui mcp --json STDOUT_REGEX "^$")

# U30: the example of an application in C++ (gui/examples/embedding): run headless (its tree, with the readings that the
# application posts); its interface compiled by ikizamac with the declarations that ikizama_gui_natives() writes, then
# run from the .ikb file; built against the installed package (package.cmake: an installation, a configuration and a
# build of their own, about a minute).
gui_e2e(example_embedding EXIT 0 COMMAND gui-embedding-example --headless --frames 10 --dump-tree
    embedding/dashboard.ikui STDOUT embedding.tree STDERR empty.stderr)
gui_e2e(example_embedding_compile EXIT 0 COMMAND ikizamac --natives $<TARGET_PROPERTY:meters-natives,IKIZAMA_NATIVES_FILE>
    --lib-path $<TARGET_PROPERTY:gui-with-controls,IKIZAMA_LIBRARY_PATH> -o embedding/dashboard.ikb
    embedding/dashboard.ikui STDERR empty.stderr SETUP gui_embedding_ikb)
gui_e2e(example_embedding_ikb EXIT 0 COMMAND gui-embedding-example --headless --frames 10 --dump-tree
    embedding/dashboard.ikb STDOUT embedding.tree STDERR empty.stderr REQUIRES gui_embedding_ikb)
add_test(NAME gui_e2e_embedding_package
    COMMAND ${CMAKE_COMMAND}
        -DBUILD=${CMAKE_BINARY_DIR}
        -DCONFIG=$<CONFIG>
        -DEXAMPLE=${CMAKE_CURRENT_LIST_DIR}/../../examples/embedding
        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/package
        -DGENERATOR=${CMAKE_GENERATOR}
        -DPLATFORM=${CMAKE_GENERATOR_PLATFORM}
        -DCXX=${CMAKE_CXX_COMPILER}
        -DTOOLCHAIN=${CMAKE_TOOLCHAIN_FILE}
        -DVCPKG_INSTALLED=${VCPKG_INSTALLED_DIR}
        -DTRIPLET=${VCPKG_TARGET_TRIPLET}
        -DEXPECTED=${CMAKE_CURRENT_LIST_DIR}/embedding.tree
        -P ${CMAKE_CURRENT_LIST_DIR}/package.cmake)
set_tests_properties(gui_e2e_embedding_package PROPERTIES LABELS gui TIMEOUT 900)
ikizama_gui_use_test_driver()
