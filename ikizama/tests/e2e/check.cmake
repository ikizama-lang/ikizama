# Runs one command of an end-to-end test (T20) and checks its exit code and output. Variables:
#   COMMAND          the command and its arguments, separated by "|"
#   WORKDIR          working directory
#   EXIT             expected exit code
#   STDOUT, STDERR   optional: files with the expected output (rewritten when IKIZAMA_BLESS=1)
#   STDOUT_REGEX, STDERR_REGEX
#                    optional: a regular expression that the output must match
#   NOT_WRITTEN      optional: a file (relative to WORKDIR) that the command must not write
#   INPUT            optional: a file given as stdin
# Line ends are normalized ("\r\n" -> "\n") before comparing: the expected files are the same on every platform.
cmake_minimum_required(VERSION 3.20) # policies of the project (a -P script starts with the old ones)

string(REPLACE "|" ";" command "${COMMAND}")
set(ENV{NO_COLOR} 1)
# IKIZAMA_BLESS rewrites the expected files below, never what the command reads (T44f: `ikizama-dev test` would rewrite
# its snapshots).
set(bless "$ENV{IKIZAMA_BLESS}")
unset(ENV{IKIZAMA_BLESS})
set(input)
if (INPUT)
    set(input INPUT_FILE "${INPUT}")
endif()
execute_process(
    COMMAND ${command}
    ${input}
    WORKING_DIRECTORY "${WORKDIR}"
    RESULT_VARIABLE code
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
)
string(REPLACE "\r\n" "\n" out "${out}")
string(REPLACE "\r\n" "\n" err "${err}")

set(failed FALSE)
if (NOT "${code}" STREQUAL "${EXIT}")
    message(SEND_ERROR "exit code ${code}, expected ${EXIT}")
    set(failed TRUE)
endif()

foreach (stream STDOUT STDERR)
    if (stream STREQUAL "STDOUT")
        set(actual "${out}")
    else()
        set(actual "${err}")
    endif()

    if (DEFINED ${stream} AND NOT "${${stream}}" STREQUAL "")
        if ("${bless}" STREQUAL "1")
            file(WRITE "${${stream}}" "${actual}")
        elseif (NOT EXISTS "${${stream}}")
            message(SEND_ERROR "missing ${${stream}} (run with IKIZAMA_BLESS=1 to create it)")
            set(failed TRUE)
        else()
            file(READ "${${stream}}" expected)
            string(REPLACE "\r\n" "\n" expected "${expected}")
            if (NOT "${actual}" STREQUAL "${expected}")
                message(SEND_ERROR "${stream} differs from ${${stream}}:\n--- expected\n${expected}\n--- actual\n${actual}")
                set(failed TRUE)
            endif()
        endif()
    endif()
endforeach()

if (DEFINED STDOUT_REGEX AND NOT "${STDOUT_REGEX}" STREQUAL "" AND NOT "${out}" MATCHES "${STDOUT_REGEX}")
    message(SEND_ERROR "stdout does not match '${STDOUT_REGEX}':\n${out}")
    set(failed TRUE)
endif()

if (DEFINED STDERR_REGEX AND NOT "${STDERR_REGEX}" STREQUAL "" AND NOT "${err}" MATCHES "${STDERR_REGEX}")
    message(SEND_ERROR "stderr does not match '${STDERR_REGEX}':\n${err}")
    set(failed TRUE)
endif()

if (NOT_WRITTEN AND EXISTS "${WORKDIR}/${NOT_WRITTEN}")
    message(SEND_ERROR "${NOT_WRITTEN} was written")
    set(failed TRUE)
endif()

if (failed)
    message(FATAL_ERROR "command: ${command}\n--- stdout\n${out}\n--- stderr\n${err}")
endif()
