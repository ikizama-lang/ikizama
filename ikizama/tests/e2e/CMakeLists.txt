# End-to-end tests of the executables (T20): ikizamac -> .ikb -> ikizama, ikizama-dev, wrong command lines. Each test
# runs one command with check.cmake and compares exit code, stdout and stderr with the expected files of this
# directory (*.stdout, *.stderr; IKIZAMA_BLESS=1 rewrites them). The programs are copied in the build directory and
# the commands run there with relative paths, so that the diagnostics do not contain absolute paths.

set(E2E_DIR ${CMAKE_CURRENT_BINARY_DIR}/work)
file(MAKE_DIRECTORY ${E2E_DIR})
file(GLOB_RECURSE E2E_PROGRAMS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/*.iki)
# T44f: the snapshots of the tests too.
file(GLOB_RECURSE E2E_SNAPSHOTS CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/*.txt)
list(FILTER E2E_SNAPSHOTS INCLUDE REGEX "\\.snapshots/[^/]+\\.txt$")
# T77b: the data of a project.
foreach (program ${E2E_PROGRAMS} ${E2E_SNAPSHOTS} projects/uses/data/word.txt)
    configure_file(${CMAKE_CURRENT_LIST_DIR}/${program} ${E2E_DIR}/${program} COPYONLY)
endforeach()

# ikizama_e2e(<name> EXIT <code> COMMAND <tool> <args>... [STDOUT <file>] [STDERR <file>] [STDOUT_REGEX <regex>]
#            [STDERR_REGEX <regex>] [SETUP <fixture>] [REQUIRES <fixture>...] [INPUT <file>] [NOT_WRITTEN <file>])
# <tool> is ikizamac, ikizama, ikizama-dev, ikizama-lsp, ikizama-dap, ikizama-build or ikizama-mcp; INPUT: a file of this directory given as stdin;
# NOT_WRITTEN: a file of the work directory that the command must not make.
function(ikizama_e2e NAME)
    cmake_parse_arguments(E2E "" "EXIT;STDOUT;STDERR;STDOUT_REGEX;STDERR_REGEX;SETUP;INPUT;NOT_WRITTEN" "COMMAND;REQUIRES" ${ARGN})
    list(POP_FRONT E2E_COMMAND tool)
    if (tool STREQUAL "ikizama-dev")
        set(tool ikizamadev)
    elseif (tool STREQUAL "ikizama-lsp")
        set(tool ikizamalsp)
    elseif (tool STREQUAL "ikizama-dap")
        set(tool ikizamadap)
    elseif (tool STREQUAL "ikizama-build")
        set(tool ikizamabuild)
    elseif (tool STREQUAL "ikizama-mcp")
        set(tool ikizamamcp)
    endif()
    string(JOIN "|" command "$<TARGET_FILE:${tool}>" ${E2E_COMMAND})
    foreach (stream STDOUT STDERR)
        if (E2E_${stream})
            set(E2E_${stream} ${CMAKE_CURRENT_LIST_DIR}/${E2E_${stream}})
        endif()
    endforeach()

    add_test(NAME e2e_${NAME}
        COMMAND ${CMAKE_COMMAND}
            "-DCOMMAND=${command}"
            "-DWORKDIR=${E2E_DIR}"
            "-DEXIT=${E2E_EXIT}"
            "-DSTDOUT=${E2E_STDOUT}"
            "-DSTDERR=${E2E_STDERR}"
            "-DSTDOUT_REGEX=${E2E_STDOUT_REGEX}"
            "-DSTDERR_REGEX=${E2E_STDERR_REGEX}"
            "-DNOT_WRITTEN=${E2E_NOT_WRITTEN}"
            "-DINPUT=$<$<BOOL:${E2E_INPUT}>:${CMAKE_CURRENT_LIST_DIR}/${E2E_INPUT}>"
            -P ${CMAKE_CURRENT_LIST_DIR}/check.cmake
    )
    if (E2E_SETUP)
        set_tests_properties(e2e_${NAME} PROPERTIES FIXTURES_SETUP ${E2E_SETUP})
    endif()
    if (E2E_REQUIRES)
        set_tests_properties(e2e_${NAME} PROPERTIES FIXTURES_REQUIRED "${E2E_REQUIRES}")
    endif()
endfunction()

# Compile, then run.
ikizama_e2e(compile_hello EXIT 0 COMMAND ikizamac hello.iki SETUP hello)
ikizama_e2e(run_hello EXIT 0 COMMAND ikizama hello.ikb STDOUT hello.stdout REQUIRES hello)
ikizama_e2e(compile_runtime_error EXIT 0 COMMAND ikizamac runtime_error.iki SETUP runtime_error)
ikizama_e2e(run_runtime_error EXIT 2 COMMAND ikizama runtime_error.ikb
    STDOUT runtime_error.stdout STDERR runtime_error.stderr REQUIRES runtime_error)
ikizama_e2e(compile_no_debug_info EXIT 0 COMMAND ikizamac --no-debug-info -o no_debug_info.ikb runtime_error.iki
    SETUP no_debug_info)
ikizama_e2e(run_no_debug_info EXIT 2 COMMAND ikizama no_debug_info.ikb STDERR no_debug_info.stderr
    REQUIRES no_debug_info)
ikizama_e2e(compile_unicode_path EXIT 0 COMMAND ikizamac "unicodé 日本.iki" -o "unicodé 日本.ikb" SETUP unicode)
ikizama_e2e(run_unicode_path EXIT 0 COMMAND ikizama "unicodé 日本.ikb" STDOUT_REGEX "^unicode path\n$"
    REQUIRES unicode)
ikizama_e2e(disassemble EXIT 0 COMMAND ikizamac --disassemble -o disassemble.ikb hello.iki
    STDOUT_REGEX "== <script> ==.*== greet ==")

# The recursions that end with the stack of the process (E0502): with the stack of the system, and with 1 MB, the one of
# Windows. Not among tests/programs: a collection at every allocation takes seconds on thousands of nested calls.
ikizama_e2e(too_deep EXIT 0 COMMAND ikizama-dev run too_deep.iki STDOUT too_deep.stdout STDERR empty.stderr)
if (UNIX)
    add_test(NAME e2e_too_deep_small_stack
        COMMAND sh -c "ulimit -s 1024 && \"$<TARGET_FILE:ikizamadev>\" run too_deep.iki | cmp - too_deep.stdout"
        WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR})
endif()

# The examples of the repository (examples/) run, without warnings. The benchmark is only compiled: its loop takes
# seconds, minutes under the sanitizers.
foreach (example hello basics functions classes tour catalog)
    ikizama_e2e(example_${example} EXIT 0 COMMAND ikizama-dev run ${PROJECT_SOURCE_DIR}/examples/${example}.iki
        STDOUT example_${example}.stdout STDERR empty.stderr)
endforeach()
# The embedding example (T45): an application with its own library and class of the host.
if (IKIZAMA_BUILD_EXAMPLES)
    ikizama_e2e(example_embedding EXIT 0 COMMAND embedding-example ${PROJECT_SOURCE_DIR}/examples/embedding/scene.iki
        STDOUT example_embedding.stdout STDERR empty.stderr)
    # T80: the scene compiled by ikizamac with the declarations of `stage` written by the build (ikizama_natives()),
    # then run by the application.
    ikizama_e2e(example_embedding_natives_compile EXIT 0
        COMMAND ikizamac --natives $<TARGET_PROPERTY:stage-natives,IKIZAMA_NATIVES_FILE> -o embedding_scene.ikb
            ${PROJECT_SOURCE_DIR}/examples/embedding/scene.iki
        STDERR empty.stderr SETUP embedding_natives)
    ikizama_e2e(example_embedding_natives_run EXIT 0 COMMAND embedding-example embedding_scene.ikb
        STDOUT example_embedding.stdout STDERR empty.stderr REQUIRES embedding_natives)
endif()
# T80: declarations that cannot be read.
ikizama_e2e(natives_missing EXIT 66 COMMAND ikizamac --natives missing.natives.json hello.iki
    STDERR natives_missing.stderr)
# The example project with modules (examples/shop), compiled into one .ikb file and run.
ikizama_e2e(example_shop_compile EXIT 0 COMMAND ikizamac -o shop.ikb ${PROJECT_SOURCE_DIR}/examples/shop/main.iki
    STDERR empty.stderr SETUP shop)
ikizama_e2e(example_shop_run EXIT 0 COMMAND ikizama shop.ikb STDOUT example_shop.stdout STDERR empty.stderr REQUIRES shop)
# T44f: the tests of the shop, with a snapshot; T70: and the example in the documentation of its module money.iki.
ikizama_e2e(example_shop_tests EXIT 0 COMMAND ikizama-dev test ${PROJECT_SOURCE_DIR}/examples/shop/tests.iki
    STDOUT_REGEX "ok: 5 tests: 5 passed, 0 failed, 0 errors\n$" STDERR empty.stderr)
# The example of a compiled library (examples/library): the library, then the program against it, then the run.
ikizama_e2e(example_library_lib EXIT 0 COMMAND ikizamac --lib geometry --lib-version 1.0.0 -o geometry.ikl
    ${PROJECT_SOURCE_DIR}/examples/library/geometry/geometry.iki STDERR empty.stderr SETUP example_library_lib)
ikizama_e2e(example_library_compile EXIT 0 COMMAND ikizamac --lib-path . -o library.ikb
    ${PROJECT_SOURCE_DIR}/examples/library/main.iki STDERR empty.stderr
    REQUIRES example_library_lib SETUP example_library_program)
ikizama_e2e(example_library_run EXIT 0 COMMAND ikizama --lib-path . library.ikb STDOUT example_library.stdout
    STDERR empty.stderr REQUIRES example_library_program)
ikizama_e2e(example_benchmark EXIT 0 COMMAND ikizamac -o benchmark.ikb ${PROJECT_SOURCE_DIR}/examples/benchmark.iki
    STDERR empty.stderr)
# The programs of benchmarks/ (T38a) are only compiled, without warnings: benchmarks/run.py times them by hand, in
# Release, and checks that they print what their Python twins print.
file(GLOB BENCHMARK_PROGRAMS CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/benchmarks/*.iki)
foreach (program ${BENCHMARK_PROGRAMS})
    get_filename_component(benchmark ${program} NAME_WE)
    ikizama_e2e(benchmark_${benchmark} EXIT 0 COMMAND ikizamac -o benchmark_${benchmark}.ikb ${program}
        STDERR empty.stderr)
endforeach()

# A program made of modules (T26): one .ikb; the runtime error shows the code of the module.
ikizama_e2e(compile_modules EXIT 0 COMMAND ikizamac modules/app.iki SETUP modules)
ikizama_e2e(run_modules EXIT 2 COMMAND ikizama modules/app.ikb STDOUT modules.stdout STDERR modules.stderr
    REQUIRES modules)
ikizama_e2e(dev_run_modules EXIT 2 COMMAND ikizama-dev run modules/app.iki STDOUT modules.stdout STDERR modules.stderr)

# Compilation errors and warnings.
ikizama_e2e(compile_error EXIT 1 COMMAND ikizamac compile_error.iki STDERR compile_error.stderr)
# T50: the diagnostics as JSON on stdout (nothing on stderr), also when there is none.
ikizama_e2e(diagnostics_json EXIT 1 COMMAND ikizamac --diagnostics-format=json json/main.iki
    STDOUT diagnostics_json.stdout STDERR empty.stderr)
ikizama_e2e(diagnostics_json_none EXIT 0 COMMAND ikizamac --diagnostics-format json -o json_none.ikb hello.iki
    STDOUT diagnostics_json_none.stdout STDERR empty.stderr)
# T66: the structured fixes. The same program fixed with the safe ones (what is left are errors), then with all of them.
function(ikizama_e2e_fix NAME TOOL EXIT)
    add_test(NAME e2e_fix_${NAME}
        COMMAND ${CMAKE_COMMAND} "-DTOOL=$<TARGET_FILE:${TOOL}>" "-DARGUMENTS=${ARGN}" "-DEXIT=${EXIT}"
            "-DSOURCE=${CMAKE_CURRENT_LIST_DIR}/fixes" "-DWORK=${E2E_DIR}/fix_${NAME}" "-DEXPECTED=${NAME}"
            -P ${CMAKE_CURRENT_LIST_DIR}/check_fix.cmake)
endfunction()
ikizama_e2e_fix(safe ikizamac 1 "--check|--fix|main.iki")
ikizama_e2e_fix(unsafe ikizamac 0 "--fix-unsafe|-o|main.ikb|main.iki")
ikizama_e2e_fix(run ikizamadev 0 "run|--fix-unsafe|main.iki")
ikizama_e2e(fix_nothing EXIT 0 COMMAND ikizamac --check --fix hello.iki STDERR empty.stderr)
ikizama_e2e(fix_json EXIT 1 COMMAND ikizamac --check --diagnostics-format=json fixes/main.iki
    STDOUT fix_json.stdout STDERR empty.stderr)

# T66: the runtime errors as JSON, on one line of stderr after what the program writes there.
foreach (error division panic propagated recursion native)
    ikizama_e2e(runtime_json_${error} EXIT 2 COMMAND ikizama-dev run --errors-format=json runtime_json/${error}.iki
        STDERR runtime_json/${error}.stderr)
endforeach()
ikizama_e2e(runtime_json_compile_error EXIT 1 COMMAND ikizama-dev run --errors-format=json compile_error.iki
    STDERR runtime_json/compile_error.stderr)
ikizama_e2e(runtime_json_compiled EXIT 0 COMMAND ikizamac -o runtime_json.ikb runtime_json/propagated.iki SETUP runtime_json)
ikizama_e2e(runtime_json_bytecode EXIT 2 COMMAND ikizama --errors-format=json runtime_json.ikb
    STDERR runtime_json/propagated.stderr REQUIRES runtime_json)
ikizama_e2e(runtime_json_not_bytecode EXIT 3 COMMAND ikizama --errors-format=json hello.iki
    STDERR runtime_json/not_bytecode.stderr)
ikizama_e2e(runtime_json_missing EXIT 66 COMMAND ikizama --errors-format json missing.ikb
    STDERR runtime_json/missing.stderr)
ikizama_e2e(runtime_json_wrong EXIT 64 COMMAND ikizama --errors-format=xml hello.ikb STDERR runtime_json/wrong.stderr)

# T68: the embedded reference is the file, byte by byte.
ikizama_e2e(reference EXIT 0 COMMAND ikizama-dev reference STDOUT ../../docs/ai-reference.md)
ikizama_e2e(reference_no_file EXIT 64 COMMAND ikizama-dev reference hello.iki
    STDERR_REGEX "^error: `reference` takes no file")

# T86: the debugger without a person: what is asked for on stderr, the program goes on.
ikizama_e2e(debug_break EXIT 2 COMMAND ikizama-dev run --break "32:i % 2 == 1" debug/program.iki
    STDOUT debug/program.stdout STDERR debug/break.stderr)
ikizama_e2e(debug_print EXIT 2 COMMAND ikizama-dev run --print "program.iki:33=total * 10" --debug-limit 3
    debug/program.iki STDOUT debug/program.stdout STDERR debug/print.stderr)
ikizama_e2e(debug_calls EXIT 2 COMMAND ikizama-dev run --trace-calls --trace-depth 2 debug/program.iki
    STDOUT debug/program.stdout STDERR debug/calls.stderr)
ikizama_e2e(debug_on_error EXIT 2 COMMAND ikizama-dev run --on-error debug/program.iki
    STDOUT debug/program.stdout STDERR debug/on_error.stderr)
ikizama_e2e(debug_json EXIT 2 COMMAND ikizama-dev run --break 32 --print 33=total --trace-calls=fib,Point::scaled
    --on-error --debug-limit 2 --debug-format json --errors-format json debug/program.iki
    STDOUT debug/program.stdout STDERR debug/json.stderr)
# The options that do not fit the program: it does not run.
ikizama_e2e(debug_wrong EXIT 64 COMMAND ikizama-dev run --break 30 --break "32:i +" --print 32=missing
    --break other.iki:3 --trace-calls=fbi debug/program.iki STDERR debug/wrong.stderr)
# An expression in a module, with the path of the program written relative to the current folder.
ikizama_e2e(debug_module EXIT 0 COMMAND ikizama-dev run --print "shapes.iki:9=this.side + 1" --break "shapes.iki:9:this.side > 2"
    debug/modules.iki STDERR debug/modules.stderr)
ikizama_e2e(debug_bad_place EXIT 64 COMMAND ikizama-dev run --print 30 debug/program.iki
    STDERR_REGEX "^error: invalid value '30' for --print: no expression after the line")
ikizama_e2e(debug_only_run EXIT 64 COMMAND ikizama-dev test --on-error debug/program.iki
    STDERR_REGEX "^error: --on-error is an option of `run`")
ikizama_e2e(debug_limit_alone EXIT 64 COMMAND ikizama-dev run --debug-limit 3 debug/program.iki
    STDERR_REGEX "^error: the option --debug-limit needs --break, --print, --trace-calls or --on-error")
ikizama_e2e(debug_profile EXIT 64 COMMAND ikizama-dev run --on-error --profile debug.cpuprofile debug/program.iki
    STDERR_REGEX "^error: --on-error and the options of the profile cannot be used together")
# The limits and the end of the program are the ones of an ordinary run.
ikizama_e2e(debug_timeout EXIT 5 COMMAND ikizama-dev run --timeout 0.3 --on-error endless.iki
    STDERR_REGEX "^.error. E0507: .*\nerror.E0507.: ")
ikizama_e2e(debug_compile_error EXIT 1 COMMAND ikizama-dev run --on-error compile_error.iki STDERR compile_error.stderr)

ikizama_e2e(warning EXIT 0 COMMAND ikizamac -o warning.ikb warning.iki STDERR warning.stderr)
ikizama_e2e(warning_as_error EXIT 1 COMMAND ikizamac -W error -o warning_as_error.ikb warning.iki
    STDERR warning_as_error.stderr)
ikizama_e2e(warning_allowed EXIT 0 COMMAND ikizamac -A W0001 -o warning_allowed.ikb warning.iki
    STDERR empty.stderr)

# ikizama-dev.
ikizama_e2e(dev_run EXIT 0 COMMAND ikizama-dev run hello.iki STDOUT hello.stdout)
ikizama_e2e(dev_run_runtime_error EXIT 2 COMMAND ikizama-dev run runtime_error.iki
    STDOUT runtime_error.stdout STDERR runtime_error.stderr)
ikizama_e2e(dev_compile_error EXIT 1 COMMAND ikizama-dev run compile_error.iki STDERR compile_error.stderr)
ikizama_e2e(dev_disasm_source EXIT 0 COMMAND ikizama-dev disasm hello.iki STDOUT_REGEX "== <script> ==.*== greet ==")
ikizama_e2e(dev_disasm_bytecode EXIT 0 COMMAND ikizama-dev disasm hello.ikb STDOUT_REGEX "== <script> ==.*== greet =="
    REQUIRES hello)
ikizama_e2e(dev_ast EXIT 0 COMMAND ikizama-dev ast hello.iki STDOUT_REGEX "greet")

# Command lines and files.
ikizama_e2e(help EXIT 0 COMMAND ikizamac --help STDOUT_REGEX "^Usage: ikizamac")
ikizama_e2e(vm_help EXIT 0 COMMAND ikizama -h STDOUT_REGEX "^Usage: ikizama ")
ikizama_e2e(dev_help EXIT 0 COMMAND ikizama-dev --help STDOUT_REGEX "^Usage: ikizama-dev")
ikizama_e2e(version EXIT 0 COMMAND ikizamac --version STDOUT_REGEX "^ikizamac [0-9]+\\.[0-9]+\\.[0-9]+ \\(\\.ikb format")
ikizama_e2e(vm_version EXIT 0 COMMAND ikizama --version STDOUT_REGEX "^ikizama [0-9]")
ikizama_e2e(explain EXIT 0 COMMAND ikizamac --explain E0500 STDOUT_REGEX "^### E0500 — division by zero\n")
ikizama_e2e(explain_unknown EXIT 64 COMMAND ikizamac --explain E9999 STDERR explain_unknown.stderr)
ikizama_e2e(no_input EXIT 64 COMMAND ikizamac STDERR no_input.stderr)
ikizama_e2e(unknown_option EXIT 64 COMMAND ikizamac --bogus hello.iki)
# T44b: for ikizama the words after the file are the arguments of the program (wordcount_vm below).
ikizama_e2e(two_inputs EXIT 64 COMMAND ikizamac a.iki b.iki)
ikizama_e2e(invalid_color EXIT 64 COMMAND ikizama --color=sometimes hello.ikb)
ikizama_e2e(dev_unknown_command EXIT 64 COMMAND ikizama-dev build hello.iki)
ikizama_e2e(missing_source EXIT 66 COMMAND ikizamac missing.iki STDERR missing_source.stderr)
ikizama_e2e(missing_bytecode EXIT 66 COMMAND ikizama missing.ikb STDERR missing_bytecode.stderr)
ikizama_e2e(not_bytecode EXIT 3 COMMAND ikizama hello.iki STDERR not_bytecode.stderr)
ikizama_e2e(unwritable_output EXIT 73 COMMAND ikizamac -o missing_dir/hello.ikb hello.iki)

# T69: the permissions of the program run (nothing by default; the console always), checked by the native functions
# (tests/core/common/permissionstests.cpp, tests/embed/permissiontests.cpp); here the options.
ikizama_e2e(permissions_dev_run EXIT 0 COMMAND ikizama-dev run --allow-read=.,missing --allow-env=HOME,LANG --allow-run
    hello.iki STDOUT hello.stdout STDERR empty.stderr)
ikizama_e2e(permissions_vm_run EXIT 0 COMMAND ikizama --allow-all --allow-net=example.com:443 hello.ikb STDOUT hello.stdout
    STDERR empty.stderr REQUIRES hello)
ikizama_e2e(permissions_unknown EXIT 64 COMMAND ikizama-dev run --allow-disk=/ hello.iki STDERR permissions_unknown.stderr)
ikizama_e2e(permissions_empty_list EXIT 64 COMMAND ikizama --allow-env= hello.ikb STDERR permissions_empty_list.stderr)
ikizama_e2e(permissions_vm_help EXIT 0 COMMAND ikizama --help
    STDOUT_REGEX "\nPermissions .none by default.*\n  --allow-read.=<paths>.  ")
ikizama_e2e(permissions_dev_help EXIT 0 COMMAND ikizama-dev --help STDOUT_REGEX "\n  --allow-all  ")

# T71: deterministic runs: the same output every day on every computer, from the sources and from the .ikb; the options.
ikizama_e2e(deterministic_dev EXIT 0 COMMAND ikizama-dev run --deterministic --allow-env deterministic.iki
    STDOUT deterministic.stdout STDERR empty.stderr)
ikizama_e2e(deterministic_compile EXIT 0 COMMAND ikizamac deterministic.iki STDERR empty.stderr SETUP deterministic)
ikizama_e2e(deterministic_vm EXIT 0 COMMAND ikizama --allow-env --deterministic deterministic.ikb
    STDOUT deterministic.stdout STDERR empty.stderr REQUIRES deterministic)
ikizama_e2e(deterministic_options EXIT 0 COMMAND ikizama-dev run --now 2030-06-15T12:00:00+02:00 --seed=7 --deterministic
    --allow-env deterministic.iki STDOUT deterministic_options.stdout STDERR empty.stderr)
ikizama_e2e(deterministic_test EXIT 0 COMMAND ikizama-dev test --deterministic --allow-env deterministic.iki
    STDOUT deterministic_test.stdout STDERR empty.stderr)
ikizama_e2e(deterministic_missing EXIT 64 COMMAND ikizama --seed 1 hello.ikb STDERR deterministic_missing.stderr)
ikizama_e2e(deterministic_bad_now EXIT 64 COMMAND ikizama --deterministic --now=today hello.ikb
    STDERR deterministic_bad_now.stderr)
ikizama_e2e(deterministic_bad_seed EXIT 64 COMMAND ikizama --deterministic --seed=-1 hello.ikb
    STDERR deterministic_bad_seed.stderr)
ikizama_e2e(deterministic_build_command EXIT 64 COMMAND ikizama-build package --deterministic
    STDOUT_REGEX "^$")

# T85: the limits of a run: an error of their own exit code (5) with the place in the program, also from a .ikb.
ikizama_e2e(limits_steps EXIT 5 COMMAND ikizama-dev run --max-steps 100000 endless.iki
    STDOUT endless.stdout STDERR limits_steps.stderr)
# Where the time is over changes from run to run, but it is always in the same loop.
ikizama_e2e(limits_time EXIT 5 COMMAND ikizama-dev run --timeout=0.25 endless.iki
    STDOUT endless.stdout STDERR_REGEX
    "^error.E0507.: time limit exceeded: the program ran for more than 0.25 seconds\n.*endless.iki:(7|8).*spin.*endless.iki:13")
ikizama_e2e(limits_memory EXIT 5 COMMAND ikizama-dev run --max-memory 4M hungry.iki STDERR limits_memory.stderr)
ikizama_e2e(limits_compile EXIT 0 COMMAND ikizamac endless.iki STDERR empty.stderr SETUP endless)
ikizama_e2e(limits_vm_steps EXIT 5 COMMAND ikizama --max-steps=100000 endless.ikb
    STDOUT endless.stdout STDERR limits_steps.stderr REQUIRES endless)
ikizama_e2e(limits_vm_time EXIT 5 COMMAND ikizama --timeout 0.25 endless.ikb STDOUT endless.stdout STDERR_REGEX
    "^error.E0507.: time limit exceeded: the program ran for more than 0.25 seconds\n" REQUIRES endless)
# A program that stays below them, and catches the one of the memory.
ikizama_e2e(limits_within EXIT 0 COMMAND ikizama-dev run --max-steps 1000000 --max-memory 1M --timeout 60 within_limits.iki
    STDOUT within_limits.stdout STDERR empty.stderr)
if (UNIX)
    # The standard input stays open and empty for longer than the time limit and the second that follows it.
    add_test(NAME e2e_limits_stuck
        COMMAND sh -c "sleep 4 | { \"$<TARGET_FILE:ikizamadev>\" run --color never --timeout 0.2 waiting.iki 2>&1; echo \"exit $?\"; } | cmp - \"${CMAKE_CURRENT_LIST_DIR}/limits_stuck.stdout\""
        WORKING_DIRECTORY ${E2E_DIR})
endif()
# Of each test: the one after the test that never ends runs.
ikizama_e2e(limits_test EXIT 2 COMMAND ikizama-dev test --max-steps 1000 limits_tests.iki
    STDOUT limits_test.stdout STDERR empty.stderr)
ikizama_e2e(limits_test_time EXIT 2 COMMAND ikizama-dev test --timeout 0.25 limits_tests.iki
    STDOUT_REGEX "time limit exceeded: .*2 tests: 1 passed, 0 failed, 1 error")
ikizama_e2e(limits_bad_steps EXIT 64 COMMAND ikizama --max-steps 0 hello.ikb STDERR_REGEX
    "^error: invalid value '0' for --max-steps: a number from 1\n")
ikizama_e2e(limits_bad_memory EXIT 64 COMMAND ikizama --max-memory=64MB hello.ikb STDERR_REGEX
    "^error: invalid value '64MB' for --max-memory: a number of bytes from 1, or with K, M or G .64M, 1G.\n")
ikizama_e2e(limits_bad_time EXIT 64 COMMAND ikizama --timeout=soon hello.ikb STDERR_REGEX
    "^error: invalid value 'soon' for --timeout: a number of seconds ")
ikizama_e2e(limits_missing EXIT 64 COMMAND ikizama --timeout STDERR_REGEX "^error: missing value after --timeout\n")
ikizama_e2e(limits_build_command EXIT 64 COMMAND ikizama-build package --timeout 1 STDOUT_REGEX "^$")

# T93: the profile: its numbers change from run to run, not who has the time. The program that writes it, then the check
# that the file is there and is of the program.
ikizama_e2e(profile_run EXIT 0 COMMAND ikizama-dev run --profile profile_run.cpuprofile profile.iki
    STDOUT_REGEX "^[0-9]+\n$" STDERR_REGEX
    "^profile: .* at work, [0-9]+ samples?\n.*function\n.*busy  profile.iki:6\n.*line\n.*profile.iki:[78]\n.*\nwritten to profile_run.cpuprofile\n$"
    SETUP profile_run)
add_test(NAME e2e_profile_file COMMAND ${CMAKE_COMMAND} -DFILE=${E2E_DIR}/profile_run.cpuprofile
    -DSOURCE=${E2E_DIR}/profile.iki -P ${CMAKE_CURRENT_LIST_DIR}/check_profile.cmake)
set_tests_properties(e2e_profile_file PROPERTIES FIXTURES_REQUIRED profile_run)
ikizama_e2e(profile_calls EXIT 0 COMMAND ikizama-dev run --profile=profile_calls.cpuprofile --profile-calls profile.iki
    STDERR_REGEX "every call measured.* 20  busy  profile.iki:6\n")
ikizama_e2e(profile_compile EXIT 0 COMMAND ikizamac profile.iki -o profile.ikb SETUP profile_program)
ikizama_e2e(profile_vm EXIT 0 COMMAND ikizama --profile profile_vm.cpuprofile --profile-interval 0.2 profile.ikb
    STDERR_REGEX "busy  profile.iki:6\n" REQUIRES profile_program)
# Written also after an error, a limit and os::exit, with their exit code.
ikizama_e2e(profile_error EXIT 2 COMMAND ikizama-dev run --profile profile_error.cpuprofile profile.iki -- error
    STDERR_REGEX "^error.E0513.*profile: .*busy  profile.iki:6\n.*written to profile_error.cpuprofile\n$")
ikizama_e2e(profile_exit EXIT 3 COMMAND ikizama-dev run --profile profile_exit.cpuprofile profile.iki -- exit
    STDERR_REGEX "^profile: .*busy  profile.iki:6\n.*written to profile_exit.cpuprofile\n$")
ikizama_e2e(profile_limit EXIT 5 COMMAND ikizama-dev run --timeout 0.3 --profile profile_limit.cpuprofile endless.iki
    STDERR_REGEX "^error.E0507.*profile: .*spin  endless.iki.*written to profile_limit.cpuprofile\n$")
# Enough steps to last many samples: with 1000 of them the whole test could fit between two.
ikizama_e2e(profile_tests EXIT 2 COMMAND ikizama-dev test --max-steps 1000000 --profile profile_tests.cpuprofile limits_tests.iki
    STDERR_REGEX "^profile: .*limits_tests.iki.*written to profile_tests.cpuprofile\n$")
ikizama_e2e(profile_not_writable EXIT 73 COMMAND ikizama-dev run --profile missing/p.cpuprofile hello.iki
    STDERR_REGEX "error: cannot write the profile 'missing/p.cpuprofile'\n$")
ikizama_e2e(profile_missing EXIT 64 COMMAND ikizama --profile STDERR_REGEX "^error: missing value after --profile\n")
ikizama_e2e(profile_alone EXIT 64 COMMAND ikizama --profile-calls hello.ikb
    STDERR_REGEX "^error: the option --profile-calls needs --profile\n")
ikizama_e2e(profile_bad_interval EXIT 64 COMMAND ikizama --profile p.cpuprofile --profile-interval 0 hello.ikb STDERR_REGEX
    "^error: invalid value '0' for --profile-interval: a number of milliseconds from 0.01 to 1000\n")
# T94: the memory, alone and with the time; the lines for an editor that follows the program.
ikizama_e2e(profile_memory EXIT 0 COMMAND ikizama-dev run --profile-memory profile_memory.heapprofile profile_memory.iki
    STDERR_REGEX
    "^memory: [0-9.]+ MB at most .*line\n.*profile_memory.iki:8\n.*function\n.*keep  profile_memory.iki:.*type\n.*Point\n.*\nwritten to profile_memory.heapprofile\n$"
    SETUP profile_memory_run)
add_test(NAME e2e_profile_memory_file COMMAND ${CMAKE_COMMAND} -DFILE=${E2E_DIR}/profile_memory.heapprofile
    -DSOURCE=${E2E_DIR}/profile_memory.iki -P ${CMAKE_CURRENT_LIST_DIR}/check_memory_profile.cmake)
set_tests_properties(e2e_profile_memory_file PROPERTIES FIXTURES_REQUIRED profile_memory_run)
ikizama_e2e(profile_both EXIT 2 COMMAND ikizama-dev run --profile both.cpuprofile --profile-memory=both.heapprofile
    --profile-live both.live profile_memory.iki -- error
    STDERR_REGEX "^error.E0513.*profile: .*written to both.cpuprofile\n\nmemory: .*written to both.heapprofile\n$")
ikizama_e2e(profile_memory_missing EXIT 64 COMMAND ikizama --profile-memory
    STDERR_REGEX "^error: missing value after --profile-memory\n")
ikizama_e2e(profile_live_alone EXIT 64 COMMAND ikizama --profile-live p.live hello.ikb
    STDERR_REGEX "^error: the option --profile-live needs --profile or --profile-memory\n")
ikizama_e2e(profile_build_command EXIT 64 COMMAND ikizama-build build --profile p.cpuprofile STDOUT_REGEX "^$")

# T85: --check: the errors and nothing written; several programs at once, the warning of their module given once.
ikizama_e2e(check_ok EXIT 0 COMMAND ikizamac --check check/shared.iki -A W0001 STDERR empty.stderr STDOUT_REGEX "^$"
    NOT_WRITTEN check/shared.ikb)
ikizama_e2e(check_error EXIT 1 COMMAND ikizama-dev check check/first.iki STDERR check_error.stderr
    NOT_WRITTEN check/first.ikb)
ikizama_e2e(check_several EXIT 1 COMMAND ikizama-dev check check/first.iki check/second.iki check/shared.iki
    STDERR check_several.stderr NOT_WRITTEN check/second.ikb)
ikizama_e2e(check_several_json EXIT 1 COMMAND ikizamac --check --diagnostics-format=json check/first.iki check/second.iki
    STDOUT check_several_json.stdout STDERR empty.stderr)
ikizama_e2e(check_json_none EXIT 0 COMMAND ikizamac --check --diagnostics-format=json hello.iki
    STDOUT diagnostics_json_none.stdout STDERR empty.stderr)
ikizama_e2e(check_missing EXIT 66 COMMAND ikizamac --check missing.iki check/first.iki STDERR check_missing.stderr)
ikizama_e2e(check_output EXIT 64 COMMAND ikizamac --check -o out.ikb hello.iki STDERR_REGEX
    "^error: --check only looks for errors: it has no output file")

# T44b: the arguments of the program (after the file for ikizama, after `--` for ikizama-dev run), its input and its
# exit code (os::exit, without a message), through the example examples/wordcount.iki (options with `args`, files with
# `fs`).
set(WORDCOUNT ${PROJECT_SOURCE_DIR}/examples/wordcount.iki)
ikizama_e2e(example_wordcount EXIT 0 COMMAND ikizama-dev run ${WORDCOUNT} -- --top 3 INPUT wordcount.input
    STDOUT example_wordcount.stdout STDERR empty.stderr)
ikizama_e2e(wordcount_files EXIT 1 COMMAND ikizama-dev run --allow-read=. ${WORDCOUNT} -- -l hello.iki "unicodé 日本.iki"
    missing.iki STDOUT wordcount_files.stdout STDERR wordcount_files.stderr)
# Without --allow-read: the error E0518 names the absolute path, only the exit code is checked.
ikizama_e2e(wordcount_denied EXIT 1 COMMAND ikizama-dev run ${WORDCOUNT} -- hello.iki)
ikizama_e2e(wordcount_help EXIT 0 COMMAND ikizama-dev run ${WORDCOUNT} -- --help STDOUT wordcount_help.stdout
    STDERR empty.stderr)
ikizama_e2e(wordcount_unknown_option EXIT 2 COMMAND ikizama-dev run ${WORDCOUNT} -- --lines --nope
    STDERR wordcount_unknown_option.stderr)
ikizama_e2e(wordcount_wrong_value EXIT 2 COMMAND ikizama-dev run ${WORDCOUNT} -- -t many
    STDERR wordcount_wrong_value.stderr)
ikizama_e2e(wordcount_compile EXIT 0 COMMAND ikizamac -o wordcount.ikb ${WORDCOUNT} STDERR empty.stderr SETUP wordcount)
ikizama_e2e(wordcount_vm EXIT 0 COMMAND ikizama wordcount.ikb -lt1 INPUT wordcount.input STDOUT wordcount_vm.stdout
    STDERR empty.stderr REQUIRES wordcount)
ikizama_e2e(wordcount_vm_options_after_file EXIT 0 COMMAND ikizama wordcount.ikb --allow-read --help
    STDOUT wordcount_help.stdout STDERR empty.stderr REQUIRES wordcount)
# T82: the commands of a program: the help and the mistakes are the ones of the command.
ikizama_e2e(commands_run EXIT 0 COMMAND ikizama-dev run commands.iki -- -v add -t home Tea STDOUT commands_run.stdout
    STDERR empty.stderr)
ikizama_e2e(commands_help EXIT 0 COMMAND ikizama-dev run commands.iki -- add --help STDOUT commands_help.stdout
    STDERR empty.stderr)
ikizama_e2e(commands_unknown_option EXIT 2 COMMAND ikizama-dev run commands.iki -- add --nope
    STDERR commands_unknown_option.stderr)
ikizama_e2e(program_arguments_without_separator EXIT 64 COMMAND ikizama-dev run hello.iki extra
    STDERR program_arguments_without_separator.stderr)

# Compiled libraries (T28): a library compiled once and imported by name from the search path; a program compiled with
# it runs with it, fails without it or with an incompatible version.
ikizama_e2e(library_compile EXIT 0 COMMAND ikizamac --lib geo --lib-version 1.0.0 libraries/v1/geo.iki
    STDERR empty.stderr SETUP library)
ikizama_e2e(library_compile_v2 EXIT 0 COMMAND ikizamac --lib geo --lib-version 2.0.0 libraries/v2/geo.iki
    STDERR empty.stderr SETUP library_v2)
ikizama_e2e(library_compile_program EXIT 0 COMMAND ikizamac --lib-path libraries/v1 libraries/app.iki
    STDERR empty.stderr SETUP library_program REQUIRES library)
ikizama_e2e(library_run EXIT 2 COMMAND ikizama --lib-path libraries/v1 libraries/app.ikb
    STDOUT library_run.stdout STDERR library_run.stderr REQUIRES library library_program)
ikizama_e2e(library_dev_run EXIT 2 COMMAND ikizama-dev run --lib-path libraries/v1 libraries/app.iki
    STDOUT library_run.stdout STDERR library_dev_run.stderr REQUIRES library)
ikizama_e2e(library_missing EXIT 4 COMMAND ikizama --lib-path libraries libraries/app.ikb REQUIRES library_program)
ikizama_e2e(library_incompatible EXIT 4 COMMAND ikizama --lib-path libraries/v2 libraries/app.ikb
    STDERR library_incompatible.stderr REQUIRES library_v2 library_program)
ikizama_e2e(library_unknown EXIT 1 COMMAND ikizamac --lib-path libraries libraries/app.iki)
ikizama_e2e(library_disasm EXIT 0 COMMAND ikizama-dev disasm libraries/v1/geo.ikl
    STDOUT_REGEX "^== library geo 1\\.0\\.0 ==\nexport fun area : \\(real, real\\) -> real" REQUIRES library)
ikizama_e2e(library_not_a_program EXIT 3 COMMAND ikizama libraries/v1/geo.ikl REQUIRES library)
# U20: a library made of several files.
ikizama_e2e(library_files EXIT 0 COMMAND ikizamac --lib shop -o libraries/shop.ikl libraries/files/shop.iki
    libraries/files/basket.iki STDERR empty.stderr SETUP library_files)
ikizama_e2e(library_files_run EXIT 2 COMMAND ikizama-dev run --lib-path libraries libraries/files/app.iki
    STDERR library_files_run.stderr REQUIRES library_files)
ikizama_e2e(library_files_only EXIT 64 COMMAND ikizamac libraries/files/shop.iki libraries/files/basket.iki)
ikizama_e2e(library_invalid_name EXIT 64 COMMAND ikizamac --lib 2d libraries/v1/geo.iki)
# A library next to the program (its .iki, then its .ikb) is found without --lib-path.
ikizama_e2e(library_nearby EXIT 0 COMMAND ikizamac --lib geo -o libraries/nearby/geo.ikl libraries/v1/geo.iki
    STDERR empty.stderr SETUP library_nearby)
ikizama_e2e(library_nearby_compile EXIT 0 COMMAND ikizamac libraries/nearby/app.iki STDERR empty.stderr
    SETUP library_nearby_program REQUIRES library_nearby)
ikizama_e2e(library_nearby_run EXIT 0 COMMAND ikizama libraries/nearby/app.ikb STDOUT_REGEX "^7\n$" STDERR empty.stderr
    REQUIRES library_nearby library_nearby_program)

# T51: the language server with its framing: a session on stdin (initialize, a document with an error, a hover,
# shutdown, exit), the answers on stdout; exit code 0 after `shutdown`, 1 without it.
set(LSP_SESSION_OUTPUT "^Content-Length: [0-9]+\n\n{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"capabilities\".*Content-Length: [0-9]+\n\n.*publishDiagnostics.*E0100.*\"id\":2,\"result\":{\"contents\".*var a : int.*Content-Length: 38\n\n{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":null}$")
ikizama_e2e(lsp_session EXIT 0 COMMAND ikizama-lsp INPUT lsp_session.input STDERR empty.stderr
    STDOUT_REGEX "${LSP_SESSION_OUTPUT}")
ikizama_e2e(lsp_no_shutdown EXIT 1 COMMAND ikizama-lsp INPUT lsp_no_shutdown.input STDERR empty.stderr)
ikizama_e2e(lsp_version EXIT 0 COMMAND ikizama-lsp -W W0007 -A W0001 --version STDOUT_REGEX "^ikizama-lsp ")
ikizama_e2e(lsp_bad_option EXIT 64 COMMAND ikizama-lsp -W nonsense STDOUT_REGEX "^$")

# T87: the server of the tools for the assistants: two requests on stdin, a program that runs in another process (the sessions
# of tests/mcp have the rest).
set(MCP_SESSION_OUTPUT "^{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"protocolVersion\":\"2025-06-18\".*\n{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":{\"content\":.*hello, world.*exit code 0.*\"isError\":false}}\n$")
ikizama_e2e(mcp_session EXIT 0 COMMAND ikizama-mcp --tool $<TARGET_FILE:ikizamadev> INPUT mcp_session.input
    STDERR empty.stderr STDOUT_REGEX "${MCP_SESSION_OUTPUT}")
ikizama_e2e(mcp_dev EXIT 0 COMMAND ikizama-dev mcp --timeout 5 --folder . INPUT mcp_session.input
    STDERR empty.stderr STDOUT_REGEX "${MCP_SESSION_OUTPUT}")
ikizama_e2e(mcp_version EXIT 0 COMMAND ikizama-mcp --version STDOUT_REGEX "^ikizama-mcp ")
ikizama_e2e(mcp_help EXIT 0 COMMAND ikizama-mcp --help STDOUT_REGEX "Usage: ikizama-mcp.*--folder.*--timeout.*--allow-read")
ikizama_e2e(mcp_bad_option EXIT 64 COMMAND ikizama-mcp --allow-everything STDOUT_REGEX "^$" STDERR_REGEX "--allow-everything")
ikizama_e2e(mcp_bad_folder EXIT 64 COMMAND ikizama-mcp --folder nothing STDOUT_REGEX "^$" STDERR_REGEX "'nothing' is not a folder")

# T53: the debug adapter with its framing: a program that does not compile (its diagnostics in an output event), the
# threads, disconnect (the sessions of tests/dap run programs).
set(DAP_SESSION_OUTPUT "^Content-Length: [0-9]+\n\n{\"type\":\"response\",\"request_seq\":1,\"success\":true,\"command\":\"initialize\".*\"category\":\"stderr\".*E0300.*\"command\":\"launch\",\"message\":\"the program has errors\".*\"command\":\"threads\".*\"command\":\"disconnect\",\"seq\":[0-9]+}$")
ikizama_e2e(dap_session EXIT 0 COMMAND ikizama-dap INPUT dap_session.input STDERR empty.stderr
    STDOUT_REGEX "${DAP_SESSION_OUTPUT}")
ikizama_e2e(dap_version EXIT 0 COMMAND ikizama-dap --lib-path . --version STDOUT_REGEX "^ikizama-dap ")
ikizama_e2e(dap_bad_option EXIT 64 COMMAND ikizama-dap --nonsense STDOUT_REGEX "^$")

# T44f: the tests of the scripts, `ikizama-dev test`: a file (passing, failing, errors, snapshots matched, different and
# new, an unused one), the files of a directory that have tests (prices.iki is a module of shop.iki with its own test)
# as JSON, the list, a filter, a file that does not compile and one that stops before its tests, a file without tests.
ikizama_e2e(test_file EXIT 2 COMMAND ikizama-dev test testing/shop.iki STDOUT test_file.stdout STDERR empty.stderr)
ikizama_e2e(test_json EXIT 2 COMMAND ikizama-dev test --format=json testing STDOUT test_json.stdout STDERR empty.stderr)
ikizama_e2e(test_list EXIT 0 COMMAND ikizama-dev test --list testing STDOUT test_list.stdout STDERR empty.stderr)
ikizama_e2e(test_filter EXIT 0 COMMAND ikizama-dev test --filter receipt testing/shop.iki STDOUT test_filter.stdout
    STDERR empty.stderr)
# T54: the tests of some functions (the Test panel of VS Code runs them so).
ikizama_e2e(test_only EXIT 2 COMMAND ikizama-dev test --only apple --only=average testing/shop.iki STDOUT test_only.stdout
    STDERR empty.stderr)
ikizama_e2e(test_errors EXIT 1 COMMAND ikizama-dev test testing_errors STDOUT test_errors.stdout STDERR empty.stderr)
ikizama_e2e(test_none EXIT 0 COMMAND ikizama-dev test hello.iki STDOUT test_none.stdout STDERR empty.stderr)
# T70: the examples of the documentation: of a file and of its module, wrong in every way (with their places), as JSON, one
# chosen by its function, the ones of a directory (each file its own).
ikizama_e2e(test_examples EXIT 0 COMMAND ikizama-dev test testing_examples/geometry.iki STDOUT test_examples.stdout
    STDERR empty.stderr)
ikizama_e2e(test_examples_wrong EXIT 2 COMMAND ikizama-dev test -A W0003 testing_examples/wrong-examples.iki
    STDOUT test_examples_wrong.stdout STDERR empty.stderr)
ikizama_e2e(test_examples_json EXIT 2 COMMAND ikizama-dev test --format=json -A W0003 --only example:half --only example:area\#2
    testing_examples STDOUT test_examples_json.stdout STDERR empty.stderr)
ikizama_e2e(test_examples_list EXIT 0 COMMAND ikizama-dev test --list -A W0003 testing_examples
    STDOUT test_examples_list.stdout STDERR empty.stderr)
ikizama_e2e(test_bad_format EXIT 64 COMMAND ikizama-dev test --format=xml hello.iki STDOUT_REGEX "^$")

# T52: the formatter, `ikizama-dev fmt`: stdin to stdout, --check of a directory (the files not formatted on stdout),
# a file rewritten then checked, a file with syntax errors (not changed), a wrong width.
ikizama_e2e(fmt_stdin EXIT 0 COMMAND ikizama-dev fmt - INPUT formatting/unformatted.iki STDOUT fmt_stdin.stdout
    STDERR empty.stderr)
ikizama_e2e(fmt_check EXIT 1 COMMAND ikizama-dev fmt --check formatting/formatted.iki formatting/unformatted.iki
    STDOUT fmt_check.stdout STDERR empty.stderr)
ikizama_e2e(fmt_rewrite EXIT 0 COMMAND ikizama-dev fmt formatting/rewrite.iki STDERR empty.stderr SETUP fmt_rewrite)
ikizama_e2e(fmt_rewritten EXIT 0 COMMAND ikizama-dev fmt --check formatting/rewrite.iki formatting/formatted.iki
    STDOUT empty.stderr STDERR empty.stderr REQUIRES fmt_rewrite)
# U19: a file of components.
ikizama_e2e(fmt_components EXIT 0 COMMAND ikizama-dev fmt --components - INPUT formatting/components.ikui
    STDOUT fmt_components.stdout STDERR empty.stderr)
ikizama_e2e(fmt_syntax_error EXIT 1 COMMAND ikizama-dev fmt formatting_errors STDERR fmt_syntax_error.stderr)
ikizama_e2e(fmt_bad_width EXIT 64 COMMAND ikizama-dev fmt --width=wide formatting STDOUT_REGEX "^$")
# T54: the commands of the other tools in ikizama-dev (the one executable bundled with the VS Code extension): compile,
# the sessions of the language server and of the debug adapter, their options.
ikizama_e2e(dev_compile EXIT 0 COMMAND ikizama-dev compile -o dev_hello.ikb hello.iki STDERR empty.stderr SETUP dev_hello)
ikizama_e2e(dev_compiled EXIT 0 COMMAND ikizama dev_hello.ikb STDOUT hello.stdout REQUIRES dev_hello)
ikizama_e2e(dev_compile_help EXIT 0 COMMAND ikizama-dev compile --help STDOUT_REGEX "^Usage: ikizamac ")
ikizama_e2e(dev_lsp_session EXIT 0 COMMAND ikizama-dev lsp INPUT lsp_session.input STDERR empty.stderr
    STDOUT_REGEX "${LSP_SESSION_OUTPUT}")
ikizama_e2e(dev_lsp_bad_option EXIT 64 COMMAND ikizama-dev lsp -W nonsense STDOUT_REGEX "^$")
ikizama_e2e(dev_dap_session EXIT 0 COMMAND ikizama-dev dap INPUT dap_session.input STDERR empty.stderr
    STDOUT_REGEX "${DAP_SESSION_OUTPUT}")
ikizama_e2e(dev_dap_version EXIT 0 COMMAND ikizama-dev dap --version STDOUT_REGEX "^ikizama-dap ")
# The examples are formatted (the files that are not are listed).
ikizama_e2e(format_examples EXIT 0 COMMAND ikizama-dev fmt --check ${PROJECT_SOURCE_DIR}/examples STDOUT_REGEX "^$")

# T77: the projects, `ikizama-build` (the incremental builds in tests/project): a chain of libraries built, up to date,
# run with arguments, stopped by a runtime error, tested, cleaned; the errors of a project file; a new project.
ikizama_e2e(project_clean_before EXIT 0 COMMAND ikizama-build clean --project projects/chain SETUP project_cleaned)
ikizama_e2e(project_build EXIT 0 COMMAND ikizama-build build --project projects/chain -j 4 STDOUT empty.stderr
    STDERR project_build.stderr SETUP project_built REQUIRES project_cleaned)
ikizama_e2e(project_up_to_date EXIT 0 COMMAND ikizama-build build app --project=projects/chain/project.iki
    STDERR project_up_to_date.stderr REQUIRES project_built)
ikizama_e2e(project_run EXIT 0 COMMAND ikizama-build run app --project projects/chain -- -a b STDOUT project_run.stdout
    STDERR empty.stderr REQUIRES project_built)
# T93: with the functions of its libraries.
ikizama_e2e(project_run_profile EXIT 0
    COMMAND ikizama-build run app --project projects/chain --profile project_run.cpuprofile --profile-calls
    STDERR_REGEX "every call measured.*  show  .*text.iki:.*written to project_run.cpuprofile\n$" REQUIRES project_built)
ikizama_e2e(project_run_by_hand EXIT 0 COMMAND ikizama --lib-path projects/chain/build/lib projects/chain/build/bin/app.ikb -a b
    STDOUT project_run.stdout STDERR empty.stderr REQUIRES project_built)
ikizama_e2e(project_runtime_error EXIT 2 COMMAND ikizama-build run fails --project projects/chain
    STDERR project_runtime_error.stderr REQUIRES project_built)
ikizama_e2e(project_test EXIT 0 COMMAND ikizama-build test --project projects/chain STDOUT project_test.stdout
    STDERR empty.stderr REQUIRES project_built)
ikizama_e2e(project_describe EXIT 0 COMMAND ikizama-build describe --project projects/chain
    STDOUT project_describe.stdout STDERR empty.stderr)
ikizama_e2e(project_describe_json EXIT 0 COMMAND ikizama-build describe --json --project projects/chain
    STDOUT_REGEX "^{\"name\":\"chain\",\"version\":\"0\\.2\\.0\",\"root\":\".*projects[^\"]+chain\",\"dependencies\":\\[\\],\"targets\":\\[{\"name\":\"core\",\"kind\":\"library\",\"version\":\"1\\.0\\.0\",\"sources\":\\[\"core/core\\.iki\"\\],\"libraries\":\\[\\],\"output\":\"build/lib/core\\.ikl\"},.*{\"name\":\"tests\",\"kind\":\"test\",.*\"libraries\":\\[\"text\"\\],\"output\":null}\\]}\n$"
    STDERR empty.stderr)
ikizama_e2e(project_which_executable EXIT 64 COMMAND ikizama-build run --project projects/chain
    STDERR project_which_executable.stderr)
ikizama_e2e(project_unknown_target EXIT 64 COMMAND ikizama-build build ap --project projects/chain
    STDERR project_unknown_target.stderr)
ikizama_e2e(project_wrong_kind EXIT 64 COMMAND ikizama-build test app --project projects/chain)
foreach (case type_error sandbox duplicate twice none missing_source undeclared)
    ikizama_e2e(project_${case} EXIT 1 COMMAND ikizama-build build --project projects/${case}
        STDERR project_${case}.stderr)
endforeach()
ikizama_e2e(project_missing EXIT 66 COMMAND ikizama-build build --project formatting STDERR project_missing.stderr)
ikizama_e2e(project_no_command EXIT 64 COMMAND ikizama-build STDOUT_REGEX "^$")
ikizama_e2e(project_wrong_option EXIT 64 COMMAND ikizama-build build --json)
ikizama_e2e(project_help EXIT 0 COMMAND ikizama-build --help STDOUT_REGEX "^Usage: ikizama-build")
ikizama_e2e(dev_project EXIT 0 COMMAND ikizama-dev project --version STDOUT_REGEX "^ikizama-build [0-9]")
# T77b: a project that uses the libraries of another one (`build::path()`), its lock file, the packages: the one of an
# executable is run from where it is extracted (only the VM of the build is given to it), the one of a library has its sources.
ikizama_e2e(project_dependency_build EXIT 0 COMMAND ikizama-build build --project projects/uses
    SETUP project_dependency)
ikizama_e2e(project_dependency_run EXIT 3 COMMAND ikizama-build run --project projects/uses -- a
    STDOUT project_dependency.stdout STDERR empty.stderr REQUIRES project_dependency SETUP project_dependency_ran)
ikizama_e2e(project_dependency_describe EXIT 0 COMMAND ikizama-build describe --project projects/uses
    STDOUT project_dependency_describe.stdout STDERR empty.stderr)
ikizama_e2e(project_dependency_conflict EXIT 1 COMMAND ikizama-build build --project projects/conflict
    STDERR project_dependency_conflict.stderr)
ikizama_e2e(project_update EXIT 0 COMMAND ikizama-build update --project projects/uses STDERR project_update.stderr)
add_test(NAME e2e_project_package
    COMMAND ${CMAKE_COMMAND}
        -DTOOL=$<TARGET_FILE:ikizamabuild>
        -DRUNTIME=$<TARGET_FILE:ikizama>
        -DWORKDIR=${E2E_DIR}
        -P ${CMAKE_CURRENT_LIST_DIR}/package.cmake
)
set_tests_properties(e2e_project_package PROPERTIES FIXTURES_REQUIRED project_dependency_ran FIXTURES_SETUP project_packaged)
ikizama_e2e(project_package_other EXIT 64 COMMAND ikizama-build package text --project projects/uses)
ikizama_e2e(project_package_runtime EXIT 66
    COMMAND ikizama-build package --runtime missing/ikizama --project projects/uses
    STDOUT_REGEX "^$" REQUIRES project_packaged)
# A new project: created (its folder is removed first), formatted, tested and run; not over another one.
add_test(NAME e2e_project_init_before COMMAND ${CMAKE_COMMAND} -E rm -rf ${E2E_DIR}/projects/new)
set_tests_properties(e2e_project_init_before PROPERTIES FIXTURES_SETUP project_removed)
ikizama_e2e(project_init EXIT 0 COMMAND ikizama-build init projects/new STDOUT project_init.stdout STDERR empty.stderr
    SETUP project_new REQUIRES project_removed)
ikizama_e2e(project_init_twice EXIT 73 COMMAND ikizama-build init projects/new REQUIRES project_new)
ikizama_e2e(project_init_formatted EXIT 0 COMMAND ikizama-dev fmt --check projects/new STDOUT empty.stderr
    REQUIRES project_new)
ikizama_e2e(project_init_run EXIT 0 COMMAND ikizama-build run --project projects/new STDOUT_REGEX "^hello, world\n$"
    REQUIRES project_new)
ikizama_e2e(project_init_test EXIT 0 COMMAND ikizama-build test --project projects/new
    STDOUT_REGEX "ok: 1 test: 1 passed, 0 failed, 0 errors\n$" STDERR empty.stderr REQUIRES project_new)
# The example, built in a copy of its folder.
file(COPY ${PROJECT_SOURCE_DIR}/examples/library DESTINATION ${E2E_DIR}/examples)
ikizama_e2e(example_library_project EXIT 0 COMMAND ikizama-build run --project examples/library
    STDOUT example_library.stdout)

# T67: `ikizama-dev query`, on the workspace of the tests of the language server; every question is in tests/query, here the
# command line, the exit codes and the messages.
foreach (program main.iki geo.iki errors.iki card.ikui)
    configure_file(${PROJECT_SOURCE_DIR}/tests/lsp/workspace/${program} ${E2E_DIR}/query/${program} COPYONLY)
endforeach()
# T91: the catalog of the components of a file, with the declarations of a module like `ui`.
configure_file(${PROJECT_SOURCE_DIR}/editors/vscode/test/workspace/natives/ui.json ${E2E_DIR}/query/ui.json COPYONLY)
ikizama_e2e(components_catalog EXIT 0 COMMAND ikizama-dev components --natives query/ui.json query/card.ikui
    STDOUT components_catalog.stdout STDERR_REGEX "generated 2 warnings\n$")
ikizama_e2e(components_missing EXIT 66 COMMAND ikizama-dev components query/missing.ikui STDOUT empty.stderr
    STDERR_REGEX "missing.ikui")
ikizama_e2e(query_type EXIT 0 COMMAND ikizama-dev query type query/main.iki:21:25
    STDOUT_REGEX "^query/main.iki:21:25: Point\n$" STDERR empty.stderr)
ikizama_e2e(query_type_json EXIT 0 COMMAND ikizama-dev query --json type query/main.iki geo::area
    STDOUT_REGEX "^{\"query\":\"type\",\"target\":\"query/main.iki\",\"name\":\"geo::area\",\"errors\":0,\"answer\":{\"type\":\"[(]real, real[)] -> real\"}}\n$"
    STDERR empty.stderr)
ikizama_e2e(query_definition EXIT 0 COMMAND ikizama-dev query definition query/main.iki:21:20
    STDOUT_REGEX "^query/geo.iki:4:12: fun area" STDERR empty.stderr)
ikizama_e2e(query_references EXIT 0 COMMAND ikizama-dev query references query/main.iki geo::area
    STDOUT query_references.stdout STDERR empty.stderr)
ikizama_e2e(query_symbols EXIT 0 COMMAND ikizama-dev query symbols query/main.iki
    STDOUT query_symbols.stdout STDERR empty.stderr)
ikizama_e2e(query_members EXIT 0 COMMAND ikizama-dev query members query/main.iki geo
    STDOUT_REGEX "^class Shape\nfun area" STDERR empty.stderr)
ikizama_e2e(query_signature EXIT 0 COMMAND ikizama-dev query signature query/main.iki:27:21
    STDOUT_REGEX "^twice[(]n : int[)] : int\nargument 1: n : int\n$" STDERR empty.stderr)
ikizama_e2e(query_visible EXIT 0 COMMAND ikizama-dev query visible query/main.iki:16:9
    STDOUT_REGEX "^n: n : int\ntwice: " STDERR empty.stderr)
ikizama_e2e(query_errors EXIT 0 COMMAND ikizama-dev query symbols query/errors.iki
    STDOUT_REGEX "variable count : int" STDERR query_errors.stderr)
ikizama_e2e(query_outside EXIT 1 COMMAND ikizama-dev query type query/main.iki:100:1
    STDOUT_REGEX "^$" STDERR query_outside.stderr)
ikizama_e2e(query_unknown_name EXIT 1 COMMAND ikizama-dev query definition query/main.iki nothing
    STDERR query_unknown_name.stderr)
ikizama_e2e(query_missing_file EXIT 66 COMMAND ikizama-dev query symbols query/missing.iki
    STDERR query_missing_file.stderr)
ikizama_e2e(query_line_only EXIT 64 COMMAND ikizama-dev query type query/main.iki:12
    STDERR_REGEX "^error: 'query/main.iki:12' has a line without a column")
ikizama_e2e(query_no_place EXIT 64 COMMAND ikizama-dev query type query/main.iki
    STDERR_REGEX "^error: `type` needs a position")
ikizama_e2e(query_unknown EXIT 64 COMMAND ikizama-dev query kind query/main.iki:1:1
    STDERR_REGEX "^error: unknown question 'kind'")
ikizama_e2e(query_bad_all EXIT 64 COMMAND ikizama-dev query --all symbols query/main.iki
    STDERR_REGEX "^error: --all is an option of `outline` and of `members`")
ikizama_e2e(query_help EXIT 0 COMMAND ikizama-dev query --help STDOUT_REGEX "^Usage: ikizama-dev query" STDERR empty.stderr)
ikizama_e2e(query_outline EXIT 0 COMMAND ikizama-dev query outline query/geo.iki
    STDOUT query_outline.stdout STDERR empty.stderr)
ikizama_e2e(query_outline_native EXIT 0 COMMAND ikizama-dev query outline utf8
    STDOUT_REGEX "^fun .*;\n$" STDERR empty.stderr)
# A compiled library: by its file and by its name in the search path.
ikizama_e2e(query_outline_library EXIT 0 COMMAND ikizama-dev query outline geometry.ikl
    STDOUT query_outline_library.stdout STDERR empty.stderr REQUIRES example_library_lib)
ikizama_e2e(query_outline_library_name EXIT 0 COMMAND ikizama-dev query outline --lib-path . geometry
    STDOUT query_outline_library.stdout STDERR empty.stderr REQUIRES example_library_lib)
ikizama_e2e(query_outline_invalid EXIT 3 COMMAND ikizama-dev query outline hello.ikl
    STDERR_REGEX "^error: 'hello.ikl' is a program, not a library" REQUIRES query_invalid)
ikizama_e2e(query_invalid_library EXIT 0 COMMAND ikizamac -o hello.ikl hello.iki SETUP query_invalid)
