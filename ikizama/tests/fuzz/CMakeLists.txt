# Fuzz targets (libFuzzer, Clang only), built with -DIKIZAMA_BUILD_FUZZERS=ON (preset linux-clang-fuzz): see README.md.
if (NOT IKIZAMA_BUILD_FUZZERS)
    return()
endif()

set(_CORPUS "${CMAKE_CURRENT_BINARY_DIR}/corpus")

set(_FUZZERS compiler bytecode library project messages)
set(_project_LIBRARIES ikizama::project)
set(_messages_LIBRARIES ikizama::lsp ikizama::dap ikizama::mcp)

foreach (_FUZZER IN LISTS _FUZZERS)
    IKIZAMA_FUN_DECLARE_TARGET_EXECUTABLE(${_FUZZER}fuzzer TESTS OUT ${_FUZZER}fuzzer)
    if (NOT ${TARGET_DECLARED})
        continue()
    endif()
    target_sources(${TARGET_NAME} PRIVATE ${_FUZZER}fuzzer.cpp)
    target_link_libraries(${TARGET_NAME} PRIVATE ikizama::compiler ikizama::vm ikizama::stdlib
        ${_${_FUZZER}_LIBRARIES})
    target_compile_definitions(${TARGET_NAME} PRIVATE
        IKIZAMA_FUZZ_LIBRARY_PROGRAM="${CMAKE_CURRENT_SOURCE_DIR}/library.iki"
        IKIZAMA_FUZZ_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
    target_link_options(${TARGET_NAME} PRIVATE -fsanitize=fuzzer)
    set(_${_FUZZER}_FUZZER ${TARGET_NAME})
endforeach()

# All of them.
add_custom_target(ikizama-fuzzers)

foreach (_FUZZER IN LISTS _FUZZERS)
    add_dependencies(ikizama-fuzzers ${_${_FUZZER}_FUZZER})
endforeach()

# The seeds: see corpus.cmake.
add_custom_target(ikizama-fuzz-corpus
    COMMAND ${CMAKE_COMMAND} -DIKIZAMAC=$<TARGET_FILE:ikizamac> -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/../..
            -DCORPUS=${_CORPUS} -P ${CMAKE_CURRENT_SOURCE_DIR}/corpus.cmake
    COMMENT "Seed corpus of the fuzzers in ${_CORPUS}"
    VERBATIM)

# The fuzzers run their seeds once: they build, they start and the seeds pass (a short check, not fuzzing).
add_test(NAME fuzz_corpus
         COMMAND ${CMAKE_COMMAND} -DIKIZAMAC=$<TARGET_FILE:ikizamac> -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/../..
                 -DCORPUS=${_CORPUS} -P ${CMAKE_CURRENT_SOURCE_DIR}/corpus.cmake)
set_tests_properties(fuzz_corpus PROPERTIES FIXTURES_SETUP fuzz_corpus)
foreach (_FUZZER IN LISTS _FUZZERS)
    add_test(NAME fuzz_${_FUZZER}_seeds COMMAND ${_${_FUZZER}_FUZZER} -runs=0 ${_CORPUS}/${_FUZZER})
    set_tests_properties(fuzz_${_FUZZER}_seeds PROPERTIES FIXTURES_REQUIRED fuzz_corpus)
endforeach()
