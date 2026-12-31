# T91: random programs compared with their twins in Python, and between the ways of running them (differential.py); the
# standard library compared with the one of Python on random values (library.py). A few here; more with the environment
# variable IKIZAMA_DIFFERENTIAL (`first-last`: the seeds). Skipped without Python.
find_package(Python3 COMPONENTS Interpreter QUIET)

if (NOT Python3_Interpreter_FOUND)
    message(STATUS "Python not found: the random programs compared with Python are left out")
    return()
endif ()

add_test(NAME differential_programs
    COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/differential.py --build-dir ${CMAKE_BINARY_DIR} --count 40)
set_tests_properties(differential_programs PROPERTIES TIMEOUT 1500 ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1" LABELS "long")

# The paths of Windows are not those that Python is asked about (posixpath).
if (NOT WIN32)
    add_test(NAME differential_library
        COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/library.py --build-dir ${CMAKE_BINARY_DIR})
    set_tests_properties(differential_library PROPERTIES TIMEOUT 600 ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1" LABELS "long")
endif ()
