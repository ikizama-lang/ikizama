# T88: the evaluation suite of evals/, without a model: the solutions of its tasks pass their tests, the script judges and
# reports recorded answers. Skipped without Python.
find_package(Python3 COMPONENTS Interpreter QUIET)

if (NOT Python3_Interpreter_FOUND)
    message(STATUS "Python not found: the tests of the evaluation suite are left out")
    return()
endif ()

set(IKIZAMA_EVALS ${PROJECT_SOURCE_DIR}/evals)

add_test(NAME evals_solutions
    COMMAND Python3::Interpreter ${IKIZAMA_EVALS}/run.py --check --build-dir ${CMAKE_BINARY_DIR})
add_test(NAME evals_tests COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/evalstests.py ${CMAKE_BINARY_DIR})
set_tests_properties(evals_solutions evals_tests PROPERTIES TIMEOUT 600 ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1")

# Their programs are formatted (but the ones to correct, some of which do not compile).
file(GLOB evals_programs CONFIGURE_DEPENDS ${IKIZAMA_EVALS}/tasks/*/solution.iki ${IKIZAMA_EVALS}/tasks/*/tests.iki
    ${IKIZAMA_EVALS}/tasks/*/program.iki ${IKIZAMA_EVALS}/tasks/*/files/*.iki)
add_test(NAME evals_formatted COMMAND ikizamadev fmt --check ${evals_programs})
